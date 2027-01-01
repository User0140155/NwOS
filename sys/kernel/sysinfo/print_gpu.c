#include "nwos_internal.h"
#include <stddef.h>
#include <stdint.h>

static void nwf_outl(unsigned short port, unsigned int v);
static unsigned int nwf_inl(unsigned short port);
static unsigned int nwf_pci_read(int bus, int slot, int func, int off);
static int nwf_find_gpu(unsigned short* ven, unsigned short* dev);
static void nwf_print_hex16(unsigned short v);

unsigned int nwf_ram_mb(void)
{
    if (pmm_is_ready()) {
        uint64_t bytes = pmm_total_bytes();
        if (bytes >= 1024ULL * 1024ULL) return (unsigned int)(bytes / (1024ULL * 1024ULL));
    }
    unsigned int above16 = (unsigned int)rtc_read(0x34) | ((unsigned int)rtc_read(0x35) << 8);
    if (above16) return 16 + above16 / 16;
    unsigned int ext = (unsigned int)rtc_read(0x30) | ((unsigned int)rtc_read(0x31) << 8);
    return ext / 1024 + 1;
}
static void nwf_outl(unsigned short port, unsigned int v)
{ __asm__ volatile ("outl %0, %1" : : "a"(v), "Nd"(port)); }
static unsigned int nwf_inl(unsigned short port)
{ unsigned int r; __asm__ volatile ("inl %1, %0" : "=a"(r) : "Nd"(port)); return r; }
static unsigned int nwf_pci_read(int bus, int slot, int func, int off)
{
    nwf_outl(0xCF8, 0x80000000u | ((unsigned int)bus << 16) |
        ((unsigned int)slot << 11) | ((unsigned int)func << 8) | (unsigned int)(off & 0xFC));
    return nwf_inl(0xCFC);
}
static int nwf_find_gpu(unsigned short* ven, unsigned short* dev)
{
    for (int bus = 0; bus < 256; bus++) for (int slot = 0; slot < 32; slot++) {
        unsigned int id = nwf_pci_read(bus, slot, 0, 0x00);
        if ((id & 0xFFFF) == 0xFFFF) continue;
        unsigned int hdr = (nwf_pci_read(bus, slot, 0, 0x0C) >> 16) & 0xFF;
        int funcs = (hdr & 0x80) ? 8 : 1;
        for (int func = 0; func < funcs; func++) {
            id = nwf_pci_read(bus, slot, func, 0x00);
            if ((id & 0xFFFF) == 0xFFFF) continue;
            unsigned int cls = nwf_pci_read(bus, slot, func, 0x08) >> 24;
            if (cls == 0x03) { *ven = (unsigned short)(id & 0xFFFF); *dev = (unsigned short)(id >> 16); return 1; }
        }
    }
    return 0;
}
static void nwf_print_hex16(unsigned short v)
{ print_hex_byte((unsigned char)(v >> 8)); print_hex_byte((unsigned char)(v & 0xFF)); }
static void out_copy(char* out, unsigned int cap, const char* src)
{ unsigned int i = 0; if (!cap) return; while (src[i] && i + 1 < cap) { out[i] = src[i]; i++; } out[i] = 0; }
static void out_hex16(char* out, unsigned int cap, unsigned short v)
{
    static const char h[] = "0123456789ABCDEF";
    unsigned int n = 0; while (out[n] && n + 1 < cap) n++;
    if (n + 4 >= cap) return;
    out[n++] = h[(v >> 12) & 15]; out[n++] = h[(v >> 8) & 15];
    out[n++] = h[(v >> 4) & 15]; out[n++] = h[v & 15]; out[n] = 0;
}
static void nwf_build_gpu_name(char* out, unsigned int cap)
{
    unsigned short ven, dev;
    const char* vendor = "Unknown";
    if (!out || !cap) return;
    if (!nwf_find_gpu(&ven, &dev)) { out_copy(out, cap, "Not detected"); return; }
    if (ven == 0x1234 && dev == 0x1111) { out_copy(out, cap, "QEMU Standard VGA"); return; }
    if (ven == 0x1B36 && dev == 0x0100) { out_copy(out, cap, "QEMU QXL"); return; }
    if (ven == 0x1AF4 && dev == 0x1050) { out_copy(out, cap, "Virtio GPU"); return; }
    if (ven == 0x15AD && dev == 0x0405) { out_copy(out, cap, "VMware SVGA II"); return; }
    if (ven == 0x80EE && dev == 0xBEEF) { out_copy(out, cap, "VirtualBox Graphics"); return; }
    if (ven == 0x8086) vendor = "Intel";
    else if (ven == 0x10DE) vendor = "NVIDIA";
    else if (ven == 0x1002) vendor = "AMD";
    out_copy(out, cap, vendor);
    unsigned int n = 0; while (out[n] && n + 1 < cap) n++;
    const char* suffix = " GPU [";
    for (unsigned int i = 0; suffix[i] && n + 1 < cap; i++) out[n++] = suffix[i]; out[n] = 0;
    out_hex16(out, cap, ven);
    n = 0; while (out[n] && n + 1 < cap) n++;
    if (n + 1 < cap) { out[n++] = ':'; out[n] = 0; }
    out_hex16(out, cap, dev);
    n = 0; while (out[n] && n + 1 < cap) n++;
    if (n + 1 < cap) { out[n++] = ']'; out[n] = 0; }
}

