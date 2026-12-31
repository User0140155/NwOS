#include "xhci.h"
#include "msd.h"
#include "../../sys/kernel/desk/desk.h"
#include "../keyboard.h"
#include "../mouse.h"
#include "../../sys/kernel/network/pci.h"
#include "../../sys/kernel/memory/pmm.h"
#include "../../sys/kernel/memory/mmu.h"
#include "../../sys/kernel/kernel.h"
#include <stdint.h>
#include <stddef.h>

#define XHCI_MAX_CONTROLLERS       16
#define XHCI_RING_TRBS             256u
#define XHCI_EVENT_TRBS            256u
#define XHCI_CONTROL_BUFFER_SIZE   4096u
#define XHCI_CONFIG_LIMIT          4096u
#define XHCI_CMD_TIMEOUT_US        2000000ull
#define XHCI_XFER_TIMEOUT_US       1000000ull
#define XHCI_POLL_XFER_TIMEOUT_US  100000ull
#define XHCI_PORT_TIMEOUT_US       500000ull
#define XHCI_HUB_MAX_DEPTH         4u
#define XHCI_PAGE_SIZE             4096u
#define XHCI_EXT_CAP_LIMIT         0x40000u
#define XHCI_MMIO_MAP_SIZE         0x100000ull
#define XHCI_PORT_SCAN_US          250000ull
#define XHCI_PORT_RETRY_US         500000ull
#define XHCI_PORT_ATTEMPTS         3u
#define XHCI_SLOT_PAGES            9u

#define XHCI_CAP_CAPLENGTH         0x00u
#define XHCI_CAP_HCSPARAMS1        0x04u
#define XHCI_CAP_HCSPARAMS2        0x08u
#define XHCI_CAP_HCCPARAMS1        0x10u
#define XHCI_CAP_DBOFF             0x14u
#define XHCI_CAP_RTSOFF            0x18u
#define XHCI_USBCMD                0x00u
#define XHCI_USBSTS                0x04u
#define XHCI_PAGESIZE              0x08u
#define XHCI_CRCR                  0x18u
#define XHCI_DCBAAP                0x30u
#define XHCI_CONFIG                0x38u
#define XHCI_PORTSC_BASE           0x400u
#define XHCI_PORTSC_STRIDE         0x10u

#define XHCI_CMD_RUN               (1u << 0)
#define XHCI_CMD_RESET             (1u << 1)
#define XHCI_STS_HALTED            (1u << 0)
#define XHCI_STS_HSE               (1u << 2)
#define XHCI_STS_EINT              (1u << 3)
#define XHCI_STS_PCD               (1u << 4)
#define XHCI_STS_NOT_READY         (1u << 11)
#define XHCI_STS_HCE               (1u << 12)
#define XHCI_PORT_CCS              (1u << 0)
#define XHCI_PORT_PED              (1u << 1)
#define XHCI_PORT_PR               (1u << 4)
#define XHCI_PORT_PP               (1u << 9)
#define XHCI_PORT_SPEED_SHIFT      10u
#define XHCI_PORT_SPEED_MASK       (0xFu << XHCI_PORT_SPEED_SHIFT)
#define XHCI_PORT_WPR              (1u << 31)
#define XHCI_PORT_CHANGE_BITS      (0x7Fu << 17)
#define XHCI_TRB_CYCLE             (1u << 0)
#define XHCI_TRB_TOGGLE_CYCLE      (1u << 1)
#define XHCI_TRB_CHAIN             (1u << 4)
#define XHCI_TRB_IOC               (1u << 5)
#define XHCI_TRB_ISP               (1u << 2)
#define XHCI_TRB_IDT               (1u << 6)
#define XHCI_TRB_TYPE_SHIFT        10u
#define XHCI_TRB_TYPE_MASK         (0x3Fu << XHCI_TRB_TYPE_SHIFT)
#define XHCI_TRB_DIR_IN            (1u << 16)
#define XHCI_TRB_LINK               6u
#define XHCI_TRB_ENABLE_SLOT        9u
#define XHCI_TRB_DISABLE_SLOT      10u
#define XHCI_TRB_ADDRESS_DEVICE    11u
#define XHCI_TRB_CONFIGURE_EP      12u
#define XHCI_TRB_EVALUATE_CONTEXT  13u
#define XHCI_TRB_RESET_ENDPOINT    14u
#define XHCI_TRB_STOP_ENDPOINT     15u
#define XHCI_TRB_SET_TR_DEQUEUE    16u
#define XHCI_TRB_SETUP_STAGE        2u
#define XHCI_TRB_DATA_STAGE         3u
#define XHCI_TRB_STATUS_STAGE       4u
#define XHCI_TRB_NORMAL             1u
#define XHCI_EVENT_TRANSFER         32u
#define XHCI_EVENT_COMMAND          33u
#define XHCI_EVENT_PORT             34u
#define XHCI_CC_SUCCESS             1u
#define XHCI_CC_STALL               6u
#define XHCI_CC_SHORT_PACKET        13u
#define XHCI_RT_INTERRUPTER0        0x20u
#define XHCI_IMAN                   0x00u
#define XHCI_IMOD                   0x04u
#define XHCI_ERSTSZ                 0x08u
#define XHCI_ERSTBA                 0x10u
#define XHCI_ERDP                   0x18u
#define XHCI_IMAN_IP                (1u << 0)
#define XHCI_ERDP_EHB               (1u << 3)
#define XHCI_EP0_ID                 1u
#define XHCI_USB_EP_INTERRUPT_IN    7u

#define XHCI_SPEED_LOW              1u
#define XHCI_SPEED_FULL             2u
#define XHCI_SPEED_HIGH             3u
#define XHCI_SPEED_SUPER            4u
#define XHCI_SPEED_SUPER_PLUS       5u
static int xhci_wait_microframes(uint32_t ticks);
struct xhci_trb { uint32_t d[4]; } __attribute__((aligned(16)));
typedef struct xhci_trb xhci_trb_t;
typedef struct xhci_erst_entry {
    uint64_t base;
    uint32_t size;
    uint32_t reserved;
} __attribute__((packed)) xhci_erst_entry_t;

#define HID_MAX_SEGS 16u
typedef struct xhci_kbd_layout {
    uint8_t valid, has_id, report_id, nsegs;
    uint16_t seg_off[HID_MAX_SEGS], seg_count[HID_MAX_SEGS], seg_base[HID_MAX_SEGS];
    uint16_t arr_off, arr_umin, arr_lmin;
    uint8_t arr_size, arr_count;
    uint16_t report_bytes;
} xhci_kbd_layout_t;

typedef struct xhci_mouse_layout {
    uint8_t valid, report_id, button_count, x_size, y_size;
    uint16_t button_off, x_off, y_off, report_bytes;
    uint16_t wheel_off;
    uint8_t wheel_size;
} xhci_mouse_layout_t;

#define XHCI_MAX_KEYBOARDS         8u   /* HID endpoints: keyboards and mice */

typedef struct xhci_keyboard {
    xhci_trb_t *ring;
    uint8_t *report_buffer;
    uint64_t ring_phys, report_phys;
    uint32_t events;
    uint16_t index;
    uint8_t cycle, used, slot_id, endpoint_id;
    uint16_t packet_size;
    uint8_t report_offset, report_id, pending, errors, need_recover, fail_cc;
    uint8_t use_layout;
    uint16_t queue_len;
    uint8_t root_port;
    uint8_t *dev_ctx;
    xhci_trb_t *ep0_ring;
    uint64_t ep0_ring_phys;
    uint8_t *ctl_buf;
    uint16_t ep0_index;
    uint8_t ep0_cycle, iface, fallback, fb_fail;
    uint8_t fb_last[8];
    uint64_t fb_last_us;
    uint32_t fb_polls, fb_reports;
    uint16_t desc_len;
    uint8_t desc[256];                  /* kept for the F12 dump */
    xhci_kbd_layout_t layout, layout2;
    uint8_t is_mouse;
    xhci_mouse_layout_t mouse;
} xhci_keyboard_t;

static void keyboard_handle_event(const xhci_trb_t *ev);

typedef struct xhci_state {
    volatile uint8_t *mmio, *op, *runtime, *doorbells;
    uint32_t max_ports, max_slots, context_size;
    uint64_t dcbaa_phys, command_ring_phys, event_ring_phys, erst_phys;
    uint64_t device_context_phys, input_context_phys, ep0_ring_phys;
    uint64_t keyboard_ring_phys, control_buffer_phys, config_buffer_phys;
    uint64_t report_buffer_phys;
    uint64_t *dcbaa, *scratchpad_array;
    xhci_trb_t *command_ring, *event_ring, *ep0_ring, *keyboard_ring;
    xhci_erst_entry_t *erst;
    uint8_t *device_context, *input_context, *control_buffer;
    uint8_t *config_buffer, *report_buffer;
    uint16_t command_index, event_index, ep0_index, keyboard_index;
    uint8_t command_cycle, event_cycle, ep0_cycle, keyboard_cycle;
    uint8_t slot_id, port_id, speed, speed_class, protocol_major;
    uint8_t keyboard_endpoint_id, keyboard_interface;
    uint16_t keyboard_packet_size;
    uint8_t keyboard_interval;
    uint8_t keyboard_report_offset, keyboard_report_id;
    uint8_t keyboard_boot_protocol, keyboard_pending, ready, initialized;
    uint8_t keyboard_via_hub, port_power_control, controller_running;
    uint16_t keyboard_report_descriptor_length;
    uint32_t root_connected_ports, root_reset_ports;
    uint64_t next_port_scan_us;
    uint64_t port_retry_us[256];
    uint8_t port_done[256], port_tries[256];
    uint8_t slot_port[256];                 /* root port that owns a slot  */
    void *slot_pages[256][XHCI_SLOT_PAGES]; /* freed when it is unplugged  */
    uint8_t pci_bus, pci_slot, pci_func, enum_error;
    uint32_t hubs_seen, hub_status_errors, hub_connected_ports, hub_reset_ports;
    uint8_t port_protocol[256];
    uint8_t speed_class_by_protocol[4][16];
    uint8_t speed_id_by_class[4][6];
    const char *last_error;
    const char *status;
    uint8_t bios_released;
    uint8_t keyboard_errors, diag;
    uint8_t last_xfer_cc, last_cmd_cc;
    uint32_t dbg_xfer_events, dbg_xfer_errors, dbg_reports, dbg_polls;
    xhci_keyboard_t keyboards[XHCI_MAX_KEYBOARDS];
    uint8_t keyboard_count;
    xhci_kbd_layout_t kbd_layout, kbd_layout2;
    xhci_mouse_layout_t mouse_layout;
    uint8_t stash_is_mouse;
    uint8_t keyboard_use_layout;
    uint32_t dbg_unmatched;
    uint8_t last_unm_slot, last_unm_ep, last_unm_cc;
} xhci_state_t;

typedef struct xhci_device_snapshot {
    uint64_t device_context_phys, input_context_phys, ep0_ring_phys;
    uint64_t control_buffer_phys, config_buffer_phys;
    uint8_t *device_context, *input_context;
    xhci_trb_t *ep0_ring;
    uint8_t *control_buffer, *config_buffer;
    uint16_t ep0_index;
    uint8_t ep0_cycle, slot_id, port_id, speed, speed_class, protocol_major;
} xhci_device_snapshot_t;

/* One state per controller: AM4/AM5 boards expose two or three of them. */
static xhci_state_t g_controllers[XHCI_MAX_CONTROLLERS];
static uint32_t g_controller_count;
static xhci_state_t *g_cur=&g_controllers[0];
#define g_xhci (*g_cur)
extern unsigned long long timer_us(void);
static void xhci_stage(const char *s)
{
    if (g_xhci.diag) { print("[XHCI]   "); print(s); print("\n"); }
}

static inline void xhci_pause(void) { __asm__ volatile("pause" ::: "memory"); }
static inline uint32_t mmio_read32(volatile uint8_t *b, uint32_t o)
{ return *(volatile uint32_t *)(b + o); }
static inline void mmio_write32(volatile uint8_t *b, uint32_t o, uint32_t v)
{ *(volatile uint32_t *)(b + o) = v; }
static inline void mmio_write64(volatile uint8_t *b, uint32_t o, uint64_t v)
{
    mmio_write32(b, o, (uint32_t)v);
    mmio_write32(b, o + 4u, (uint32_t)(v >> 32));
}
static void zero_bytes(void *ptr, size_t n)
{
    volatile uint8_t *p=(volatile uint8_t *)ptr;
    for (size_t i=0;i<n;++i) p[i]=0;
}
static void *dma_alloc(size_t n,size_t a,uint64_t *phys)
{
    void *p=pmm_alloc_dma32(n,a,phys);
    /* a drive plugged in while a window polls the keyboard: the memory is the
       driver's, not that window's */
    desk_track_free((uintptr_t)p);
    return p;
}
static uint32_t trb_type(uint32_t c)
{ return (c & XHCI_TRB_TYPE_MASK) >> XHCI_TRB_TYPE_SHIFT; }
static uint32_t *ctx_in(uint32_t index)
{ return (uint32_t *)(g_xhci.input_context + (size_t)index * g_xhci.context_size); }
static volatile uint32_t *ctx_out(uint32_t index)
{ return (volatile uint32_t *)(g_xhci.device_context + (size_t)index * g_xhci.context_size); }
static void dbg_value(const char *what,uint32_t value)
{
    if (!g_xhci.diag) return;
    print(what); print_int(value); print("\n");
}
static void dbg_hex(const char *what,uint32_t value)
{
    static const char digits[]="0123456789ABCDEF";
    char text[11];
    if (!g_xhci.diag) return;
    text[0]='0'; text[1]='x';
    for (unsigned int i=0;i<8u;++i) text[2u+i]=digits[(value>>(28u-4u*i))&0xFu];
    text[10]=0;
    print(what); print(text); print("\n");
}
static void speed_fill_usb2_defaults(void)
{
    if (!g_xhci.speed_class_by_protocol[2][1] && !g_xhci.speed_id_by_class[2][XHCI_SPEED_FULL]) {
        g_xhci.speed_class_by_protocol[2][1]=XHCI_SPEED_FULL;
        g_xhci.speed_id_by_class[2][XHCI_SPEED_FULL]=1;
    }
    if (!g_xhci.speed_class_by_protocol[2][2] && !g_xhci.speed_id_by_class[2][XHCI_SPEED_LOW]) {
        g_xhci.speed_class_by_protocol[2][2]=XHCI_SPEED_LOW;
        g_xhci.speed_id_by_class[2][XHCI_SPEED_LOW]=2;
    }
    if (!g_xhci.speed_class_by_protocol[2][3] && !g_xhci.speed_id_by_class[2][XHCI_SPEED_HIGH]) {
        g_xhci.speed_class_by_protocol[2][3]=XHCI_SPEED_HIGH;
        g_xhci.speed_id_by_class[2][XHCI_SPEED_HIGH]=3;
    }
}

static uint8_t speed_class_for(uint8_t protocol, uint8_t speed_id)
{
    if (protocol > 3u || speed_id > 15u) return 0;
    return g_xhci.speed_class_by_protocol[protocol][speed_id];
}
static uint8_t speed_id_for(uint8_t protocol, uint8_t speed_class)
{
    if (protocol > 3u || speed_class > 5u) return 0;
    return g_xhci.speed_id_by_class[protocol][speed_class];
}
static int parse_supported_protocols(uint32_t hccparams1)
{
    uint32_t offset=((hccparams1 >> 16) & 0xFFFFu) * 4u;
    uint32_t visited=0;
    int found=0;

    if (!offset || offset < 0x20u || offset >= XHCI_EXT_CAP_LIMIT) return 0;
    while (offset && offset + 16u <= XHCI_EXT_CAP_LIMIT && visited++ < 128u) {
        uint32_t header=mmio_read32(g_xhci.mmio,offset);
        uint8_t id=(uint8_t)header;
        uint8_t next=(uint8_t)(header >> 8);
        if (id==2u) {
            uint8_t minor=(uint8_t)(header >> 16);
            uint8_t major=(uint8_t)(header >> 24);
            uint32_t name=mmio_read32(g_xhci.mmio,offset+4u);
            uint32_t ports=mmio_read32(g_xhci.mmio,offset+8u);
            uint8_t first=(uint8_t)ports;
            uint8_t count=(uint8_t)(ports >> 8);
            uint8_t psic=(uint8_t)(ports >> 28);
            if (name==0x20425355u && (major==2u || major==3u) &&
                first!=0u && count!=0u &&
                (uint32_t)first+(uint32_t)count-1u<=g_xhci.max_ports &&
                offset+16u+(uint32_t)psic*4u<=XHCI_EXT_CAP_LIMIT) {
                for (uint32_t p=first;p<(uint32_t)first+count;++p)
                    g_xhci.port_protocol[p]=major;
                found=1;
                if (psic) {
                    for (uint8_t i=0;i<psic;++i) {
                        uint32_t psi=mmio_read32(g_xhci.mmio,offset+16u+(uint32_t)i*4u);
                        uint8_t psiv=(uint8_t)(psi & 0x0Fu);
                        uint8_t exp=(uint8_t)((psi >> 4) & 3u);
                        uint8_t plt=(uint8_t)((psi >> 6) & 3u);
                        uint8_t lp=(uint8_t)((psi >> 14) & 3u);
                        uint32_t mantissa=psi >> 16;
                        uint64_t rate=mantissa;
                        static const uint32_t units[4]={1u,1000u,1000000u,1000000000u};
                        uint8_t cls=0;
                        if (psiv==0u || !mantissa || plt==1u || plt==3u) continue;
                        rate *= units[exp];
                        if (major==2u) {
                            if (rate < 3000000ull) cls=XHCI_SPEED_LOW;
                            else if (rate < 100000000ull) cls=XHCI_SPEED_FULL;
                            else cls=XHCI_SPEED_HIGH;
                        } else {
                            cls=(lp==1u || rate>=8000000000ull) ?
                                XHCI_SPEED_SUPER_PLUS : XHCI_SPEED_SUPER;
                        }
                        g_xhci.speed_class_by_protocol[major][psiv]=cls;
                        if (!g_xhci.speed_id_by_class[major][cls])
                            g_xhci.speed_id_by_class[major][cls]=psiv;
                    }
                } else if (major==2u) {
                    g_xhci.speed_class_by_protocol[2][1]=XHCI_SPEED_FULL;
                    g_xhci.speed_class_by_protocol[2][2]=XHCI_SPEED_LOW;
                    g_xhci.speed_class_by_protocol[2][3]=XHCI_SPEED_HIGH;
                    g_xhci.speed_id_by_class[2][XHCI_SPEED_FULL]=1;
                    g_xhci.speed_id_by_class[2][XHCI_SPEED_LOW]=2;
                    g_xhci.speed_id_by_class[2][XHCI_SPEED_HIGH]=3;
                } else if (major==3u) {
                    g_xhci.speed_class_by_protocol[3][4]=XHCI_SPEED_SUPER;
                    g_xhci.speed_id_by_class[3][XHCI_SPEED_SUPER]=4;
                    if (minor>=0x10u) {
                        g_xhci.speed_class_by_protocol[3][5]=XHCI_SPEED_SUPER_PLUS;
                        g_xhci.speed_id_by_class[3][XHCI_SPEED_SUPER_PLUS]=5;
                    }
                    if (minor>=0x20u) {
                        g_xhci.speed_class_by_protocol[3][6]=XHCI_SPEED_SUPER_PLUS;
                        g_xhci.speed_class_by_protocol[3][7]=XHCI_SPEED_SUPER_PLUS;
                    }
                }
                if (major==2u) speed_fill_usb2_defaults();
            }
        }
        if (!next) break;
        offset += (uint32_t)next * 4u;
    }
    return found;
}

