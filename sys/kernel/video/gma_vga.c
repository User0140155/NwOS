#include "nwos_internal.h"
#include "../fb.h"
#include "../memory/mmu.h"
#include "../network/pci.h"
#include "gma_vga.h"

#define DPLL_A        0x06014
#define DPLL_A_MD     0x0601C
#define FPA0          0x06040
#define FPA1          0x06044
#define PALETTE_A     0x0A000
#define FW_BLC_SELF   0x020E0
#define GMBUS0        0x05100
#define GMBUS1        0x05104
#define GMBUS2        0x05108
#define GMBUS3        0x0510C
#define HTOTAL_A      0x60000
#define HBLANK_A      0x60004
#define HSYNC_A       0x60008
#define VTOTAL_A      0x6000C
#define VBLANK_A      0x60010
#define VSYNC_A       0x60014
#define PIPEASRC      0x6001C
#define ADPA          0x61100
#define PIPEACONF     0x70008
#define DSPCNTR       0x70180
#define DSPLINOFF     0x70184
#define DSPSTRIDE     0x70188
#define DSPSURF       0x7019C
#define DSPTILEOFF    0x701A4

#define ENABLE        0x80000000u
#define PIPE_STATE    0x40000000u
#define PLANE_PIPE_B  (1u << 24)

typedef struct {
    uint16_t w, hss, hse, ht;
    uint16_t h, vss, vse, vt;
    uint32_t khz;
    uint8_t hpos, vpos;
} vga_mode_t;

static const vga_mode_t modes[] = {
    {  640,  656,  752,  800,  480,  490,  492,  525,  25175, 0, 0 },
    {  800,  840,  968, 1056,  600,  601,  605,  628,  40000, 1, 1 },
    { 1024, 1048, 1184, 1344,  768,  771,  777,  806,  65000, 0, 0 },
    { 1280, 1390, 1430, 1650,  720,  725,  730,  750,  74250, 1, 1 },
    { 1280, 1352, 1480, 1680,  800,  803,  809,  831,  83500, 0, 1 },
    { 1280, 1328, 1440, 1688, 1024, 1025, 1028, 1066, 108000, 1, 1 },
};

static volatile uint8_t* mmio;
static display_mode_t current = DISPLAY_LAPTOP;
static int src_plane = -1;
static uint32_t src_cntr;

static uint32_t rd(uint32_t reg) { return *(volatile uint32_t*)(mmio + reg); }
static void wr(uint32_t reg, uint32_t v)
{
    *(volatile uint32_t*)(mmio + reg) = v;
    (void)rd(reg);
}

static void udelay(uint32_t us)
{
    while (us--)
        __asm__ volatile ("outb %%al, $0x80" : : "a"(0));
}

static int gm45_init(void)
{
    pci_dev_t dev;
    uint64_t bar = 0;
    int is64 = 0;

    if (mmio) return 1;
    if (!pci_find(0x8086, 0x2A42, &dev)) return 0;
    pci_enable_mem_busmaster(&dev);
    pci_get_mmio_bar(&dev, 0, &bar, &is64);
    if (!bar || bar >= MMU_IDENTITY_MAP_LIMIT - 0x100000ull) return 0;
    mmu_mark_mmio_uncached(bar, 0x100000);
    mmio = (volatile uint8_t*)(uintptr_t)bar;
    return 1;
}

static int monitor_present(void)
{
    uint32_t data[2] = { 0, 0 };
    int got = 0;

    wr(GMBUS0, 2);
    wr(GMBUS1, (1u << 30) | (3u << 25) | (8u << 16) | (0x50u << 1) | 1u);
    for (int i = 0; i < 2; i++) {
        uint32_t status = 0;
        for (int t = 0; t < 5000; t++) {
            status = rd(GMBUS2);
            if (status & ((1u << 11) | (1u << 10))) break;
            udelay(10);
        }
        if (!(status & (1u << 11)) || (status & (1u << 10))) break;
        data[i] = rd(GMBUS3);
        got++;
    }
    wr(GMBUS1, (1u << 30) | (4u << 25));
    udelay(100);
    wr(GMBUS1, 1u << 31);
    wr(GMBUS1, 0);
    wr(GMBUS0, 0);
    return got == 2 && data[0] == 0xFFFFFF00u && data[1] == 0x00FFFFFFu;
}

static int find_pll(uint32_t khz, uint32_t* fp, uint32_t* dpll)
{
    uint32_t p2 = khz < 165000 ? 10 : 5;
    uint32_t best = 0xFFFFFFFFu;

    for (uint32_t n = 1; n <= 4; n++)
    for (uint32_t m1 = 16; m1 <= 23; m1++)
    for (uint32_t m2 = 5; m2 <= 11; m2++)
    for (uint32_t p1 = 1; p1 <= 8; p1++) {
        uint32_t m = 5 * (m1 + 2) + (m2 + 2);
        uint32_t vco = 96000u * m / (n + 2);
        uint32_t dot = vco / (p1 * p2);
        uint32_t err = dot > khz ? dot - khz : khz - dot;

        if (m < 104 || m > 138 || vco < 1750000 || vco > 3500000 || err >= best)
            continue;
        best = err;
        *fp = (n << 16) | (m1 << 8) | m2;
        *dpll = ENABLE | (1u << 28) /* no legacy VGA */ | (1u << 26) /* DAC */ |
                (p2 == 5 ? 1u << 24 : 0) | ((1u << (p1 - 1)) << 16) |
                (6u << 9) | (1u << (p1 - 1));
    }
    return best != 0xFFFFFFFFu && best <= khz / 200;
}