void nwf_gpu_name(char* out, unsigned int cap)
{
    static int cached;
    static char cache[96];
    if (!cached) { nwf_build_gpu_name(cache, sizeof(cache)); cached = 1; }
    out_copy(out, cap, cache);
}

static int sum_zero(const unsigned char* p, unsigned int n)
{ unsigned int s = 0; for (unsigned int i = 0; i < n; i++) s += p[i]; return (s & 255u) == 0; }
static const char* ddr_name(unsigned char type)
{
    switch (type) {
        case 0x0F: return "SDRAM";
        case 0x12: return "DDR";
        case 0x13: return "DDR2";
        case 0x18: return "DDR3";
        case 0x1A: return "DDR4";
        case 0x1B: return "LPDDR";
        case 0x1C: return "LPDDR2";
        case 0x1D: return "LPDDR3";
        case 0x1E: return "LPDDR4";
        case 0x22: return "DDR5";
        case 0x23: return "LPDDR5";
        case 0x24: return "LPDDR5X";
        default: return 0;
    }
}
static const char* scan_smbios_table(uintptr_t base, unsigned int limit)
{
    unsigned int at = 0;
    if (!base || base > 0xFFFFFFFFull || limit > 1024u * 1024u) return 0;
    while (at + 4 < limit) {
        const unsigned char* p = (const unsigned char*)(base + at);
        unsigned int len = p[1];
        if (len < 4 || at + len > limit) break;
        if (p[0] == 17 && len >= 0x13) {
            const char* name = ddr_name(p[0x12]);
            if (name) return name;
        }
        if (p[0] == 127) break;
        at += len;
        /* skip the double-NUL terminated string set */
        while (at + 1 < limit) {
            const unsigned char* q = (const unsigned char*)(base + at);
            if (q[0] == 0 && q[1] == 0) { at += 2; break; }
            at++;
        }
    }
    return 0;
}
static void nwf_build_ddr_name(char* out, unsigned int cap)
{
    if (!out || !cap) return;
    out_copy(out, cap, "Not reported by firmware");
    /* SMBIOS 2.x entry point, located on a 16-byte boundary in 0xF0000-0xFFFFF. */
    for (uintptr_t a = 0xF0000; a < 0x100000; a += 16) {
        const unsigned char* p = (const unsigned char*)a;
        if (p[0] == '_' && p[1] == 'S' && p[2] == 'M' && p[3] == '_') {
            unsigned int len = p[5];
            if (len >= 0x1F && len <= 0x40 && sum_zero(p, len) &&
                p[0x10] == '_' && p[0x11] == 'D' && p[0x12] == 'M' && p[0x13] == 'I' && p[0x14] == '_' &&
                sum_zero(p + 0x10, 0x0F)) {
                unsigned int table_len = p[0x16] | ((unsigned int)p[0x17] << 8);
                uintptr_t table = (uintptr_t)p[0x18] | ((uintptr_t)p[0x19] << 8) |
                    ((uintptr_t)p[0x1A] << 16) | ((uintptr_t)p[0x1B] << 24);
                const char* name = scan_smbios_table(table, table_len);
                if (name) { out_copy(out, cap, name); return; }
            }
        }
    }
    /* SMBIOS 3.x may provide a 64-bit table address. */
    for (uintptr_t a = 0xF0000; a < 0x100000; a += 16) {
        const unsigned char* p = (const unsigned char*)a;
        if (p[0] == '_' && p[1] == 'S' && p[2] == 'M' && p[3] == '3' && p[4] == '_') {
            unsigned int len = p[6];
            if (len >= 0x18 && len <= 0x40 && sum_zero(p, len)) {
                unsigned int max_len = *(const unsigned int*)(p + 0x0C);
                uintptr_t table = (uintptr_t)(*(const uint64_t*)(p + 0x10));
                if (max_len > 1024u * 1024u) max_len = 1024u * 1024u;
                const char* name = scan_smbios_table(table, max_len);
                if (name) { out_copy(out, cap, name); return; }
            }
        }
    }
}
void nwf_ddr_name(char* out, unsigned int cap)
{
    static int cached;
    static char cache[40];
    if (!cached) { nwf_build_ddr_name(cache, sizeof(cache)); cached = 1; }
    out_copy(out, cap, cache);
}
void nwf_print_gpu(void)
{
    char name[96]; nwf_gpu_name(name, sizeof(name)); print(name);
}