static uint64_t ring_push(xhci_trb_t *ring,uint64_t ring_phys,uint16_t *index,
                          uint8_t *cycle,uint32_t d0,uint32_t d1,uint32_t d2,
                          uint32_t control)
{
    xhci_trb_t *trb;
    uint64_t phys;
    if (*index>=XHCI_RING_TRBS-1u) {
        xhci_trb_t *link=&ring[XHCI_RING_TRBS-1u];
        uint32_t lc=((*cycle)?XHCI_TRB_CYCLE:0u)|XHCI_TRB_TOGGLE_CYCLE|
                    (XHCI_TRB_LINK<<XHCI_TRB_TYPE_SHIFT);
        if (ring[XHCI_RING_TRBS-2u].d[3]&XHCI_TRB_CHAIN) lc|=XHCI_TRB_CHAIN;
        link->d[0]=(uint32_t)ring_phys; link->d[1]=(uint32_t)(ring_phys>>32);
        link->d[2]=0; link->d[3]=lc; *index=0; *cycle^=1u;
    }
    trb=&ring[*index];
    phys=ring_phys+(uint64_t)(*index)*sizeof(xhci_trb_t);
    trb->d[0]=d0; trb->d[1]=d1; trb->d[2]=d2;
    trb->d[3]=(control&~XHCI_TRB_CYCLE)|((*cycle)?XHCI_TRB_CYCLE:0u);
    ++(*index);
    return phys;
}

static int event_pop(xhci_trb_t *out)
{
    volatile xhci_trb_t *ev=&g_xhci.event_ring[g_xhci.event_index];
    uint32_t control=ev->d[3];
    if ((control&XHCI_TRB_CYCLE)!=(g_xhci.event_cycle?XHCI_TRB_CYCLE:0u)) return 0;
    __asm__ volatile("lfence" ::: "memory");
    out->d[0]=ev->d[0]; out->d[1]=ev->d[1]; out->d[2]=ev->d[2]; out->d[3]=ev->d[3];
    if (++g_xhci.event_index>=XHCI_EVENT_TRBS) { g_xhci.event_index=0; g_xhci.event_cycle^=1u; }
    mmio_write64(g_xhci.runtime, XHCI_RT_INTERRUPTER0+XHCI_ERDP,
        (g_xhci.event_ring_phys+(uint64_t)g_xhci.event_index*sizeof(xhci_trb_t))|XHCI_ERDP_EHB);
    return 1;
}
static void event_discard_unrelated(const xhci_trb_t *ev)
{ keyboard_handle_event(ev); }

static int wait_command(uint64_t command_phys,uint8_t *slot_out)
{
    uint64_t start=timer_us();
    g_xhci.last_cmd_cc=0;
    for (;;) {
        xhci_trb_t ev;
        if (!event_pop(&ev)) {
            if (mmio_read32(g_xhci.op,XHCI_USBSTS) & XHCI_STS_HSE) {
                print("[XHCI] HSE detected! DMA blocked.\n");
                return 0;
            }
            if (timer_us()-start>XHCI_CMD_TIMEOUT_US) break;
            xhci_pause();
            continue;
        }
        if (trb_type(ev.d[3])==XHCI_EVENT_COMMAND) {
            uint64_t ptr=((uint64_t)ev.d[1]<<32)|ev.d[0];
            uint8_t cc=(uint8_t)(ev.d[2]>>24),slot=(uint8_t)(ev.d[3]>>24);
            if (ptr==command_phys) {
                g_xhci.last_cmd_cc=cc; if (slot_out) *slot_out=slot;
                if (cc!=XHCI_CC_SUCCESS)
                    dbg_value("[XHCI] command failed, completion code=",cc);
                return cc==XHCI_CC_SUCCESS;
            }
        }
        event_discard_unrelated(&ev);
    }
    print("[XHCI] Cmd Timeout. USBSTS=");
    print_int(mmio_read32(g_xhci.op,XHCI_USBSTS));
    print("\n");
    /* Abort the stuck command so that the command ring keeps working. */
    mmio_write64(g_xhci.op,XHCI_CRCR,4u);
    start=timer_us();
    while ((mmio_read32(g_xhci.op,XHCI_CRCR)&(1u<<3))&&timer_us()-start<1000000ull)
        xhci_pause();
    return 0;
}
static uint64_t g_xfer_timeout_us=XHCI_XFER_TIMEOUT_US;
static int wait_transfer(uint8_t slot,uint8_t ep,uint8_t *cc_out,uint64_t timeout_us)
{
    uint64_t start=timer_us();
    for (;;) {
        xhci_trb_t ev;
        if (!event_pop(&ev)) {
            if (timer_us()-start>timeout_us) return 0;
            xhci_pause();
            continue;
        }
        if (trb_type(ev.d[3])==XHCI_EVENT_TRANSFER) {
            uint8_t es=(uint8_t)(ev.d[3]>>24),ee=(uint8_t)((ev.d[3]>>16)&0x1Fu);
            if (es==slot && ee==ep) {
                if (cc_out) *cc_out=(uint8_t)(ev.d[2]>>24);
                __asm__ volatile("mfence" ::: "memory");
                return 1;
            }
        }
        event_discard_unrelated(&ev);
    }
}
static int command_submit(uint32_t p0,uint32_t p1,uint32_t status,
                          uint32_t control,uint8_t *slot_out)
{
    uint64_t phys=ring_push(g_xhci.command_ring,g_xhci.command_ring_phys,
        &g_xhci.command_index,&g_xhci.command_cycle,p0,p1,status,control);
    __asm__ volatile("sfence" ::: "memory");
    mmio_write32(g_xhci.doorbells,0,0);
    return wait_command(phys,slot_out);
}

static void clear_active_device_fields(void)
{
    g_xhci.slot_id=g_xhci.port_id=g_xhci.speed=g_xhci.speed_class=0;
    g_xhci.device_context_phys=g_xhci.input_context_phys=g_xhci.ep0_ring_phys=0;
    g_xhci.control_buffer_phys=g_xhci.config_buffer_phys=g_xhci.report_buffer_phys=0;
    g_xhci.device_context=g_xhci.input_context=0;
    g_xhci.ep0_ring=g_xhci.keyboard_ring=0;
    g_xhci.control_buffer=g_xhci.config_buffer=g_xhci.report_buffer=0;
    g_xhci.ep0_index=g_xhci.keyboard_index=0;
    g_xhci.ep0_cycle=g_xhci.keyboard_cycle=1;
    g_xhci.keyboard_pending=0;   /* 'ready' belongs to the stashed keyboards */
    g_xhci.keyboard_endpoint_id=g_xhci.keyboard_packet_size=g_xhci.keyboard_interval=0;
    g_xhci.keyboard_report_offset=g_xhci.keyboard_report_id=0;
    g_xhci.keyboard_report_descriptor_length=0;
    g_xhci.keyboard_boot_protocol=0;
    g_xhci.keyboard_errors=0;
    g_xhci.keyboard_use_layout=0;
    g_xhci.kbd_layout.valid=0;
    g_xhci.kbd_layout2.valid=0;
    g_xhci.mouse_layout.valid=0;
    g_xhci.stash_is_mouse=0;
}

static void disable_active_slot(void)
{
    uint8_t slot=g_xhci.slot_id;
    int disabled;
    if (!slot || !g_xhci.command_ring) return;
    disabled=command_submit(0,0,0,(XHCI_TRB_DISABLE_SLOT<<XHCI_TRB_TYPE_SHIFT)|((uint32_t)slot<<24),0);
    if (disabled) {
        if (g_xhci.dcbaa && slot<=g_xhci.max_slots) g_xhci.dcbaa[slot]=0;
        if (g_xhci.device_context) pmm_free_pages((uintptr_t)g_xhci.device_context,1u);
        if (g_xhci.input_context) pmm_free_pages((uintptr_t)g_xhci.input_context,1u);
        if (g_xhci.ep0_ring) pmm_free_pages((uintptr_t)g_xhci.ep0_ring,1u);
        if (g_xhci.keyboard_ring) pmm_free_pages((uintptr_t)g_xhci.keyboard_ring,1u);
        if (g_xhci.control_buffer) pmm_free_pages((uintptr_t)g_xhci.control_buffer,1u);
        if (g_xhci.config_buffer) pmm_free_pages((uintptr_t)g_xhci.config_buffer,1u);
        if (g_xhci.report_buffer) pmm_free_pages((uintptr_t)g_xhci.report_buffer,1u);
    }
    clear_active_device_fields();
}

static void save_device_snapshot(xhci_device_snapshot_t *s)
{
    s->device_context_phys=g_xhci.device_context_phys;
    s->input_context_phys=g_xhci.input_context_phys;
    s->ep0_ring_phys=g_xhci.ep0_ring_phys;
    s->control_buffer_phys=g_xhci.control_buffer_phys;
    s->config_buffer_phys=g_xhci.config_buffer_phys;
    s->device_context=g_xhci.device_context; s->input_context=g_xhci.input_context;
    s->ep0_ring=g_xhci.ep0_ring; s->control_buffer=g_xhci.control_buffer;
    s->config_buffer=g_xhci.config_buffer; s->ep0_index=g_xhci.ep0_index;
    s->ep0_cycle=g_xhci.ep0_cycle; s->slot_id=g_xhci.slot_id;
    s->port_id=g_xhci.port_id; s->speed=g_xhci.speed;
    s->speed_class=g_xhci.speed_class; s->protocol_major=g_xhci.protocol_major;
}
static void restore_device_snapshot(const xhci_device_snapshot_t *s)
{
    clear_active_device_fields();
    g_xhci.device_context_phys=s->device_context_phys;
    g_xhci.input_context_phys=s->input_context_phys;
    g_xhci.ep0_ring_phys=s->ep0_ring_phys;
    g_xhci.control_buffer_phys=s->control_buffer_phys;
    g_xhci.config_buffer_phys=s->config_buffer_phys;
    g_xhci.device_context=s->device_context; g_xhci.input_context=s->input_context;
    g_xhci.ep0_ring=s->ep0_ring; g_xhci.control_buffer=s->control_buffer;
    g_xhci.config_buffer=s->config_buffer; g_xhci.ep0_index=s->ep0_index;
    g_xhci.ep0_cycle=s->ep0_cycle; g_xhci.slot_id=s->slot_id;
    g_xhci.port_id=s->port_id; g_xhci.speed=s->speed;
    g_xhci.speed_class=s->speed_class; g_xhci.protocol_major=s->protocol_major;
}

/* A STALL or timeout leaves EP0 halted/running on a dead TD: every later
   request would fail until the endpoint is reset and re-pointed. */
static void ep0_recover(int timed_out)
{
    uint32_t slot=(uint32_t)g_xhci.slot_id<<24,ep=XHCI_EP0_ID<<16;
    uint64_t deq=g_xhci.ep0_ring_phys+(uint64_t)g_xhci.ep0_index*sizeof(xhci_trb_t);
    (void)command_submit(0,0,0,
        ((timed_out?XHCI_TRB_STOP_ENDPOINT:XHCI_TRB_RESET_ENDPOINT)<<XHCI_TRB_TYPE_SHIFT)|ep|slot,0);
    (void)command_submit((uint32_t)deq|(g_xhci.ep0_cycle?1u:0u),(uint32_t)(deq>>32),0,
        (XHCI_TRB_SET_TR_DEQUEUE<<XHCI_TRB_TYPE_SHIFT)|ep|slot,0);
}

static int control_transfer(uint8_t request_type,uint8_t request,uint16_t value,
                            uint16_t index,void *data,uint16_t length)
{
    uint8_t setup[8],cc=0;
    uint64_t setup_value;
    uint32_t setup_control,data_control,status_control;
    if ((length&&!data)||length>XHCI_CONTROL_BUFFER_SIZE) return 0;
    setup[0]=request_type; setup[1]=request;
    setup[2]=(uint8_t)value; setup[3]=(uint8_t)(value>>8);
    setup[4]=(uint8_t)index; setup[5]=(uint8_t)(index>>8);
    setup[6]=(uint8_t)length; setup[7]=(uint8_t)(length>>8);
    setup_value=(uint64_t)setup[0]|((uint64_t)setup[1]<<8)|
        ((uint64_t)setup[2]<<16)|((uint64_t)setup[3]<<24)|
        ((uint64_t)setup[4]<<32)|((uint64_t)setup[5]<<40)|
        ((uint64_t)setup[6]<<48)|((uint64_t)setup[7]<<56);
    setup_control=XHCI_TRB_IDT|(XHCI_TRB_SETUP_STAGE<<XHCI_TRB_TYPE_SHIFT);
    if (length) setup_control|=((request_type&0x80u)?3u:2u)<<16;
    (void)ring_push(g_xhci.ep0_ring,g_xhci.ep0_ring_phys,&g_xhci.ep0_index,
        &g_xhci.ep0_cycle,(uint32_t)setup_value,(uint32_t)(setup_value>>32),8u,setup_control);
    if (length) {
        uint64_t phys=(uint64_t)(uintptr_t)data;
        data_control=(XHCI_TRB_DATA_STAGE<<XHCI_TRB_TYPE_SHIFT);
        if (request_type&0x80u) data_control|=XHCI_TRB_DIR_IN;
        (void)ring_push(g_xhci.ep0_ring,g_xhci.ep0_ring_phys,&g_xhci.ep0_index,
            &g_xhci.ep0_cycle,(uint32_t)phys,(uint32_t)(phys>>32),length,data_control);
    }
    status_control=XHCI_TRB_IOC|(XHCI_TRB_STATUS_STAGE<<XHCI_TRB_TYPE_SHIFT);
    if (!length || !(request_type&0x80u)) status_control|=XHCI_TRB_DIR_IN;
    (void)ring_push(g_xhci.ep0_ring,g_xhci.ep0_ring_phys,&g_xhci.ep0_index,
        &g_xhci.ep0_cycle,0,0,0,status_control);
    __asm__ volatile("sfence" ::: "memory");
    mmio_write32(g_xhci.doorbells,(uint32_t)g_xhci.slot_id*4u,XHCI_EP0_ID);
    if (!wait_transfer(g_xhci.slot_id,XHCI_EP0_ID,&cc,g_xfer_timeout_us)) {
        dbg_value("[XHCI] control transfer timeout, bRequest=",request);
        ep0_recover(1);
        return 0;
    }
    if (cc!=XHCI_CC_SUCCESS && cc!=XHCI_CC_SHORT_PACKET) {
        dbg_value("[XHCI] control transfer failed, bRequest=",request);
        dbg_value("[XHCI]   completion code=",cc);
        ep0_recover(0);
        return 0;
    }
    return 1;
}

static int legacy_handoff(volatile uint8_t *mmio,uint32_t hccparams1)
{
    uint32_t off=((hccparams1>>16)&0xFFFFu)*4u,visited=0;
    if (!off) return 1;
    while (off && visited++<64u && off<XHCI_EXT_CAP_LIMIT) {
        uint32_t h=mmio_read32(mmio,off);
        uint8_t id=(uint8_t)h,next=(uint8_t)(h>>8);
        if (id==1u) {
            uint32_t ctl;
            int released=!(h&(1u<<16));            /* BIOS Owned Semaphore */
            mmio_write32(mmio,off,h|(1u<<24));     /* HC OS Owned Semaphore */
            if (!released) {
                unsigned long long t0=timer_us();
                while (timer_us()-t0<1000000ull) {
                    h=mmio_read32(mmio,off);
                    if (!(h&(1u<<16))) { released=1; break; }
                    xhci_pause();
                }
                if (!released) {
                    mmio_write32(mmio,off,(h&~(1u<<16))|(1u<<24));
                }
            }
            g_xhci.bios_released=(uint8_t)released;
            ctl=mmio_read32(mmio,off+4u);
            ctl&=~((1u<<0)|(1u<<4)|(1u<<13)|(1u<<14)|(1u<<15));
            ctl|=(7u<<29);
            mmio_write32(mmio,off+4u,ctl);
            return 1;
        }
        if (!next) break;
        off+=(uint32_t)next*4u;
    }
    return 1;
}

