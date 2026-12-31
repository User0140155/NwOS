#include "e1000e.h"
#include "pci.h"
#include "timer.h"
#include "../memory/mmu.h"
#include "../memory/pmm.h"

/* Register offsets (82574L / I217-I219 register space) */
#define REG_CTRL        0x00000
#define REG_STATUS      0x00008
#define REG_CTRL_EXT    0x00018
#define REG_ICR         0x000C0
#define REG_IMC         0x000D8
#define REG_RCTL        0x00100
#define REG_RDBAL0      0x02800
#define REG_RDBAH0      0x02804
#define REG_RDLEN0      0x02808
#define REG_RDH0        0x02810
#define REG_RDT0        0x02818
#define REG_RXDCTL0     0x02828
#define REG_TCTL        0x00400
#define REG_TIPG        0x00410
#define REG_TDBAL0      0x03800
#define REG_TDBAH0      0x03804
#define REG_TDLEN0      0x03808
#define REG_TDH0        0x03810
#define REG_TDT0        0x03818
#define REG_TXDCTL0     0x03828
#define REG_MTA         0x05200
#define REG_RAL0        0x05400
#define REG_RAH0        0x05404

#define CTRL_ASDE       (1u << 5)
#define CTRL_SLU        (1u << 6)
#define CTRL_RST        (1u << 26)

#define CTRL_EXT_DRV_LOAD   (1u << 28)

#define STATUS_LU       (1u << 1)

#define RCTL_EN         (1u << 1)
#define RCTL_BAM        (1u << 15)
#define RCTL_SECRC      (1u << 26)

#define TCTL_EN         (1u << 1)
#define TCTL_PSP        (1u << 3)
#define TCTL_CT         (0x0Fu << 4)
#define TCTL_COLD       (0x40u << 12)

#define TX_CMD_EOP      0x01
#define TX_CMD_IFCS     0x02
#define TX_CMD_RS       0x08
#define DESC_DD         0x01

#define RX_N    16
#define TX_N    8
#define BUF_SZ  2048

typedef struct {
    unsigned long long addr;
    unsigned short length;
    unsigned short csum;
    unsigned char status;
    unsigned char errors;
    unsigned short special;
} __attribute__((packed)) e1000e_rx_desc_t;

typedef struct {
    unsigned long long addr;
    unsigned short length;
    unsigned char cso;
    unsigned char cmd;
    unsigned char status;
    unsigned char css;
    unsigned short special;
} __attribute__((packed)) e1000e_tx_desc_t;

static volatile unsigned char *mmio;
static e1000e_rx_desc_t *rx_ring;
static e1000e_tx_desc_t *tx_ring;
static unsigned char *rx_bufs;
static unsigned char *tx_bufs;
static unsigned char mac[6];
static unsigned int rx_cur;
static unsigned int tx_tail;
static int ready;

static inline unsigned int rd32(unsigned int reg)
{
    return *(volatile unsigned int *)(mmio + reg);
}

static inline void wr32(unsigned int reg, unsigned int v)
{
    *(volatile unsigned int *)(mmio + reg) = v;
}

#define E1000E_DEBUG_LOCAL 1
#if E1000E_DEBUG_LOCAL
extern void print(const char *s);
extern void print_int(int n);
static void dbg(const char *s, int n) { print("[e1000e] "); print(s); print_int(n); print("\n"); }
#else
static void dbg(const char *s, int n) { (void)s; (void)n; }
#endif

static void delay_ms(unsigned int ms)
{
    unsigned long long t = timer_ms();
    while (timer_ms() - t < ms)
        __asm__ volatile ("pause");
}