static const vga_mode_t* pick_mode(uint32_t w, uint32_t h)
{
    const vga_mode_t* fit = 0;

    for (unsigned i = 0; i < sizeof(modes) / sizeof(modes[0]); i++)
        if (modes[i].w <= w && modes[i].h <= h)
            fit = &modes[i];
    return fit;
}

static int find_source_plane(void)
{
    if (src_plane >= 0) return 1;
    for (int p = 1; p >= 0; p--) {
        uint32_t c = rd(DSPCNTR + p * 0x1000);
        if ((c & ENABLE) && (c & PLANE_PIPE_B)) {
            src_plane = p;
            src_cntr = c;
            return 1;
        }
    }
    return 0;
}

static void panel_plane(int on)
{
    uint32_t off = src_plane * 0x1000;

    wr(DSPCNTR + off, on ? src_cntr : src_cntr & ~ENABLE);
    wr(DSPSURF + off, rd(DSPSURF + off));
}

static void vga_off(void)
{
    uint32_t off = (src_plane ^ 1) * 0x1000;

    wr(ADPA, (rd(ADPA) & ~ENABLE) | (3u << 10));
    wr(DSPCNTR + off, rd(DSPCNTR + off) & ~ENABLE);
    wr(DSPSURF + off, rd(DSPSURF + off));
    udelay(20000);
    wr(PIPEACONF, rd(PIPEACONF) & ~ENABLE);
    for (int t = 0; t < 1000 && (rd(PIPEACONF) & PIPE_STATE); t++) udelay(100);
    wr(DPLL_A, rd(DPLL_A) & ~ENABLE);
}

static int vga_on(void)
{
    uint32_t from = src_plane * 0x1000, to = (src_plane ^ 1) * 0x1000;
    const vga_mode_t* m = pick_mode(fb_get_width(), fb_get_height());
    uint32_t fp = 0, dpll = 0;

    if (!m || !find_pll(m->khz, &fp, &dpll)) return 0;

    wr(FPA0, fp);
    wr(FPA1, fp);
    wr(DPLL_A, dpll & ~ENABLE);
    wr(DPLL_A, dpll);
    udelay(150);
    wr(DPLL_A_MD, 0);
    for (int i = 0; i < 3; i++) { wr(DPLL_A, dpll); udelay(150); }

    wr(HTOTAL_A, ((uint32_t)(m->ht - 1) << 16) | (m->w - 1));
    wr(HBLANK_A, ((uint32_t)(m->ht - 1) << 16) | (m->w - 1));
    wr(HSYNC_A,  ((uint32_t)(m->hse - 1) << 16) | (m->hss - 1));
    wr(VTOTAL_A, ((uint32_t)(m->vt - 1) << 16) | (m->h - 1));
    wr(VBLANK_A, ((uint32_t)(m->vt - 1) << 16) | (m->h - 1));
    wr(VSYNC_A,  ((uint32_t)(m->vse - 1) << 16) | (m->vss - 1));
    wr(PIPEASRC, ((uint32_t)(m->w - 1) << 16) | (m->h - 1));

    for (uint32_t i = 0; i < 256; i++)
        wr(PALETTE_A + i * 4, i * 0x010101u);

    wr(FW_BLC_SELF, rd(FW_BLC_SELF) & ~(1u << 15));
    wr(PIPEACONF, ENABLE);
    udelay(20000);

    wr(DSPSTRIDE + to, rd(DSPSTRIDE + from));
    wr(DSPLINOFF + to, rd(DSPLINOFF + from));
    wr(DSPTILEOFF + to, rd(DSPTILEOFF + from));
    wr(DSPCNTR + to, src_cntr & ~PLANE_PIPE_B);
    wr(DSPSURF + to, rd(DSPSURF + from));

    wr(ADPA, ENABLE | (m->vpos ? 1u << 4 : 0) | (m->hpos ? 1u << 3 : 0));
    return 1;
}

int display_set(display_mode_t mode)
{
    if (!fb_is_available() || !gm45_init()) return 0;

    if (current == DISPLAY_LAPTOP) {
        if ((rd(ADPA) & ENABLE) || (rd(PIPEACONF) & ENABLE) || !find_source_plane())
            return mode == DISPLAY_LAPTOP;
        if (mode == DISPLAY_LAPTOP) return 1;
        if (!vga_on()) return 0;
    }

    if (mode == DISPLAY_LAPTOP) {
        panel_plane(1);
        vga_off();
    } else {
        panel_plane(mode == DISPLAY_BOTH);
    }
    current = mode;
    return 1;
}

void display_autodetect(void)
{
    if (gm45_init() && monitor_present())
        (void)display_set(DISPLAY_BOTH);
}

void display_cycle(void)
{
    (void)display_set((display_mode_t)((current + 1) % 3));
}

void display_command(const char* args)
{
    static const char* const names[] = { "laptop", "both", "vga" };

    while (args && *args == ' ') args++;
    if (args && *args) {
        for (int i = 0; i < 3; i++)
            if (strcmp(args, names[i]) == 0) {
                if (!display_set((display_mode_t)i))
                    print("display: cannot switch (GMA 4500MHD only, or the BIOS already drives VGA)\n");
                return;
            }
        print("Usage: display [laptop|both|vga]   (Ctrl+Alt+M cycles)\n");
        return;
    }
    if (!gm45_init()) {
        print("display: no Intel GMA 4500MHD, switching is not supported\n");
        return;
    }
    print("display: ");
    print(names[current]);
    print(monitor_present() ? ", VGA monitor detected\n" : ", no VGA monitor answered\n");
}