static int xhci_wait_microframes(uint32_t ticks);
static int controller_reset(void)
{
    uint32_t cmd;
    {
        unsigned long long t0=timer_us();
        while (mmio_read32(g_xhci.op,XHCI_USBSTS)&XHCI_STS_NOT_READY) {
            if (timer_us()-t0>1000000ull) return 0;
            xhci_pause();
        }
    }
    cmd=mmio_read32(g_xhci.op,XHCI_USBCMD);
    mmio_write32(g_xhci.op,XHCI_USBCMD,cmd&~XHCI_CMD_RUN);
    {
        unsigned long long t0=timer_us();
        for (;;) {
            if (mmio_read32(g_xhci.op,XHCI_USBSTS)&XHCI_STS_HALTED) break;
            if (timer_us()-t0>500000ull) return 0;
            xhci_pause();
        }
    }
    mmio_write32(g_xhci.op,XHCI_USBCMD,
        (mmio_read32(g_xhci.op,XHCI_USBCMD)&~XHCI_CMD_RUN)|XHCI_CMD_RESET);
    (void)xhci_wait_microframes(8u);
    {
        unsigned long long t0=timer_us();
        for (;;) {
            if (!(mmio_read32(g_xhci.op,XHCI_USBCMD)&XHCI_CMD_RESET)) break;
            if (timer_us()-t0>1000000ull) return 0;
            xhci_pause();
        }
        t0=timer_us();
        while (timer_us()-t0<1000000ull) {
            if (!(mmio_read32(g_xhci.op,XHCI_USBSTS)&XHCI_STS_NOT_READY)) return 1;
            xhci_pause();
        }
    }
    return 0;
}

static int controller_allocate_rings(uint32_t hcsparams2)
{
    uint32_t scratch_count =
        (((hcsparams2 >> 21) & 0x1Fu) << 5) |
        ((hcsparams2 >> 27) & 0x1Fu);

    g_xhci.dcbaa=(uint64_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&g_xhci.dcbaa_phys);
    g_xhci.command_ring=(xhci_trb_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&g_xhci.command_ring_phys);
    g_xhci.event_ring=(xhci_trb_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&g_xhci.event_ring_phys);
    g_xhci.erst=(xhci_erst_entry_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&g_xhci.erst_phys);
    if (!g_xhci.dcbaa||!g_xhci.command_ring||!g_xhci.event_ring||!g_xhci.erst) return 0;
    zero_bytes(g_xhci.dcbaa,XHCI_PAGE_SIZE);
    zero_bytes(g_xhci.command_ring,XHCI_PAGE_SIZE);
    zero_bytes(g_xhci.event_ring,XHCI_PAGE_SIZE);
    zero_bytes(g_xhci.erst,XHCI_PAGE_SIZE);
    g_xhci.dcbaa[0]=0;
    if (scratch_count) {
        uint64_t array_phys=0;
        size_t array_bytes = (size_t)scratch_count * 8u;
        if (array_bytes < XHCI_PAGE_SIZE) array_bytes = XHCI_PAGE_SIZE;
        uint64_t *array=(uint64_t *)dma_alloc(array_bytes,64u,&array_phys);
        if (!array) return 0;
        zero_bytes(array,array_bytes);
        for (uint32_t i=0;i<scratch_count;++i) {
            uint64_t page_phys=0;
            void *page=dma_alloc(XHCI_PAGE_SIZE,XHCI_PAGE_SIZE,&page_phys);
            if (!page) return 0;
            zero_bytes(page,XHCI_PAGE_SIZE);
            array[i]=page_phys;
        }
        g_xhci.scratchpad_array=array;
        g_xhci.dcbaa[0]=array_phys;
    }
    g_xhci.command_index=0; g_xhci.command_cycle=1;
    g_xhci.event_index=0; g_xhci.event_cycle=1;
    g_xhci.command_ring[XHCI_RING_TRBS-1u].d[0]=(uint32_t)g_xhci.command_ring_phys;
    g_xhci.command_ring[XHCI_RING_TRBS-1u].d[1]=(uint32_t)(g_xhci.command_ring_phys>>32);
    g_xhci.command_ring[XHCI_RING_TRBS-1u].d[2]=0;
    g_xhci.command_ring[XHCI_RING_TRBS-1u].d[3]=XHCI_TRB_CYCLE|XHCI_TRB_TOGGLE_CYCLE|
        (XHCI_TRB_LINK<<XHCI_TRB_TYPE_SHIFT);
    g_xhci.erst[0].base=g_xhci.event_ring_phys;
    g_xhci.erst[0].size=XHCI_EVENT_TRBS; g_xhci.erst[0].reserved=0;
    mmio_write64(g_xhci.op,XHCI_DCBAAP,g_xhci.dcbaa_phys);
    mmio_write64(g_xhci.op,XHCI_CRCR,g_xhci.command_ring_phys|1u);
    mmio_write32(g_xhci.runtime,XHCI_RT_INTERRUPTER0+XHCI_ERSTSZ,1u);
    mmio_write64(g_xhci.runtime,XHCI_RT_INTERRUPTER0+XHCI_ERDP,g_xhci.event_ring_phys);
    mmio_write64(g_xhci.runtime,XHCI_RT_INTERRUPTER0+XHCI_ERSTBA,g_xhci.erst_phys);
    mmio_write32(g_xhci.runtime,XHCI_RT_INTERRUPTER0+XHCI_IMOD,0u);
    mmio_write32(g_xhci.runtime,XHCI_RT_INTERRUPTER0+XHCI_IMAN,XHCI_IMAN_IP);
    return 1;
}

static int xhci_wait_microframes(uint32_t ticks);

static int controller_start(volatile uint8_t *mmio)
{
    uint32_t caplen=mmio_read32(mmio,XHCI_CAP_CAPLENGTH)&0xFFu;
    uint32_t hcs1=mmio_read32(mmio,XHCI_CAP_HCSPARAMS1);
    uint32_t hcs2=mmio_read32(mmio,XHCI_CAP_HCSPARAMS2);
    uint32_t hcc1=mmio_read32(mmio,XHCI_CAP_HCCPARAMS1);
    uint32_t dboff=mmio_read32(mmio,XHCI_CAP_DBOFF)&~3u;
    uint32_t rtsoff=mmio_read32(mmio,XHCI_CAP_RTSOFF)&~0x1Fu;
    if (caplen<0x20u||!(hcs1&0xFFu)) { g_xhci.status="xHCI: invalid capability registers"; return 0; }
    g_xhci.mmio=mmio; g_xhci.op=mmio+caplen;
    g_xhci.runtime=mmio+rtsoff; g_xhci.doorbells=mmio+dboff;
    g_xhci.max_slots=hcs1&0xFFu; g_xhci.max_ports=hcs1>>24;
    g_xhci.context_size=(hcc1&(1u<<2))?64u:32u;
    g_xhci.port_power_control=(uint8_t)((hcc1>>3)&1u);
    if (!g_xhci.max_slots||!g_xhci.max_ports) { g_xhci.status="xHCI: no slots or root ports"; return 0; }
    if (!(mmio_read32(g_xhci.op,XHCI_PAGESIZE)&1u)) { g_xhci.status="xHCI: 4 KiB pages unsupported"; return 0; }
    if (!parse_supported_protocols(hcc1)) {
        g_xhci.status="xHCI: Supported Protocol capabilities missing or invalid";
        return 0;
    }
    xhci_stage("BIOS handoff");
    g_xhci.status="xHCI: BIOS ownership handoff";
    (void)legacy_handoff(mmio,hcc1);
    xhci_stage("reset");
    g_xhci.status="xHCI: controller reset";
    if (!controller_reset()) { g_xhci.status="xHCI: halt/reset timed out"; return 0; }
    mmio_write32(g_xhci.op, XHCI_USBSTS, 0x1Eu);
    xhci_stage("rings");
    g_xhci.status="xHCI: allocating DMA rings";
    if (!controller_allocate_rings(hcs2)) { g_xhci.status="xHCI: DMA ring allocation failed"; return 0; }
    mmio_write32(g_xhci.op,XHCI_CONFIG,g_xhci.max_slots);
    mmio_write32(g_xhci.op,XHCI_USBCMD,XHCI_CMD_RUN);   /* polled: no IRQs */
    
    {
        unsigned long long t0=timer_us();
        while (timer_us()-t0<1000000ull) {
            uint32_t sts=mmio_read32(g_xhci.op,XHCI_USBSTS);
            if (!(sts&XHCI_STS_HALTED) && !(sts&XHCI_STS_NOT_READY)) {
                xhci_stage("running");
                (void)xhci_wait_microframes(160);
                return 1;
            }
            xhci_pause();
        }
    }
    g_xhci.status="xHCI: controller did not enter Running state";
    return 0;
}

static int port_reset(uint8_t port_id,uint8_t protocol_major,uint8_t *speed_out)
{
    uint32_t off=XHCI_PORTSC_BASE+((uint32_t)port_id-1u)*XHCI_PORTSC_STRIDE;
    uint32_t portsc=mmio_read32(g_xhci.op,off);
    uint32_t reset_mask,done_bit,pls;
    uint64_t start;

    if (!(portsc&XHCI_PORT_CCS)) return 0;
    if (protocol_major!=2u && protocol_major!=3u) return 0;

    if (!(portsc&XHCI_PORT_PP)) {
        mmio_write32(g_xhci.op,off,XHCI_PORT_PP);
        (void)xhci_wait_microframes(160u);
        portsc=mmio_read32(g_xhci.op,off);
        if (!(portsc&XHCI_PORT_CCS)) return 0;
    }

    if (protocol_major==3u) {
        /* SuperSpeed ports train on their own; give the link time first. */
        start=timer_us();
        do {
            portsc=mmio_read32(g_xhci.op,off);
            pls=(portsc>>5)&0xFu;
            if ((portsc&XHCI_PORT_PED) && pls==0u) break;
            xhci_pause();
        } while (timer_us()-start<100000ull);
        uint8_t sp=(uint8_t)((portsc&XHCI_PORT_SPEED_MASK)>>XHCI_PORT_SPEED_SHIFT);
        if ((portsc&XHCI_PORT_PED) && pls==0u && sp!=0u) {
            *speed_out=sp;
            mmio_write32(g_xhci.op,off,(portsc&XHCI_PORT_PP)|XHCI_PORT_CHANGE_BITS);
            return 1;
        }
        reset_mask=(pls==6u||pls==10u)?XHCI_PORT_WPR:XHCI_PORT_PR;
    } else {
        reset_mask=XHCI_PORT_PR;
    }
    done_bit=(reset_mask==XHCI_PORT_WPR)?(1u<<19):(1u<<21);   /* WRC : PRC */

    mmio_write32(g_xhci.op,off,(portsc&XHCI_PORT_PP)|XHCI_PORT_CHANGE_BITS);
    mmio_write32(g_xhci.op,off,(portsc&XHCI_PORT_PP)|reset_mask);

    start=timer_us();
    for (;;) {
        portsc=mmio_read32(g_xhci.op,off);
        if ((portsc&done_bit) && !(portsc&XHCI_PORT_PR)) {
            uint8_t speed=(uint8_t)((portsc&XHCI_PORT_SPEED_MASK)>>XHCI_PORT_SPEED_SHIFT);
            if ((portsc&XHCI_PORT_PED) && speed!=0u) {
                *speed_out=speed;
                /* Acknowledge PRC/WRC/CSC/... so they do not linger. */
                mmio_write32(g_xhci.op,off,(portsc&XHCI_PORT_PP)|XHCI_PORT_CHANGE_BITS);
                return 1;
            }
        }
        if (timer_us()-start>XHCI_PORT_TIMEOUT_US) return 0;
        xhci_pause();
    }
}

static int allocate_device_contexts(void)
{
    g_xhci.device_context=(uint8_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&g_xhci.device_context_phys);
    g_xhci.input_context=(uint8_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&g_xhci.input_context_phys);
    g_xhci.ep0_ring=(xhci_trb_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&g_xhci.ep0_ring_phys);
    g_xhci.control_buffer=(uint8_t *)dma_alloc(XHCI_CONTROL_BUFFER_SIZE,XHCI_PAGE_SIZE,&g_xhci.control_buffer_phys);
    g_xhci.config_buffer=(uint8_t *)dma_alloc(XHCI_CONTROL_BUFFER_SIZE,XHCI_PAGE_SIZE,&g_xhci.config_buffer_phys);
    if (!g_xhci.device_context||!g_xhci.input_context||!g_xhci.ep0_ring||
        !g_xhci.control_buffer||!g_xhci.config_buffer) return 0;
    zero_bytes(g_xhci.device_context,XHCI_PAGE_SIZE);
    zero_bytes(g_xhci.input_context,XHCI_PAGE_SIZE);
    zero_bytes(g_xhci.ep0_ring,XHCI_PAGE_SIZE);
    zero_bytes(g_xhci.control_buffer,XHCI_CONTROL_BUFFER_SIZE);
    zero_bytes(g_xhci.config_buffer,XHCI_CONTROL_BUFFER_SIZE);
    g_xhci.ep0_index=0; g_xhci.ep0_cycle=1;
    g_xhci.ep0_ring[XHCI_RING_TRBS-1u].d[0]=(uint32_t)g_xhci.ep0_ring_phys;
    g_xhci.ep0_ring[XHCI_RING_TRBS-1u].d[1]=(uint32_t)(g_xhci.ep0_ring_phys>>32);
    g_xhci.ep0_ring[XHCI_RING_TRBS-1u].d[2]=0;
    g_xhci.ep0_ring[XHCI_RING_TRBS-1u].d[3]=XHCI_TRB_CYCLE|XHCI_TRB_TOGGLE_CYCLE|
        (XHCI_TRB_LINK<<XHCI_TRB_TYPE_SHIFT);
    return 1;
}
static void build_address_input_context(uint8_t root_port,uint8_t speed,
    uint8_t speed_class,uint32_t route_string,uint8_t parent_hub_slot,
    uint8_t parent_hub_port,uint8_t parent_hub_speed,uint8_t upstream_tt_slot,
    uint8_t upstream_tt_port,uint16_t ep0_packet)
{
    uint32_t *in,*slot,*ep0;
    uint64_t deq;
    zero_bytes(g_xhci.input_context,XHCI_PAGE_SIZE);
    in=ctx_in(0); slot=ctx_in(1); ep0=ctx_in(2);
    deq=g_xhci.ep0_ring_phys+(uint64_t)g_xhci.ep0_index*sizeof(xhci_trb_t);
    in[0]=0;
    in[1]=(1u<<0)|(1u<<XHCI_EP0_ID);
    slot[0]=((uint32_t)speed<<20)|(1u<<27)|(route_string&0x000FFFFFu);
    slot[1]=(uint32_t)root_port<<16;
    slot[2]=0;
    if (speed_class<=XHCI_SPEED_FULL) {
        uint8_t tt_slot=upstream_tt_slot,tt_port=upstream_tt_port;
        if (!tt_slot && parent_hub_slot &&
            speed_class_for(g_xhci.protocol_major,parent_hub_speed)==XHCI_SPEED_HIGH) {
            tt_slot=parent_hub_slot;
            tt_port=parent_hub_port;
        }
        if (tt_slot) slot[2]=(uint32_t)tt_slot|((uint32_t)tt_port<<8);
    }
    ep0[0]=0;
    ep0[1]=((uint32_t)ep0_packet<<16)|(3u<<1)|(4u<<3);   /* CErr=3, Control */
    ep0[2]=(uint32_t)deq|(g_xhci.ep0_cycle?1u:0u);
    ep0[3]=(uint32_t)(deq>>32);
    ep0[4]=8u;
    __asm__ volatile("sfence" ::: "memory");
}

static int address_device_cmd(int bsr)
{
    uint32_t control=(XHCI_TRB_ADDRESS_DEVICE<<XHCI_TRB_TYPE_SHIFT)|
                     ((uint32_t)g_xhci.slot_id<<24)|(bsr?(1u<<9):0u);
    uint64_t phys=ring_push(g_xhci.command_ring,g_xhci.command_ring_phys,
        &g_xhci.command_index,&g_xhci.command_cycle,
        (uint32_t)g_xhci.input_context_phys,
        (uint32_t)(g_xhci.input_context_phys>>32),0,control);
    __asm__ volatile("sfence" ::: "memory");
    mmio_write32(g_xhci.doorbells,0,0);
    return wait_command(phys,0);
}

static uint8_t xhci_interval(uint8_t speed_class,uint8_t b_interval)
{
    uint32_t microframes;
    uint8_t exponent=0;
    if (!b_interval) b_interval=1;
    if (speed_class>=XHCI_SPEED_HIGH) {
        exponent=(uint8_t)(b_interval-1u);
    } else {
        microframes=(uint32_t)b_interval*8u;
        while (exponent<10u && ((uint32_t)1u<<(exponent+1u))<=microframes)
            ++exponent;
        if (exponent<3u) exponent=3u;               /* FS/LS range is 3..10 */
    }
    if (exponent>15u) exponent=15u;
    return exponent;
}

#define XHCI_HID_IFACES 8u
typedef struct hid_iface {
    uint8_t iface, subclass, protocol, dci, interval;
    uint16_t maxp, report_length;
} hid_iface_t;

/* Every HID interface (alternate 0) that has an interrupt IN endpoint. */
static uint32_t list_hid_interfaces(const uint8_t *config,uint16_t total,hid_iface_t *out)
{
    uint32_t pos=0,n=0;
    hid_iface_t cur;
    int in_hid=0;
    zero_bytes(&cur,sizeof(cur));
    while (pos+2u<=total) {
        uint8_t len=config[pos],type=config[pos+1u];
        if (len<2u||pos+len>total) break;
        if (type==4u&&len>=9u) {
            zero_bytes(&cur,sizeof(cur));
            cur.iface=config[pos+2u];
            cur.subclass=config[pos+6u];
            cur.protocol=config[pos+7u];
            in_hid=(config[pos+5u]==3u&&config[pos+3u]==0u);
        } else if (type==0x21u&&len>=9u&&in_hid) {
            for (uint32_t d=0;d<config[pos+5u];++d) {
                uint32_t dp=pos+6u+d*3u;
                if (dp+3u>pos+len) break;
                if (config[dp]==0x22u) {
                    cur.report_length=(uint16_t)(config[dp+1u]|((uint16_t)config[dp+2u]<<8));
                    break;
                }
            }
        } else if (type==5u&&len>=7u&&in_hid&&n<XHCI_HID_IFACES) {
            uint8_t addr=config[pos+2u],attr=config[pos+3u]&3u;
            uint16_t maxp=(uint16_t)((config[pos+4u]|((uint16_t)config[pos+5u]<<8))&0x07FFu);
            if ((addr&0x80u)&&attr==3u&&(addr&0x0Fu)&&maxp>=1u&&maxp<=1024u) {
                cur.dci=(uint8_t)((addr&0x0Fu)*2u+1u);
                cur.maxp=maxp;
                cur.interval=config[pos+6u]?config[pos+6u]:1u;
                out[n++]=cur;
                in_hid=0;                       /* one IN endpoint each */
            }
        }
        pos+=len;
    }
    return n;
}