static const struct { unsigned short vendor, device; } supported_ids[] = {
    /* Desktop / server PCIe controllers */
    { 0x8086, 0x10D3 }, /* 82574L (also QEMU -nic model=e1000e) */
    { 0x8086, 0x10D4 }, /* 82574L                                */
    { 0x8086, 0x10D5 }, /* 82574L                                */
    { 0x8086, 0x10F0 }, /* 82571EB                               */
    { 0x8086, 0x10F1 }, /* 82571EB                               */
    { 0x8086, 0x10F4 }, /* 82572EI                               */
    { 0x8086, 0x10F5 }, /* 82572EI                               */
    { 0x8086, 0x10F6 }, /* 82572EI                               */
    { 0x8086, 0x10AA }, /* 82573L                                */
    { 0x8086, 0x10AB }, /* 82573L                                */
    { 0x8086, 0x10C9 }, /* 82576EB                               */
    { 0x8086, 0x10C0 }, /* 82576EB                               */
    { 0x8086, 0x1502 }, /* 82579LM                               */
    { 0x8086, 0x1503 }, /* 82579LM                               */
    { 0x8086, 0x1507 }, /* 82579V                                */
    /* PCH integrated LAN: I217 / I218 / I219 */
    { 0x8086, 0x153A }, /* I217-LM */
    { 0x8086, 0x153B }, /* I217-V  */
    { 0x8086, 0x1559 }, /* I218-LM */
    { 0x8086, 0x155A }, /* I218-V  */
    { 0x8086, 0x15A0 }, /* I218-LM */
    { 0x8086, 0x15A1 }, /* I218-V  */
    { 0x8086, 0x15A2 }, /* I218-LM */
    { 0x8086, 0x15A3 }, /* I218-V  */
    { 0x8086, 0x156F }, /* I219-LM */
    { 0x8086, 0x1570 }, /* I219-V  */
    { 0x8086, 0x15B7 }, /* I219-LM */
    { 0x8086, 0x15B8 }, /* I219-V  */
    { 0x8086, 0x15B9 }, /* I219-LM */
    { 0x8086, 0x15BB }, /* I219-V  */
    { 0x8086, 0x15BC }, /* I219-LM */
    { 0x8086, 0x15BD }, /* I219-V  */
    { 0x8086, 0x15BE }, /* I219-V  */
    { 0x8086, 0x15D6 }, /* I219-LM */
    { 0x8086, 0x15D7 }, /* I219-V  */
    { 0x8086, 0x15D8 }, /* I219-LM */
    { 0x8086, 0x15E0 }, /* I219-V  */
    { 0x8086, 0x15E1 }, /* I219-V  */
    { 0x8086, 0x15E2 }, /* I219-LM */
    { 0x8086, 0x15E3 }, /* I219-V  */
    { 0x8086, 0x0D4C }, /* I219-LM */
    { 0x8086, 0x0D4D }, /* I219-V  */
    { 0x8086, 0x0D4E }, /* I219-LM */
    { 0x8086, 0x0D4F }, /* I219-V  */
    { 0x8086, 0x0D50 }, /* I219-LM */
    { 0x8086, 0x0D51 }, /* I219-V  */
    { 0x8086, 0x0D52 }, /* I219-LM */
    { 0x8086, 0x0D53 }, /* I219-V  */
    { 0x8086, 0x0D54 }, /* I219-LM */
    { 0x8086, 0x0D55 }, /* I219-V  */
};

static int find_supported(pci_dev_t *dev)
{
    for (unsigned int i = 0; i < sizeof(supported_ids) / sizeof(supported_ids[0]); i++) {
        if (pci_find(supported_ids[i].vendor, supported_ids[i].device, dev))
            return 1;
    }
    return 0;
}