static int control_transfer(uint8_t request_type,uint8_t request,uint16_t value,
                            uint16_t index,void *data,uint16_t length);

static int read_report_descriptor(uint8_t iface,uint16_t length)
{
    if (!length||length>XHCI_CONTROL_BUFFER_SIZE) return 0;
    for (int attempt=0;attempt<3;++attempt) {
        if (control_transfer(0x81u,6u,0x2200u,iface,g_xhci.control_buffer,length))
            return 1;
        (void)xhci_wait_microframes(160u);
    }
    return 0;
}

static void hid_seg_add(xhci_kbd_layout_t *l,uint32_t off,uint32_t count,uint32_t base)
{
    if (l->nsegs>=HID_MAX_SEGS||off>0xFFFFu||count>0xFFFFu) return;
    l->seg_off[l->nsegs]=(uint16_t)off;
    l->seg_count[l->nsegs]=(uint16_t)count;
    l->seg_base[l->nsegs]=(uint16_t)base;
    ++l->nsegs;
}

static int hid_parse_keyboard_layout(const uint8_t *desc,uint16_t length,
                                     xhci_kbd_layout_t *out,int skip_id)
{
    uint32_t usage_page=0,rsize=0,rcount=0,umin=0,umax=0,lmin=0;
    uint32_t stack[4][4],sp=0;
    uint8_t stack_id[4];
    uint32_t usages[16];
    uint32_t nusages=0,depth=0,kbd_depth=0,nids=0,target_idx=8u;
    uint8_t ids[8];
    uint32_t bitpos[8];
    uint8_t cur_id=0,target_id=0;
    int have_min=0,have_max=0,have_target=0;
    uint16_t pos=0;

    if (!desc||!length||!out) return 0;
    for (unsigned int i=0;i<sizeof(*out);++i) ((uint8_t *)out)[i]=0;
    while (pos<length) {
        uint8_t prefix=desc[pos++],size_code,item_size,item_type,item_tag;
        uint32_t value=0;
        if (prefix==0xFEu) {                        /* long item: skip */
            uint8_t n;
            if ((uint32_t)pos+2u>length) break;
            n=desc[pos];
            pos=(uint16_t)(pos+2u);
            if ((uint32_t)pos+n>length) break;
            pos=(uint16_t)(pos+n);
            continue;
        }
        size_code=prefix&3u; item_size=(size_code==3u)?4u:size_code;
        item_type=(prefix>>2)&3u; item_tag=(prefix>>4)&0x0Fu;
        if ((uint32_t)pos+item_size>length) break;
        for (uint8_t i=0;i<item_size;++i) value|=(uint32_t)desc[pos+i]<<(8u*i);
        pos=(uint16_t)(pos+item_size);

        if (item_type==1u) {                        /* Global */
            if (item_tag==0u) usage_page=value&0xFFFFu;
            else if (item_tag==1u) lmin=value;
            else if (item_tag==10u) {                /* Push */
                if (sp<4u) {
                    stack[sp][0]=usage_page; stack[sp][1]=rsize;
                    stack[sp][2]=rcount; stack[sp][3]=lmin; stack_id[sp]=cur_id; ++sp;
                }
            } else if (item_tag==11u) {              /* Pop */
                if (sp) {
                    --sp; usage_page=stack[sp][0]; rsize=stack[sp][1];
                    rcount=stack[sp][2]; lmin=stack[sp][3]; cur_id=stack_id[sp];
                }
            }
            else if (item_tag==7u) rsize=value;
            else if (item_tag==8u) cur_id=(uint8_t)value;
            else if (item_tag==9u) rcount=value;
        } else if (item_type==2u) {                 /* Local */
            if (item_tag==0u) { if (nusages<16u) usages[nusages++]=value&0xFFFFu; }
            else if (item_tag==1u) { umin=value&0xFFFFu; have_min=1; }
            else if (item_tag==2u) { umax=value&0xFFFFu; have_max=1; }
        } else if (item_type==0u) {                 /* Main */
            if (item_tag==10u) {                    /* Collection */
                int is_kbd=(value==1u&&usage_page==1u&&nusages&&
                            (usages[nusages-1u]==6u||usages[nusages-1u]==7u));
                ++depth;
                if (is_kbd&&!kbd_depth) kbd_depth=depth;
            } else if (item_tag==12u) {             /* End Collection */
                if (depth) {
                    if (kbd_depth&&depth==kbd_depth) kbd_depth=0;
                    --depth;
                }
            } else if (item_tag==8u) {              /* Input */
                uint32_t idx=8u,bits=rsize*rcount;
                for (uint32_t i=0;i<nids;++i) if (ids[i]==cur_id) { idx=i; break; }
                if (idx==8u&&nids<8u) {
                    ids[nids]=cur_id; bitpos[nids]=0; idx=nids++;
                }
                if (idx<8u) {
                    uint32_t start=bitpos[idx];
                    int active=(kbd_depth&&depth>=kbd_depth);
                    if (active&&usage_page==7u&&!(value&1u)&&rsize&&rcount&&
                        (int)cur_id!=skip_id&&(!have_target||cur_id==target_id)) {
                        int found=0;
                        if (value&2u) {             /* variable: 1-bit fields */
                            if (rsize==1u) {
                                if (nusages) {
                                    for (uint32_t i=0;i<rcount&&i<nusages;++i)
                                        hid_seg_add(out,start+i,1u,usages[i]);
                                    found=1;
                                } else if (have_min&&have_max&&umax>=umin) {
                                    hid_seg_add(out,start,rcount,umin);
                                    found=1;
                                }
                            }
                        } else if (rsize<=8u&&rcount<=255u&&!out->arr_count) {
                            out->arr_off=(uint16_t)start;
                            out->arr_umin=(uint16_t)(have_min?umin:0u);
                            out->arr_lmin=(uint16_t)(lmin<0x8000u?lmin:0u);
                            out->arr_size=(uint8_t)rsize;
                            out->arr_count=(uint8_t)rcount;
                            found=1;
                        }
                        if (found&&!have_target) {
                            have_target=1; target_id=cur_id; target_idx=idx;
                        }
                    }
                    bitpos[idx]=start+bits;
                }
            }
            nusages=0; have_min=have_max=0; umin=umax=0;
        }
    }
    if (!have_target||(!out->nsegs&&!out->arr_count)) return 0;
    out->valid=1;
    out->has_id=(target_id!=0u);
    out->report_id=target_id;
    out->report_bytes=(uint16_t)(((bitpos[target_idx]+7u)/8u)+(target_id?1u:0u));
    return 1;
}

static uint32_t hid_get_bits(const uint8_t *buf,uint32_t len,uint32_t off,uint32_t size)
{
    uint32_t v=0;
    for (uint32_t i=0;i<size;++i) {
        uint32_t bit=off+i,byte=bit>>3;
        if (byte>=len) return 0;
        v|=(uint32_t)((buf[byte]>>(bit&7u))&1u)<<i;
    }
    return v;
}

static int hid_layout_to_boot(const xhci_kbd_layout_t *l,const uint8_t *buf,
                              uint32_t len,uint8_t out[8])
{
    const uint8_t *d=buf;
    uint32_t n=len,keys=0;
    for (unsigned int i=0;i<8u;++i) out[i]=0;
    if (!l->valid||len<l->report_bytes) return 0;
    if (l->has_id) {
        if (!len||buf[0]!=l->report_id) return 0;
        d=buf+1; n=len-1u;
    }
    for (uint32_t s=0;s<l->nsegs;++s) {
        for (uint32_t i=0;i<l->seg_count[s];++i) {
            uint32_t key;
            if (!hid_get_bits(d,n,(uint32_t)l->seg_off[s]+i,1u)) continue;
            key=(uint32_t)l->seg_base[s]+i;
            if (key>=0xE0u&&key<=0xE7u) out[0]|=(uint8_t)(1u<<(key-0xE0u));
            else if (key>=4u&&key<0xE0u&&keys<6u) out[2u+keys++]=(uint8_t)key;
        }
    }
    for (uint32_t j=0;j<l->arr_count;++j) {
        uint32_t key=hid_get_bits(d,n,(uint32_t)l->arr_off+j*l->arr_size,l->arr_size);
        if (key<l->arr_lmin) continue;
        key=key-l->arr_lmin+l->arr_umin;
        if (key==1u) return 0;              /* rollover: keep previous state */
        if (key>=0xE0u&&key<=0xE7u) out[0]|=(uint8_t)(1u<<(key-0xE0u));
        else if (key>=4u&&key<0xE0u&&keys<6u) out[2u+keys++]=(uint8_t)key;
    }
    return 1;
}

/* Find buttons, X and Y of the first pointer report in a HID descriptor. */
static int hid_parse_mouse_layout(const uint8_t *desc,uint16_t length,
                                  xhci_mouse_layout_t *out)
{
    uint32_t usage_page=0,rsize=0,rcount=0,umin=0,depth=0,mouse_depth=0;
    uint32_t usages[16],nusages=0,nids=0,i;
    uint32_t bitpos[16];
    uint8_t ids[16],cur_id=0;
    int have_min=0,have_x=0,have_y=0;
    uint32_t pos=0;

    zero_bytes(out,sizeof(*out));
    while (pos<length) {
        uint8_t prefix=desc[pos++];
        uint32_t value=0,size,type,tag;
        if (prefix==0xFEu) {                        /* long item */
            if (pos+2u>length) break;
            pos+=2u+desc[pos];
            continue;
        }
        size=prefix&3u; if (size==3u) size=4u;
        type=(prefix>>2)&3u; tag=prefix>>4;
        if (pos+size>length) break;
        for (i=0;i<size;++i) value|=(uint32_t)desc[pos+i]<<(8u*i);
        pos+=size;
        if (type==1u) {
            if (tag==0u) usage_page=value&0xFFFFu;
            else if (tag==7u) rsize=value;
            else if (tag==8u) cur_id=(uint8_t)value;
            else if (tag==9u) rcount=value;
        } else if (type==2u) {
            if (tag==0u) { if (nusages<16u) usages[nusages++]=value&0xFFFFu; }
            else if (tag==1u) { umin=value&0xFFFFu; have_min=1; }
        } else if (type==0u) {
            if (tag==10u) {                         /* Collection */
                ++depth;
                if (!mouse_depth&&value==1u&&usage_page==1u&&nusages&&
                    (usages[nusages-1u]==2u||usages[nusages-1u]==1u))
                    mouse_depth=depth;
            } else if (tag==12u) {                  /* End Collection */
                if (depth) {
                    if (mouse_depth==depth) mouse_depth=0;
                    --depth;
                }
            } else if (tag==8u) {                   /* Input */
                uint32_t idx=0,start;
                while (idx<nids&&ids[idx]!=cur_id) ++idx;
                if (idx==nids) {
                    if (nids>=16u) break;
                    ids[nids]=cur_id; bitpos[nids]=0; ++nids;
                }
                start=bitpos[idx];
                bitpos[idx]=start+rsize*rcount;
                if (mouse_depth&&!(value&1u)&&(value&2u)&&rsize&&rsize<=32u&&rcount<=64u) {
                    if (usage_page==9u&&rsize==1u) {
                        if (!out->button_count&&(!(have_x||have_y)||cur_id==out->report_id)) {
                            out->report_id=cur_id;
                            out->button_off=(uint16_t)start;
                            out->button_count=(uint8_t)(rcount>8u?8u:rcount);
                        }
                    } else if (usage_page==1u&&(value&4u)) {   /* relative only */
                        for (i=0;i<rcount;++i) {
                            uint32_t u=nusages?usages[i<nusages?i:nusages-1u]:
                                       (have_min?umin+i:0u);
                            if ((out->button_count||have_x||have_y)&&cur_id!=out->report_id)
                                break;
                            if (u==0x38u&&!out->wheel_size) {
                                out->wheel_off=(uint16_t)(start+i*rsize); out->wheel_size=(uint8_t)rsize;
                            } else if (u==0x30u&&!have_x) {
                                out->report_id=cur_id; have_x=1;
                                out->x_off=(uint16_t)(start+i*rsize); out->x_size=(uint8_t)rsize;
                            } else if (u==0x31u&&!have_y) {
                                out->report_id=cur_id; have_y=1;
                                out->y_off=(uint16_t)(start+i*rsize); out->y_size=(uint8_t)rsize;
                            }
                        }
                    }
                }
            }
            nusages=0; have_min=0; umin=0;
        }
    }
    if (!have_x||!have_y) return 0;
    for (i=0;i<nids;++i)
        if (ids[i]==out->report_id)
            out->report_bytes=(uint16_t)((bitpos[i]+7u)/8u+(out->report_id?1u:0u));
    out->valid=1;
    return 1;
}

static int32_t hid_signed(uint32_t v,uint32_t size)
{
    if (size&&size<32u&&(v&(1u<<(size-1u)))) v|=~((1u<<size)-1u);
    return (int32_t)v;
}

static int hid_decode_mouse(const xhci_mouse_layout_t *m,const uint8_t *buf,
                            uint32_t len,int *dx,int *dy,int *buttons)
{
    if (!m->valid) {                                /* boot protocol */
        if (len<3u) return 0;
        *buttons=buf[0]&7u; *dx=(int8_t)buf[1]; *dy=(int8_t)buf[2];
        if (len>=4u) mouse_add_wheel((int8_t)buf[3]);
        return 1;
    }
    if (m->report_id) {
        if (!len||buf[0]!=m->report_id) return 0;
        ++buf; --len;
    }
    if ((uint32_t)m->x_off+m->x_size>len*8u||(uint32_t)m->y_off+m->y_size>len*8u) return 0;
    *dx=hid_signed(hid_get_bits(buf,len,m->x_off,m->x_size),m->x_size);
    *dy=hid_signed(hid_get_bits(buf,len,m->y_off,m->y_size),m->y_size);
    *buttons=(int)(hid_get_bits(buf,len,m->button_off,m->button_count)&7u);
    if (m->wheel_size&&(uint32_t)m->wheel_off+m->wheel_size<=len*8u)
        mouse_add_wheel(hid_signed(hid_get_bits(buf,len,m->wheel_off,m->wheel_size),m->wheel_size));
    return 1;
}

static void dbg_hex16(uint16_t v)
{
    static const char digits[]="0123456789ABCDEF";
    char text[5];
    for (unsigned int i=0;i<4u;++i) text[i]=digits[(v>>(12u-4u*i))&0xFu];
    text[4]=0;
    print(text);
}

static void dbg_dump_device(uint8_t root_port,uint16_t vid,uint16_t pid,
                            const uint8_t *cfg,uint16_t total)
{
    uint16_t pos=0;
    if (!g_xhci.diag) return;
    print("[XHCI] dev port "); print_int(root_port);
    print(" VID="); dbg_hex16(vid);
    print(" PID="); dbg_hex16(pid);
    print(" if");
    while (pos+2u<=total) {
        uint8_t len=cfg[pos],type=cfg[pos+1u];
        if (len<2u||(uint32_t)pos+len>total) break;
        if (type==4u&&len>=9u) {
            print(" "); print_int(cfg[pos+2u]);
            print(":"); print_int(cfg[pos+5u]);
            print("/"); print_int(cfg[pos+6u]);
            print("/"); print_int(cfg[pos+7u]);
        } else if (type==5u&&len>=7u) {
            print(" e"); print_int(cfg[pos+2u]);
            print("/"); print_int(cfg[pos+3u]);
            print("/"); print_int((int)((uint16_t)cfg[pos+4u]|((uint16_t)cfg[pos+5u]<<8)));
            print("/"); print_int(cfg[pos+6u]);
        }
        pos=(uint16_t)(pos+len);
    }
    print("\n");
}

static void kbd_ring_init(xhci_trb_t *ring,uint64_t phys)
{
    zero_bytes(ring,XHCI_PAGE_SIZE);
    ring[XHCI_RING_TRBS-1u].d[0]=(uint32_t)phys;
    ring[XHCI_RING_TRBS-1u].d[1]=(uint32_t)(phys>>32);
    ring[XHCI_RING_TRBS-1u].d[2]=0;
    ring[XHCI_RING_TRBS-1u].d[3]=XHCI_TRB_CYCLE|XHCI_TRB_TOGGLE_CYCLE|
        (XHCI_TRB_LINK<<XHCI_TRB_TYPE_SHIFT);
}

static int configure_keyboard_endpoint(void)
{
    uint32_t *in,*slot,*ep;
    volatile uint32_t *slot_out;
    uint64_t cmd_phys;
    uint32_t control,interval,dci=g_xhci.keyboard_endpoint_id;

    if (dci<2u||dci>31u) return 0;
    g_xhci.keyboard_ring=(xhci_trb_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&g_xhci.keyboard_ring_phys);
    g_xhci.report_buffer=(uint8_t *)dma_alloc(XHCI_PAGE_SIZE,XHCI_PAGE_SIZE,&g_xhci.report_buffer_phys);
    if (!g_xhci.keyboard_ring||!g_xhci.report_buffer) return 0;
    kbd_ring_init(g_xhci.keyboard_ring,g_xhci.keyboard_ring_phys);
    g_xhci.keyboard_index=0; g_xhci.keyboard_cycle=1;
    zero_bytes(g_xhci.report_buffer,XHCI_PAGE_SIZE);

    zero_bytes(g_xhci.input_context,XHCI_PAGE_SIZE);
    in=ctx_in(0); slot=ctx_in(1); ep=ctx_in(1u+dci);
    slot_out=ctx_out(0);
    for (uint32_t i=0;i<g_xhci.context_size/4u;++i) slot[i]=slot_out[i];
    /* Context Entries must cover the highest DCI that is added. */
    {
        uint32_t entries=(slot[0]>>27)&0x1Fu;
        if (dci>entries) entries=dci;
        slot[0]=(slot[0]&~(0x1Fu<<27))|(entries<<27);
    }
    slot[3]=0;
    in[0]=0;
    in[1]=(1u<<0)|(1u<<dci);                         /* A0 (slot) + A<DCI> */
    interval=xhci_interval(g_xhci.speed_class,g_xhci.keyboard_interval);
    ep[0]=(interval<<16);
    ep[1]=((uint32_t)g_xhci.keyboard_packet_size<<16)|(3u<<1)|
          (XHCI_USB_EP_INTERRUPT_IN<<3);             /* CErr=3, Interrupt IN */
    ep[2]=(uint32_t)g_xhci.keyboard_ring_phys|1u;    /* DCS = 1 */
    ep[3]=(uint32_t)(g_xhci.keyboard_ring_phys>>32);
    ep[4]=(uint32_t)g_xhci.keyboard_packet_size|
          ((uint32_t)g_xhci.keyboard_packet_size<<16); /* avg TRB len | max ESIT payload */
    __asm__ volatile("sfence" ::: "memory");
    control=(XHCI_TRB_CONFIGURE_EP<<XHCI_TRB_TYPE_SHIFT)|((uint32_t)g_xhci.slot_id<<24);
    cmd_phys=ring_push(g_xhci.command_ring,g_xhci.command_ring_phys,
        &g_xhci.command_index,&g_xhci.command_cycle,
        (uint32_t)g_xhci.input_context_phys,(uint32_t)(g_xhci.input_context_phys>>32),0,control);
    __asm__ volatile("sfence" ::: "memory");
    mmio_write32(g_xhci.doorbells,0,0);
    return wait_command(cmd_phys,0);
}

static int control_transfer(uint8_t request_type,uint8_t request,uint16_t value,
                            uint16_t index,void *data,uint16_t length);

/* Remember which root port owns the active slot and what it allocated. */
static void slot_record(void)
{
    uint8_t slot=g_xhci.slot_id;
    void **p;
    if (!slot) return;
    p=g_xhci.slot_pages[slot];
    g_xhci.slot_port[slot]=g_xhci.port_id;
    p[0]=g_xhci.device_context; p[1]=g_xhci.input_context; p[2]=g_xhci.ep0_ring;
    p[3]=g_xhci.control_buffer; p[4]=g_xhci.config_buffer;
    if (!p[5]||p[5]==g_xhci.keyboard_ring) {
        p[5]=g_xhci.keyboard_ring; p[6]=g_xhci.report_buffer;
    } else {
        p[7]=g_xhci.keyboard_ring; p[8]=g_xhci.report_buffer;
    }
}

static uint32_t keyboard_source(const xhci_keyboard_t *k)
{
    return (uint32_t)(g_cur-g_controllers)*XHCI_MAX_KEYBOARDS+
           (uint32_t)(k-g_xhci.keyboards);
}

static void keyboard_drop(xhci_keyboard_t *k)
{
    static const uint8_t released[8];
    if (k->is_mouse) mouse_usb_report(0,0,0);
    else keyboard_usb_hid_submit_report_from(keyboard_source(k),released);
    k->used=0; k->pending=0;
}

/* The device on a root port is gone: release every slot behind it. */
static void msd_port_gone(uint8_t port);

static void port_release(uint8_t port)
{
    msd_port_gone(port);
    for (uint32_t i=0;i<g_xhci.keyboard_count;++i)
        if (g_xhci.keyboards[i].used&&g_xhci.keyboards[i].root_port==port)
            keyboard_drop(&g_xhci.keyboards[i]);
    for (uint32_t slot=1;slot<=g_xhci.max_slots;++slot) {
        if (g_xhci.slot_port[slot]!=port) continue;
        if (command_submit(0,0,0,(XHCI_TRB_DISABLE_SLOT<<XHCI_TRB_TYPE_SHIFT)|(slot<<24),0)) {
            g_xhci.dcbaa[slot]=0;
            for (uint32_t i=0;i<XHCI_SLOT_PAGES;++i) {
                if (g_xhci.slot_pages[slot][i])
                    pmm_free_pages((uintptr_t)g_xhci.slot_pages[slot][i],1u);
                g_xhci.slot_pages[slot][i]=0;
            }
        }
        g_xhci.slot_port[slot]=0;
    }
}

static void keyboard_endpoint_recover(xhci_keyboard_t *k)
{
    uint32_t ep=k->endpoint_id,slot=k->slot_id;
    (void)command_submit(0,0,0,
        (XHCI_TRB_RESET_ENDPOINT<<XHCI_TRB_TYPE_SHIFT)|(ep<<16)|(slot<<24),0);
    if (k->fail_cc==XHCI_CC_STALL && k->ep0_ring) {
        /* The device side is halted too: CLEAR_FEATURE(ENDPOINT_HALT). */
        xhci_trb_t *s_ring=g_xhci.ep0_ring;
        uint64_t s_phys=g_xhci.ep0_ring_phys;
        uint16_t s_index=g_xhci.ep0_index;
        uint8_t s_cycle=g_xhci.ep0_cycle,s_slot=g_xhci.slot_id;
        g_xhci.ep0_ring=k->ep0_ring; g_xhci.ep0_ring_phys=k->ep0_ring_phys;
        g_xhci.ep0_index=k->ep0_index; g_xhci.ep0_cycle=k->ep0_cycle;
        g_xhci.slot_id=k->slot_id;
        (void)control_transfer(0x02u,1u,0u,(uint16_t)(0x80u|(ep/2u)),0,0);
        k->ep0_index=g_xhci.ep0_index; k->ep0_cycle=g_xhci.ep0_cycle;
        g_xhci.ep0_ring=s_ring; g_xhci.ep0_ring_phys=s_phys;
        g_xhci.ep0_index=s_index; g_xhci.ep0_cycle=s_cycle; g_xhci.slot_id=s_slot;
    }
    kbd_ring_init(k->ring,k->ring_phys);
    k->index=0; k->cycle=1;
    (void)command_submit((uint32_t)k->ring_phys|1u,
        (uint32_t)(k->ring_phys>>32),0,
        (XHCI_TRB_SET_TR_DEQUEUE<<XHCI_TRB_TYPE_SHIFT)|(ep<<16)|(slot<<24),0);
    k->pending=0;
}

static int keyboard_stash(void)
{
    xhci_keyboard_t *k;
    uint32_t n=0;
    while (n<g_xhci.keyboard_count&&g_xhci.keyboards[n].used) ++n;
    if (n>=XHCI_MAX_KEYBOARDS) return 0;
    if (n==g_xhci.keyboard_count) ++g_xhci.keyboard_count;
    k=&g_xhci.keyboards[n];
    zero_bytes(k,sizeof(*k));
    slot_record();
    k->ring=g_xhci.keyboard_ring;
    k->ring_phys=g_xhci.keyboard_ring_phys;
    k->report_buffer=g_xhci.report_buffer;
    k->report_phys=g_xhci.report_buffer_phys;
    k->index=g_xhci.keyboard_index;
    k->cycle=g_xhci.keyboard_cycle;
    k->slot_id=g_xhci.slot_id;
    k->endpoint_id=g_xhci.keyboard_endpoint_id;
    k->packet_size=g_xhci.keyboard_packet_size;
    k->report_offset=g_xhci.keyboard_report_offset;
    k->report_id=g_xhci.keyboard_report_id;
    k->pending=0; k->errors=0; k->need_recover=0; k->events=0;
    k->use_layout=g_xhci.keyboard_use_layout;
    k->layout=g_xhci.kbd_layout;
    k->layout2=g_xhci.kbd_layout2;
    k->is_mouse=g_xhci.stash_is_mouse;
    k->mouse=g_xhci.mouse_layout;
    k->queue_len=k->packet_size;
    if (k->use_layout&&k->layout.report_bytes>k->queue_len&&k->layout.report_bytes<=1024u)
        k->queue_len=k->layout.report_bytes;
    if (k->layout2.valid&&k->layout2.report_bytes>k->queue_len&&k->layout2.report_bytes<=1024u)
        k->queue_len=k->layout2.report_bytes;
    if (k->is_mouse&&k->mouse.report_bytes>k->queue_len&&k->mouse.report_bytes<=1024u)
        k->queue_len=k->mouse.report_bytes;
    k->root_port=g_xhci.port_id;
    k->dev_ctx=g_xhci.device_context;
    k->ep0_ring=g_xhci.ep0_ring;
    k->ep0_ring_phys=g_xhci.ep0_ring_phys;
    k->ep0_index=g_xhci.ep0_index;
    k->ep0_cycle=g_xhci.ep0_cycle;
    k->ctl_buf=g_xhci.control_buffer;
    k->iface=g_xhci.keyboard_interface;
    k->fallback=(!k->is_mouse&&k->ep0_ring&&k->ctl_buf)?1u:0u;
    if (k->is_mouse) k->ep0_ring=0;     /* EP0 state is owned by the keyboard */
    k->used=1;
    if (!k->is_mouse) g_xhci.ready=1;
    return 1;
}

/* ---------- USB mass storage (flash drives) ----------------------------- */

#define MSD_BOUNCE_BYTES   65536u
#define MSD_BULK_TIMEOUT   5000000ull

typedef struct {
    uint8_t used, slot, root_port, iface, dci_in, dci_out;
    uint8_t in_cycle, out_cycle, ep0_cycle;
    uint16_t in_index, out_index, ep0_index;
    xhci_trb_t *in_ring, *out_ring, *ep0_ring;
    uint64_t in_phys, out_phys, ep0_phys, buf_phys;
    uint8_t *buf;                       /* one page: CBW at 0, CSW at 512 */
    uint8_t *device_context, *input_context, *control_buffer;
    xhci_state_t *ctl;
    uint32_t serial, blocks, tag;
    char model[28];
    uint8_t pending, broken;            /* not probed yet / never answered */
} usb_msd_t;

extern int nwos_safe_mode;

static usb_msd_t g_msd[USB_MSD_MAX];
static uint8_t *g_msd_bounce;
static uint64_t g_msd_bounce_phys;
static uint32_t g_msd_serial;

/* EP0 belongs to whichever device is active: borrow it for a request. */
static int msd_control(usb_msd_t *m,uint8_t type,uint8_t request,uint16_t value,
                       uint16_t index)
{
    xhci_trb_t *s_ring=g_xhci.ep0_ring;
    uint64_t s_phys=g_xhci.ep0_ring_phys;
    uint16_t s_index=g_xhci.ep0_index;
    uint8_t s_cycle=g_xhci.ep0_cycle,s_slot=g_xhci.slot_id;
    int ok;
    g_xhci.ep0_ring=m->ep0_ring; g_xhci.ep0_ring_phys=m->ep0_phys;
    g_xhci.ep0_index=m->ep0_index; g_xhci.ep0_cycle=m->ep0_cycle;
    g_xhci.slot_id=m->slot;
    ok=control_transfer(type,request,value,index,0,0);
    m->ep0_index=g_xhci.ep0_index; m->ep0_cycle=g_xhci.ep0_cycle;
    g_xhci.ep0_ring=s_ring; g_xhci.ep0_ring_phys=s_phys;
    g_xhci.ep0_index=s_index; g_xhci.ep0_cycle=s_cycle; g_xhci.slot_id=s_slot;
    return ok;
}

/* A stalled or stuck pipe: reset it on both sides and start a fresh ring. */
static void msd_recover(usb_msd_t *m,int in,int stalled)
{
    uint32_t ep=in?m->dci_in:m->dci_out,slot=m->slot;
    xhci_trb_t *ring=in?m->in_ring:m->out_ring;
    uint64_t phys=in?m->in_phys:m->out_phys;
    (void)command_submit(0,0,0,
        ((stalled?XHCI_TRB_RESET_ENDPOINT:XHCI_TRB_STOP_ENDPOINT)<<XHCI_TRB_TYPE_SHIFT)|
        (ep<<16)|(slot<<24),0);
    (void)msd_control(m,0x02u,1u,0u,(uint16_t)((in?0x80u:0u)|(ep/2u)));
    kbd_ring_init(ring,phys);
    if (in) { m->in_index=0; m->in_cycle=1; } else { m->out_index=0; m->out_cycle=1; }
    (void)command_submit((uint32_t)phys|1u,(uint32_t)(phys>>32),0,
        (XHCI_TRB_SET_TR_DEQUEUE<<XHCI_TRB_TYPE_SHIFT)|(ep<<16)|(slot<<24),0);
}

/* One bulk transfer; returns the completion code, 0 on timeout. */
static uint8_t msd_bulk(usb_msd_t *m,int in,uint64_t phys,uint32_t length)
{
    uint8_t cc=0,dci=in?m->dci_in:m->dci_out;
    (void)ring_push(in?m->in_ring:m->out_ring,in?m->in_phys:m->out_phys,
        in?&m->in_index:&m->out_index,in?&m->in_cycle:&m->out_cycle,
        (uint32_t)phys,(uint32_t)(phys>>32),length,
        (1u<<XHCI_TRB_TYPE_SHIFT)|XHCI_TRB_IOC|(in?(1u<<2):0u));   /* Normal, ISP */
    __asm__ volatile("sfence" ::: "memory");
    mmio_write32(g_xhci.doorbells,(uint32_t)m->slot*4u,dci);
    if (!wait_transfer(m->slot,dci,&cc,MSD_BULK_TIMEOUT)) return 0;
    return cc;
}

/* Command, optional data through the bounce buffer, status. */
static int msd_scsi(usb_msd_t *m,const uint8_t *cdb,uint8_t cdb_len,
                    uint32_t length,int in)
{
    uint8_t *cbw=m->buf,*csw=m->buf+512,cc;
    zero_bytes(m->buf,1024);
    cbw[0]='U'; cbw[1]='S'; cbw[2]='B'; cbw[3]='C';
    ++m->tag;
    for (int i=0;i<4;++i) {
        cbw[4+i]=(uint8_t)(m->tag>>(8*i));
        cbw[8+i]=(uint8_t)(length>>(8*i));
    }
    cbw[12]=in?0x80u:0u;
    cbw[14]=cdb_len;
    for (int i=0;i<cdb_len;++i) cbw[15+i]=cdb[i];

    cc=msd_bulk(m,0,m->buf_phys,31u);
    if (cc!=XHCI_CC_SUCCESS) goto reset;
    if (length) {
        cc=msd_bulk(m,in,g_msd_bounce_phys,length);
        if (cc==XHCI_CC_STALL) msd_recover(m,in,1);     /* status follows */
        else if (cc!=XHCI_CC_SUCCESS&&cc!=XHCI_CC_SHORT_PACKET) goto reset;
    }
    cc=msd_bulk(m,1,m->buf_phys+512u,13u);
    if (cc==XHCI_CC_STALL) { msd_recover(m,1,1); cc=msd_bulk(m,1,m->buf_phys+512u,13u); }
    if (cc!=XHCI_CC_SUCCESS&&cc!=XHCI_CC_SHORT_PACKET) goto reset;
    if (csw[0]!='U'||csw[1]!='S'||csw[2]!='B'||csw[3]!='S'||csw[12]>1u) goto reset;
    return csw[12]==0u;

reset:
    (void)msd_control(m,0x21u,0xFFu,0u,m->iface);       /* Bulk-Only reset */
    msd_recover(m,1,cc==XHCI_CC_STALL);
    msd_recover(m,0,cc==XHCI_CC_STALL);
    return 0;
}

/* Spin-up, size and name of a freshly configured drive. */
static int msd_probe(usb_msd_t *m)
{
    uint8_t cdb[10];
    uint32_t block_size;
    uint64_t start=timer_us();
    int n=0;

    zero_bytes(cdb,sizeof(cdb));
    cdb[0]=0x12; cdb[4]=36;                             /* INQUIRY */
    if (msd_scsi(m,cdb,6,36u,1)) {
        for (int i=8;i<32&&n<27;++i) {
            uint8_t c=g_msd_bounce[i];
            if (c<32||c>126) c=' ';
            if (c==' '&&(!n||m->model[n-1]==' ')) continue;
            m->model[n++]=(char)c;
        }
        while (n&&m->model[n-1]==' ') --n;
    }
    m->model[n]=0;

    for (;;) {
        zero_bytes(cdb,sizeof(cdb));                    /* TEST UNIT READY */
        if (msd_scsi(m,cdb,6,0u,0)) break;
        if (timer_us()-start>4000000ull) return 0;
        cdb[0]=0x03; cdb[4]=18;                         /* REQUEST SENSE */
        (void)msd_scsi(m,cdb,6,18u,1);
        (void)xhci_wait_microframes(400u);
    }
    zero_bytes(cdb,sizeof(cdb));
    cdb[0]=0x25;                                        /* READ CAPACITY(10) */
    if (!msd_scsi(m,cdb,10,8u,1)) return 0;
    m->blocks=((uint32_t)g_msd_bounce[0]<<24)|((uint32_t)g_msd_bounce[1]<<16)|
              ((uint32_t)g_msd_bounce[2]<<8)|g_msd_bounce[3];
    block_size=((uint32_t)g_msd_bounce[4]<<24)|((uint32_t)g_msd_bounce[5]<<16)|
               ((uint32_t)g_msd_bounce[6]<<8)|g_msd_bounce[7];
    if (m->blocks!=0xFFFFFFFFu) ++m->blocks;            /* last LBA + 1 */
    return block_size==512u;
}