int e1000e_probe(void)
{
    pci_dev_t dev;
    uint64_t bar = 0, phys = 0;
    int is64 = 0;

    if (ready)
        return 0;

    timer_init();
    if (!find_supported(&dev)) { dbg("no device ", 0); return -1; }
    dbg("device ", dev.device_id);

    pci_set_power_d0(&dev);
    if (!pci_enable_mem_busmaster(&dev)) { dbg("busmaster ", -2); return -2; }

    if (!pci_get_mmio_bar(&dev, 0, &bar, &is64) || bar == 0) { dbg("bar ", -3); return -3; }
    dbg("bar lo ", (int)bar);

    if (bar >= MMU_IDENTITY_MAP_LIMIT ||
        0x20000ull > MMU_IDENTITY_MAP_LIMIT - bar)
        return -4;

    mmio = (volatile unsigned char *)(uintptr_t)bar;
    mmu_mark_mmio_uncached(bar, 0x20000);

    /* Mask interrupts and issue a device reset. */
    wr32(REG_IMC, 0xFFFFFFFFu);
    (void)rd32(REG_ICR);
    wr32(REG_CTRL, rd32(REG_CTRL) | CTRL_RST);

    dbg("pre-reset ctrl ", (int)rd32(REG_CTRL));
    unsigned long long t = timer_ms();
    while (rd32(REG_CTRL) & CTRL_RST) {
        if (timer_ms() - t > 200) { dbg("reset timeout ", -5); return -5; }
        __asm__ volatile ("pause");
    }
    dbg("post-reset ctrl ", (int)rd32(REG_CTRL));

    /* Tell PCH management firmware that a driver owns the device. */
    wr32(REG_CTRL_EXT, rd32(REG_CTRL_EXT) | CTRL_EXT_DRV_LOAD);
    wr32(REG_IMC, 0xFFFFFFFFu);
    (void)rd32(REG_ICR);
    wr32(REG_CTRL, (rd32(REG_CTRL) | CTRL_SLU | CTRL_ASDE) &
                   ~((1u << 3) | (1u << 30) | (1u << 31)));

    /* The MAC is loaded from NVM into RAL0/RAH0 by the hardware on reset. */
    unsigned int ral = rd32(REG_RAL0);
    unsigned int rah = rd32(REG_RAH0);
    mac[0] = (unsigned char)(ral);
    mac[1] = (unsigned char)(ral >> 8);
    mac[2] = (unsigned char)(ral >> 16);
    mac[3] = (unsigned char)(ral >> 24);
    mac[4] = (unsigned char)(rah);
    mac[5] = (unsigned char)(rah >> 8);

    dbg("ral ", (int)ral); dbg("rah ", (int)rah);
    if ((ral | (rah & 0xFFFFu)) == 0 ||
        (ral == 0xFFFFFFFFu && (rah & 0xFFFFu) == 0xFFFFu)) { dbg("no mac ", -6); return -6; }

    wr32(REG_RAL0, ral);
    wr32(REG_RAH0, (rah & 0xFFFFu) | (1u << 31));

    for (unsigned int i = 0; i < 128; i++)
        wr32(REG_MTA + i * 4, 0);

    /* One contiguous DMA32 allocation, rings 128-byte aligned. */
    size_t rx_ring_sz = sizeof(e1000e_rx_desc_t) * RX_N;   /* 256 */
    size_t tx_ring_sz = sizeof(e1000e_tx_desc_t) * TX_N;   /* 128 */
    size_t total = rx_ring_sz + tx_ring_sz +
                   RX_N * BUF_SZ + TX_N * BUF_SZ;
    void *mem = pmm_alloc_dma32(total, 4096, &phys);
    if (!mem) { dbg("dma fail free pages ", (int)pmm_free_page_count()); dbg("total ", (int)pmm_total_bytes()); return -7; }
    dbg("dma phys ", (int)phys);

    unsigned char *p = (unsigned char *)mem;
    rx_ring = (e1000e_rx_desc_t *)p; p += rx_ring_sz;
    tx_ring = (e1000e_tx_desc_t *)p; p += tx_ring_sz;
    rx_bufs = p; p += RX_N * BUF_SZ;
    tx_bufs = p;

    for (unsigned int i = 0; i < RX_N; i++) {
        uint64_t b = (uint64_t)(uintptr_t)(rx_bufs + i * BUF_SZ);
        rx_ring[i].addr = b;
        rx_ring[i].length = 0;
        rx_ring[i].csum = 0;
        rx_ring[i].status = 0;
        rx_ring[i].errors = 0;
        rx_ring[i].special = 0;
    }
    for (unsigned int i = 0; i < TX_N; i++) {
        uint64_t b = (uint64_t)(uintptr_t)(tx_bufs + i * BUF_SZ);
        tx_ring[i].addr = b;
        tx_ring[i].length = 0;
        tx_ring[i].cso = 0;
        tx_ring[i].cmd = 0;
        tx_ring[i].status = DESC_DD;
        tx_ring[i].css = 0;
        tx_ring[i].special = 0;
    }

    rx_cur = 0;
    tx_tail = 0;

    wr32(REG_RDBAL0, (unsigned int)(phys + rx_ring_sz));
    wr32(REG_RDBAH0, (unsigned int)((phys + rx_ring_sz) >> 32));
    wr32(REG_RDLEN0, (unsigned int)rx_ring_sz);
    wr32(REG_RDH0, 0);
    wr32(REG_RDT0, RX_N - 1);
    wr32(REG_RXDCTL0, (rd32(REG_RXDCTL0) & ~0x007F0000u) | 0x01000000u);
    wr32(REG_RCTL, RCTL_EN | RCTL_BAM | RCTL_SECRC);

    wr32(REG_TDBAL0, (unsigned int)(phys + rx_ring_sz + tx_ring_sz));
    wr32(REG_TDBAH0, (unsigned int)((phys + rx_ring_sz + tx_ring_sz) >> 32));
    wr32(REG_TDLEN0, (unsigned int)tx_ring_sz);
    wr32(REG_TDH0, 0);
    wr32(REG_TDT0, 0);
    wr32(REG_TIPG, 0x0060200A);
    wr32(REG_TXDCTL0, (rd32(REG_TXDCTL0) & ~0x007F0000u) | 0x01010000u);
    wr32(REG_TCTL, TCTL_EN | TCTL_PSP | TCTL_CT | TCTL_COLD);

    delay_ms(5);
    dbg("status ", (int)rd32(REG_STATUS));
    ready = 1;
    return 0;
}