/* The active device's configuration: take it if it is a flash drive. */
static int msd_attach(const uint8_t *config,uint16_t total,uint8_t config_value)
{
    uint32_t pos=0;
    int in_msd=0,iface=-1;
    uint8_t ep_in=0,ep_out=0,burst_in=0,burst_out=0,*burst=0;
    uint16_t mps_in=0,mps_out=0;
    usb_msd_t *m=0;
    uint32_t *in,*slot,*ep;
    volatile uint32_t *slot_out;
    uint32_t dci_in,dci_out,entries;

    while (pos+2u<=total) {
        uint8_t len=config[pos],type=config[pos+1u];
        if (len<2u||pos+len>total) break;
        if (type==4u&&len>=9u) {
            if (ep_in&&ep_out) break;
            in_msd=config[pos+5u]==8u&&config[pos+7u]==0x50u&&config[pos+3u]==0u;
            if (in_msd) { iface=config[pos+2u]; ep_in=ep_out=0; }
            burst=0;
        } else if (type==5u&&len>=7u&&in_msd&&(config[pos+3u]&3u)==2u) {
            uint8_t addr=config[pos+2u];
            uint16_t mps=(uint16_t)((config[pos+4u]|((uint16_t)config[pos+5u]<<8))&0x07FFu);
            if (addr&0x80u) { ep_in=addr; mps_in=mps; burst=&burst_in; }
            else { ep_out=addr; mps_out=mps; burst=&burst_out; }
        } else if (type==0x30u&&len>=6u&&burst) {       /* SuperSpeed companion */
            *burst=config[pos+2u]; burst=0;
        }
        pos+=len;
    }
    if (iface<0||!ep_in||!ep_out||nwos_safe_mode) return 0;

    for (int i=0;i<USB_MSD_MAX;++i) if (!g_msd[i].used) { m=&g_msd[i]; break; }
    if (!m) return 0;
    zero_bytes(m,sizeof(*m));
    if (!g_msd_bounce)
        g_msd_bounce=(uint8_t *)dma_alloc(MSD_BOUNCE_BYTES,MSD_BOUNCE_BYTES,&g_msd_bounce_phys);
    m->in_ring=(xhci_trb_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&m->in_phys);
    m->out_ring=(xhci_trb_t *)dma_alloc(XHCI_PAGE_SIZE,64u,&m->out_phys);
    m->buf=(uint8_t *)dma_alloc(XHCI_PAGE_SIZE,XHCI_PAGE_SIZE,&m->buf_phys);
    if (!g_msd_bounce||!m->in_ring||!m->out_ring||!m->buf) return 0;
    kbd_ring_init(m->in_ring,m->in_phys);
    kbd_ring_init(m->out_ring,m->out_phys);
    m->in_cycle=m->out_cycle=1;

    if (!control_transfer(0x00u,9u,config_value,0u,0,0)) return 0;

    dci_in=(uint32_t)(ep_in&0x0Fu)*2u+1u;
    dci_out=(uint32_t)(ep_out&0x0Fu)*2u;
    zero_bytes(g_xhci.input_context,XHCI_PAGE_SIZE);
    in=ctx_in(0); slot=ctx_in(1); slot_out=ctx_out(0);
    for (uint32_t i=0;i<g_xhci.context_size/4u;++i) slot[i]=slot_out[i];
    entries=(slot[0]>>27)&0x1Fu;
    if (dci_in>entries) entries=dci_in;
    if (dci_out>entries) entries=dci_out;
    slot[0]=(slot[0]&~(0x1Fu<<27))|(entries<<27);
    slot[3]=0;
    in[1]=1u|(1u<<dci_in)|(1u<<dci_out);
    ep=ctx_in(1u+dci_in);
    ep[1]=((uint32_t)mps_in<<16)|((uint32_t)burst_in<<8)|(3u<<1)|(6u<<3);   /* Bulk IN */
    ep[2]=(uint32_t)m->in_phys|1u; ep[3]=(uint32_t)(m->in_phys>>32); ep[4]=3072u;
    ep=ctx_in(1u+dci_out);
    ep[1]=((uint32_t)mps_out<<16)|((uint32_t)burst_out<<8)|(3u<<1)|(2u<<3); /* Bulk OUT */
    ep[2]=(uint32_t)m->out_phys|1u; ep[3]=(uint32_t)(m->out_phys>>32); ep[4]=3072u;
    __asm__ volatile("sfence" ::: "memory");
    if (!command_submit((uint32_t)g_xhci.input_context_phys,
            (uint32_t)(g_xhci.input_context_phys>>32),0,
            (XHCI_TRB_CONFIGURE_EP<<XHCI_TRB_TYPE_SHIFT)|((uint32_t)g_xhci.slot_id<<24),0))
        return 0;

    m->slot=g_xhci.slot_id; m->root_port=g_xhci.port_id; m->iface=(uint8_t)iface;
    m->dci_in=(uint8_t)dci_in; m->dci_out=(uint8_t)dci_out;
    m->ep0_ring=g_xhci.ep0_ring; m->ep0_phys=g_xhci.ep0_ring_phys;
    m->ep0_index=g_xhci.ep0_index; m->ep0_cycle=g_xhci.ep0_cycle;
    m->ctl=g_cur;
    /* No SCSI traffic while booting: the drive is asked for its size the
     * first time something wants to see it (msd_probe_pending). */
    m->pending=1;
    m->used=1;

    slot_record();                      /* freed when the drive is pulled */
    g_xhci.slot_pages[m->slot][5]=m->in_ring;
    g_xhci.slot_pages[m->slot][6]=m->out_ring;
    g_xhci.slot_pages[m->slot][7]=m->buf;
    return 1;
}

static void msd_port_gone(uint8_t port)
{
    for (int i=0;i<USB_MSD_MAX;++i)
        if (g_msd[i].used&&g_msd[i].ctl==g_cur&&g_msd[i].root_port==port)
            g_msd[i].used=0;
}

static void msd_probe_pending(void)
{
    xhci_poll();                        /* notice plugging and unplugging */
    for (int i=0;i<USB_MSD_MAX;++i) {
        usb_msd_t *m=&g_msd[i];
        if (!m->used||!m->pending) continue;
        xhci_state_t *saved=g_cur;
        g_cur=m->ctl;
        m->pending=0;
        if (msd_probe(m)) m->serial=++g_msd_serial;
        else m->broken=1;
        g_cur=saved;
    }
}

static usb_msd_t *msd_get(int index)
{
    msd_probe_pending();
    for (int i=0;i<USB_MSD_MAX;++i)
        if (g_msd[i].used&&!g_msd[i].broken&&!index--) return &g_msd[i];
    return 0;
}

int usb_msd_count(void)
{
    int n=0;
    msd_probe_pending();
    for (int i=0;i<USB_MSD_MAX;++i) n+=g_msd[i].used&&!g_msd[i].broken;
    return n;
}

uint32_t usb_msd_serial(int index) { usb_msd_t *m=msd_get(index); return m?m->serial:0; }
uint32_t usb_msd_blocks(int index) { usb_msd_t *m=msd_get(index); return m?m->blocks:0; }
const char *usb_msd_model(int index) { usb_msd_t *m=msd_get(index); return m?m->model:""; }

static int msd_transfer(int index,uint32_t lba,uint32_t count,uint8_t *data,int write)
{
    usb_msd_t *m=msd_get(index);
    xhci_state_t *saved=g_cur;
    int ok=1;

    if (!m||lba>=m->blocks||count>m->blocks-lba) return 0;
    g_cur=m->ctl;
    while (count&&ok) {
        uint32_t n=count>MSD_BOUNCE_BYTES/512u?MSD_BOUNCE_BYTES/512u:count;
        uint8_t cdb[10];
        zero_bytes(cdb,sizeof(cdb));
        cdb[0]=write?0x2Au:0x28u;
        cdb[2]=(uint8_t)(lba>>24); cdb[3]=(uint8_t)(lba>>16);
        cdb[4]=(uint8_t)(lba>>8);  cdb[5]=(uint8_t)lba;
        cdb[7]=(uint8_t)(n>>8);    cdb[8]=(uint8_t)n;
        if (write) for (uint32_t i=0;i<n*512u;++i) g_msd_bounce[i]=data[i];
        ok=0;
        for (int attempt=0;attempt<2&&!ok&&m->used;++attempt)
            ok=msd_scsi(m,cdb,10,n*512u,!write);
        if (ok&&!write) for (uint32_t i=0;i<n*512u;++i) data[i]=g_msd_bounce[i];
        data+=n*512u; lba+=n; count-=n;
    }
    g_cur=saved;
    return ok;
}

int usb_msd_read(int index,uint32_t lba,uint32_t count,void *buffer)
{ return msd_transfer(index,lba,count,(uint8_t *)buffer,0); }

int usb_msd_write(int index,uint32_t lba,uint32_t count,const void *buffer)
{ return msd_transfer(index,lba,count,(uint8_t *)(uintptr_t)buffer,1); }

void usb_msd_flush(int index)
{
    usb_msd_t *m=msd_get(index);
    xhci_state_t *saved=g_cur;
    uint8_t cdb[10];
    if (!m) return;
    g_cur=m->ctl;
    zero_bytes(cdb,sizeof(cdb));
    cdb[0]=0x35;                        /* SYNCHRONIZE CACHE; optional */
    (void)msd_scsi(m,cdb,10,0u,0);
    g_cur=saved;
}

static int update_hub_context(uint8_t port_count,uint8_t multi_tt,uint8_t tt_think)
{
    uint32_t *in,*slot;
    volatile uint32_t *slot_out;
    uint64_t cmd_phys;
    uint32_t control;
    if (!port_count||port_count>127u) return 0;
    __asm__ volatile("mfence" ::: "memory");
    zero_bytes(g_xhci.input_context,XHCI_PAGE_SIZE);
    in=ctx_in(0); slot=ctx_in(1); slot_out=ctx_out(0);
    for (uint32_t i=0;i<g_xhci.context_size/4u;++i) slot[i]=slot_out[i];
    slot[3]=0;
    slot[0]|=(1u<<26);                                   /* Hub */
    if (multi_tt&&g_xhci.speed_class==XHCI_SPEED_HIGH) slot[0]|=(1u<<25);   /* MTT */
    slot[1]=(slot[1]&0x00FFFFFFu)|((uint32_t)port_count<<24);
    if (g_xhci.speed_class==XHCI_SPEED_HIGH)
        slot[2]=(slot[2]&~(3u<<16))|(((uint32_t)tt_think&3u)<<16);        /* TT Think Time */
    in[0]=0;
    in[1]=1u;                                            /* A0 only */
    __asm__ volatile("sfence" ::: "memory");
    control=(XHCI_TRB_CONFIGURE_EP<<XHCI_TRB_TYPE_SHIFT)|((uint32_t)g_xhci.slot_id<<24);
    cmd_phys=ring_push(g_xhci.command_ring,g_xhci.command_ring_phys,
        &g_xhci.command_index,&g_xhci.command_cycle,
        (uint32_t)g_xhci.input_context_phys,(uint32_t)(g_xhci.input_context_phys>>32),0,control);
    __asm__ volatile("sfence" ::: "memory");
    mmio_write32(g_xhci.doorbells,0,0);
    return wait_command(cmd_phys,0);
}

static int configuration_has_hub(const uint8_t *config,uint16_t length,uint8_t *multi_tt)
{
    uint16_t pos=0;
    int found=0;
    if (multi_tt) *multi_tt=0;
    while (pos+2u<=length) {
        uint8_t n=config[pos],type=config[pos+1u];
        if (n<2u||(uint32_t)pos+n>length) return 0;
        if (type==4u&&n>=9u&&config[pos+5u]==9u) {
            found=1;
            if (multi_tt&&config[pos+7u]==2u) *multi_tt=1;
        }
        pos=(uint16_t)(pos+n);
    }
    return found;
}

static void hub_delay(uint8_t units_2ms)
{
    uint32_t units=units_2ms?units_2ms:1u;
    (void)xhci_wait_microframes(units*16u);
}

static int hub_get_port_status(uint8_t port,uint16_t *status_out,uint16_t *change_out)
{
    uint8_t *b=g_xhci.control_buffer;
    b[0]=b[1]=b[2]=b[3]=0;
    if (!control_transfer(0xA3u,0u,0u,port,b,4u)) return 0;
    if (status_out) *status_out=(uint16_t)b[0]|((uint16_t)b[1]<<8);
    if (change_out) *change_out=(uint16_t)b[2]|((uint16_t)b[3]<<8);
    return 1;
}
static int hub_set_port_feature(uint8_t port,uint16_t feature)
{ return control_transfer(0x23u,3u,feature,port,0,0); }
static void hub_clear_port_feature(uint8_t port,uint16_t feature)
{ (void)control_transfer(0x23u,1u,feature,port,0,0); }

static int hub_reset_downstream_port(uint8_t port,uint8_t hub_speed,
    uint8_t power_good,uint8_t power_switching,uint8_t *device_speed_out)
{
    uint16_t ps=0,pc=0;
    uint8_t hub_class=speed_class_for(g_xhci.protocol_major,hub_speed);
    int ss_hub=hub_class>=XHCI_SPEED_SUPER;
    if (!hub_get_port_status(port,&ps,&pc)||!(ps&1u)) return 0;
    if (power_switching!=2u&&power_switching!=3u&&
        !(ps&(1u<<(ss_hub?9u:8u)))) {
        if (!hub_set_port_feature(port,8u)) return 0;
        hub_delay(power_good);
    }
    if (!hub_set_port_feature(port,4u)) return 0;               /* PORT_RESET */
    for (uint64_t t0=timer_us();timer_us()-t0<XHCI_PORT_TIMEOUT_US;) {
        if (!hub_get_port_status(port,&ps,&pc)||!(ps&1u)) return 0;
        if (!ss_hub) {
            if (!(ps&(1u<<4))&&(ps&(1u<<1))) {
                uint8_t cls=(ps&(1u<<9))?XHCI_SPEED_LOW:
                    ((ps&(1u<<10))?XHCI_SPEED_HIGH:XHCI_SPEED_FULL);
                *device_speed_out=speed_id_for(2u,cls);
                if (!*device_speed_out) return 0;
                hub_clear_port_feature(port,16u);
                hub_clear_port_feature(port,20u);
                (void)xhci_wait_microframes(160u);      /* reset recovery */
                return 1;
            }
        } else {
            uint8_t code=(uint8_t)((ps>>10)&7u);
            uint8_t cls=(code==0u)?XHCI_SPEED_SUPER:
                ((code==1u)?XHCI_SPEED_SUPER_PLUS:0u);
            if ((ps&(1u<<1))&&(((ps>>5)&0x0Fu)==0u)&&cls) {
                *device_speed_out=speed_id_for(3u,cls);
                if (!*device_speed_out) return 0;
                hub_clear_port_feature(port,16u);
                hub_clear_port_feature(port,20u);
                hub_clear_port_feature(port,29u);
                (void)xhci_wait_microframes(160u);
                return 1;
            }
        }
        (void)xhci_wait_microframes(16u);
    }
    return 0;
}

static int enumerate_usb_device(uint8_t root_port,uint8_t speed,
    uint32_t route_string,uint8_t parent_hub_slot,uint8_t parent_hub_port,
    uint8_t parent_hub_speed,uint8_t parent_hub_think,
    uint8_t upstream_tt_slot,uint8_t upstream_tt_port,
    uint8_t upstream_tt_think,uint8_t hub_depth);

static int enumerate_hub_children(uint8_t root_port,uint32_t route_string,
    uint8_t hub_depth,uint8_t port_count,uint8_t power_good,
    uint8_t power_switching,uint8_t tt_think,uint8_t upstream_tt_slot,
    uint8_t upstream_tt_port,uint8_t upstream_tt_think)
{
    xhci_device_snapshot_t hub;
    int found=0;
    if (!port_count||hub_depth>=XHCI_HUB_MAX_DEPTH) return 0;
    save_device_snapshot(&hub);
    for (uint16_t port=1u;port<=port_count;++port) {
        uint16_t ps=0,pc=0;
        uint8_t child_speed=0;
        restore_device_snapshot(&hub);
        if (!hub_get_port_status((uint8_t)port,&ps,&pc)) {
            ++g_xhci.hub_status_errors; save_device_snapshot(&hub); continue;
        }
        if (!(ps&1u)) { save_device_snapshot(&hub); continue; }
        ++g_xhci.hub_connected_ports;
        if (!hub_reset_downstream_port((uint8_t)port,hub.speed,power_good,
                                      power_switching,&child_speed)) {
            save_device_snapshot(&hub); continue;
        }
        ++g_xhci.hub_reset_ports;
        save_device_snapshot(&hub);
        {
            uint8_t tt_slot=upstream_tt_slot,tt_port=upstream_tt_port,tt_time=upstream_tt_think;
            if (hub.speed_class==XHCI_SPEED_HIGH) {
                tt_slot=hub.slot_id; tt_port=(uint8_t)port; tt_time=tt_think;
            }
        if (enumerate_usb_device(root_port,child_speed,
            route_string|((uint32_t)(port>15u?15u:port)<<(4u*hub_depth)),
            hub.slot_id,(uint8_t)port,hub.speed,tt_think,
            tt_slot,tt_port,tt_time,(uint8_t)(hub_depth+1u))) found=1;
        }
    }
    restore_device_snapshot(&hub);
    if (found) { slot_record(); return 1; }   /* hub stays for its keyboard(s) */
    disable_active_slot();
    return 0;
}

static int enumerate_usb_device(uint8_t root_port,uint8_t speed,
    uint32_t route_string,uint8_t parent_hub_slot,uint8_t parent_hub_port,
    uint8_t parent_hub_speed,uint8_t parent_hub_think,
    uint8_t upstream_tt_slot,uint8_t upstream_tt_port,
    uint8_t upstream_tt_think,uint8_t hub_depth)
{
    uint8_t *device_desc,*config_header;
    uint8_t device_class=0,config_value=0;
        uint8_t hub_multi_tt=0;
    uint8_t hub_desc_type,hub_ports,hub_power_good,hub_tt_think=0;
    uint8_t speed_class;
    int config_is_hub=0;
    uint16_t total_length,hub_chars,ep0_packet;
    uint16_t vid=0,pid=0;

    (void)parent_hub_think; (void)upstream_tt_think;
    clear_active_device_fields();
    g_xhci.port_id=root_port;
    g_xhci.speed=speed;
    if (root_port==0u||root_port>g_xhci.max_ports) goto fail_no_slot;
    g_xhci.protocol_major=g_xhci.port_protocol[root_port];
    speed_class=speed_class_for(g_xhci.protocol_major,speed);
    if (!speed_class) {
        dbg_value("[XHCI] Unknown Speed ID: ",speed);
        g_xhci.status="xHCI: PORTSC returned an unknown Protocol Speed ID";
        goto fail_no_slot;
    }
    g_xhci.speed_class=speed_class;

    g_xhci.status="xHCI: enabling USB device slot";
    if (!command_submit(0,0,0,XHCI_TRB_ENABLE_SLOT<<XHCI_TRB_TYPE_SHIFT,&g_xhci.slot_id)) {
        g_xhci.status="xHCI: Enable Slot command failed";
        goto fail_no_slot;
    }
    if (!g_xhci.slot_id||g_xhci.slot_id>g_xhci.max_slots) {
        g_xhci.status="xHCI: Enable Slot returned an invalid slot id";
        goto fail;
    }
    if (!allocate_device_contexts()) {
        g_xhci.status="xHCI: DMA allocation for USB device failed";
        goto fail;
    }
    g_xhci.dcbaa[g_xhci.slot_id]=g_xhci.device_context_phys;
    __asm__ volatile("sfence" ::: "memory");

    ep0_packet=(speed_class==XHCI_SPEED_HIGH)?64u:
               (speed_class>=XHCI_SPEED_SUPER)?512u:8u;

    build_address_input_context(root_port,speed,speed_class,route_string,
        parent_hub_slot,parent_hub_port,parent_hub_speed,
        upstream_tt_slot,upstream_tt_port,ep0_packet);
    g_xhci.status="xHCI: Address Device (BSR=1)";
    if (!address_device_cmd(1)) {
        g_xhci.status="xHCI: Address Device (BSR=1) failed";
        goto fail;
    }

    device_desc=g_xhci.control_buffer;
    config_header=g_xhci.control_buffer;
    g_xhci.status="xHCI: reading first 8 bytes of USB device descriptor";
    if (!control_transfer(0x80u,6u,0x0100u,0u,device_desc,8u)) {
        g_xhci.status="xHCI: GET_DEVICE_DESCRIPTOR(8) failed";
        goto fail;
    }
    if (speed_class>=XHCI_SPEED_SUPER) {
        if (device_desc[7]==9u) ep0_packet=512u;       /* 2^9 */
    } else if (speed_class!=XHCI_SPEED_HIGH) {
        uint8_t m=device_desc[7];
        if (m==8u||m==16u||m==32u||m==64u) ep0_packet=m;
    }

    build_address_input_context(root_port,speed,speed_class,route_string,
        parent_hub_slot,parent_hub_port,parent_hub_speed,
        upstream_tt_slot,upstream_tt_port,ep0_packet);
    g_xhci.status="xHCI: Address Device (BSR=0)";
    if (!address_device_cmd(0)) {
        g_xhci.status="xHCI: Address Device (BSR=0) failed";
        goto fail;
    }
    (void)xhci_wait_microframes(160);                  /* SET_ADDRESS recovery */

    g_xhci.status="xHCI: reading USB device descriptor";
    if (!control_transfer(0x80u,6u,0x0100u,0u,device_desc,18u)) {
        g_xhci.status="xHCI: GET_DEVICE_DESCRIPTOR failed";
        goto fail;
    }
    device_class=device_desc[4];
    vid=(uint16_t)device_desc[8]|((uint16_t)device_desc[9]<<8);
    pid=(uint16_t)device_desc[10]|((uint16_t)device_desc[11]<<8);

    g_xhci.status="xHCI: reading USB configuration header";
    if (!control_transfer(0x80u,6u,0x0200u,0u,config_header,9u)) {
        g_xhci.status="xHCI: GET_CONFIGURATION header failed";
        goto fail;
    }
    total_length=(uint16_t)config_header[2]|((uint16_t)config_header[3]<<8);
    config_value=config_header[5];
    if (total_length<9u||total_length>XHCI_CONFIG_LIMIT||!config_value) {
        g_xhci.status="xHCI: invalid USB configuration descriptor";
        goto fail;
    }
    g_xhci.status="xHCI: reading USB configuration";
    if (!control_transfer(0x80u,6u,0x0200u,0u,g_xhci.config_buffer,total_length)) {
        g_xhci.status="xHCI: GET_CONFIGURATION failed";
        goto fail;
    }

    dbg_dump_device(root_port,vid,pid,g_xhci.config_buffer,total_length);
    config_is_hub=configuration_has_hub(g_xhci.config_buffer,total_length,&hub_multi_tt);
    if (device_class==9u||config_is_hub) {
        uint8_t *hub_desc=g_xhci.control_buffer;
        uint16_t desc_len=(speed_class>=XHCI_SPEED_SUPER)?12u:7u;
        ++g_xhci.hubs_seen;
        g_xhci.status="xHCI: USB hub detected; reading hub descriptor";
        for (uint16_t i=0;i<12u;++i) hub_desc[i]=0;
        if (hub_depth>=XHCI_HUB_MAX_DEPTH) {
            g_xhci.status="xHCI: USB hub nesting limit reached";
            goto fail;
        }
        if (!control_transfer(0x00u,9u,config_value,0u,0,0)) {
            g_xhci.status="xHCI: SET_CONFIGURATION failed for hub";
            goto fail;
        }
        /* SuperSpeed hubs cannot route packets before SET_HUB_DEPTH. */
        if (speed_class>=XHCI_SPEED_SUPER &&
            !control_transfer(0x20u,12u,hub_depth,0u,0,0)) {
            g_xhci.status="xHCI: SET_HUB_DEPTH failed";
            goto fail;
        }
        hub_desc_type=(speed_class>=XHCI_SPEED_SUPER)?0x2Au:0x29u;
        if (!control_transfer(0xA0u,6u,(uint16_t)((uint16_t)hub_desc_type<<8),
                              0u,hub_desc,desc_len)) {
            g_xhci.status="xHCI: GET_DESCRIPTOR(HUB) failed";
            goto fail;
        }
        hub_ports=hub_desc[2];
        hub_power_good=hub_desc[5];
        hub_chars=(uint16_t)hub_desc[3]|((uint16_t)hub_desc[4]<<8);
        if (!hub_ports||hub_ports>15u) {
            g_xhci.status="xHCI: hub port count outside route-string range";
            goto fail;
        }
        if (speed_class==XHCI_SPEED_HIGH)
            hub_tt_think=(uint8_t)((hub_chars>>5)&3u);
        (void)hub_multi_tt;
        if (!update_hub_context(hub_ports,0u,hub_tt_think)) {
            g_xhci.status="xHCI: updating hub Slot Context failed";
            goto fail;
        }
        {
            uint8_t switching=(uint8_t)(hub_chars&3u);
            if (switching!=2u&&switching!=3u) {
                for (uint16_t p=1u;p<=hub_ports;++p)
                    (void)hub_set_port_feature((uint8_t)p,8u);
                hub_delay(hub_power_good);
            }
        }
        (void)xhci_wait_microframes(800u);              /* 100 ms debounce */
        g_xhci.status="xHCI: scanning downstream hub ports";
        if (enumerate_hub_children(root_port,route_string,hub_depth,hub_ports,
                hub_power_good,(uint8_t)(hub_chars&3u),hub_tt_think,
                upstream_tt_slot,upstream_tt_port,upstream_tt_think)) return 1;
        g_xhci.status="xHCI: hub scanned; no supported keyboard below it";
        return 0;
    }

    if (msd_attach(g_xhci.config_buffer,total_length,config_value)) {
        g_xhci.status="xHCI: USB flash drive ready";
        clear_active_device_fields();
        return 1;
    }

    g_xhci.status="xHCI: searching HID interfaces";
    {
        hid_iface_t list[XHCI_HID_IFACES];
        uint32_t n=list_hid_interfaces(g_xhci.config_buffer,total_length,list);
        int kbd=-1,mouse=-1,kbd_entry=-1;
        static uint8_t kdesc[256];
        uint16_t kdesc_len=0;
        if (!n) goto no_hid;
        if (!control_transfer(0x00u,9u,config_value,0u,0,0)) {
            g_xhci.status="xHCI: SET_CONFIGURATION failed for HID device";
            goto fail;
        }
        /* Keyboard: boot-keyboard interfaces first, then any other HID one. */
        for (uint32_t pass=0;pass<2u&&kbd<0;++pass) {
            for (uint32_t i=0;i<n&&kbd<0;++i) {
                const hid_iface_t *h=&list[i];
                int boot=(h->subclass==1u&&h->protocol==1u);
                if (h->protocol==2u||(pass==0u)!=(h->protocol==1u)) continue;
                /* Read the real report format. Many keyboards accept
                   SET_PROTOCOL(Boot) and keep sending report-ID packets. */
                if (h->subclass==1u) (void)control_transfer(0x21u,0x0Bu,1u,h->iface,0,0);
                if (read_report_descriptor(h->iface,h->report_length)&&
                    hid_parse_keyboard_layout(g_xhci.control_buffer,h->report_length,
                                              &g_xhci.kbd_layout,-1)) {
                    if (g_xhci.kbd_layout.has_id)
                        (void)hid_parse_keyboard_layout(g_xhci.control_buffer,h->report_length,
                            &g_xhci.kbd_layout2,(int)g_xhci.kbd_layout.report_id);
                    kbd=(int)i;
                    kdesc_len=h->report_length<sizeof(kdesc)?h->report_length:(uint16_t)sizeof(kdesc);
                    for (uint32_t j=0;j<kdesc_len;++j) kdesc[j]=g_xhci.control_buffer[j];
                } else if (boot&&control_transfer(0x21u,0x0Bu,0u,h->iface,0,0)) {
                    g_xhci.kbd_layout.valid=0;
                    kbd=(int)i;
                }
            }
        }
        /* Mouse: same idea on the remaining interfaces. */
        for (uint32_t i=0;i<n&&mouse<0;++i) {
            const hid_iface_t *h=&list[i];
            if ((int)i==kbd||h->protocol==1u) continue;
            if (h->subclass==1u) (void)control_transfer(0x21u,0x0Bu,1u,h->iface,0,0);
            if (h->report_length&&h->report_length<=XHCI_CONTROL_BUFFER_SIZE&&
                control_transfer(0x81u,6u,0x2200u,h->iface,g_xhci.control_buffer,h->report_length)&&
                hid_parse_mouse_layout(g_xhci.control_buffer,h->report_length,
                                       &g_xhci.mouse_layout))
                mouse=(int)i;
            else if (h->subclass==1u&&h->protocol==2u&&
                     control_transfer(0x21u,0x0Bu,0u,h->iface,0,0)) {
                g_xhci.mouse_layout.valid=0;
                mouse=(int)i;
            }
        }
        if (kbd<0&&mouse<0) goto no_hid;

        for (int is_mouse=0;is_mouse<2;++is_mouse) {
            int pick=is_mouse?mouse:kbd;
            const hid_iface_t *h;
            if (pick<0) continue;
            h=&list[pick];
            if (g_xhci.diag) {
                print(is_mouse?"[XHCI]   mouse iface ":"[XHCI]   keyboard iface ");
                print_int(h->iface); print(" dci "); print_int(h->dci);
                print(" maxp "); print_int(h->maxp);
                if (is_mouse) {
                    print(g_xhci.mouse_layout.valid?" report id ":" boot ");
                    print_int(g_xhci.mouse_layout.valid?g_xhci.mouse_layout.report_id:1);
                } else {
                    print(g_xhci.kbd_layout.valid?" report id ":" boot ");
                    print_int(g_xhci.kbd_layout.valid?g_xhci.kbd_layout.report_id:1);
                }
                print("\n");
            }
            g_xhci.stash_is_mouse=(uint8_t)is_mouse;
            g_xhci.keyboard_interface=h->iface;
            g_xhci.keyboard_endpoint_id=h->dci;
            g_xhci.keyboard_packet_size=h->maxp;
            g_xhci.keyboard_interval=h->interval;
            g_xhci.keyboard_use_layout=(uint8_t)(!is_mouse&&g_xhci.kbd_layout.valid);
            g_xhci.status="xHCI: configuring HID interrupt endpoint";
            if (!configure_keyboard_endpoint()) {
                g_xhci.status="xHCI: Configure Endpoint failed for HID device";
                if (is_mouse&&kbd_entry>=0) break;      /* keep the keyboard */
                goto fail;
            }
            (void)control_transfer(0x21u,0x0Au,0u,h->iface,0,0); /* may stall */
            if (!keyboard_stash()) {
                g_xhci.status="xHCI: too many USB HID devices";
                if (is_mouse&&kbd_entry>=0) break;
                goto fail;
            }
            if (!is_mouse) {
                for (uint32_t i=0;i<g_xhci.keyboard_count;++i)
                    if (g_xhci.keyboards[i].used&&g_xhci.keyboards[i].slot_id==g_xhci.slot_id)
                        kbd_entry=(int)i;
                if (kbd_entry>=0) {
                    xhci_keyboard_t *k=&g_xhci.keyboards[kbd_entry];
                    k->desc_len=kdesc_len;
                    for (uint32_t j=0;j<kdesc_len;++j) k->desc[j]=kdesc[j];
                }
            }
        }
        /* The mouse setup used EP0 too: resync the keyboard's ring position. */
        if (kbd_entry>=0) {
            g_xhci.keyboards[kbd_entry].ep0_index=g_xhci.ep0_index;
            g_xhci.keyboards[kbd_entry].ep0_cycle=g_xhci.ep0_cycle;
        }
    }
    if (parent_hub_slot) g_xhci.keyboard_via_hub=1;
    clear_active_device_fields();
    return 1;

no_hid:
    g_xhci.status="xHCI: USB device has no supported keyboard or mouse";
    disable_active_slot();
    return 0;
fail:
    g_xhci.enum_error=1;
    g_xhci.last_error = g_xhci.status;
    if (g_xhci.diag) { print("[XHCI]   device rejected: "); print(g_xhci.status); print("\n"); }
    disable_active_slot();
    return 0;
fail_no_slot:
    g_xhci.enum_error=1;
    clear_active_device_fields();
    return 0;
}

static int xhci_wait_microframes(uint32_t ticks)
{
    uint64_t start=timer_us(),us=(uint64_t)ticks*125ull;
    while (timer_us()-start<us) xhci_pause();
    return 1;
}
static void xhci_port_clear_changes(uint32_t off)
{
    uint32_t v=mmio_read32(g_xhci.op,off);
    if (!(v&XHCI_PORT_CHANGE_BITS)) return;
    mmio_write32(g_xhci.op,off,(v&XHCI_PORT_PP)|XHCI_PORT_CHANGE_BITS);
}

static void xhci_prepare_root_ports(void)
{
    uint32_t powered=0;
    for (uint32_t p=1;p<=g_xhci.max_ports;++p) {
        uint32_t off=XHCI_PORTSC_BASE+(p-1u)*XHCI_PORTSC_STRIDE;
        uint32_t v=mmio_read32(g_xhci.op,off);
        if (!(v&XHCI_PORT_PP)) {
            mmio_write32(g_xhci.op,off,XHCI_PORT_PP);
            ++powered;
        }
    }
    if (powered) (void)xhci_wait_microframes(160u);
}

static void port_enumerate(uint8_t p)
{
    uint32_t off=XHCI_PORTSC_BASE+((uint32_t)p-1u)*XHCI_PORTSC_STRIDE;
    uint8_t proto=g_xhci.port_protocol[p],speed=0;
    int ok=0;

    if (g_xhci.diag) {
        print("[XHCI] connected root port "); print_int(p);
        print(" (protocol USB"); print_int(proto); print(")\n");
        dbg_hex("[XHCI]   PORTSC=",mmio_read32(g_xhci.op,off));
    }
    if (proto!=2u&&proto!=3u) { g_xhci.port_done[p]=1; return; }

    g_xhci.protocol_major=proto;
    g_xhci.status=(proto==2u)?
        "xHCI: USB2 root port connected; issuing Port Reset":
        "xHCI: USB3 root port connected; issuing Warm Port Reset";
    g_xhci.enum_error=0;
    if (!port_reset(p,proto,&speed)) {
        g_xhci.enum_error=1;
        g_xhci.last_error="xHCI: root port reset failed";
    } else {
        ++g_xhci.root_reset_ports;
        (void)xhci_wait_microframes(400u);              /* reset recovery */
        ok=enumerate_usb_device(p,speed,0u,0u,0u,0u,0u,0u,0u,0u,0u);
        xhci_port_clear_changes(off);
    }
    /* A found keyboard wins even if a sibling behind the same hub failed. */
    if (ok || !g_xhci.enum_error) { g_xhci.port_done[p]=1; return; }
    ++g_xhci.port_tries[p];
    g_xhci.port_retry_us[p]=timer_us()+XHCI_PORT_RETRY_US;
}

/* Handle connects and disconnects (hot plug), and retry failed ports. */
static void xhci_scan_root_ports(void)
{
    uint32_t connected=0;
    for (uint32_t p=1;p<=g_xhci.max_ports&&p<=255u;++p) {
        uint32_t off=XHCI_PORTSC_BASE+(p-1u)*XHCI_PORTSC_STRIDE;
        uint32_t portsc=mmio_read32(g_xhci.op,off);
        if (!(portsc&XHCI_PORT_CCS) || (portsc&(1u<<17))) {   /* gone/changed */
            if (g_xhci.port_done[p]||g_xhci.port_tries[p]) {
                port_release((uint8_t)p);
                g_xhci.port_done[p]=g_xhci.port_tries[p]=0;
            }
            xhci_port_clear_changes(off);
            portsc=mmio_read32(g_xhci.op,off);
        }
        if (!(portsc&XHCI_PORT_CCS)) continue;
        ++connected;
        if (g_xhci.port_done[p]||g_xhci.port_tries[p]>=XHCI_PORT_ATTEMPTS) continue;
        if (g_xhci.port_tries[p]&&timer_us()<g_xhci.port_retry_us[p]) continue;
        port_enumerate((uint8_t)p);
    }
    g_xhci.root_connected_ports=connected;
}

static int controller_keyboards(void)
{
    int n=0;
    for (uint32_t i=0;i<g_xhci.keyboard_count;++i) n+=g_xhci.keyboards[i].used&&!g_xhci.keyboards[i].is_mouse;
    return n;
}

static void controller_update_status(void)
{
    if (controller_keyboards())
        g_xhci.status=g_xhci.keyboard_via_hub?
            "USB HID keyboard ready behind USB hub":
            "USB HID keyboard ready on root port";
    else if (!g_xhci.root_connected_ports)
        g_xhci.status="running, nothing connected";
    else if (g_xhci.last_error)
        g_xhci.status=g_xhci.last_error;
    else
        g_xhci.status="no USB keyboard on this controller";
}