int e1000e_link_up(void)
{
    return (ready && (rd32(REG_STATUS) & STATUS_LU)) ? 1 : 0;
}

const unsigned char *e1000e_mac(void)
{
    return mac;
}

int e1000e_send(const void *frame, unsigned int len)
{
    if (!ready || !frame || len == 0 || len > BUF_SZ)
        return -1;

    unsigned int i = tx_tail;
    volatile e1000e_tx_desc_t *d = &tx_ring[i];

    unsigned long long t = timer_ms();
    while (!(d->status & DESC_DD)) {
        if (timer_ms() - t > 100)
            return -2;
        __asm__ volatile ("pause");
    }

    const unsigned char *src = (const unsigned char *)frame;
    for (unsigned int k = 0; k < len; k++)
        tx_bufs[i * BUF_SZ + k] = src[k];

    d->addr = (unsigned long long)(uintptr_t)(tx_bufs + i * BUF_SZ);
    d->length = (unsigned short)len;
    d->cso = 0;
    d->css = 0;
    d->special = 0;
    d->status = 0;
    __asm__ volatile ("" : : : "memory");
    d->cmd = TX_CMD_EOP | TX_CMD_IFCS | TX_CMD_RS;
    __asm__ volatile ("" : : : "memory");

    tx_tail = (i + 1) % TX_N;
    wr32(REG_TDT0, tx_tail);
    return 0;
}

int e1000e_recv(void *buf, unsigned int max)
{
    if (!ready || !buf)
        return 0;

    volatile e1000e_rx_desc_t *d = &rx_ring[rx_cur];
    if (!(d->status & DESC_DD))
        return 0;

    unsigned int len = d->length;
    int result = 0;

    if (d->errors == 0 && len > 0) {
        if (len > max)
            len = max;
        const unsigned char *src = rx_bufs + rx_cur * BUF_SZ;
        unsigned char *dst = (unsigned char *)buf;
        for (unsigned int k = 0; k < len; k++)
            dst[k] = src[k];
        result = (int)len;
    }

    d->status = 0;
    d->errors = 0;
    __asm__ volatile ("" : : : "memory");
    wr32(REG_RDT0, rx_cur);
    rx_cur = (rx_cur + 1) % RX_N;
    return result;
}

const nic_driver_t e1000e_driver = {
    .name = "Intel e1000e",
    .probe = e1000e_probe,
    .link_up = e1000e_link_up,
    .mac = e1000e_mac,
    .send = e1000e_send,
    .recv = e1000e_recv,
};