static void controller_halt(void)
{
    if (g_xhci.op)
        mmio_write32(g_xhci.op,XHCI_USBCMD,
            mmio_read32(g_xhci.op,XHCI_USBCMD)&~XHCI_CMD_RUN);
}

static int controller_bring_up(const pci_dev_t *dev)
{
    uint64_t bar=0;
    int is64=0;
    if (!pci_set_power_d0(dev)) {
        g_xhci.status="xHCI PCI: failed to force D0 power state";
        return 0;
    }
    if (!pci_enable_mem_busmaster(dev)) {
        g_xhci.status="xHCI PCI: could not enable memory/bus mastering";
        return 0;
    }
    for (unsigned int i=0;i<6u;++i) {
        if (!pci_get_mmio_bar(dev,i,&bar,&is64)) continue;
        break;
    }
    if (!bar || bar >= MMU_IDENTITY_MAP_LIMIT ||
        XHCI_MMIO_MAP_SIZE > MMU_IDENTITY_MAP_LIMIT - bar) {
        g_xhci.status="xHCI PCI: MMIO BAR is outside the 4 TiB identity map";
        return 0;
    }
    mmu_mark_mmio_uncached(bar,XHCI_MMIO_MAP_SIZE);
    {
        volatile uint8_t *probe=(volatile uint8_t *)(uintptr_t)bar;
        uint32_t caplen=*(volatile uint32_t *)(probe+XHCI_CAP_CAPLENGTH);
        if ((caplen&0xFFu)<0x20u||(caplen&0xFFu)==0xFFu) {
            g_xhci.status="xHCI PCI: BAR not readable (MMIO mapping missing)";
            return 0;
        }
    }
    xhci_stage("start");
    if (!controller_start((volatile uint8_t *)(uintptr_t)bar)) { controller_halt(); return 0; }
    if (mmio_read32(g_xhci.op,XHCI_USBSTS)&(XHCI_STS_HSE|XHCI_STS_HALTED)) {
        g_xhci.status="xHCI: controller error right after RUN";
        controller_halt();
        return 0;
    }
    g_xhci.controller_running=1;
    xhci_prepare_root_ports();
    return 1;
}

/* Devices appear at different times (a flash drive long before a keyboard):
   wait until the set of connected ports stays unchanged for a while. */
static void xhci_wait_for_connections(void)
{
    uint64_t start=timer_us(),changed=start;
    uint32_t last=0;
    for (;;) {
        uint32_t sig=0;
        uint64_t now;
        for (uint32_t c=0;c<g_controller_count;++c) {
            g_cur=&g_controllers[c];
            if (!g_xhci.controller_running) continue;
            for (uint32_t p=1;p<=g_xhci.max_ports;++p)
                if (mmio_read32(g_xhci.op,XHCI_PORTSC_BASE+(p-1u)*XHCI_PORTSC_STRIDE)&XHCI_PORT_CCS)
                    sig=sig*31u+c*256u+p;
        }
        now=timer_us();
        if (sig!=last) { last=sig; changed=now; }
        if (now-start>=1500000ull) return;
        if (now-start>=400000ull && now-changed>=200000ull) return;
        xhci_pause();
    }
}

int xhci_init(void)
{
    static uint8_t done;
    pci_dev_t devs[XHCI_MAX_CONTROLLERS];
    int count;
    if (done) return xhci_keyboard_ready();
    if (!pmm_is_ready()) {
        g_xhci.status="PMM is not initialized; xHCI DMA unavailable";
        return 0;
    }
    done=1;
    count=pci_scan_xhci(devs,XHCI_MAX_CONTROLLERS);
    if (count<=0) {
        g_xhci.status="No PCI xHCI controller found";
        return 0;
    }
    g_controller_count=(uint32_t)count;
    print("[XHCI] input driver v3 (F12 shows raw keyboard reports)\n");
    /* Start every controller first, then enumerate them all. */
    for (int i=0;i<count;++i) {
        g_cur=&g_controllers[i];
        zero_bytes(g_cur,sizeof(*g_cur));
        g_xhci.initialized=1;
        g_xhci.diag=1;
        g_xhci.pci_bus=devs[i].bus; g_xhci.pci_slot=devs[i].slot; g_xhci.pci_func=devs[i].func;
        print("[XHCI] Starting controller at PCI ");
        print_int(devs[i].bus);   print(":");
        print_int(devs[i].slot);  print(".");
        print_int(devs[i].func);  print("\n");
        if (!controller_bring_up(&devs[i])) {
            print("[XHCI]   failed: "); print(g_xhci.status); print("\n");
        }
    }
    xhci_wait_for_connections();
    for (int i=0;i<count;++i) {
        g_cur=&g_controllers[i];
        if (!g_xhci.controller_running) continue;
        xhci_scan_root_ports();
        controller_update_status();
        g_xhci.next_port_scan_us=timer_us()+XHCI_PORT_SCAN_US;
        g_xhci.diag=0;
    }
    return xhci_keyboard_ready();
}

static xhci_keyboard_t *keyboard_find(uint8_t slot,uint8_t ep)
{
    for (uint32_t i=0;i<g_xhci.keyboard_count;++i) {
        xhci_keyboard_t *k=&g_xhci.keyboards[i];
        if (k->used && k->slot_id==slot && k->endpoint_id==ep) return k;
    }
    return 0;
}

static uint8_t g_raw_dump;          /* toggled with F12 */

static void print_byte(uint8_t v)
{
    static const char hex[]="0123456789ABCDEF";
    char t[4]={' ',hex[v>>4],hex[v&15u],0};
    print(t);
}

static void dump_report(const volatile uint8_t *data,uint32_t len,uint32_t source)
{
    print("[KB "); print_int(source); print("] len "); print_int(len); print(":");
    for (uint32_t i=0;i<len&&i<20u;++i) print_byte(data[i]);
    print("\n");
}

static void dump_keyboards(void)
{
    xhci_state_t *saved=g_cur;
    for (uint32_t c=0;c<g_controller_count;++c) {
        g_cur=&g_controllers[c];
        for (uint32_t i=0;i<g_xhci.keyboard_count;++i) {
            const xhci_keyboard_t *k=&g_xhci.keyboards[i];
            if (!k->used||k->is_mouse) continue;
            print("[KB "); print_int(keyboard_source(k));
            print("] PCI "); print_int(g_xhci.pci_bus); print(":"); print_int(g_xhci.pci_slot);
            print("."); print_int(g_xhci.pci_func);
            print(" port "); print_int(k->root_port); print(" iface "); print_int(k->iface);
            print(k->use_layout?" report id ":" BOOT ");
            print_int(k->use_layout?k->layout.report_id:0);
            print(" maxp "); print_int(k->packet_size);
            print("\n  desc "); print_int(k->desc_len); print(":");
            for (uint32_t j=0;j<k->desc_len;++j) print_byte(k->desc[j]);
            print("\n");
        }
    }
    g_cur=saved;
}

static void keyboard_emit(const xhci_keyboard_t *k,const uint8_t report[8])
{
    static uint8_t f12_was;
    uint8_t f12=0;
    for (int i=2;i<8;++i) f12|=(uint8_t)(report[i]==0x45u);
    if (f12&&!f12_was) {
        g_raw_dump=(uint8_t)!g_raw_dump;
        print(g_raw_dump?"\n[KB] raw dump ON (F12 to stop)\n":"\n[KB] raw dump OFF\n");
        if (g_raw_dump) dump_keyboards();
    }
    f12_was=f12;
    keyboard_usb_hid_submit_report_from(keyboard_source(k),report);
}

static void keyboard_handle_event(const xhci_trb_t *ev)
{
    xhci_keyboard_t *k;
    uint8_t slot,ep,cc;
    uint32_t residual;
    if (trb_type(ev->d[3])!=XHCI_EVENT_TRANSFER) return;
    slot=(uint8_t)(ev->d[3]>>24);
    ep=(uint8_t)((ev->d[3]>>16)&0x1Fu);
    cc=(uint8_t)(ev->d[2]>>24);
    residual=ev->d[2]&0x00FFFFFFu;
    k=keyboard_find(slot,ep);
    if (!k) {
        ++g_xhci.dbg_unmatched;
        g_xhci.last_unm_slot=slot; g_xhci.last_unm_ep=ep; g_xhci.last_unm_cc=cc;
        return;
    }
    ++k->events;
    ++g_xhci.dbg_xfer_events;
    g_xhci.last_xfer_cc=cc;
    if (!k->pending) return;
    if (cc==XHCI_CC_SUCCESS||cc==XHCI_CC_SHORT_PACKET) {
        uint32_t received=(residual<=k->queue_len)?
            (uint32_t)k->queue_len-residual:0u;
        uint8_t report[8];
        volatile uint8_t *src=(volatile uint8_t *)k->report_buffer;
        k->errors=0;
        __asm__ volatile("mfence" ::: "memory");
        if (g_raw_dump&&!k->is_mouse) dump_report(src,received,keyboard_source(k));
        if (k->is_mouse) {
            static uint8_t mraw[1024];
            int dx,dy,buttons;
            if (received>sizeof(mraw)) received=sizeof(mraw);
            for (uint32_t i=0;i<received;++i) mraw[i]=src[i];
            if (hid_decode_mouse(&k->mouse,mraw,received,&dx,&dy,&buttons)) {
                ++g_xhci.dbg_reports;
                mouse_usb_report(dx,dy,buttons);
            }
        } else if (k->use_layout) {
            static uint8_t raw[1024];
            if (received>sizeof(raw)) received=sizeof(raw);
            for (uint32_t i=0;i<received;++i) raw[i]=src[i];
            if (hid_layout_to_boot(&k->layout,raw,received,report)||
                hid_layout_to_boot(&k->layout2,raw,received,report)) {
                ++g_xhci.dbg_reports;
                keyboard_emit(k,report);
            }
        } else if (received>=8u) {
            for (unsigned int i=0;i<8u;++i) report[i]=src[i];
            ++g_xhci.dbg_reports;
            keyboard_emit(k,report);
        }
    } else {
        ++k->errors;
        k->fail_cc=cc;
        ++g_xhci.dbg_xfer_errors;
        k->need_recover=1;
    }
    k->pending=0;
}

static void keyboard_fallback_poll(xhci_keyboard_t *k)
{
    uint64_t now;
    uint32_t len;
    uint8_t report[8];
    int ok;
    xhci_trb_t *s_ring;
    uint64_t s_phys;
    uint16_t s_index;
    uint8_t s_cycle,s_slot;

    if (!k->fallback) return;
    if (k->events) { k->fallback=0; return; }
    now=timer_us();
    if (now-k->fb_last_us<10000ull) return;                     /* 10 ms */
    k->fb_last_us=now;
    ++k->fb_polls;

    len=k->use_layout?k->layout.report_bytes:8u;
    if (len<8u) len=8u;
    if (len>64u) len=64u;

    s_ring=g_xhci.ep0_ring; s_phys=g_xhci.ep0_ring_phys;
    s_index=g_xhci.ep0_index; s_cycle=g_xhci.ep0_cycle; s_slot=g_xhci.slot_id;
    g_xhci.ep0_ring=k->ep0_ring; g_xhci.ep0_ring_phys=k->ep0_ring_phys;
    g_xhci.ep0_index=k->ep0_index; g_xhci.ep0_cycle=k->ep0_cycle;
    g_xhci.slot_id=k->slot_id;
    zero_bytes(k->ctl_buf,len);
    g_xfer_timeout_us=XHCI_POLL_XFER_TIMEOUT_US;
    ok=control_transfer(0xA1u,0x01u,
        (uint16_t)(0x0100u|((k->use_layout&&k->layout.has_id)?k->layout.report_id:0u)),
        k->iface,k->ctl_buf,(uint16_t)len);
    g_xfer_timeout_us=XHCI_XFER_TIMEOUT_US;
    k->ep0_index=g_xhci.ep0_index; k->ep0_cycle=g_xhci.ep0_cycle;
    g_xhci.ep0_ring=s_ring; g_xhci.ep0_ring_phys=s_phys;
    g_xhci.ep0_index=s_index; g_xhci.ep0_cycle=s_cycle; g_xhci.slot_id=s_slot;

    if (!ok) {
        if (++k->fb_fail>8u) k->fallback=0;
        return;
    }
    k->fb_fail=0;
    if (k->use_layout) {
        if (!hid_layout_to_boot(&k->layout,k->ctl_buf,len,report)) return;
    } else {
        for (unsigned int i=0;i<8u;++i) report[i]=k->ctl_buf[i];
        if (report[1]) return;              /* reserved byte: not a boot report */
    }
    for (unsigned int i=0;i<8u;++i) {
        if (report[i]!=k->fb_last[i]) {
            for (unsigned int j=0;j<8u;++j) k->fb_last[j]=report[j];
            ++k->fb_reports;
            ++g_xhci.dbg_reports;
            if (g_raw_dump) {
                print("(GET_REPORT) ");
                dump_report(k->ctl_buf,len,keyboard_source(k));
            }
            keyboard_emit(k,report);
            break;
        }
    }
}

static void controller_poll(void)
{
    if (g_xhci.dbg_polls!=0xFFFFFFFFu) ++g_xhci.dbg_polls;
    for (;;) {
        xhci_trb_t ev;
        if (!event_pop(&ev)) break;
        keyboard_handle_event(&ev);
    }
    for (uint32_t i=0;i<g_xhci.keyboard_count;++i) {
        xhci_keyboard_t *k=&g_xhci.keyboards[i];
        if (!k->used) continue;
        if (k->need_recover) {
            k->need_recover=0;
            if (k->errors>8u) {
                uint8_t port=k->root_port;
                keyboard_drop(k);
                port_release(port);
                g_xhci.port_done[port]=0;
                ++g_xhci.port_tries[port];
                g_xhci.port_retry_us[port]=timer_us()+XHCI_PORT_RETRY_US;
                continue;
            }
            keyboard_endpoint_recover(k);
        }
        if (!k->pending) {
            (void)ring_push(k->ring,k->ring_phys,&k->index,&k->cycle,
                (uint32_t)k->report_phys,(uint32_t)(k->report_phys>>32),k->queue_len,
                XHCI_TRB_IOC|XHCI_TRB_ISP|(XHCI_TRB_NORMAL<<XHCI_TRB_TYPE_SHIFT));
            __asm__ volatile("sfence" ::: "memory");
            mmio_write32(g_xhci.doorbells,(uint32_t)k->slot_id*4u,k->endpoint_id);
            k->pending=1;
        } else if ((g_xhci.dbg_polls&0xFFFFFu)==0u) {
            mmio_write32(g_xhci.doorbells,(uint32_t)k->slot_id*4u,k->endpoint_id);
        }
        keyboard_fallback_poll(k);
    }
    if (timer_us()>=g_xhci.next_port_scan_us) {
        xhci_scan_root_ports();
        controller_update_status();
        g_xhci.next_port_scan_us=timer_us()+XHCI_PORT_SCAN_US;
    }
}

void xhci_poll(void)
{
    static uint8_t busy;            /* enumeration prints, never re-enter */
    xhci_state_t *saved=g_cur;
    if (busy) return;
    busy=1;
    for (uint32_t c=0;c<g_controller_count;++c) {
        g_cur=&g_controllers[c];
        if (g_xhci.controller_running) controller_poll();
    }
    g_cur=saved;
    busy=0;
}

int xhci_keyboard_ready(void)
{
    for (uint32_t c=0;c<g_controller_count;++c)
        for (uint32_t i=0;i<g_controllers[c].keyboard_count;++i)
            if (g_controllers[c].keyboards[i].used&&!g_controllers[c].keyboards[i].is_mouse) return 1;
    return 0;
}
static char g_status_buf[1024];
static void sb_text(size_t *pos,const char *s)
{
    while (*s && *pos+1u<sizeof(g_status_buf)) g_status_buf[(*pos)++]=*s++;
    g_status_buf[*pos]=0;
}
static void sb_uint(size_t *pos,uint32_t v)
{
    char tmp[11];
    unsigned int n=0;
    if (!v) tmp[n++]='0';
    while (v&&n<sizeof(tmp)) { tmp[n++]=(char)('0'+(v%10u)); v/=10u; }
    while (n&&*pos+1u<sizeof(g_status_buf)) g_status_buf[(*pos)++]=tmp[--n];
    g_status_buf[*pos]=0;
}
static void sb_hex(size_t *pos,uint32_t v)
{
    static const char digits[]="0123456789ABCDEF";
    sb_text(pos,"0x");
    for (int s=28;s>=0;s-=4) {
        char c[2];
        c[0]=digits[(v>>s)&0xFu]; c[1]=0;
        sb_text(pos,c);
    }
}
const char *xhci_status_string(void)
{
    size_t pos=0;
    if (!g_controller_count)
        return g_controllers[0].status?g_controllers[0].status:"xHCI not initialized";
    g_status_buf[0]=0;
    for (uint32_t c=0;c<g_controller_count;++c) {
        const xhci_state_t *x=&g_controllers[c];
        uint32_t kbds=0,mice=0;
        for (uint32_t i=0;i<x->keyboard_count;++i) {
            if (!x->keyboards[i].used) continue;
            if (x->keyboards[i].is_mouse) ++mice; else ++kbds;
        }
        if (c) sb_text(&pos,"\n       ");
        sb_uint(&pos,x->pci_bus); sb_text(&pos,":");
        sb_uint(&pos,x->pci_slot); sb_text(&pos,".");
        sb_uint(&pos,x->pci_func); sb_text(&pos," ");
        sb_text(&pos,x->status?x->status:"?");
        sb_text(&pos," {ports="); sb_uint(&pos,x->root_connected_ports);
        sb_text(&pos," kbd=");    sb_uint(&pos,kbds);
        sb_text(&pos," mouse=");  sb_uint(&pos,mice);
        sb_text(&pos," cmdcc=");  sb_uint(&pos,x->last_cmd_cc);
        sb_text(&pos," err=");    sb_uint(&pos,x->dbg_xfer_errors);
        sb_text(&pos,"}");
    }
    return g_status_buf;
}
int xhci_bios_released(void)
{
    for (uint32_t c=0;c<g_controller_count;++c)
        if (g_controllers[c].bios_released) return 1;
    return 0;
}
