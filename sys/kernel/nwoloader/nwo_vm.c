#include "../audio/audio.h"
#include "../../../drivers/mouse.h"
#include "../desk/desk.h"
#include "../desk/desk.h"
#include "../engine/nw3d.h"
#include "nwo_vm.h"
#include "fb.h"
#include "image/img_decoder.h"
#include "image/img_encoder.h"

void print(const char* text);
void print_int(int number);
void putchar_os(uint32_t c);
int strcmp(const char* a, const char* b);
unsigned int strlen(const char* s);
void* memcpy(void* dst, const void* src, unsigned int n);

void read_line(char* buffer, int max);

void clear(void);
void set_color(unsigned char color);

int keyboard_getkey(void);
int keyboard_pollkey(void);
void keyboard_poll_hw(void);
unsigned char keyboard_get_modifiers(void);
#define KEY_MOD_LALT (1u<<2)
#define KEY_MOD_RALT (1u<<6)
#define KEY_F4 271
int mouse_x(void);
int mouse_y(void);
int mouse_buttons(void);
void poweroff(void);
void reboot(void);
void get_time(int* hour, int* minute, int* second);
int nwf_tz_get(void);
void nwf_tz_set(int hours);
int nwf_cpu_load(void);
int nwf_gpu_load(void);
void nwf_cpu_name(char* out);
void nwf_gpu_name(char* out, unsigned int cap);
void nwf_ddr_name(char* out, unsigned int cap);
int nwf_fs_create(const char* name);
int nwf_fs_mkdir(const char* name);
int nwf_fs_delete(const char* name);
int nwf_fs_rename(const char* old_name, const char* new_name);
void nwf_fs_props(int index);
int nwf_fs_write(const char* name, const char* text);
int nwf_fs_read(const char* name, char* buffer, unsigned int max_size);
int fs_read_binary_path(const char* path, unsigned char* buffer,
                        unsigned int max_size, unsigned int* out_size);
int fs_write_binary_path(const char* path, const unsigned char* data,
                         unsigned int size);
const char* fs_current_path(void);
int nwf_disk_count(void);
int nwf_disk_letter(int idx);
unsigned int nwf_disk_total_mb(int idx);
int nwf_disk_used_percent(int idx);
int nwf_disk_free_mb(int idx);
int nwf_disk_has_fs(int idx);
int nwf_disk_change(int idx);
const char* nwf_disk_model(int idx);
void fb_draw_cursor(int x, int y);
void fb_clear(unsigned int color);
void fb_subsurface_present(void);
void fb_draw_rect(int x, int y, int w, int h, unsigned int color);
void fb_draw_image_transparent(int x, int y, const uint16_t* data, int width, int height);
int gui_term_shi(int op, int a);
void gui_term_set_view(int x, int y, int w, int h, int scroll);
void gui_term_pending_run(const char* filename);
const char* nwf_dialog_input(const char* prompt, const char* initial);
int nwf_dialog_confirm(const char* message);
int nwo_run_in_window(const char* filename, int x, int y, int w, int h);
int nwo_default_window(const char* filename, const char* title);
int nwo_program_is_gui(const char* filename);
int keyboard_take_ctrl_c(void);

/* A desktop taskkill request is task-local; merge it with the physical Ctrl+C queue. */
static int vm_take_ctrl_c(void)
{
    if (desk_in_task() && desk_task_ctrl_c()) return 1;
    return keyboard_take_ctrl_c();
}
const char* gui_term_shs(int op, int a);
void fb_draw_gradient(int x, int y, int w, int h, unsigned int top, unsigned int bottom);
void fb_draw_rgrad(int x, int y, int w, int h, int r, unsigned int top, unsigned int bottom);
void fb_draw_glass(int x, int y, int w, int h, int r, unsigned int color, int alpha);
void fb_draw_orb(int cx, int cy, int r, unsigned int color);
void fb_draw_ellipse(int x, int y, int w, int h, unsigned int c1, unsigned int c2, int alpha);
void fb_draw_bubble(int cx, int cy, int r, int alpha);
void fb_draw_frame(int x, int y, int w, int h, unsigned int color);
void fb_draw_cube_default(unsigned int color);
void fb_draw_line(int x0, int y0, int x1, int y1, unsigned int color);
void fb_draw_tri(int x0, int y0, int x1, int y1, int x2, int y2, unsigned int color);
void fb_draw_cube3d(int cx, int cy, int size, int rx, int ry, int depth, unsigned int color);
void fb_draw_line3d(int x0, int y0, int z0, int x1, int y1, int z1,
                    int cx, int cy, int scale, unsigned int color);
void fb_draw_pyramid3d(int cx, int cy, int size, int rx, int ry, int depth, unsigned int color);
int fb_sin_deg(int deg);
int fb_cos_deg(int deg);
void fb_draw_tex_rect(int x, int y, int w, int h,
                      const unsigned short* tex, int tw, int th);
void fb_draw_tex_column(int x, int y, int h,
                        const unsigned short* tex, int u, int shade);
void fb_draw_tex_column_w(int x, int y, int w, int h,
                          const unsigned short* tex, int u, int shade);
void fb_draw_window(int x, int y, int w, int h, unsigned int color, const char* title);
void fb_draw_text(int x, int y, const char* text, unsigned int color);
void fb_draw_int(int x, int y, int value, unsigned int color);
void fb_draw_wallpaper(void);
void fb_present(void);
void fb_set_backbuffer_enabled(int enabled);
void graphics_begin(void);
extern int fb_graphics_mode;
void sleep(unsigned int ms);
unsigned int nwf_ram_mb(void);
unsigned int nwf_disk_used_kb(void);
unsigned int nwf_disk_files(void);
unsigned long long timer_ms(void);

void port_outb(unsigned short port, unsigned char val);
void port_outw(unsigned short port, unsigned short val);
void port_outl(unsigned short port, unsigned int val);
unsigned char port_inb(unsigned short port);
unsigned short port_inw(unsigned short port);
unsigned int port_inl(unsigned short port);
int fs_write_binary_path(const char* path, const unsigned char* data,
                         unsigned int size);

/* Scratch buffers for GrSavePNG / GrSaveJPG (640x480 RGB + encoded output). */
#define VM_SAVE_W 640u
#define VM_SAVE_H 480u
static uint8_t vm_save_rgb[VM_SAVE_W * VM_SAVE_H * 3u];
static uint8_t vm_save_out[VM_SAVE_W * VM_SAVE_H * 3u + 65536u];


#define OP_LOAD_ARR    0x24
#define OP_STORE_ARR   0x25

#define OP_ABS          0x01
#define OP_SQRT         0x02
#define OP_POW          0x03
#define OP_TO_INT       0x04
#define OP_TO_FLOAT     0x05
#define OP_TO_BOOL      0x06
#define OP_STRLEN       0x07
#define OP_STRCOPY      0x08
#define OP_STRCAT       0x09
#define OP_STRFIND      0x0A
#define OP_STRPRINT     0x0B
#define OP_MALLOC       0x0C
#define OP_FREE         0x0D
#define OP_MSIZE        0x0E
#define OP_MEMSET       0x0F
#define OP_MEMCPY       0x16
#define OP_MIN          0x1A
#define OP_MAX          0x1B
#define OP_CLAMP        0x1C
#define OP_RAND         0x1D
#define OP_STREQ        0x1E
#define OP_SGN          0x1F
#define OP_WINDOW_LOOP  0x26
#define OP_CIRCLE       0x27

#define OP_FS_COUNT    0xA0
#define OP_FS_NAME     0xA1
#define OP_FS_TYPE     0xA2
#define OP_FS_SIZE     0xA3
#define OP_FS_ENTER    0xA4
#define OP_FS_UP       0xA5
#define OP_FS_PATH     0xA6
#define OP_RAM_MB      0xA7
#define OP_UPTIME_SEC  0xA8
#define OP_DISK_KB     0xA9
#define OP_DISK_FILES  0xAA
#define OP_TIME_HOUR   0xAB
#define OP_TIME_MINUTE 0xAC
#define OP_TIME_SECOND 0xAD
#define OP_TZ_GET      0xAE
#define OP_TZ_SET      0xAF
#define OP_CPU_LOAD    0xB0
#define OP_GPU_LOAD    0xB1
#define OP_CPU_NAME    0xBF
#define OP_GPU_NAME    0xEF
#define OP_DDR_TYPE    0xF1
#define OP_CURSOR      0xB2
#define OP_GRADIENT    0xC0
#define OP_RGRAD       0xC1
#define OP_GLASS       0xC2
#define OP_ORB         0xC3
#define OP_ELLIPSE     0xC4
#define OP_BUBBLE      0xC5
#define OP_SHI         0xC6
#define OP_SHS         0xC7
#define OP_FS_RENAME   0xC8
#define OP_FS_NWO_GUI  0xC9
#define OP_DIALOG_INPUT 0xCA
#define OP_DIALOG_CONFIRM 0xCB
#define OP_RUN_EMBEDDED 0xCC
#define OP_FS_READ_TEXT  0xF5
#define OP_ETC_PATH      0xF6
#define OP_ETC_FILE      0xF7
#define OP_MKDIR_P       0xF8
#define OP_TERM_RUN    0xCD
#define OP_TERM_VIEW   0xCE
#define OP_FS_PROPS    0xCF
#define OP_FS_CREATE   0xB3
#define OP_FS_DELETE   0xB4
#define OP_FS_WRITE    0xB5
#define OP_FS_MKDIR    0xB6
#define OP_BUF_CLEAR   0xB7
#define OP_BUF_LEN     0xB8
#define OP_BUF_PUT     0xB9
#define OP_BUF_BACK    0xBA
#define OP_BUF_TEXT    0xBB
#define OP_BUF_LOAD    0xBC
#define OP_BUF_SAVE    0xBD
#define OP_POLLKEY     0xBE

#define OP_GUI_SPAWN      0xD0
#define OP_GUI_GEOMETRY   0xD1
#define OP_GUI_BG         0xD2
#define OP_GUI_RESIZABLE  0xD3
#define OP_GUI_LABEL      0xD4
#define OP_GUI_BUTTON     0xD5
#define OP_GUI_ENTRY      0xD6
#define OP_GUI_DESTROY    0xD7
#define OP_GUI_ENTRY_GET  0xD8
#define OP_GUI_ENTRY_SCAN 0xD9
#define OP_GUI_ON_ENTER   0xDA

/* images and disk information (NwC 2A img / nw::image / nw::disk_*) */
#define OP_GUI_IMAGE      0xDB
#define OP_IMAGE_DRAW     0xE0
#define OP_DISK_COUNT     0xE1
#define OP_DISK_LETTER    0xE2
#define OP_DISK_TOTAL_MB  0xE3
#define OP_DISK_USED_PCT  0xE4
#define OP_DISK_FREE_MB   0xE5
#define OP_DISK_HAS_FS    0xE6
#define OP_DRIVE_ENTER    0xE7
#define OP_DISK_MODEL     0xE8
#define OP_GR_SAVE_PNG    0xF9
#define OP_GR_SAVE_JPG    0xFA
#define OP_GR_LOAD_IMAGE  0xFB
#define OP_GR_INPUT       0xFC
#define OP_GR_CURSOR      0xFD
#define OP_STR_ENDS       0xFE

#define VM_KEY_ESC        255
#define VM_KEY_ENTER      256
#define VM_KEY_BACKSPACE  257

#include "../../../compiler/HolyC/g3d_ops.h"
#include "../gfx3d.h"
#include "../audio/game_sfx.h"

/* command line arguments and byte-wise file reading for HolyC programs */
#define VM_ARGS 8
#define VM_ARG_LEN 256
static char vm_args[VM_ARGS][VM_ARG_LEN];
static int vm_argc = 0;
static int vm_file_index = -1;
static int vm_file_size = 0;
static int vm_cache_at = -1;
static unsigned char vm_cache[512];

int vm_hc_open(const char* path);
int vm_hc_read(int index, unsigned int offset, unsigned char* buf, unsigned int len);

void nwo_vm_set_args(int argc, const char* const* argv)
{
    int i, k;
    vm_argc = 0;
    vm_file_index = -1;
    vm_file_size = 0;
    vm_cache_at = -1;
    for (i = 0; argv && i < argc && i < VM_ARGS; i++)
    {
        for (k = 0; argv[i] && argv[i][k] && k < VM_ARG_LEN - 1; k++)
            vm_args[i][k] = argv[i][k];
        vm_args[i][k] = '\0';
        vm_argc++;
    }
}

#define OP_JUMP             0x80
#define OP_JUMP_FALSE       0x81
/* HolyC do/while emits 0x82 as "jump if not zero". NwC declares 0x82 as
 * OP_BREAK but never emits it, so the slot is free in the VM. */
#define OP_JUMP_NOT_ZERO    0x82

#define NWO_STACK_SIZE      128
#define NWO_VARIABLES       768
#define NWO_ARRAY_POOL_SIZE 4096
#define NWO_MAX_FUNCTIONS   128
#define NWO_SHADOW_POOL     2048

extern int  fs_dir_count(void);
extern int  fs_dir_entry(int, const char**, int*, unsigned int*);
extern const char* fs_current_path(void);
extern void fs_cd(const char* name);
int  fs_dir_count(void);
int  fs_dir_entry(int index, const char** name, int* type, unsigned int* size);
const char* fs_current_path(void);
void fs_cd(const char* name);
#define NWO_NAME_SIZE       32
#define NWO_INPUT_SIZE      256

#define NWO_MAX_CALL_DEPTH  16
#define NWO_MAX_PARAMS      16

static char vm_string_storage[NWO_VARIABLES][NWO_INPUT_SIZE];

#define VM_LITERAL_SLOTS 16
static char vm_literal_storage[VM_LITERAL_SLOTS][NWO_INPUT_SIZE];
static int  vm_literal_next = 0;

#define HC_HEAP_SIZE 65536
#define HC_HEAP_BLOCKS 256
static unsigned char hc_heap[HC_HEAP_SIZE];
static unsigned int hc_heap_off = 0;
typedef struct { unsigned int off; unsigned int size; int used; } HcBlock;
static HcBlock hc_blocks[HC_HEAP_BLOCKS];
static int hc_block_count = 0;
static char hc_strtmp[32][NWO_INPUT_SIZE];
static int hc_strtmp_next = 0;

static void hc_heap_reset(void){ hc_heap_off=0; hc_block_count=0; hc_strtmp_next=0; }
static int hc_alloc(int size){
    if(size<=0) size=1;
    unsigned int us=(unsigned int)size;
    for(int i=0;i<hc_block_count;i++){ if(!hc_blocks[i].used && hc_blocks[i].size>=us){ hc_blocks[i].used=1; return (int)hc_blocks[i].off+1; } }
    if(hc_heap_off+us > HC_HEAP_SIZE) return 0;
    if(hc_block_count>=HC_HEAP_BLOCKS) return 0;
    hc_blocks[hc_block_count].off=hc_heap_off;
    hc_blocks[hc_block_count].size=us;
    hc_blocks[hc_block_count].used=1;
    hc_block_count++;
    hc_heap_off += us;
    return (int)(hc_blocks[hc_block_count-1].off + 1);
}
static void hc_free_ptr(int ptr){
    if(ptr<=0) return;
    unsigned int off=(unsigned int)(ptr-1);
    for(int i=0;i<hc_block_count;i++){ if(hc_blocks[i].used && hc_blocks[i].off==off){ hc_blocks[i].used=0; return; } }
}
static int hc_msize(int ptr){
    if(ptr<=0) return 0;
    unsigned int off=(unsigned int)(ptr-1);
    for(int i=0;i<hc_block_count;i++){ if(hc_blocks[i].used && hc_blocks[i].off==off) return (int)hc_blocks[i].size; }
    return 0;
}
static unsigned char* hc_ptr(int ptr, int *ok, unsigned int need){
    if(ptr<=0){ if(ok)*ok=0; return 0; }
    unsigned int off=(unsigned int)(ptr-1);
    for(int i=0;i<hc_block_count;i++){
        if(hc_blocks[i].used && hc_blocks[i].off==off){
            if(need>hc_blocks[i].size){ if(ok)*ok=0; return 0; }
            if(ok)*ok=1;
            return &hc_heap[off];
        }
    }
    if(ok)*ok=0; return 0;
}
static char* hc_tmpstr(void){ char* b=hc_strtmp[hc_strtmp_next%32]; hc_strtmp_next++; b[0]=0; return b; }


static int vm_window_active = 0;
static int vm_window_dx = 0;
static int vm_window_dy = 0;
static int vm_window_dw = 0;
static int vm_window_dh = 0;
static int vm_cancel_enabled = 0;
static int vm_cancel_requested = 0;

#define VM_SAVE_DEPTH 2
void nwo_vm_state_push(void);
void nwo_vm_state_pop(void);

#define VM_GUI_MAX_WIDGETS 32
#define VM_GUI_TEXT_MAX 128
#define VM_GUI_IMG_MAX_DIM 96
#define VM_IMAGE_FILE_MAX (16u * 1024u * 1024u)

typedef struct {
    int used;
    int type; /*1 label 2 button 3 entry 4 image*/
    int x,y,w,h;
    unsigned int fg,bg;
    char text[VM_GUI_TEXT_MAX];
    char value[VM_GUI_TEXT_MAX];
    int enter_func; /* function index, -1 none */
    int img_w, img_h;
    int visible;
    char path[128];
} VmGuiWidget;
static VmGuiWidget vm_gui_widgets[VM_GUI_MAX_WIDGETS];
/* Per-widget decoded RGB565 pixels (type 4 widgets). */
static uint16_t vm_gui_img_pixels[VM_GUI_MAX_WIDGETS]
                                 [VM_GUI_IMG_MAX_DIM * VM_GUI_IMG_MAX_DIM];
/* 64x64 textures loaded from NwOS files for NwDoom. */
#define VM_TEX_SLOTS 8
#define VM_TEX_DIM   64
static uint16_t vm_tex_pixels[VM_TEX_SLOTS][VM_TEX_DIM * VM_TEX_DIM];
static int vm_tex_ready[VM_TEX_SLOTS];
static uint16_t vm_image_pixels[NW_IMAGE_MAX_WIDTH * NW_IMAGE_MAX_HEIGHT];
static uint16_t vm_image_scaled[NW_IMAGE_MAX_WIDTH * NW_IMAGE_MAX_HEIGHT];
/* Small cache so repeatedly drawn sprites (e.g. both Talons legs) are
   decoded only once, even when alternating between files every frame. */
#define VM_IMAGE_CACHE_SLOTS 4
static struct {
    char path[128];
    uint16_t pixels[NW_IMAGE_MAX_WIDTH * NW_IMAGE_MAX_HEIGHT];
    unsigned int w, h;
    int used;
} vm_image_cache[VM_IMAGE_CACHE_SLOTS];
static unsigned int vm_image_cache_next = 0;
static int vm_gui_root_active = 0;
static int vm_gui_root_w = 256;
static int vm_gui_root_h = 256;
static unsigned int vm_gui_root_bg = 0x101010;
static int vm_gui_res_w = 1;
static int vm_gui_res_h = 1;
static int vm_gui_focus = -1;

static int vm_gui_strlen(const char* s){ int n=0; if(!s) return 0; while(s[n]) n++; return n; }
static void vm_gui_strcpy(char* d, const char* s, int max){ int i=0; if(!d||!s||max<=0) return; while(s[i] && i<max-1){ d[i]=s[i]; i++; } d[i]=0; }

static void vm_gui_reset(void){
    for(int i=0;i<VM_GUI_MAX_WIDGETS;i++){
        vm_gui_widgets[i].used=0; vm_gui_widgets[i].enter_func=-1;
        vm_gui_widgets[i].text[0]=0; vm_gui_widgets[i].value[0]=0;
        vm_gui_widgets[i].path[0]=0; vm_gui_widgets[i].img_w=0;
        vm_gui_widgets[i].img_h=0; vm_gui_widgets[i].visible=1;
    }
    vm_gui_root_active=0; vm_gui_root_w=256; vm_gui_root_h=256; vm_gui_root_bg=0x101010; vm_gui_res_w=1; vm_gui_res_h=1; vm_gui_focus=-1;
    for(int i=0;i<VM_IMAGE_CACHE_SLOTS;i++) vm_image_cache[i].used=0;
}
static int vm_gui_alloc(int type){
    for(int i=1;i<VM_GUI_MAX_WIDGETS;i++) if(!vm_gui_widgets[i].used){
        vm_gui_widgets[i].used=1; vm_gui_widgets[i].type=type;
        vm_gui_widgets[i].enter_func=-1; vm_gui_widgets[i].text[0]=0;
        vm_gui_widgets[i].value[0]=0; vm_gui_widgets[i].path[0]=0;
        vm_gui_widgets[i].img_w=0; vm_gui_widgets[i].img_h=0;
        vm_gui_widgets[i].visible=1;
        vm_gui_widgets[i].w=120; vm_gui_widgets[i].h=24;
        return i;
    }
    return -1;
}

/* Load and decode a .png/.jpg file into the shared decode buffer. */
unsigned int fs_get_file_size_path(const char* path);
void* fs_mem_alloc(unsigned long size);
void fs_mem_free(void* ptr, unsigned long size);

static int vm_image_decode_file(const char* path, uint16_t* pixels,
                                unsigned int capacity,
                                unsigned int* width, unsigned int* height)
{
    unsigned int w = 0, h = 0, file_size = 0, size;
    unsigned char* data;
    int ok;

    if (!path || path[0] == 0 || !pixels) return -1;
    size = fs_get_file_size_path(path);
    if (size < 8 || size > VM_IMAGE_FILE_MAX) return -1;
    data = fs_mem_alloc(size);
    if (!data) return -1;
    ok = fs_read_binary_path(path, data, size, &file_size) &&
         nw_image_decode(data, file_size, pixels, capacity, &w, &h) == 0;
    fs_mem_free(data, size);
    if (!ok || w == 0 || h == 0) return -1;
    *width = w;
    *height = h;
    return 0;
}

static uint16_t* vm_image_decode_file_cached(const char* path,
                                             unsigned int* width,
                                             unsigned int* height)
{
    unsigned int slot;
    int i;

    if (!path || path[0] == 0) return 0;

    for (i = 0; i < VM_IMAGE_CACHE_SLOTS; i++)
    {
        if (vm_image_cache[i].used && strcmp(vm_image_cache[i].path, path) == 0)
        {
            *width = vm_image_cache[i].w;
            *height = vm_image_cache[i].h;
            return vm_image_cache[i].pixels;
        }
    }

    slot = vm_image_cache_next;
    vm_image_cache_next = (slot + 1) % VM_IMAGE_CACHE_SLOTS;
    if (vm_image_decode_file(path, vm_image_cache[slot].pixels,
                             NW_IMAGE_MAX_WIDTH * NW_IMAGE_MAX_HEIGHT,
                             width, height) != 0)
        return 0;

    vm_gui_strcpy(vm_image_cache[slot].path, path,
                  (int)sizeof(vm_image_cache[slot].path));
    vm_image_cache[slot].w = *width;
    vm_image_cache[slot].h = *height;
    vm_image_cache[slot].used = 1;
    return vm_image_cache[slot].pixels;
}

/* Nearest-neighbour resize, used for both img() widgets and nw::image(). */
static void vm_image_resize(uint16_t* dst, unsigned int dw, unsigned int dh,
                            const uint16_t* src, unsigned int sw, unsigned int sh)
{
    if (!dst || !src || dw == 0 || dh == 0 || sw == 0 || sh == 0) return;

    for (unsigned int y = 0; y < dh; y++)
    {
        unsigned int iy = y * sh / dh;
        for (unsigned int x = 0; x < dw; x++)
        {
            unsigned int ix = x * sw / dw;
            dst[y * dw + x] = src[iy * sw + ix];
        }
    }
}

/* Scale a decoded picture down to the widget cache size, keeping its ratio. */
static void vm_image_fit(uint16_t* dst, unsigned int max_dim,
                         const uint16_t* src, unsigned int sw, unsigned int sh,
                         unsigned int* out_w, unsigned int* out_h)
{
    unsigned int dw = sw;
    unsigned int dh = sh;

    if (!dst || !src || !out_w || !out_h || sw == 0 || sh == 0) return;

    if (sw > max_dim || sh > max_dim)
    {
        if (sw >= sh)
        {
            dw = max_dim;
            dh = sh * max_dim / sw;
        }
        else
        {
            dh = max_dim;
            dw = sw * max_dim / sh;
        }
        if (dh == 0) dh = 1;
        if (dw == 0) dw = 1;
    }

    vm_image_resize(dst, dw, dh, src, sw, sh);
    *out_w = dw;
    *out_h = dh;
}

/* Graphics-mode path/filename prompt for HolyC programs (GrInput). */
static void vm_hc_input_redraw(int x, int y, int w,
                               const char* prompt, const char* buf, int len)
{
    int prompt_len = 0, tx, avail, start, i;
    char tail[128];

    while (prompt[prompt_len]) prompt_len++;

    graphics_begin();
    fb_draw_rect(x, y, w, 28, 0x101820);
    fb_draw_rect(x, y, w, 2, 0x3FA9C8);
    fb_draw_rect(x, y + 26, w, 2, 0x3FA9C8);
    fb_draw_text(x + 6, y + 10, prompt, 0x0066DDFF);

    tx = x + 6 + prompt_len * 8;
    avail = (x + w - 8 - tx) / 8;
    if (avail < 1) avail = 1;
    start = len - avail;
    if (start < 0) start = 0;
    for (i = 0; i + start < len && i < (int)sizeof(tail) - 1; i++)
        tail[i] = buf[start + i];
    tail[i] = '\0';
    fb_draw_text(tx, y + 10, tail, 0x00FFFFFF);
    fb_draw_rect(tx + (len - start) * 8, y + 9, 8, 10, 0x003FA9C8);
    fb_cursor_draw_back(mouse_x(), mouse_y());

    if (vm_window_active)
        fb_subsurface_present();
    else
        fb_present();
}

static void vm_hc_input_read(int x, int y, int w, const char* prompt,
                             char* out, int cap)
{
    int len = 0;
    int key;

    out[0] = '\0';
    vm_hc_input_redraw(x, y, w, prompt, out, len);

    for (;;)
    {
        key = keyboard_getkey();
        if (key == VM_KEY_ENTER) break;
        if (key == VM_KEY_ESC || key == 3) { out[0] = '\0'; break; }
        if (key == VM_KEY_BACKSPACE)
        {
            if (len == 0) continue;
            len--;
            out[len] = '\0';
        }
        else if (key >= 32 && key < 127)
        {
            if (len + 1 >= cap) continue;
            out[len++] = (char)key;
            out[len] = '\0';
        }
        else continue;
        vm_hc_input_redraw(x, y, w, prompt, out, len);
    }
}

static void vm_gui_draw(void){
    if(!vm_gui_root_active) return;
    int x0=vm_window_dx, y0=vm_window_dy, w=vm_gui_root_w, h=vm_gui_root_h;
    if (vm_window_active) fb_draw_rect(x0,y0,w,h,vm_gui_root_bg);
    else {
        fb_draw_window(x0-4, y0-24, w+8, h+28, 0x002BA3E6, "2A GUI");
        fb_draw_rect(x0,y0,w,h,vm_gui_root_bg);
    }
    for(int i=1;i<VM_GUI_MAX_WIDGETS;i++){
        VmGuiWidget* wg=&vm_gui_widgets[i]; if(!wg->used) continue;
        int x=x0+wg->x, y=y0+wg->y;
        if(wg->type==1){ fb_draw_text(x,y,wg->text,wg->fg); }
        else if(wg->type==2){ fb_draw_rect(x-4,y-2, (int)vm_gui_strlen(wg->text)*8+8, 20, wg->bg); fb_draw_text(x,y,wg->text,wg->fg); }
        else if(wg->type==3){ fb_draw_rect(x-4,y-2, wg->w, 20, wg->bg); const char* t=wg->value[0]?wg->value:wg->text; fb_draw_text(x,y,t,wg->fg); if(vm_gui_focus==i) fb_draw_rect(x+(int)vm_gui_strlen(t)*8,y+10,8,2,wg->fg); }
        else if(wg->type==4){
            if(wg->visible && wg->img_w>0 && wg->img_h>0)
                fb_draw_image_transparent(x, y, vm_gui_img_pixels[i], wg->img_w, wg->img_h);
        }
    }
    if (vm_window_active) fb_subsurface_present();
    else fb_present();
}

void nwo_vm_window_begin(int x, int y, int w, int h)
{
    vm_window_active = 1;
    vm_window_dx = x;
    vm_window_dy = y;
    vm_window_dw = w > 0 ? w : 1;
    vm_window_dh = h > 0 ? h : 1;
}

void nwo_vm_window_end(void)
{
    vm_window_active = 0;
}

void nwo_vm_cancel_begin(void)
{
    nwo_vm_state_push();
    /* the desktop shell is left only by logging out; Ctrl+C belongs to
       the programs in its windows */
    vm_cancel_enabled = !(desk_active() && !desk_in_task());
    vm_cancel_requested = 0;
    for (int i = 0; i < 16 && keyboard_take_ctrl_c(); i++) { }
}

void nwo_vm_cancel_end(void)
{
    vm_cancel_enabled = 0;
    vm_cancel_requested = 0;
    nwo_vm_state_pop();
}

int nwo_vm_cancelled(void)
{
    return vm_cancel_requested;
}

void nwo_vm_request_cancel(void)
{
    vm_cancel_requested = 1;
}

#define VM_FILE_BUF_SIZE 4096
static char vm_file_buf[VM_FILE_BUF_SIZE];
static int  vm_file_len = 0;

#define OP_NOP          0x00

#define OP_PUSH_INT     0x10
#define OP_PUSH_FLOAT   0x11
#define OP_PUSH_STRING  0x12
#define OP_PUSH_CHAR    0x13
#define OP_PUSH_BOOL    0x14
#define OP_POP          0x15
#define OP_PUSH_INT8    0x17
#define OP_PUSH_INT32   0x18

#define OP_LOAD         0x20
#define OP_STORE        0x21
#define OP_DECLARE      0x22
#define OP_DECLARE_ARR  0x23

#define OP_ADD          0x30
#define OP_SUB          0x31
#define OP_MUL          0x32
#define OP_DIV          0x33
#define OP_MOD          0x34
#define OP_BIT_AND_BIN  0x35
#define OP_BIT_OR_BIN   0x36
#define OP_BIT_XOR_BIN  0x37
#define OP_SHL          0x38
#define OP_SHR          0x39
#define OP_BIT_NOT      0x3A
#define OP_VOLATILE     0x3B

#define OP_LOW_OUT8         0x90
#define OP_LOW_IN8          0x91
#define OP_LOW_OUT16        0x92
#define OP_LOW_IN16         0x93
#define OP_LOW_OUT32        0x94
#define OP_LOW_IN32         0x95
#define OP_LOW_MEM_WRITE8   0x96
#define OP_LOW_MEM_READ8    0x97
#define OP_LOW_MEM_WRITE16  0x98
#define OP_LOW_MEM_READ16   0x99
#define OP_LOW_MEM_WRITE32  0x9A
#define OP_LOW_MEM_READ32   0x9B
#define OP_LOW_CLI          0x9C
#define OP_LOW_STI          0x9D

#define OP_EQ           0x40
#define OP_NEQ          0x41
#define OP_LT           0x42
#define OP_GT           0x43
#define OP_LTE          0x44
#define OP_GTE          0x45
#define OP_AND          0x46
#define OP_OR           0x47
#define OP_NOT          0x48

#define OP_STRCMP       0x49
#define OP_STRNCMP      0x4A

#define OP_OUT          0x50
#define OP_OUT_ENDL     0x51
#define OP_IN           0x52
#define OP_LINE_IN      0x53
#define OP_IN_STORE     0x54

#define OP_TIME         0x60
#define OP_COLOR        0x61
#define OP_GETKEY       0x62
#define OP_CLEAR        0x63
#define OP_RECT         0x64
#define OP_COLOR_PUSH   0x65
#define OP_COLOR_POP    0x66
#define OP_SLEEP        0x67
#define OP_GETKEY_FILTER 0x68
#define OP_ASM_HLT      0x69
#define OP_DRAW_FRAME   0x6A
#define OP_DRAW_CUBE    0x6B
#define OP_DRAW_WINDOW  0x6C
#define OP_DRAW_TEXT    0x6D
#define OP_MOUSE_X      0x6E
#define OP_MOUSE_Y      0x6F

#define OP_FUNC_BEGIN   0x70
#define OP_FUNC_END     0x71
#define OP_CALL         0x72
#define OP_RETURN       0x73
#define OP_RETURN_VOID  0x74
#define OP_POWEROFF     0x75
#define OP_REBOOT       0x76
#define OP_MOUSE_BUTTONS 0x77
#define OP_WALLPAPER    0x78
#define OP_DRAW_INT     0x79
#define OP_FLUSH        0x7A

/* 3D / geometry primitives */
#define OP_DRAW_LINE    0x7B
#define OP_DRAW_TRI     0x7C
#define OP_DRAW_CUBE3D  0x7D
#define OP_DRAW_LINE3D  0x7E
#define OP_DRAW_PYRAMID 0x7F
#define OP_SIN          0xE9
#define OP_COS          0xEA
#define OP_TEX_LOAD     0xEB
#define OP_TEX_RECT     0xEC
#define OP_TEX_COLUMN   0xED
#define OP_TEX_COLUMN_W 0xEE

#define OP_JUMP          0x80
#define OP_JUMP_FALSE    0x81
#define OP_JUMP_NOT_ZERO 0x82

#define OP_HALT         0xFF

typedef enum
{
    VM_NONE = 0,
    VM_INT,
    VM_UINT,
    VM_FLOAT,
    VM_BOOL,
    VM_CHAR,
    VM_STRING

} VmValueType;

#define VM_TYPE_BASE_MASK  0x1F
#define VM_TYPE_UNSIGNED   0x80
#define VM_TYPE_VOLATILE   0x40
#define VM_TYPE_CONST      0x20

static unsigned char vm_type_base(unsigned char type)
{
    return (unsigned char)(type & VM_TYPE_BASE_MASK);
}


typedef struct
{
    VmValueType type;

    unsigned int string_length;

    union
    {
        int integer;

        double floating;

        unsigned int boolean;
        unsigned int character;

        const char* string;

    } as;

} VmValue;

static void vm_keep_string(unsigned int slot, VmValue* value)
{
    const char* from = value->as.string;
    unsigned int i;

    if (value->type != VM_STRING || slot >= NWO_VARIABLES || !from ||
        from == vm_string_storage[slot])
        return;
    for (i = 0; i + 1 < NWO_INPUT_SIZE && from[i]; i++)
        vm_string_storage[slot][i] = from[i];
    vm_string_storage[slot][i] = '\0';
    value->as.string = vm_string_storage[slot];
    value->string_length = i;
}

typedef struct
{
    int active;
    unsigned char declared_type;
    int is_array;
    int array_start;
    unsigned int array_size;
    int binding_frame;
    VmValue value;
} VmVariable;

static VmValue vm_array_pool[NWO_ARRAY_POOL_SIZE];

/* ---- HolyC GrButton ---------------------------------------------------- */
extern int keyboard_key_down(int key);
uint32_t fb_get_width(void);
void fb_hide_cursor(void);
void fb_set_program_mouse(int visible);
uint32_t fb_get_height(void);
extern void keyboard_poll_hw(void);
extern int keyboard_pollkey(void);

#define HC_BUTTONS 64
#define HC_LABEL   32

extern int mouse_x(void);
extern int mouse_y(void);
extern int mouse_buttons(void);
void graphics_begin(void);

typedef struct {
    int site, x, y, w, h;
    unsigned int color, seen;
    char label[HC_LABEL];
} HcButton;

static HcButton hc_buttons[HC_BUTTONS];
static int hc_button_count;
static int hc_button_pending = -1;
static int hc_close_requested;
static int hc_mouse_was_down, hc_click_x, hc_click_y;
static unsigned int hc_click_seq;

static void hc_mouse_update(void)
{
    int x = mouse_x(), y = mouse_y();
    int down = mouse_buttons() & 1;

    if (down && !hc_mouse_was_down) { hc_click_x = x; hc_click_y = y; hc_click_seq++; }
    hc_mouse_was_down = down;
    fb_draw_cursor(x, y);
}

static int hc_button_inside(const HcButton* b)
{
    return hc_click_x >= b->x && hc_click_x < b->x + b->w &&
           hc_click_y >= b->y && hc_click_y < b->y + b->h;
}

static void hc_button_draw(const HcButton* b)
{
    int len = 0;
    unsigned int r = (b->color >> 16) & 255, g = (b->color >> 8) & 255, bl = b->color & 255;

    fb_draw_rect(b->x, b->y, b->w, b->h, b->color);
    while (b->label[len]) len++;
    if (len)   /* black text on light buttons, white on dark ones */
        fb_draw_text(b->x + (b->w - len * 8) / 2, b->y + (b->h - 8) / 2, b->label,
                     (r * 3 + g * 6 + bl) / 10 > 128 ? 0x000000 : 0xFFFFFF);
}

static void hc_buttons_redraw(void)
{
    for (int i = 0; i < hc_button_count; i++) hc_button_draw(&hc_buttons[i]);
}

/* Register and draw one button; 1 if it was clicked since the last call. */
static int hc_button(int site, const int* box, unsigned int color, const char* label)
{
    HcButton* b = 0;
    int i, clicked;

    hc_mouse_update();
    for (i = 0; i < hc_button_count; i++)
        if (hc_buttons[i].site == site && hc_buttons[i].x == box[0] &&
            hc_buttons[i].y == box[1])
            b = &hc_buttons[i];
    if (!b) {
        if (hc_button_count >= HC_BUTTONS) return 0;
        b = &hc_buttons[hc_button_count++];
        b->seen = hc_click_seq;
    }
    b->site = site;
    b->x = box[0]; b->y = box[1]; b->w = box[2]; b->h = box[3];
    b->color = color;
    for (i = 0; i < HC_LABEL - 1 && label[i]; i++) b->label[i] = label[i];
    b->label[i] = '\0';
    hc_button_draw(b);
    clicked = b->seen != hc_click_seq && hc_button_inside(b);
    b->seen = hc_click_seq;
    return clicked;
}

/* Topmost button under the last click. */
static int hc_button_hit(void)
{
    for (int i = hc_button_count - 1; i >= 0; i--)
        if (hc_button_inside(&hc_buttons[i])) {
            hc_buttons[i].seen = hc_click_seq;
            hc_button_pending = hc_buttons[i].site;
            return 1;
        }
    return 0;
}

static void hc_buttons_reset(void)
{
    hc_button_count = 0;
    hc_button_pending = -1;
    hc_close_requested = 0;
    hc_mouse_was_down = mouse_buttons() & 1;
}
static int     vm_array_pool_used = 0;

typedef struct
{
    int slot;
    int prev_active;
    unsigned char prev_declared_type;
    int prev_is_array;
    int prev_array_start;
    unsigned int prev_array_size;
    int prev_binding_frame;
    VmValue prev_value;
} VmShadow;

static VmShadow vm_shadow_pool[NWO_SHADOW_POOL];
static int vm_shadow_used = 0;

#define NWO_TYPE_VOID   0
#define NWO_TYPE_STRING 7
#define NWO_ARRAY_STRING_SLOTS 64
static char vm_array_string_storage[NWO_ARRAY_STRING_SLOTS][NWO_INPUT_SIZE];
static int  vm_array_string_used = 0;

typedef struct
{
    unsigned int return_ip;
    int array_pool_mark;
    int array_string_mark;
    int shadow_mark;

} VmCallFrame;

typedef struct
{
    unsigned int body_ip;
    unsigned char param_count;

    unsigned int param_slots[NWO_MAX_PARAMS];
    unsigned char param_types[NWO_MAX_PARAMS];
    unsigned char param_arrays[NWO_MAX_PARAMS];

    char name[NWO_NAME_SIZE];

} VmFunctionEntry;

static VmFunctionEntry vm_functions[NWO_MAX_FUNCTIONS];
static int vm_function_count = 0;
static int vm_main_index = -1;

typedef struct
{
    char strings[NWO_VARIABLES][NWO_INPUT_SIZE];
    int literal_next;
    char literals[VM_LITERAL_SLOTS][NWO_INPUT_SIZE];
    VmValue arrays[NWO_ARRAY_POOL_SIZE];
    int arrays_used;
    char array_strings[NWO_ARRAY_STRING_SLOTS][NWO_INPUT_SIZE];
    int array_strings_used;
    VmShadow shadows[NWO_SHADOW_POOL];
    int shadows_used;
    VmFunctionEntry functions[NWO_MAX_FUNCTIONS];
    int function_count;
    int main_index;
    VmGuiWidget widgets[VM_GUI_MAX_WIDGETS];
    uint16_t gui_img[VM_GUI_MAX_WIDGETS]
                    [VM_GUI_IMG_MAX_DIM * VM_GUI_IMG_MAX_DIM];
    uint16_t tex[VM_TEX_SLOTS][VM_TEX_DIM * VM_TEX_DIM];
    int tex_ready[VM_TEX_SLOTS];
    int root_active, root_w, root_h, root_res_w, root_res_h, root_focus;
    unsigned int root_bg;
    int window_active, window_dx, window_dy, window_dw, window_dh;
    int cancel_enabled, cancel_requested;
} VmSavedState;

static VmSavedState vm_saved[VM_SAVE_DEPTH];
static int vm_saved_depth = 0;

void nwo_vm_state_push(void)
{
    if (vm_saved_depth >= VM_SAVE_DEPTH) return;

    VmSavedState* s = &vm_saved[vm_saved_depth++];

    memcpy(s->strings, vm_string_storage, sizeof(s->strings));
    s->literal_next = vm_literal_next;
    memcpy(s->literals, vm_literal_storage, sizeof(s->literals));
    memcpy(s->arrays, vm_array_pool, sizeof(s->arrays));
    s->arrays_used = vm_array_pool_used;
    memcpy(s->array_strings, vm_array_string_storage, sizeof(s->array_strings));
    s->array_strings_used = vm_array_string_used;
    memcpy(s->shadows, vm_shadow_pool, sizeof(s->shadows));
    s->shadows_used = vm_shadow_used;
    memcpy(s->functions, vm_functions, sizeof(s->functions));
    s->function_count = vm_function_count;
    s->main_index = vm_main_index;
    memcpy(s->widgets, vm_gui_widgets, sizeof(s->widgets));
    memcpy(s->gui_img, vm_gui_img_pixels, sizeof(s->gui_img));
    memcpy(s->tex, vm_tex_pixels, sizeof(s->tex));
    memcpy(s->tex_ready, vm_tex_ready, sizeof(s->tex_ready));
    s->root_active = vm_gui_root_active;
    s->root_w = vm_gui_root_w;
    s->root_h = vm_gui_root_h;
    s->root_res_w = vm_gui_res_w;
    s->root_res_h = vm_gui_res_h;
    s->root_bg = vm_gui_root_bg;
    s->root_focus = vm_gui_focus;
    s->window_active = vm_window_active;
    s->window_dx = vm_window_dx;
    s->window_dy = vm_window_dy;
    s->window_dw = vm_window_dw;
    s->window_dh = vm_window_dh;
    s->cancel_enabled = 0;
    s->cancel_requested = 0;

    vm_literal_next = 0;
    vm_array_pool_used = 0;
    vm_array_string_used = 0;
    vm_shadow_used = 0;
    vm_gui_reset();
    vm_window_active = 0;
}

void nwo_vm_state_pop(void)
{
    if (vm_saved_depth <= 0) return;

    VmSavedState* s = &vm_saved[--vm_saved_depth];

    memcpy(vm_string_storage, s->strings, sizeof(s->strings));
    vm_literal_next = s->literal_next;
    memcpy(vm_literal_storage, s->literals, sizeof(s->literals));
    memcpy(vm_array_pool, s->arrays, sizeof(s->arrays));
    vm_array_pool_used = s->arrays_used;
    memcpy(vm_array_string_storage, s->array_strings, sizeof(s->array_strings));
    vm_array_string_used = s->array_strings_used;
    memcpy(vm_shadow_pool, s->shadows, sizeof(s->shadows));
    vm_shadow_used = s->shadows_used;
    memcpy(vm_functions, s->functions, sizeof(s->functions));
    vm_function_count = s->function_count;
    vm_main_index = s->main_index;
    memcpy(vm_gui_widgets, s->widgets, sizeof(s->widgets));
    memcpy(vm_gui_img_pixels, s->gui_img, sizeof(s->gui_img));
    memcpy(vm_tex_pixels, s->tex, sizeof(s->tex));
    memcpy(vm_tex_ready, s->tex_ready, sizeof(s->tex_ready));
    vm_gui_root_active = s->root_active;
    vm_gui_root_w = s->root_w;
    vm_gui_root_h = s->root_h;
    vm_gui_res_w = s->root_res_w;
    vm_gui_res_h = s->root_res_h;
    vm_gui_root_bg = s->root_bg;
    vm_gui_focus = s->root_focus;
    vm_window_active = s->window_active;
    vm_window_dx = s->window_dx;
    vm_window_dy = s->window_dy;
    vm_window_dw = s->window_dw;
    vm_window_dh = s->window_dh;
    vm_cancel_enabled = s->cancel_enabled;
    vm_cancel_requested = s->cancel_requested;
}

typedef struct
{
    NwoProgram* program;

    unsigned int ip;

    VmValue stack[NWO_STACK_SIZE];
    int sp;

    VmVariable variables[NWO_VARIABLES];

    VmCallFrame call_stack[NWO_MAX_CALL_DEPTH];
    int call_sp;

    int running;

    int result;

    unsigned char text_color;

} NwoVM;

static void vm_gui_push_call(NwoVM* vm, int func_index){
    VmFunctionEntry* func;
    if(func_index < 0 || func_index >= vm_function_count) return;
    func = &vm_functions[func_index];
    if(func->param_count != 0) return;
    if(vm->call_sp >= NWO_MAX_CALL_DEPTH) return;
    vm->call_stack[vm->call_sp].return_ip = vm->ip;
    vm->call_stack[vm->call_sp].array_pool_mark = vm_array_pool_used;
    vm->call_stack[vm->call_sp].array_string_mark = vm_array_string_used;
    vm->call_stack[vm->call_sp].shadow_mark = vm_shadow_used;
    vm->call_sp++;
    vm->ip = func->body_ip;
}



static int vm_push(
    NwoVM* vm,
    VmValue value)
{
    if (vm->sp >= NWO_STACK_SIZE)
    {
        print("[NWO VM] Stack overflow.\n");
        return 0;
    }

    vm->stack[vm->sp] = value;
    vm->sp++;

    return 1;
}


static int vm_pop(
    NwoVM* vm,
    VmValue* value)
{
    if (vm->sp <= 0)
    {
        print("[NWO VM] Stack underflow.\n");
        return 0;
    }

    vm->sp--;

    if (value != 0)
        *value = vm->stack[vm->sp];

    return 1;
}


static int vm_pop_string(
    NwoVM* vm,
    char* out,
    unsigned int max)
{
    VmValue value;
    unsigned int i;
    unsigned int n;

    if (!vm_pop(vm, &value))
        return 0;

    n = (value.type == VM_STRING) ? value.string_length : 0;
    if (max == 0)
        return 0;
    if (n > max - 1)
        n = max - 1;

    if (value.type == VM_STRING && value.as.string != 0)
    {
        for (i = 0; i < n; i++)
            out[i] = value.as.string[i];
    }
    else
    {
        n = 0;
    }

    out[n] = '\0';
    return 1;
}


static int vm_read_u8(
    NwoVM* vm,
    unsigned char* value)
{
    if (vm->ip >= vm->program->code_size)
    {
        print("[NWO VM] Unexpected end of code.\n");
        return 0;
    }

    if (value != 0)
        *value = vm->program->code[vm->ip];

    vm->ip++;

    return 1;
}


static int vm_read_u32(
    NwoVM* vm,
    unsigned int* value)
{
    unsigned char b0;
    unsigned char b1;
    unsigned char b2;
    unsigned char b3;

    if (!vm_read_u8(vm, &b0))
        return 0;

    if (!vm_read_u8(vm, &b1))
        return 0;

    if (!vm_read_u8(vm, &b2))
        return 0;

    if (!vm_read_u8(vm, &b3))
        return 0;

    if (value != 0)
    {
        *value =
            ((unsigned int)b0) |
            ((unsigned int)b1 << 8) |
            ((unsigned int)b2 << 16) |
            ((unsigned int)b3 << 24);
    }

    return 1;
}


static int vm_read_len(
    NwoVM* vm,
    unsigned int* value)
{
    if (vm->program->version >= 2)
    {
        unsigned char b;

        if (!vm_read_u8(vm, &b))
            return 0;

        if (value != 0)
            *value = (unsigned int)b;

        return 1;
    }

    return vm_read_u32(vm, value);
}

static int vm_read_u64(
    NwoVM* vm,
    unsigned long long* value)
{
    unsigned int low;
    unsigned int high;

    if (!vm_read_u32(vm, &low))
        return 0;

    if (!vm_read_u32(vm, &high))
        return 0;

    if (value != 0)
    {
        *value =
            ((unsigned long long)low) |
            ((unsigned long long)high << 32);
    }

    return 1;
}
static int vm_read_string(
    NwoVM* vm,
    const char** value,
    unsigned int* length)
{
    unsigned int len;
    unsigned int start;

    if (!vm_read_len(vm, &len))
        return 0;

    start = vm->ip;

    if (start > vm->program->code_size)
        return 0;

    if (len >
        vm->program->code_size - start)
    {
        print("[NWO VM] Invalid string length.\n");
        return 0;
    }

    if (value != 0)
    {
        *value =
            (const char*)
            (vm->program->code + start);
    }

    if (length != 0)
        *length = len;

    vm->ip += len;

    return 1;
}
static int vm_string_equals(
    const char* a,
    unsigned int a_len,
    const char* b,
    unsigned int b_len)
{
    unsigned int i;

    if (a == 0 || b == 0)
        return 0;

    if (a_len != b_len)
        return 0;

    for (i = 0; i < a_len; i++)
    {
        if (a[i] != b[i])
            return 0;
    }

    return 1;
}

static void vm_clear_variables(
    NwoVM* vm)
{
    int i;

    for (i = 0; i < NWO_VARIABLES; i++)
    {
        vm->variables[i].active = 0;
        vm->variables[i].declared_type = 0;
        vm->variables[i].is_array = 0;
        vm->variables[i].array_start = -1;
        vm->variables[i].array_size = 0;
        vm->variables[i].binding_frame = -1;

        vm->variables[i].value.type =
            VM_NONE;

        vm->variables[i].value.string_length = 0;
        vm->variables[i].value.as.integer = 0;
    }

    vm_shadow_used = 0;
}

/* Restore every binding created by the frame that is being popped. */
static void vm_restore_shadows(
    NwoVM* vm,
    int mark)
{
    int i;

    for (i = vm_shadow_used - 1; i >= mark; i--)
    {
        VmShadow* rec = &vm_shadow_pool[i];
        VmVariable* var = &vm->variables[rec->slot];

        var->active = rec->prev_active;
        var->declared_type = rec->prev_declared_type;
        var->is_array = rec->prev_is_array;
        var->array_start = rec->prev_array_start;
        var->array_size = rec->prev_array_size;
        var->binding_frame = rec->prev_binding_frame;
        var->value = rec->prev_value;
    }

    vm_shadow_used = mark;
}

static int vm_push_shadow(
    NwoVM* vm,
    unsigned int slot)
{
    VmVariable* var;
    VmShadow* rec;

    if (vm_shadow_used >= NWO_SHADOW_POOL)
    {
        print("[NWO VM] Shadow pool exhausted.\n");
        return 0;
    }

    var = &vm->variables[slot];
    rec = &vm_shadow_pool[vm_shadow_used++];

    rec->slot = (int)slot;
    rec->prev_active = var->active;
    rec->prev_declared_type = var->declared_type;
    rec->prev_is_array = var->is_array;
    rec->prev_array_start = var->array_start;
    rec->prev_array_size = var->array_size;
    rec->prev_binding_frame = var->binding_frame;
    rec->prev_value = var->value;

    return 1;
}

/* Bind a slot for the current call frame.
   - inactive slot: activate it (recorded so the frame return releases it)
   - same frame: reuse the existing binding (value kept)
   - other frame (recursion): save the old binding and rebind
   Returns 1 on success, 0 on pool overflow. */
static int vm_bind_slot(
    NwoVM* vm,
    unsigned int slot)
{
    VmVariable* var;

    if (slot >= NWO_VARIABLES)
    {
        print("[NWO VM] Invalid variable slot.\n");
        return 0;
    }

    var = &vm->variables[slot];

    if (!var->active)
    {
        if (vm->call_sp > 0)
        {
            if (!vm_push_shadow(vm, slot))
                return 0;
        }

        var->active = 1;
        var->is_array = 0;
        var->array_start = -1;
        var->array_size = 0;
        var->binding_frame = vm->call_sp;
        var->value.type = VM_NONE;
        var->value.string_length = 0;
        var->value.as.integer = 0;

        return 1;
    }

    if (var->binding_frame == vm->call_sp)
        return 1;

    if (!vm_push_shadow(vm, slot))
        return 0;

    var->binding_frame = vm->call_sp;
    var->value.type = VM_NONE;
    var->value.string_length = 0;
    var->value.as.integer = 0;

    return 1;
}

static int vm_to_int(
    VmValue* value)
{
    if (value == 0)
        return 0;

    switch (value->type)
    {
        case VM_INT:
            return value->as.integer;

        case VM_UINT:
            return (int)value->as.character;

        case VM_BOOL:
            return value->as.boolean ? 1 : 0;

        case VM_CHAR:
            return (int)value->as.character;

        case VM_FLOAT:
            return (int)value->as.floating;

        default:
            return 0;
    }
}

static double vm_to_float(VmValue* v){
    if(!v) return 0.0;
    switch(v->type){
        case VM_FLOAT: return v->as.floating;
        case VM_INT: return (double)v->as.integer;
        case VM_UINT: return (double)v->as.character;
        case VM_BOOL: return v->as.boolean ? 1.0 : 0.0;
        case VM_CHAR: return (double)v->as.character;
        default: return 0.0;
    }
}
static void vm_set_float(VmValue* v, double d){ v->type=VM_FLOAT; v->string_length=0; v->as.floating=d; }
static void vm_set_int(VmValue* v, int i){ v->type=VM_INT; v->string_length=0; v->as.integer=i; }
static const char* vm_to_cstr(VmValue* v, char* tmp, unsigned int tmpcap){
    if(!v) { if(tmpcap) tmp[0]=0; return tmp; }
    if(v->type==VM_STRING) return v->as.string ? v->as.string : "";
    if(tmpcap==0) return "";
    if(v->type==VM_FLOAT){
        int ival=(int)v->as.floating;
        double frac=v->as.floating - (double)ival;
        if(frac<0) frac=-frac;
        char ib[24]; int n=0; unsigned int ux;
        if(ival<0){ ib[n++]='-'; ux=(unsigned int)(-ival);} else ux=(unsigned int)ival;
        if(ux==0) ib[n++]='0'; else { char t[24]; int tn=0; while(ux&&tn<20){t[tn++]=(char)('0'+(ux%10)); ux/=10;} while(tn--) ib[n++]=t[tn]; }
        unsigned int p=0; for(int i=0;i<n && p+1<tmpcap;i++) tmp[p++]=ib[i];
        if(p+2<tmpcap){ tmp[p++]='.'; int f=(int)(frac*1000000.0); if(f<0) f=-f; char t[12]; int tn=0; for(int k=0;k<6;k++){t[tn++]=(char)('0'+(f%10)); f/=10;} while(tn-- && p+1<tmpcap) tmp[p++]=t[tn]; }
        tmp[p]=0; return tmp;
    }
    {
        int val=vm_to_int(v); unsigned int ux; char t[24]; int n=0;
        if(val<0){ t[n++]='-'; ux=(unsigned int)(-val);} else ux=(unsigned int)val;
        char r[24]; int rn=0; if(ux==0) r[rn++]='0'; while(ux&&rn<20){r[rn++]=(char)('0'+(ux%10)); ux/=10;}
        while(rn--) t[n++]=r[rn];
        unsigned int p=0; for(int i=0;i<n && p+1<tmpcap;i++) tmp[p++]=t[i]; tmp[p]=0; return tmp;
    }
}


static int vm_string_compare(
    VmValue* a,
    VmValue* b)
{
    const unsigned char* left;
    const unsigned char* right;
    unsigned int left_len;
    unsigned int right_len;
    unsigned int count;
    unsigned int i;

    if (a == 0 || b == 0)
        return 0;

    if (a->type != VM_STRING || b->type != VM_STRING)
        return vm_to_int(a) - vm_to_int(b);

    left = (const unsigned char*)a->as.string;
    right = (const unsigned char*)b->as.string;

    if (left == 0)
        left = (const unsigned char*)"";
    if (right == 0)
        right = (const unsigned char*)"";

    left_len = a->string_length;
    right_len = b->string_length;

    count = left_len < right_len ? left_len : right_len;

    for (i = 0; i < count; i++)
    {
        if (left[i] != right[i])
            return (int)left[i] - (int)right[i];
    }

    if (left_len == right_len)
        return 0;

    return left_len < right_len ? -1 : 1;
}

static int vm_string_compare_n(
    VmValue* a,
    VmValue* b,
    int n)
{
    const unsigned char* left;
    const unsigned char* right;
    unsigned int left_len;
    unsigned int right_len;
    unsigned int count;
    unsigned int i;

    if (a == 0 || b == 0 || n <= 0)
        return 0;

    if (a->type != VM_STRING || b->type != VM_STRING)
        return vm_to_int(a) - vm_to_int(b);

    left = (const unsigned char*)a->as.string;
    right = (const unsigned char*)b->as.string;

    if (left == 0)
        left = (const unsigned char*)"";
    if (right == 0)
        right = (const unsigned char*)"";

    left_len = a->string_length;
    right_len = b->string_length;

    count = left_len < right_len ? left_len : right_len;

    if ((unsigned int)n < count)
        count = (unsigned int)n;

    for (i = 0; i < count; i++)
    {
        if (left[i] != right[i])
            return (int)left[i] - (int)right[i];
    }

    if ((unsigned int)n <= count)
        return 0;

    if (left_len == right_len)
        return 0;

    return left_len < right_len ? -1 : 1;
}

static int vm_values_equal(
    VmValue* a,
    VmValue* b)
{
    if (a == 0 || b == 0)
        return 0;

    if (a->type == VM_STRING ||
        b->type == VM_STRING)
    {
        return vm_string_compare(a, b) == 0;
    }

    return vm_to_int(a) == vm_to_int(b);
}

static int vm_binary_arithmetic(
    NwoVM* vm,
    unsigned char opcode)
{
    VmValue left;
    VmValue right;
    VmValue result;

    int a;
    int b;
    unsigned int ua;
    unsigned int ub;
    int is_unsigned;

    if (!vm_pop(vm, &right))
        return 0;

    if (!vm_pop(vm, &left))
        return 0;

    a = vm_to_int(&left);
    b = vm_to_int(&right);
    ua = (unsigned int)a;
    ub = (unsigned int)b;
    is_unsigned = (left.type == VM_UINT || right.type == VM_UINT);

    result.string_length = 0;
    result.type = is_unsigned ? VM_UINT : VM_INT;
    result.as.character = 0;

    switch (opcode)
    {
        case OP_ADD:
            result.as.character = is_unsigned ? (ua + ub) : (unsigned int)(a + b);
            break;

        case OP_SUB:
            result.as.character = is_unsigned ? (ua - ub) : (unsigned int)(a - b);
            break;

        case OP_MUL:
            result.as.character = is_unsigned ? (ua * ub) : (unsigned int)(a * b);
            break;

        case OP_DIV:

            if (b == 0)
            {
                print("[NWO VM] Division by zero.\n");
                return 0;
            }

            result.as.character = is_unsigned ? (ua / ub) : (unsigned int)(a / b);
            break;

        case OP_MOD:

            if (b == 0)
            {
                print("[NWO VM] Division by zero.\n");
                return 0;
            }

            result.as.character = is_unsigned ? (ua % ub) : (unsigned int)(a % b);
            break;

        case OP_BIT_AND_BIN:
            result.as.character = ua & ub;
            break;

        case OP_BIT_OR_BIN:
            result.as.character = ua | ub;
            break;

        case OP_BIT_XOR_BIN:
            result.as.character = ua ^ ub;
            break;

        case OP_SHL:
            result.as.character = ua << (ub & 31u);
            break;

        case OP_SHR:
            result.as.character = ua >> (ub & 31u);
            break;

        default:
            print("[NWO VM] Invalid arithmetic opcode.\n");
            return 0;
    }

    return vm_push(vm, result);
}

static int vm_compare(
    NwoVM* vm,
    unsigned char opcode)
{
    VmValue left;
    VmValue right;
    VmValue result;

    int a;
    int b;
    unsigned int ua;
    unsigned int ub;
    int is_unsigned;
    int r = 0;

    if (!vm_pop(vm, &right))
        return 0;

    if (!vm_pop(vm, &left))
        return 0;
    a = vm_to_int(&left);
    b = vm_to_int(&right);
    ua = (unsigned int)a;
    ub = (unsigned int)b;
    is_unsigned = (left.type == VM_UINT || right.type == VM_UINT);

    switch (opcode)
    {
        case OP_EQ:
            r = vm_values_equal(&left, &right);
            break;

        case OP_NEQ:
            r = !vm_values_equal(&left, &right);
            break;

        case OP_LT:
            r = is_unsigned ? (ua < ub) : (a < b);
            break;

        case OP_GT:
            r = is_unsigned ? (ua > ub) : (a > b);
            break;

        case OP_LTE:
            r = is_unsigned ? (ua <= ub) : (a <= b);
            break;

        case OP_GTE:
            r = is_unsigned ? (ua >= ub) : (a >= b);
            break;

        default:
            print("[NWO VM] Invalid comparison opcode.\n");
            return 0;
    }

    result.type = VM_BOOL;
    result.as.boolean =
        r ? 1 : 0;

    return vm_push(vm, result);
}

static void vm_print_string(
    const char* string,
    unsigned int length)
{
    unsigned int i;

    if (string == 0)
        return;

    for (i = 0; i < length; i++)
        putchar_os(string[i]);
}

static void vm_print_uint(unsigned int value)
{
    char buffer[12];
    int i = 0;

    if (value == 0)
    {
        putchar_os('0');
        return;
    }

    while (value > 0 && i < (int)sizeof(buffer))
    {
        buffer[i++] = (char)('0' + (value % 10u));
        value /= 10u;
    }

    while (i > 0)
        putchar_os(buffer[--i]);
}

static void vm_output(
    VmValue* value)
{
    if (value == 0)
        return;

    switch (value->type)
    {
        case VM_INT:
            print_int(value->as.integer);
            break;

        case VM_UINT:
            vm_print_uint(value->as.character);
            break;

        case VM_BOOL:
            if (value->as.boolean)
                print("true");
            else
                print("false");
            break;

        case VM_CHAR:
            putchar_os(
                (char)value->as.character);
            break;

        case VM_STRING:
            vm_print_string(
                value->as.string,
                value->string_length);

            break;

        case VM_FLOAT:
            print_int(
                (int)value->as.floating);
            break;

        default:
            break;
    }
}

static int vm_read_len_at(
    NwoProgram* program,
    unsigned int* ip,
    unsigned int* value)
{
    if (program->version >= 2)
    {
        if (*ip + 1 > program->code_size)
            return 0;

        *value = (unsigned int)program->code[*ip];
        *ip += 1;

        return 1;
    }

    if (*ip + 4 > program->code_size)
        return 0;

    *value =
        ((unsigned int)program->code[*ip]) |
        ((unsigned int)program->code[*ip + 1] << 8) |
        ((unsigned int)program->code[*ip + 2] << 16) |
        ((unsigned int)program->code[*ip + 3] << 24);

    *ip += 4;

    return 1;
}

static int vm_skip_name(
    NwoProgram* program,
    unsigned int* ip)
{
    unsigned int len;

    if (!vm_read_len_at(program, ip, &len))
        return 0;

    if (len > program->code_size - *ip)
        return 0;

    *ip += len;

    return 1;
}

/* freestanding name check (no libc in kernel build) */
static int vm_name_is(const char* a, const char* b)
{
    int i = 0;

    while (a[i] != '\0' && b[i] != '\0')
    {
        if (a[i] != b[i])
            return 0;
        i++;
    }

    return a[i] == '\0' && b[i] == '\0';
}

/* v3: single startup pass over the bytecode that collects the function
   table.  The compiler assigns indices in emission order, so the scan
   order matches.  Also resolves main(). */
static int vm_scan_functions(
    NwoProgram* program)
{
    unsigned int ip = 0;

    vm_function_count = 0;
    vm_main_index = -1;

    while (ip < program->code_size)
    {
        unsigned char opcode = program->code[ip++];

        switch (opcode)
        {
            case OP_FUNC_BEGIN:
            {
                VmFunctionEntry* entry;
                unsigned char name_len;
                unsigned char return_type;
                unsigned char param_count;
                unsigned int i;

                if (ip + 4 > program->code_size)
                    return 0;

                /* u32 func_index must match the scan order */
                {
                    unsigned int func_index =
                        ((unsigned int)program->code[ip]) |
                        ((unsigned int)program->code[ip + 1] << 8) |
                        ((unsigned int)program->code[ip + 2] << 16) |
                        ((unsigned int)program->code[ip + 3] << 24);
                    ip += 4;

                    if (func_index != (unsigned int)vm_function_count ||
                        func_index >= NWO_MAX_FUNCTIONS)
                    {
                        print("[NWO VM] Corrupt function index.\n");
                        return 0;
                    }
                }

                entry = &vm_functions[vm_function_count];

                if (ip >= program->code_size)
                    return 0;

                name_len = program->code[ip++];

                if (name_len >= NWO_NAME_SIZE ||
                    name_len > program->code_size - ip)
                    return 0;

                for (i = 0; i < name_len; i++)
                    entry->name[i] = (char)program->code[ip + i];
                entry->name[name_len] = '\0';
                ip += name_len;

                if (ip + 2 > program->code_size)
                    return 0;

                return_type = program->code[ip++];
                (void)return_type;

                param_count = program->code[ip++];

                if (param_count > NWO_MAX_PARAMS)
                    return 0;

                entry->param_count = param_count;
                entry->body_ip = 0;

                for (i = 0; i < param_count; i++)
                {
                    if (ip + 6 > program->code_size)
                        return 0;

                    entry->param_slots[i] =
                        ((unsigned int)program->code[ip]) |
                        ((unsigned int)program->code[ip + 1] << 8) |
                        ((unsigned int)program->code[ip + 2] << 16) |
                        ((unsigned int)program->code[ip + 3] << 24);
                    ip += 4;

                    if (entry->param_slots[i] >= NWO_VARIABLES)
                        return 0;

                    entry->param_types[i] = program->code[ip++];
                    entry->param_arrays[i] = program->code[ip++];
                }

                entry->body_ip = ip;

                if (vm_name_is(entry->name, "main"))
                    vm_main_index = vm_function_count;

                vm_function_count++;
                break;
            }

            case OP_PUSH_INT:
            case OP_PUSH_FLOAT:
                if (ip + 8 > program->code_size)
                    return 0;
                ip += 8;
                break;

            case OP_PUSH_INT8:
                if (ip + 1 > program->code_size)
                    return 0;
                ip += 1;
                break;

            case OP_PUSH_INT32:
            case OP_PUSH_CHAR:
                if (ip + 4 > program->code_size)
                    return 0;
                ip += 4;
                break;

            case OP_PUSH_BOOL:
                if (ip + 1 > program->code_size)
                    return 0;
                ip += 1;
                break;

            case OP_PUSH_STRING:
                if (!vm_skip_name(program, &ip))
                    return 0;
                break;

            case OP_LOAD:
            case OP_STORE:
            case OP_IN_STORE:
            case OP_LOAD_ARR:
            case OP_STORE_ARR:
                if (ip + 4 > program->code_size)
                    return 0;
                ip += 4;
                break;

            case OP_CALL:
                if (ip + 8 > program->code_size)
                    return 0;
                ip += 8;
                break;

            case OP_DECLARE:
                if (ip + 5 > program->code_size)
                    return 0;
                ip += 5;
                break;

            case OP_GFX3D:
                if (ip + 1 > program->code_size)
                    return 0;
                ip += 1;
                break;

            case OP_DECLARE_ARR:
                if (ip + 9 > program->code_size)
                    return 0;
                ip += 9;
                break;

            case OP_LINE_IN:
            {
                unsigned int count;
                unsigned int i;

                if (ip + 4 > program->code_size)
                    return 0;

                count =
                    ((unsigned int)program->code[ip]) |
                    ((unsigned int)program->code[ip + 1] << 8) |
                    ((unsigned int)program->code[ip + 2] << 16) |
                    ((unsigned int)program->code[ip + 3] << 24);

                ip += 4;

                if (count > NWO_VARIABLES)
                    return 0;

                for (i = 0; i < count; i++)
                {
                    if (ip + 4 > program->code_size)
                        return 0;
                    ip += 4;
                }

                break;
            }

            case OP_JUMP:
            case OP_JUMP_FALSE:
            case OP_JUMP_NOT_ZERO:
                if (ip + 4 > program->code_size)
                    return 0;
                ip += 4;
                break;

            default:
                break;
        }
    }

    if (vm_main_index == -1)
    {
        print("[NWO VM] main() not found.\n");
        return 0;
    }

    return 1;
}

/* ---------- builtins of the HolyC applications (player, photos) ---------- */

#include "../nwos_internal.h"

#define VM_DIR_FILES 128
static char vm_dir_path[VM_DIR_FILES][128];
static char vm_dir_name[VM_DIR_FILES][MAX_FILENAME];
static int vm_dir_count, vm_dir_current;

static void vm_path_add(char* out, int cap, const char* text)
{
    int n = 0;
    while (out[n]) n++;
    while (*text && n + 1 < cap) out[n++] = *text++;
    out[n] = '\0';
}

/* The files of a folder, sorted.  Given a file, its folder; the index of the
   file itself is remembered. */
static int vm_dir_open(const char* path)
{
    char dir[192], leaf[MAX_FILENAME], base[192];
    int here = !path[0] || (path[0] == '.' && !path[1]);
    int parent = here ? (int)current_dir : fs_resolve_dir_path(path);
    if (path[0] == '~' && !path[1])
    {
        uint16_t back = current_dir;
        fs_enter_user_home();
        parent = current_dir;
        current_dir = back;
    }

    leaf[0] = '\0';
    if (parent < 0)
    {
        if (fs_split_file_path(path, dir, sizeof(dir), leaf))
            parent = fs_resolve_dir_path(dir);
        else
        {
            parent = current_dir;
            leaf[0] = '\0';
            vm_path_add(leaf, sizeof(leaf), path);
        }
    }
    vm_dir_count = 0;
    vm_dir_current = -1;
    if (parent < 0) return 0;

    uint16_t saved = current_dir;
    current_dir = (uint16_t)parent;
    base[0] = '\0';
    vm_path_add(base, sizeof(base), fs_current_path());
    current_dir = saved;
    if (base[0] != '/' || base[1]) vm_path_add(base, sizeof(base), "/");

    for (int i = 1; i < fs_dir_cap && vm_dir_count < VM_DIR_FILES; i++)
    {
        if (!directory[i].used || directory[i].type != FS_TYPE_FILE ||
            directory[i].parent != parent) continue;
        int at = vm_dir_count++;
        while (at > 0 && strcmp(vm_dir_name[at - 1], directory[i].name) > 0)
        {
            vm_gui_strcpy(vm_dir_name[at], vm_dir_name[at - 1], MAX_FILENAME);
            at--;
        }
        vm_gui_strcpy(vm_dir_name[at], directory[i].name, MAX_FILENAME);
    }
    for (int i = 0; i < vm_dir_count; i++)
    {
        vm_dir_path[i][0] = '\0';
        vm_path_add(vm_dir_path[i], sizeof(vm_dir_path[i]), base);
        vm_path_add(vm_dir_path[i], sizeof(vm_dir_path[i]), vm_dir_name[i]);
        if (leaf[0] && strcmp(vm_dir_name[i], leaf) == 0) vm_dir_current = i;
    }
    return vm_dir_count;
}

/* Draw a picture into a box: zoom 100 fits it, rot counts quarter turns,
   pan moves it.  Only the part inside the box is touched. */
static int vm_image_view(const char* path, int bx, int by, int bw, int bh,
                         int zoom, int rot, int panx, int pany)
{
    unsigned int iw = 0, ih = 0;
    const uint16_t* img = vm_image_decode_file_cached(path, &iw, &ih);

    graphics_begin();
    if (bw <= 0 || bh <= 0) return 0;
    fb_draw_rect(bx, by, bw, bh, 0x00181818);
    if (!img || !iw || !ih) return 0;

    rot &= 3;
    int rw = (rot & 1) ? (int)ih : (int)iw;
    int rh = (rot & 1) ? (int)iw : (int)ih;
    long long dw = bw, dh = (long long)rh * bw / rw;
    if (dh > bh) { dh = bh; dw = (long long)rw * bh / rh; }
    if (dw > rw) { dw = rw; dh = rh; }          /* small pictures: 1:1 */
    if (zoom < 10) zoom = 10;
    if (zoom > 1000) zoom = 1000;
    dw = dw * zoom / 100;
    dh = dh * zoom / 100;
    if (dw < 1 || dh < 1) return 1;

    int left = bx + (bw - (int)dw) / 2 + panx;
    int top = by + (bh - (int)dh) / 2 + pany;
    for (int y = by; y < by + bh; y++)
    {
        if (y < top || y >= top + dh) continue;
        int v = (int)((long long)(y - top) * rh / dh);
        for (int x = bx; x < bx + bw; x++)
        {
            if (x < left || x >= left + dw) continue;
            int u = (int)((long long)(x - left) * rw / dw);
            int sx = u, sy = v;
            if (rot == 1) { sx = v; sy = (int)ih - 1 - u; }
            else if (rot == 2) { sx = (int)iw - 1 - u; sy = (int)ih - 1 - v; }
            else if (rot == 3) { sx = (int)iw - 1 - v; sy = u; }
            unsigned int p = img[sy * (int)iw + sx];
            if (p == NW_IMAGE_TRANSPARENT) continue;
            unsigned int r = (p >> 11) & 31u, g = (p >> 5) & 63u, b = p & 31u;
            fb_draw_rect(x, y, 1, 1, ((r << 3 | r >> 2) << 16) |
                                     ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2));
        }
    }
    return 1;
}

static int vm_app_op(NwoVM* vm_state, unsigned char sub)
{
    VmValue v, out;
    int a[8], result = 0;
    char path[256], app[64];

    switch (sub)
    {
        case G3D_AU_OPEN:
            if (!vm_pop_string(vm_state, path, sizeof(path))) return 0;
            result = audio_file_open(path);
            desk_task_owns_audio();
            break;
        case G3D_AU_CTL:
            for (int k = 1; k >= 0; k--)
            {
                if (!vm_pop(vm_state, &v)) return 0;
                a[k] = vm_to_int(&v);
            }
            audio_player_service();
            if (a[0] == 1) audio_file_toggle();
            else if (a[0] == 2) audio_player_stop();
            else if (a[0] == 3) audio_file_seek(a[1]);
            else if (a[0] == 4) result = audio_file_position();
            else if (a[0] == 5) result = audio_file_state();
            else if (a[0] == 6) audio_set_volume(a[1]);
            else if (a[0] == 7) result = audio_volume();
            break;
        case G3D_DIR_OPEN:
            if (!vm_pop_string(vm_state, path, sizeof(path))) return 0;
            result = vm_dir_open(path);
            break;
        case G3D_DIR_NAME:
        case G3D_DIR_SHORT:
        {
            unsigned int len = 0;
            if (!vm_pop(vm_state, &v)) return 0;
            int i = vm_to_int(&v);
            const char* text = i < 0 || i >= vm_dir_count ? ""
                             : sub == G3D_DIR_NAME ? vm_dir_path[i] : vm_dir_name[i];
            while (text[len]) len++;
            out.type = VM_STRING;
            out.as.string = text;
            out.string_length = len;
            return vm_push(vm_state, out);
        }
        case G3D_DIR_INDEX:
            result = vm_dir_current;
            break;
        case G3D_IMG_VIEW:
            for (int k = 7; k >= 0; k--)
            {
                if (!vm_pop(vm_state, &v)) return 0;
                a[k] = vm_to_int(&v);
            }
            if (!vm_pop_string(vm_state, path, sizeof(path))) return 0;
            result = vm_image_view(path, a[0], a[1], a[2], a[3],
                                   a[4], a[5], a[6], a[7]);
            break;
        case G3D_OPEN_WITH:
        {
            char command[200];
            if (!vm_pop_string(vm_state, path, sizeof(path))) return 0;
            if (!vm_pop_string(vm_state, app, sizeof(app))) return 0;
            command[0] = '\0';
            vm_path_add(command, sizeof(command), "openAs \"");
            vm_path_add(command, sizeof(command), path);
            vm_path_add(command, sizeof(command), "\" ");
            vm_path_add(command, sizeof(command), app);
            desk_request_open(command, app);
            result = desk_in_task();
            break;
        }
        case G3D_WHEEL:
            result = mouse_take_wheel();
            break;
        case G3D_PLAY:
        {
            char notation[512];
            if (!vm_pop_string(vm_state, notation, sizeof(notation))) return 0;
            result = game_sfx_phrase(notation);
            break;
        }
        case G3D_SND_ONA:
            if (!vm_pop(vm_state, &v)) return 0;
            result = game_sfx_ona(vm_to_int(&v));
            break;
        case G3D_SONG_MUTE:
            if (!vm_pop(vm_state, &v)) return 0;
            game_sfx_mute(vm_to_int(&v));
            result = 0;
            break;
        default:
            print("[NWO VM] Unknown application operation.\n");
            return 0;
    }
    vm_set_int(&out, result);
    return vm_push(vm_state, out);
}

int nwo_execute(
    NwoProgram* program)
{
    hc_buttons_reset();
    fb_set_backbuffer_enabled(program->version >= 2);
    NwoVM vm;

    if (program == 0)
        return -1;

    if (program->version != 3)
    {
        print("[NWO VM] Unsupported NWO version (need 3, recompile the program).\n");
        return -1;
    }

    if (program->code == 0 ||
        program->code_size == 0)
    {
        print("[NWO VM] Empty program.\n");
        return -1;
    }
    vm.program = program;

    vm.ip = 0;

    vm.sp = 0;
    vm.call_sp = 0;

    vm.running = 1;
    vm.result = 0;

    vm_clear_variables(&vm);

    vm_array_pool_used = 0;
    vm_array_string_used = 0;
    vm_literal_next = 0;
    hc_heap_reset();
    nw_game_reset();

    vm.text_color = 7;
    set_color(vm.text_color);
    vm_gui_reset();
    vm_window_active = 0;
    vm_window_dx = 0; vm_window_dy = 0; vm_window_dw = 1280; vm_window_dh = 720;

    if (!vm_scan_functions(program))
    {
        return -1;
    }
    vm.ip = vm_functions[vm_main_index].body_ip;


    unsigned int vm_yield_counter = 0;
    while (vm.running)
    {
        unsigned char opcode;
        if (++vm_yield_counter > 4096)
        {
            vm_yield_counter = 0;
            desk_maybe_yield();
            /* let Ctrl+C reach programs that never read the keyboard */
            if (vm_cancel_enabled)
                keyboard_poll_hw();
        }

        if (vm_gui_root_active && vm.call_sp == 0 && vm.ip >= program->code_size)
        {
            int k = keyboard_pollkey();
            if (vm_cancel_enabled && (vm_cancel_requested || vm_take_ctrl_c()))
            { vm_cancel_requested = 1; vm.result = -2; vm.running = 0; break; }
            if (k == 271 && (keyboard_get_modifiers() & (KEY_MOD_LALT|KEY_MOD_RALT)))
            { vm.running = 0; vm.result = 0; break; }
            if (k != 0 && vm_gui_focus > 0 && vm_gui_focus < VM_GUI_MAX_WIDGETS && vm_gui_widgets[vm_gui_focus].used)
            {
                VmGuiWidget* wg = &vm_gui_widgets[vm_gui_focus];
                if (wg->type == 3)
                {
                    int len = 0; while (wg->value[len] && len < VM_GUI_TEXT_MAX-1) len++;
                    if (k == '\n' || k == '\r')
                    {
                        if (wg->enter_func >= 0) { vm_gui_push_call(&vm, wg->enter_func); continue; }
                    }
                    else if (k == 8 || k == 127)
                    {
                        if (len > 0) { wg->value[len-1] = 0; vm_gui_draw(); }
                    }
                    else if (k >= 32 && k < 127 && k != 27 && len < VM_GUI_TEXT_MAX-1)
                    {
                        wg->value[len] = (char)k; wg->value[len+1] = 0; vm_gui_draw();
                    }
                }
            }
            {
                int mb = mouse_buttons();
                if (mb & 1)
                {
                    int mx = mouse_x(), my = mouse_y();
                    int wx0 = vm_window_dx - 4, wy0 = vm_window_dy - 24;
                    int ww0 = vm_window_dw + 8, wh0 = 24;
                    if (mx >= wx0 + ww0 - 28 && mx < wx0 + ww0 - 4 && my >= wy0 + 2 && my < wy0 + 22)
                    { vm.running = 0; vm.result = 0; break; }
                    for (int i=1;i<VM_GUI_MAX_WIDGETS;i++)
                    {
                        VmGuiWidget* wg=&vm_gui_widgets[i]; if(!wg->used) continue;
                        int wx=vm_window_dx+wg->x, wy=vm_window_dy+wg->y;
                        int ww = wg->w>0?wg->w:(int)vm_gui_strlen(wg->text)*8+8;
                        int wh = wg->h>0?wg->h:20;
                        if (mx>=wx-4 && mx<wx+ww && my>=wy-2 && my<wy+wh)
                        {
                            if (wg->type==3) { vm_gui_focus=i; vm_gui_draw(); }
                            if (wg->type==2 && wg->enter_func>=0) { vm_gui_push_call(&vm, wg->enter_func); break; }
                        }
                    }
                    while (mouse_buttons() & 1) { keyboard_pollkey(); sleep(10); }
                }
            }
            sleep(1);
            continue;
        }

        if (!vm_read_u8(
                &vm,
                &opcode))
        {
            return -1;
        }

        if (vm_cancel_enabled &&
            (vm_cancel_requested || vm_take_ctrl_c()))
        {
            vm_cancel_requested = 1;
            vm.result = -2;
            vm.running = 0;
            break;
        }

        switch (opcode)
        {
            case OP_NOP:
                break;

            case OP_PUSH_INT8:
            {
                unsigned char raw;
                VmValue value;

                if (!vm_read_u8(&vm, &raw))
                    return -1;

                value.type = VM_INT;
                value.as.integer = (int)(signed char)raw;

                if (!vm_push(&vm, value))
                    return -1;

                break;
            }

            case OP_PUSH_INT32:
            {
                unsigned int raw;
                VmValue value;

                if (!vm_read_u32(&vm, &raw))
                    return -1;

                value.type = VM_INT;
                value.as.integer = (int)raw;

                if (!vm_push(&vm, value))
                    return -1;

                break;
            }

            case OP_PUSH_INT:
            {
                unsigned long long raw;
                VmValue value;

                if (!vm_read_u64(
                        &vm,
                        &raw))
                {
                    return -1;
                }

                value.type =
                    VM_INT;

                value.as.integer =
                    (int)raw;

                if (!vm_push(
                        &vm,
                        value))
                {
                    return -1;
                }

                break;
            }

            case OP_PUSH_FLOAT:
            {
                unsigned long long bits;
                double value;
                VmValue vm_value;

                if (!vm_read_u64(
                        &vm,
                        &bits))
                {
                    return -1;
                }

                {
                    unsigned char* dst =
                        (unsigned char*)&value;

                    unsigned char* src =
                        (unsigned char*)&bits;

                    int i;

                    for (i = 0; i < 8; i++)
                        dst[i] = src[i];
                }

                vm_value.type =
                    VM_FLOAT;

                vm_value.as.floating =
                    value;

                if (!vm_push(
                        &vm,
                        vm_value))
                {
                    return -1;
                }

                break;
            }
            case OP_PUSH_STRING:
            {
                const char* string;
                unsigned int length;
                unsigned int copy_length;
                unsigned int i;
                char* literal;

                VmValue value;

                if (!vm_read_string(
                        &vm,
                        &string,
                        &length))
                {
                    return -1;
                }

                copy_length = length;
                if (copy_length >= NWO_INPUT_SIZE)
                    copy_length = NWO_INPUT_SIZE - 1;

                literal = vm_literal_storage[vm_literal_next];
                vm_literal_next = (vm_literal_next + 1) % VM_LITERAL_SLOTS;

                for (i = 0; i < copy_length; i++)
                    literal[i] = string[i];
                literal[copy_length] = '\0';

                value.type =
                    VM_STRING;

                value.string_length =
                    copy_length;

                value.as.string =
                    literal;

                if (!vm_push(
                        &vm,
                        value))
                {
                    return -1;
                }

                break;
            }

            case OP_PUSH_CHAR:
            {
                unsigned int character;

                VmValue value;

                if (!vm_read_u32(
                        &vm,
                        &character))
                {
                    return -1;
                }

                value.type =
                    VM_CHAR;

                value.as.character =
                    character;

                if (!vm_push(
                        &vm,
                        value))
                {
                    return -1;
                }

                break;
            }

            case OP_PUSH_BOOL:
            {
                unsigned char boolean;

                VmValue value;

                if (!vm_read_u8(
                        &vm,
                        &boolean))
                {
                    return -1;
                }

                value.type =
                    VM_BOOL;

                value.as.boolean =
                    boolean ? 1 : 0;

                if (!vm_push(
                        &vm,
                        value))
                {
                    return -1;
                }

                break;
            }

            case OP_POP:
            {
                VmValue unused;

                if (!vm_pop(
                        &vm,
                        &unused))
                {
                    return -1;
                }

                break;
            }

            case OP_DECLARE:
            {
                unsigned int slot;
                unsigned char type;

                if (!vm_read_u32(&vm, &slot))
                    return -1;

                if (!vm_read_u8(&vm, &type))
                    return -1;

                if (slot >= NWO_VARIABLES)
                {
                    print("[NWO VM] Invalid variable slot.\n");
                    return -1;
                }

                if (!vm_bind_slot(&vm, slot))
                    return -1;

                if (!vm.variables[slot].active ||
                    vm.variables[slot].declared_type == 0)
                    vm.variables[slot].declared_type = type;

                break;
            }

            case OP_DECLARE_ARR:
            {
                unsigned int slot;
                unsigned char type;
                unsigned int size;
                unsigned int k;

                if (!vm_read_u32(&vm, &slot))
                    return -1;

                if (!vm_read_u8(&vm, &type))
                    return -1;

                if (!vm_read_u32(&vm, &size))
                    return -1;

                if (slot >= NWO_VARIABLES)
                {
                    print("[NWO VM] Invalid variable slot.\n");
                    return -1;
                }

                if (!vm_bind_slot(&vm, slot))
                    return -1;

                vm.variables[slot].declared_type = type;
                vm.variables[slot].is_array = 1;
                vm.variables[slot].array_size = size;
                vm.variables[slot].array_start = -1;

                if (vm_type_base(type) != NWO_TYPE_VOID && size > 0)
                {
                    if (vm_array_pool_used + (int)size > NWO_ARRAY_POOL_SIZE)
                    {
                        print("[NWO VM] Array pool exhausted.\n");
                        return -1;
                    }

                    if (vm_type_base(type) == NWO_TYPE_STRING &&
                        vm_array_string_used + (int)size > NWO_ARRAY_STRING_SLOTS)
                    {
                        print("[NWO VM] String array pool exhausted.\n");
                        return -1;
                    }

                    vm.variables[slot].array_start = vm_array_pool_used;
                    vm_array_pool_used += (int)size;

                    for (k = 0; k < size; k++)
                    {
                        VmValue* elem =
                            &vm_array_pool[vm.variables[slot].array_start + k];

                        if (vm_type_base(type) == NWO_TYPE_STRING)
                        {
                            elem->type = VM_STRING;
                            elem->string_length = 0;
                            elem->as.string =
                                vm_array_string_storage[vm_array_string_used];
                            vm_array_string_storage[vm_array_string_used][0] = '\0';
                            vm_array_string_used++;
                        }
                        else
                        {
                            elem->type = VM_INT;
                            elem->as.integer = 0;
                            elem->string_length = 0;
                        }
                    }
                }

                break;
            }

            case OP_LOAD:
            {
                unsigned int slot;
                VmValue value;

                if (!vm_read_u32(&vm, &slot))
                    return -1;

                if (slot >= NWO_VARIABLES ||
                    !vm.variables[slot].active)
                {
                    print("[NWO VM] Variable used before assignment (slot ");
                    print_int((int)slot);
                    print(").\n");
                    return -1;
                }

                value = vm.variables[slot].value;

                if (value.type == VM_NONE)
                {
                    value.type = (vm.variables[slot].declared_type &
                                  VM_TYPE_UNSIGNED) ? VM_UINT : VM_INT;
                    value.as.character = 0;
                }

                if (!vm_push(&vm, value))
                    return -1;

                break;
            }

            case OP_STORE:
            {
                unsigned int slot;
                VmValue value;

                if (!vm_pop(&vm, &value))
                    return -1;

                if (!vm_read_u32(&vm, &slot))
                    return -1;

                if (slot >= NWO_VARIABLES)
                {
                    print("[NWO VM] Invalid variable slot.\n");
                    return -1;
                }

                /* auto-activate on first store (auto-declare semantics) */
                if (!vm.variables[slot].active)
                {
                    if (!vm_bind_slot(&vm, slot))
                        return -1;

                    vm.variables[slot].declared_type = 1;
                }

                if ((vm.variables[slot].declared_type & VM_TYPE_CONST) &&
                    vm.variables[slot].value.type != VM_NONE)
                {
                    print("[NWO VM] Assignment to const variable.\n");
                    return -1;
                }

                if ((vm.variables[slot].declared_type & VM_TYPE_UNSIGNED) &&
                    !vm.variables[slot].is_array &&
                    value.type != VM_STRING)
                {
                    VmValue converted;

                    converted.type = VM_UINT;
                    converted.string_length = 0;
                    converted.as.character =
                        (unsigned int)vm_to_int(&value);
                    value = converted;
                }

                vm_keep_string(slot, &value);
                vm.variables[slot].value = value;

                break;
            }

            case OP_LOAD_ARR:
            {
                unsigned int slot;
                VmValue idx_val;
                int idx;
                VmVariable* v;

                if (!vm_read_u32(&vm, &slot)) return -1;

                if (!vm_pop(&vm, &idx_val)) return -1;
                idx = vm_to_int(&idx_val);

                if (slot >= NWO_VARIABLES || !vm.variables[slot].active)
                {
                    print("[NWO VM] Unknown array.\n");
                    return -1;
                }

                v = &vm.variables[slot];
                if (!v->is_array || v->array_start < 0 ||
                    idx < 0 || idx >= (int)v->array_size)
                {
                    print("[NWO VM] Array index out of bounds.\n");
                    return -1;
                }

                if (!vm_push(&vm, vm_array_pool[v->array_start + idx])) return -1;
                break;
            }

            case OP_STORE_ARR:
            {
                unsigned int slot;
                VmValue val, idx_val;
                int idx;
                VmVariable* v;

                if (!vm_read_u32(&vm, &slot)) return -1;

                if (!vm_pop(&vm, &val))     return -1;
                if (!vm_pop(&vm, &idx_val)) return -1;
                idx = vm_to_int(&idx_val);

                if (slot >= NWO_VARIABLES || !vm.variables[slot].active)
                {
                    print("[NWO VM] Unknown array.\n");
                    return -1;
                }

                v = &vm.variables[slot];
                if (!v->is_array || v->array_start < 0 ||
                    idx < 0 || idx >= (int)v->array_size)
                {
                    print("[NWO VM] Array index out of bounds (slot ");
                    print_int((int)slot);
                    print(", idx ");
                    print_int(idx);
                    print(", size ");
                    print_int((int)v->array_size);
                    print(").\n");
                    return -1;
                }

                if (vm_type_base(v->declared_type) == NWO_TYPE_STRING)
                {
                    unsigned int n = 0;
                    char* dest;

                    if (val.type != VM_STRING)
                    {
                        print("[NWO VM] Type mismatch for string array.\n");
                        return -1;
                    }

                    dest = (char*)vm_array_pool[v->array_start + idx].as.string;

                    while (n < NWO_INPUT_SIZE - 1 &&
                           val.as.string != 0 &&
                           val.as.string[n] != '\0')
                    {
                        dest[n] = val.as.string[n];
                        n++;
                    }

                    dest[n] = '\0';
                    vm_array_pool[v->array_start + idx].type = VM_STRING;
                    vm_array_pool[v->array_start + idx].string_length = n;
                    vm_array_pool[v->array_start + idx].as.string = dest;
                }
                else
                {
                    vm_array_pool[v->array_start + idx] = val;
                }
                break;
            }

            case OP_FS_COUNT:
            {
                VmValue v; v.type = VM_INT; v.as.integer = fs_dir_count();
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_PATH:
            {
                const char* p = fs_current_path();
                VmValue v; v.type = VM_STRING;
                unsigned int n = 0; while (p[n]) n++;
                v.string_length = n; v.as.string = p;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_NAME:
            {
                VmValue idx_val;
                if (!vm_pop(&vm, &idx_val)) return -1;
                const char* nm = 0; int t = 0; unsigned int s = 0;
                fs_dir_entry(vm_to_int(&idx_val), &nm, &t, &s);
                VmValue v; v.type = VM_STRING;
                if (nm == 0) { v.string_length = 0; v.as.string = ""; }
                else { unsigned int n = 0; while (nm[n]) n++;
                       v.string_length = n; v.as.string = nm; }
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_TYPE:
            {
                VmValue idx_val;
                if (!vm_pop(&vm, &idx_val)) return -1;
                const char* nm = 0; int t = 0; unsigned int s = 0;
                fs_dir_entry(vm_to_int(&idx_val), &nm, &t, &s);
                VmValue v; v.type = VM_INT; v.as.integer = t;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_SIZE:
            {
                VmValue idx_val;
                if (!vm_pop(&vm, &idx_val)) return -1;
                const char* nm = 0; int t = 0; unsigned int s = 0;
                fs_dir_entry(vm_to_int(&idx_val), &nm, &t, &s);
                VmValue v; v.type = VM_INT; v.as.integer = (int)s;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_ENTER:
            {
                VmValue val;
                if (!vm_pop(&vm, &val)) return -1;
                char buf[256];
                unsigned int n = val.type == VM_STRING ? val.string_length : 0;
                if (n > 255) n = 255;
                for (unsigned int i = 0; i < n; i++) buf[i] = val.as.string[i];
                buf[n] = '\0';
                fs_cd(buf);
                break;
            }
            case OP_FS_UP:
                fs_cd("..");
                break;
            case OP_RAM_MB:
            {
                VmValue v; v.type = VM_INT; v.as.integer = (int)nwf_ram_mb();
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_UPTIME_SEC:
            {
                VmValue v; v.type = VM_INT; v.as.integer = (int)(timer_ms() / 1000ULL);
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_DISK_KB:
            {
                VmValue v; v.type = VM_INT; v.as.integer = (int)nwf_disk_used_kb();
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_DISK_FILES:
            {
                VmValue v; v.type = VM_INT; v.as.integer = (int)nwf_disk_files();
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_TIME_HOUR:
            case OP_TIME_MINUTE:
            case OP_TIME_SECOND:
            {
                int hour, minute, second;
                VmValue v; v.type = VM_INT;
                get_time(&hour, &minute, &second);
                if (opcode == OP_TIME_HOUR) v.as.integer = hour;
                else if (opcode == OP_TIME_MINUTE) v.as.integer = minute;
                else v.as.integer = second;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_TZ_GET:
            {
                VmValue v; v.type = VM_INT; v.as.integer = nwf_tz_get();
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_TZ_SET:
            {
                VmValue v;
                if (!vm_pop(&vm, &v)) return -1;
                nwf_tz_set(vm_to_int(&v));
                break;
            }
            case OP_CPU_LOAD:
            {
                VmValue v; v.type = VM_INT; v.as.integer = nwf_cpu_load();
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_GPU_LOAD:
            {
                VmValue v; v.type = VM_INT; v.as.integer = nwf_gpu_load();
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_CPU_NAME:
            {
                static char name[64];
                VmValue v; nwf_cpu_name(name); v.type = VM_STRING;
                v.as.string = name; v.string_length = 0;
                while (name[v.string_length]) v.string_length++;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_GPU_NAME:
            {
                static char name[96];
                VmValue v; nwf_gpu_name(name, sizeof(name)); v.type = VM_STRING;
                v.as.string = name; v.string_length = 0;
                while (name[v.string_length]) v.string_length++;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_DDR_TYPE:
            {
                static char name[40];
                VmValue v; nwf_ddr_name(name, sizeof(name)); v.type = VM_STRING;
                v.as.string = name; v.string_length = 0;
                while (name[v.string_length]) v.string_length++;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_CURSOR:
            {
                VmValue y;
                VmValue x;
                if (!vm_pop(&vm, &y)) return -1;
                if (!vm_pop(&vm, &x)) return -1;
                graphics_begin();
                if (!vm_window_active)
                    fb_draw_cursor(vm_to_int(&x), vm_to_int(&y));
                break;
            }
            case OP_FS_CREATE:
            {
                char name[256];
                VmValue v;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                v.type = VM_INT; v.as.integer = nwf_fs_create(name);
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_MKDIR:
            {
                char name[256];
                VmValue v;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                v.type = VM_INT; v.as.integer = nwf_fs_mkdir(name);
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_DELETE:
            {
                char name[256];
                VmValue v;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                v.type = VM_INT; v.as.integer = nwf_fs_delete(name);
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_WRITE:
            {
                char name[256];
                char text[VM_FILE_BUF_SIZE];
                VmValue v;
                if (!vm_pop_string(&vm, text, sizeof(text))) return -1;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                v.type = VM_INT; v.as.integer = nwf_fs_write(name, text);
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_READ_TEXT:
            {
                char name[256];
                VmValue v;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                vm_file_buf[0] = '\0';
                (void)nwf_fs_read(name, vm_file_buf, VM_FILE_BUF_SIZE);
                v.type = VM_STRING;
                v.as.string = vm_file_buf;
                {
                    unsigned int sl=0; while(vm_file_buf[sl]) sl++; v.string_length = sl;
                }
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_ETC_PATH:
            {
                /* normalize/ensure etc dir path exists; returns path */
                char path[256];
                VmValue v;
                if (!vm_pop_string(&vm, path, sizeof(path))) return -1;
                /* ensure directories exist by creating a temp marker via fs_write_binary_path trick: create dir path */
                {
                    char tmp[300];
                    int p = 0;
                    while (path[p] && p < 280) { tmp[p] = path[p]; p++; }
                    if (p > 0 && tmp[p-1] != '/') tmp[p++] = '/';
                    tmp[p] = '\0';
                    /* create dirs by writing then deleting a marker */
                    {
                        char marker[320];
                        int m = 0; int i = 0;
                        while (tmp[i] && m < 300) marker[m++] = tmp[i++];
                        marker[m] = '\0';
                        /* append .keep */
                        const char* k = ".keep"; while (*k && m < 318) marker[m++] = *k++; marker[m] = '\0';
                        (void)fs_write_binary_path(marker, (const unsigned char*)"", 0);
                    }
                }
                v.type = VM_STRING;
                /* return the original path */
                {
                    static char etc_buf[256];
                    int i=0; while(path[i] && i<255){etc_buf[i]=path[i];i++;} etc_buf[i]='\0';
                    v.as.string = etc_buf;
                    v.string_length = (unsigned int)i;
                }
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_ETC_FILE:
            {
                /* (name, base) -> full path string; ensure base dir exists */
                char base[256];
                char name[256];
                static char out[320];
                VmValue v;
                if (!vm_pop_string(&vm, base, sizeof(base))) return -1;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                int p = 0;
                for (int i=0; base[i] && p < 300; i++) out[p++] = base[i];
                if (p > 0 && out[p-1] != '/') out[p++] = '/';
                for (int i=0; name[i] && p < 318; i++) out[p++] = name[i];
                out[p] = '\0';
                /* ensure base dir exists */
                {
                    char marker[340];
                    int m=0; for(int i=0;base[i]&&m<300;i++) marker[m++]=base[i];
                    if (m>0 && marker[m-1] != '/') marker[m++]='/';
                    const char* k=".keep"; while(*k && m<338) marker[m++]=*k++; marker[m]='\0';
                    (void)fs_write_binary_path(marker, (const unsigned char*)"", 0);
                }
                v.type = VM_STRING; v.as.string = out; v.string_length = (unsigned int)p;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_MKDIR_P:
            {
                char path[256];
                VmValue v;
                if (!vm_pop_string(&vm, path, sizeof(path))) return -1;
                /* create marker to force dir creation */
                {
                    char marker[320];
                    int m=0; for(int i=0; path[i] && m<300; i++) marker[m++]=path[i];
                    if (m>0 && marker[m-1] != '/') marker[m++]='/';
                    const char* k=".keep"; while(*k && m<318) marker[m++]=*k++; marker[m]='\0';
                    (void)fs_write_binary_path(marker,(const unsigned char*)"",0);
                }
                v.type = VM_INT; v.as.integer = 1;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_RENAME:
            {
                char old_name[256];
                char new_name[256];
                VmValue v;
                if (!vm_pop_string(&vm, new_name, sizeof(new_name))) return -1;
                if (!vm_pop_string(&vm, old_name, sizeof(old_name))) return -1;
                v.type = VM_INT;
                v.as.integer = nwf_fs_rename(old_name, new_name);
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_NWO_GUI:
            {
                VmValue idx_val;
                const char* nm = 0;
                int t = 0;
                unsigned int sz = 0;
                int gui = -1;
                if (!vm_pop(&vm, &idx_val)) return -1;
                fs_dir_entry(vm_to_int(&idx_val), &nm, &t, &sz);
                if (nm != 0 && t == 0)
                {
                    const char* dot = 0;
                    const char* q = nm;
                    while (*q) { if (*q == '.') dot = q; q++; }
                    if (dot != 0 &&
                        dot[0] == '.' && dot[1] == 'n' &&
                        dot[2] == 'w' && dot[3] == 'o' &&
                        dot[4] == '\0')
                        gui = nwo_program_is_gui(nm) ? 1 : 0;
                }
                idx_val.type = VM_INT;
                idx_val.as.integer = gui;
                if (!vm_push(&vm, idx_val)) return -1;
                break;
            }
            case OP_RUN_EMBEDDED:
            {
                char name[256];
                VmValue v;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                v.type = VM_INT;
                v.as.integer = desk_active() ? desk_open_file(name, 0)
                                             : nwo_default_window(name, name);
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_TERM_RUN:
            {
                char name[256];
                VmValue v;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                if (desk_active())
                    desk_open_file(name, 0);
                else
                    gui_term_pending_run(name);
                v.type = VM_INT;
                v.as.integer = 1;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_TERM_VIEW:
            {
                VmValue scroll, h, w, y, x;
                if (!vm_pop(&vm, &scroll)) return -1;
                if (!vm_pop(&vm, &h)) return -1;
                if (!vm_pop(&vm, &w)) return -1;
                if (!vm_pop(&vm, &y)) return -1;
                if (!vm_pop(&vm, &x)) return -1;
                gui_term_set_view(vm_to_int(&x), vm_to_int(&y),
                                  vm_to_int(&w), vm_to_int(&h),
                                  vm_to_int(&scroll));
                break;
            }
            case OP_DIALOG_INPUT:
            {
                char initial[256];
                char prompt[256];
                const char* result;
                VmValue v;
                unsigned int n = 0;
                if (!vm_pop_string(&vm, initial, sizeof(initial))) return -1;
                if (!vm_pop_string(&vm, prompt, sizeof(prompt))) return -1;
                result = nwf_dialog_input(prompt, initial);
                while (result[n]) n++;
                v.type = VM_STRING;
                v.string_length = n;
                v.as.string = result;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_FS_PROPS:
            {
                VmValue idx_val;
                if (!vm_pop(&vm, &idx_val)) return -1;
                nwf_fs_props(vm_to_int(&idx_val));
                break;
            }
            case OP_DIALOG_CONFIRM:
            {
                char message[256];
                VmValue v;
                if (!vm_pop_string(&vm, message, sizeof(message))) return -1;
                v.type = VM_INT;
                v.as.integer = nwf_dialog_confirm(message);
                if (!vm_push(&vm, v)) return -1;
                break;
            }

            case OP_GUI_SPAWN:
            {
                VmValue v;
                vm_gui_reset();
                vm_gui_root_active = 1;
                vm_window_active = 1;
                vm_window_dx = 20; vm_window_dy = 40;
                vm_window_dw = vm_gui_root_w; vm_window_dh = vm_gui_root_h;
                v.type = VM_INT; v.as.integer = 0; /* root handle 0 */
                if (!vm_push(&vm, v)) return -1;
                fb_draw_window(vm_window_dx - 4, vm_window_dy - 24,
                               vm_window_dw + 8, vm_window_dh + 28,
                               0x002BA3E6, "2A GUI");
                vm_gui_draw();
                break;
            }
            case OP_GUI_GEOMETRY:
            {
                VmValue h,vw,root; int w,hv;
                if (!vm_pop(&vm, &h)) return -1;
                if (!vm_pop(&vm, &vw)) return -1;
                if (!vm_pop(&vm, &root)) return -1;
                w = vm_to_int(&vw); hv = vm_to_int(&h);
                if (w>0) vm_gui_root_w = w;
                if (hv>0) vm_gui_root_h = hv;
                vm_window_dw = vm_gui_root_w; vm_window_dh = vm_gui_root_h;
                vm_gui_draw();
                break;
            }
            case OP_GUI_BG:
            {
                VmValue c,root;
                if (!vm_pop(&vm, &c)) return -1;
                if (!vm_pop(&vm, &root)) return -1;
                vm_gui_root_bg = (unsigned int)vm_to_int(&c);
                vm_gui_draw();
                break;
            }
            case OP_GUI_RESIZABLE:
            {
                VmValue rh,rw,root;
                if (!vm_pop(&vm, &rh)) return -1;
                if (!vm_pop(&vm, &rw)) return -1;
                if (!vm_pop(&vm, &root)) return -1;
                vm_gui_res_w = vm_to_int(&rw)?1:0;
                vm_gui_res_h = vm_to_int(&rh)?1:0;
                break;
            }
            case OP_GUI_LABEL:
            case OP_GUI_BUTTON:
            case OP_GUI_ENTRY:
            {
                VmValue bg,fg,text,y,x,root; char txt[VM_GUI_TEXT_MAX];
                int id, type = (opcode==OP_GUI_LABEL)?1:(opcode==OP_GUI_BUTTON)?2:3;
                if (!vm_pop(&vm, &bg)) return -1;
                if (!vm_pop(&vm, &fg)) return -1;
                if (!vm_pop_string(&vm, txt, sizeof(txt))) return -1;
                if (!vm_pop(&vm, &y)) return -1;
                if (!vm_pop(&vm, &x)) return -1;
                if (!vm_pop(&vm, &root)) return -1;
                id = vm_gui_alloc(type);
                if (id >= 0) {
                    VmGuiWidget* wg=&vm_gui_widgets[id];
                    wg->x=vm_to_int(&x); wg->y=vm_to_int(&y);
                    wg->fg=(unsigned int)vm_to_int(&fg); wg->bg=(unsigned int)vm_to_int(&bg);
                    vm_gui_strcpy(wg->text, txt, VM_GUI_TEXT_MAX);
                    wg->value[0]=0;
                    if(type==3){ wg->w=160; wg->h=20; if(vm_gui_focus<0) vm_gui_focus=id; }
                    if(type==2){ wg->w=(int)vm_gui_strlen(wg->text)*8+8; wg->h=20; }
                }
                { VmValue v; v.type=VM_INT; v.as.integer=id; if(!vm_push(&vm,v)) return -1; }
                vm_gui_draw();
                break;
            }
            case OP_GUI_DESTROY:
            {
                VmValue h; if(!vm_pop(&vm,&h)) return -1; int id=vm_to_int(&h);
                if(id>0 && id<VM_GUI_MAX_WIDGETS) vm_gui_widgets[id].used=0;
                if(vm_gui_focus==id) vm_gui_focus=-1;
                vm_gui_draw();
                break;
            }
            case OP_GUI_ENTRY_GET:
            {
                VmValue h; if(!vm_pop(&vm,&h)) return -1; int id=vm_to_int(&h);
                (void)id;
                vm_gui_draw();
                break;
            }
            case OP_GUI_ENTRY_SCAN:
            {
                VmValue h,v; if(!vm_pop(&vm,&h)) return -1; int id=vm_to_int(&h);
                v.type=VM_STRING; v.string_length=0; v.as.string="";
                if(id>0 && id<VM_GUI_MAX_WIDGETS && vm_gui_widgets[id].used){
                    v.as.string = vm_gui_widgets[id].value;
                    v.string_length = (unsigned int)vm_gui_strlen(vm_gui_widgets[id].value);
                }
                if(!vm_push(&vm,v)) return -1;
                break;
            }
            case OP_GUI_ON_ENTER:
            {
                VmValue f,h; if(!vm_pop(&vm,&f)) return -1; if(!vm_pop(&vm,&h)) return -1;
                int id=vm_to_int(&h); int fn=vm_to_int(&f);
                if(id>0 && id<VM_GUI_MAX_WIDGETS && vm_gui_widgets[id].used) vm_gui_widgets[id].enter_func=fn;
                break;
            }
            case OP_GUI_IMAGE:
            {
                VmValue visible, y, x, src, parent;
                char path[128];
                int id;
                unsigned int iw = 0, ih = 0;

                if (!vm_pop(&vm, &visible)) return -1;
                if (!vm_pop(&vm, &y)) return -1;
                if (!vm_pop(&vm, &x)) return -1;
                if (!vm_pop_string(&vm, path, sizeof(path))) return -1;
                if (!vm_pop(&vm, &parent)) return -1;
                (void)parent;

                id = vm_gui_alloc(4);
                if (id >= 0)
                {
                    VmGuiWidget* wg = &vm_gui_widgets[id];
                    wg->x = vm_to_int(&x);
                    wg->y = vm_to_int(&y);
                    wg->visible = vm_to_int(&visible) ? 1 : 0;
                    vm_gui_strcpy(wg->path, path, (int)sizeof(wg->path));

                    if (vm_image_decode_file(path, vm_image_pixels,
                                             NW_IMAGE_MAX_WIDTH * NW_IMAGE_MAX_HEIGHT,
                                             &iw, &ih) == 0)
                    {
                        vm_image_fit(vm_gui_img_pixels[id], VM_GUI_IMG_MAX_DIM,
                                     vm_image_pixels, iw, ih, &iw, &ih);
                        wg->img_w = (int)iw;
                        wg->img_h = (int)ih;
                        wg->w = (int)iw;
                        wg->h = (int)ih;
                    }
                    else
                    {
                        /* Missing file: let the program draw its own fallback. */
                        wg->used = 0;
                        id = -1;
                    }
                }

                { VmValue v; v.type = VM_INT; v.as.integer = id; if (!vm_push(&vm, v)) return -1; }
                vm_gui_draw();
                break;
            }
            case OP_IMAGE_DRAW:
            {
                VmValue height, width, y, x, src;
                char path[128];
                unsigned int iw = 0, ih = 0;
                int result = 0;

                if (!vm_pop(&vm, &height)) return -1;
                if (!vm_pop(&vm, &width)) return -1;
                if (!vm_pop(&vm, &y)) return -1;
                if (!vm_pop(&vm, &x)) return -1;
                if (!vm_pop_string(&vm, path, sizeof(path))) return -1;

                uint16_t* img = vm_image_decode_file_cached(path, &iw, &ih);
                if (img)
                {
                    int dw = vm_to_int(&width);
                    int dh = vm_to_int(&height);
                    int px = vm_to_int(&x);
                    int py = vm_to_int(&y);

                    graphics_begin();
                    if (dw <= 0) dw = (int)iw;
                    if (dh <= 0) dh = (int)ih;
                    if (dw > (int)NW_IMAGE_MAX_WIDTH) dw = (int)NW_IMAGE_MAX_WIDTH;
                    if (dh > (int)NW_IMAGE_MAX_HEIGHT) dh = (int)NW_IMAGE_MAX_HEIGHT;

                    if (dw == (int)iw && dh == (int)ih)
                    {
                        fb_draw_image_transparent(px, py, img, (int)iw, (int)ih);
                    }
                    else
                    {
                        vm_image_resize(vm_image_scaled, (unsigned int)dw, (unsigned int)dh,
                                        img, iw, ih);
                        fb_draw_image_transparent(px, py, vm_image_scaled, dw, dh);
                    }
                    result = 1;
                }

                { VmValue v; v.type = VM_INT; v.as.integer = result; if (!vm_push(&vm, v)) return -1; }
                break;
            }
            case OP_GR_SAVE_PNG:
            case OP_GR_SAVE_JPG:
            {
                VmValue path_val, h_val, w_val, y_val, x_val;
                char path[256];
                char full_path[256];
                const char* cwd;
                unsigned int encoded_size = 0;
                int result = 0;
                int x, y;
                unsigned int w, h;

                if (!vm_pop_string(&vm, path, sizeof(path)) ||
                    !vm_pop(&vm, &h_val) || !vm_pop(&vm, &w_val) ||
                    !vm_pop(&vm, &y_val) || !vm_pop(&vm, &x_val))
                    return -1;

                x = vm_to_int(&x_val);
                y = vm_to_int(&y_val);
                w = (unsigned int)vm_to_int(&w_val);
                h = (unsigned int)vm_to_int(&h_val);

                if (w == 0) w = VM_SAVE_W;
                if (h == 0) h = VM_SAVE_H;
                if (w > VM_SAVE_W) w = VM_SAVE_W;
                if (h > VM_SAVE_H) h = VM_SAVE_H;
                if (x < 0) x = 0;
                if (y < 0) y = 0;

                /* Relative save names are resolved from the caller's current
                 * directory. Absolute and drive-qualified paths stay unchanged. */
                if (path[0] == '/' ||
                    ((((path[0] >= 'A' && path[0] <= 'Z') ||
                       (path[0] >= 'a' && path[0] <= 'z')) &&
                      path[1] == ':')))
                {
                    unsigned int i = 0;
                    while (path[i] && i < sizeof(full_path) - 1)
                    {
                        full_path[i] = path[i];
                        i++;
                    }
                    full_path[i] = '\0';
                    if (path[i] != '\0')
                        full_path[0] = '\0';
                }
                else
                {
                    unsigned int i = 0, j = 0;
                    cwd = fs_current_path();
                    if (!cwd) cwd = "/";
                    while (cwd[i] && i < sizeof(full_path) - 2)
                    {
                        full_path[i] = cwd[i];
                        i++;
                    }
                    if (i > 0 && full_path[i - 1] != '/')
                        full_path[i++] = '/';
                    while (path[j] && i < sizeof(full_path) - 1)
                        full_path[i++] = path[j++];
                    full_path[i] = '\0';
                    if (path[j] != '\0')
                        full_path[0] = '\0';
                }

                if (full_path[0] && fb_read_rgb(x, y, w, h, vm_save_rgb))
                {
                    int ok = (opcode == OP_GR_SAVE_PNG)
                        ? nw_png_encode_rgb(vm_save_rgb, w, h, vm_save_out,
                                            sizeof(vm_save_out), &encoded_size)
                        : nw_jpeg_encode_rgb(vm_save_rgb, w, h, vm_save_out,
                                              sizeof(vm_save_out), &encoded_size);
                    if (ok)
                        result = fs_write_binary_path(full_path, vm_save_out, encoded_size);
                }

                { VmValue v; v.type = VM_INT; v.as.integer = result; if (!vm_push(&vm, v)) return -1; }
                break;
            }
            case OP_GR_LOAD_IMAGE:
            {
                /* GrLoadImage(x, y, w, h, path): decode PNG/JPG and fit to box. */
                VmValue path_val, h_val, w_val, y_val, x_val;
                char path[256];
                unsigned int iw = 0, ih = 0, dw, dh;
                uint16_t* img;
                int bx, by, bw, bh, px, py, result = 0;

                if (!vm_pop_string(&vm, path, sizeof(path)) ||
                    !vm_pop(&vm, &h_val) || !vm_pop(&vm, &w_val) ||
                    !vm_pop(&vm, &y_val) || !vm_pop(&vm, &x_val))
                    return -1;

                bx = vm_to_int(&x_val);
                by = vm_to_int(&y_val);
                bw = vm_to_int(&w_val);
                bh = vm_to_int(&h_val);
                img = vm_image_decode_file_cached(path, &iw, &ih);
                if (img && bw > 0 && bh > 0 && iw > 0 && ih > 0)
                {
                    if ((uint64_t)iw * (unsigned int)bh >
                        (uint64_t)ih * (unsigned int)bw)
                    {
                        dw = (unsigned int)bw;
                        dh = (unsigned int)(((uint64_t)ih * (unsigned int)bw) / iw);
                    }
                    else
                    {
                        dh = (unsigned int)bh;
                        dw = (unsigned int)(((uint64_t)iw * (unsigned int)bh) / ih);
                    }
                    if (dw == 0) dw = 1;
                    if (dh == 0) dh = 1;
                    px = bx + ((int)bw - (int)dw) / 2;
                    py = by + ((int)bh - (int)dh) / 2;

                    graphics_begin();
                    fb_draw_rect(bx, by, bw, bh, 0x00FFFFFF);
                    if (dw == iw && dh == ih)
                        fb_draw_image_transparent(px, py, img, (int)dw, (int)dh);
                    else if (dw <= NW_IMAGE_MAX_WIDTH && dh <= NW_IMAGE_MAX_HEIGHT)
                    {
                        vm_image_resize(vm_image_scaled, dw, dh, img, iw, ih);
                        fb_draw_image_transparent(px, py, vm_image_scaled,
                                                  (int)dw, (int)dh);
                    }
                    result = 1;
                }

                { VmValue v; v.type = VM_INT; v.as.integer = result; if (!vm_push(&vm, v)) return -1; }
                break;
            }
            case OP_GR_INPUT:
            {
                /* GrInput(x, y, w, prompt): graphics-mode path/filename prompt. */
                VmValue prompt_val, w_val, y_val, x_val;
                char prompt[128], out[256];
                char* dst;
                VmValue v;
                int n = 0;

                if (!vm_pop_string(&vm, prompt, sizeof(prompt)) ||
                    !vm_pop(&vm, &w_val) || !vm_pop(&vm, &y_val) ||
                    !vm_pop(&vm, &x_val))
                    return -1;

                vm_hc_input_read(vm_to_int(&x_val), vm_to_int(&y_val),
                                 vm_to_int(&w_val), prompt, out, sizeof(out));

                dst = hc_tmpstr();
                while (out[n] && n < NWO_INPUT_SIZE - 1)
                {
                    dst[n] = out[n];
                    n++;
                }
                dst[n] = '\0';
                v.type = VM_STRING;
                v.as.string = dst;
                v.string_length = (unsigned int)n;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_GR_CURSOR:
            {
                /* GrCursor(x, y): flicker-free backbuffer cursor. */
                VmValue y_val, x_val;
                if (!vm_pop(&vm, &y_val) || !vm_pop(&vm, &x_val)) return -1;
                fb_cursor_draw_back(vm_to_int(&x_val), vm_to_int(&y_val));
                /* every builtin leaves a result: the compiler pops it */
                { VmValue v; v.type = VM_INT; v.string_length = 0; v.as.integer = 0;
                  if (!vm_push(&vm, v)) return -1; }
                break;
            }
            case OP_STR_ENDS:
            {
                /* StrEnds(s, suffix): case-insensitive suffix match. */
                VmValue suffix_val, str_val, r;
                char str[256], suffix[64];
                unsigned int sl, el;
                int match = 0, i;

                if (!vm_pop_string(&vm, suffix, sizeof(suffix)) ||
                    !vm_pop_string(&vm, str, sizeof(str)))
                    return -1;

                sl = (unsigned int)strlen(str);
                el = (unsigned int)strlen(suffix);
                if (el > 0 && sl >= el)
                {
                    match = 1;
                    for (i = 0; i < (int)el; i++)
                    {
                        int ca = (unsigned char)str[sl - el + i];
                        int cb = (unsigned char)suffix[i];
                        if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
                        if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
                        if (ca != cb) { match = 0; break; }
                    }
                }
                r.type = VM_INT;
                r.string_length = 0;
                r.as.integer = match;
                if (!vm_push(&vm, r)) return -1;
                break;
            }
            case OP_DISK_COUNT:
            {
                VmValue v;
                v.type = VM_INT;
                v.as.integer = nwf_disk_count();
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_DISK_MODEL:
            {
                VmValue idx, v;
                if (!vm_pop(&vm, &idx)) return -1;
                v.type = VM_STRING;
                v.as.string = nwf_disk_model(vm_to_int(&idx));
                v.string_length = 0;
                while (v.as.string && v.as.string[v.string_length] && v.string_length < NWO_INPUT_SIZE - 1)
                    v.string_length++;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_DISK_LETTER:
            case OP_DISK_TOTAL_MB:
            case OP_DISK_USED_PCT:
            case OP_DISK_FREE_MB:
            case OP_DISK_HAS_FS:
            case OP_DRIVE_ENTER:
            {
                VmValue idx, v;
                int n, result = 0;

                if (!vm_pop(&vm, &idx)) return -1;
                n = vm_to_int(&idx);

                if (opcode == OP_DISK_LETTER) result = nwf_disk_letter(n);
                else if (opcode == OP_DISK_TOTAL_MB) result = (int)nwf_disk_total_mb(n);
                else if (opcode == OP_DISK_USED_PCT) result = nwf_disk_used_percent(n);
                else if (opcode == OP_DISK_FREE_MB) result = (int)nwf_disk_free_mb(n);
                else if (opcode == OP_DISK_HAS_FS) result = nwf_disk_has_fs(n) ? 1 : 0;
                else result = nwf_disk_change(n);

                v.type = VM_INT;
                v.as.integer = result;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_BUF_CLEAR:
                vm_file_len = 0;
                vm_file_buf[0] = '\0';
                break;
            case OP_BUF_LEN:
            {
                VmValue v; v.type = VM_INT; v.as.integer = vm_file_len;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_BUF_PUT:
            {
                VmValue v;
                int ch;
                if (!vm_pop(&vm, &v)) return -1;
                ch = vm_to_int(&v);
                if (ch < 0) ch = 0;
                if (ch > 255) ch = 255;
                if (vm_file_len < VM_FILE_BUF_SIZE - 1)
                {
                    vm_file_buf[vm_file_len++] = (char)ch;
                    vm_file_buf[vm_file_len] = '\0';
                }
                break;
            }
            case OP_BUF_BACK:
                if (vm_file_len > 0)
                {
                    vm_file_len--;
                    vm_file_buf[vm_file_len] = '\0';
                }
                break;
            case OP_BUF_TEXT:
            {
                VmValue v;
                v.type = VM_STRING;
                v.string_length = (unsigned int)vm_file_len;
                v.as.string = vm_file_buf;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_BUF_LOAD:
            {
                char name[256];
                VmValue v;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                vm_file_len = 0;
                vm_file_buf[0] = '\0';
                nwf_fs_read(name, vm_file_buf, VM_FILE_BUF_SIZE);
                while (vm_file_len < VM_FILE_BUF_SIZE - 1 &&
                       vm_file_buf[vm_file_len] != '\0')
                    vm_file_len++;
                v.type = VM_INT; v.as.integer = vm_file_len;
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_BUF_SAVE:
            {
                char name[256];
                VmValue v;
                if (!vm_pop_string(&vm, name, sizeof(name))) return -1;
                v.type = VM_INT; v.as.integer = nwf_fs_write(name, vm_file_buf);
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_POLLKEY:
            {
                VmValue v;
                v.type = VM_INT;
                v.as.integer = keyboard_pollkey();
                if (vm_cancel_enabled && v.as.integer == 3)
                {
                    vm_cancel_requested = 1;
                    v.as.integer = 0;
                }
                if (!vm_push(&vm, v)) return -1;
                break;
            }
            case OP_ADD:
            case OP_SUB:
            case OP_MUL:
            case OP_DIV:
            case OP_MOD:
            case OP_BIT_AND_BIN:
            case OP_BIT_OR_BIN:
            case OP_BIT_XOR_BIN:
            case OP_SHL:
            case OP_SHR:

                if (!vm_binary_arithmetic(
                        &vm,
                        opcode))
                {
                    return -1;
                }
                break;

            case OP_EQ:
            case OP_NEQ:
            case OP_LT:
            case OP_GT:
            case OP_LTE:
            case OP_GTE:

                if (!vm_compare(
                        &vm,
                        opcode))
                {
                    return -1;
                }

                break;

            case OP_AND:
            case OP_OR:
            {
                VmValue right;
                VmValue left;
                VmValue result;

                if (!vm_pop(&vm, &right))
                    return -1;
                if (!vm_pop(&vm, &left))
                    return -1;

                result.type = VM_INT;
                result.string_length = 0;

                if (opcode == OP_AND)
                    result.as.integer = vm_to_int(&left) && vm_to_int(&right);
                else
                    result.as.integer = vm_to_int(&left) || vm_to_int(&right);

                if (!vm_push(&vm, result))
                    return -1;

                break;
            }

            case OP_NOT:
            {
                VmValue value;
                VmValue result;

                if (!vm_pop(&vm, &value))
                    return -1;

                result.type = VM_INT;
                result.string_length = 0;
                result.as.integer = !vm_to_int(&value);

                if (!vm_push(&vm, result))
                    return -1;

                break;
            }

            case OP_BIT_NOT:
            {
                VmValue value;
                VmValue result;

                if (!vm_pop(&vm, &value))
                    return -1;

                result.type = (value.type == VM_UINT) ? VM_UINT : VM_INT;
                result.string_length = 0;
                result.as.character = ~(unsigned int)vm_to_int(&value);

                if (!vm_push(&vm, result))
                    return -1;

                break;
            }

            case OP_VOLATILE:
                __asm__ volatile ("" : : : "memory");
                break;

            case OP_LOW_OUT8:
            case OP_LOW_OUT16:
            case OP_LOW_OUT32:
            {
                VmValue port;
                VmValue value;

                if (!vm_pop(&vm, &value))
                    return -1;
                if (!vm_pop(&vm, &port))
                    return -1;

                if (opcode == OP_LOW_OUT8)
                    port_outb((unsigned short)vm_to_int(&port),
                              (unsigned char)vm_to_int(&value));
                else if (opcode == OP_LOW_OUT16)
                    port_outw((unsigned short)vm_to_int(&port),
                              (unsigned short)vm_to_int(&value));
                else
                    port_outl((unsigned short)vm_to_int(&port),
                              (unsigned int)vm_to_int(&value));
                break;
            }

            case OP_LOW_IN8:
            case OP_LOW_IN16:
            case OP_LOW_IN32:
            {
                VmValue port;
                VmValue result;

                if (!vm_pop(&vm, &port))
                    return -1;

                result.type = VM_INT;
                result.string_length = 0;

                if (opcode == OP_LOW_IN8)
                    result.as.integer =
                        (int)port_inb((unsigned short)vm_to_int(&port));
                else if (opcode == OP_LOW_IN16)
                    result.as.integer =
                        (int)port_inw((unsigned short)vm_to_int(&port));
                else
                    result.as.integer =
                        (int)port_inl((unsigned short)vm_to_int(&port));

                if (!vm_push(&vm, result))
                    return -1;
                break;
            }

            case OP_LOW_MEM_WRITE8:
            case OP_LOW_MEM_WRITE16:
            case OP_LOW_MEM_WRITE32:
            {
                VmValue addr;
                VmValue value;

                if (!vm_pop(&vm, &value))
                    return -1;
                if (!vm_pop(&vm, &addr))
                    return -1;

                if (opcode == OP_LOW_MEM_WRITE8)
                    *(volatile unsigned char*)(unsigned long)
                        vm_to_int(&addr) =
                        (unsigned char)vm_to_int(&value);
                else if (opcode == OP_LOW_MEM_WRITE16)
                    *(volatile unsigned short*)(unsigned long)
                        vm_to_int(&addr) =
                        (unsigned short)vm_to_int(&value);
                else
                    *(volatile unsigned int*)(unsigned long)
                        vm_to_int(&addr) =
                        (unsigned int)vm_to_int(&value);
                break;
            }

            case OP_LOW_MEM_READ8:
            case OP_LOW_MEM_READ16:
            case OP_LOW_MEM_READ32:
            {
                VmValue addr;
                VmValue result;

                if (!vm_pop(&vm, &addr))
                    return -1;

                result.type = VM_INT;
                result.string_length = 0;

                if (opcode == OP_LOW_MEM_READ8)
                    result.as.integer =
                        (int)*(volatile unsigned char*)(unsigned long)
                        vm_to_int(&addr);
                else if (opcode == OP_LOW_MEM_READ16)
                    result.as.integer =
                        (int)*(volatile unsigned short*)(unsigned long)
                        vm_to_int(&addr);
                else
                    result.as.integer =
                        (int)*(volatile unsigned int*)(unsigned long)
                        vm_to_int(&addr);

                if (!vm_push(&vm, result))
                    return -1;
                break;
            }

            case OP_LOW_CLI:
                __asm__ volatile ("cli" : : : "memory");
                break;

            case OP_LOW_STI:
                __asm__ volatile ("sti" : : : "memory");
                break;

            case OP_STRCMP:
            {
                VmValue right;
                VmValue left;
                VmValue result;

                if (!vm_pop(&vm, &right))
                    return -1;

                if (!vm_pop(&vm, &left))
                    return -1;

                result.type = VM_INT;
                result.string_length = 0;
                result.as.integer =
                    vm_string_compare(&left, &right);

                if (!vm_push(&vm, result))
                    return -1;

                break;
            }

            case OP_STRNCMP:
            {
                VmValue count;
                VmValue right;
                VmValue left;
                VmValue result;

                if (!vm_pop(&vm, &count))
                    return -1;

                if (!vm_pop(&vm, &right))
                    return -1;

                if (!vm_pop(&vm, &left))
                    return -1;

                result.type = VM_INT;
                result.string_length = 0;
                result.as.integer =
                    vm_string_compare_n(
                        &left,
                        &right,
                        vm_to_int(&count));

                if (!vm_push(&vm, result))
                    return -1;

                break;
            }

            case OP_OUT:
            {
                VmValue value;

                if (!vm_pop(
                        &vm,
                        &value))
                {
                    return -1;
                }

                vm_output(&value);

                break;
            }
            case OP_OUT_ENDL:
                putchar_os('\n');
                break;

            case OP_IN:
            {
                char buffer[NWO_INPUT_SIZE];

                int result = 0;
                int sign = 1;
                int i = 0;

                VmValue value;

                print("> ");

                read_line(
                    buffer,
                    NWO_INPUT_SIZE);

                if (buffer[0] == '-')
                {
                    sign = -1;
                    i = 1;
                }

                while (buffer[i] >= '0' &&
                       buffer[i] <= '9')
                {
                    result =
                        result * 10 +
                        (buffer[i] - '0');

                    i++;
                }

                value.type =
                    VM_INT;

                value.as.integer =
                    result * sign;

                if (!vm_push(
                        &vm,
                        value))
                {
                    return -1;
                }

                break;
            }

            case OP_IN_STORE:
            {
                unsigned int slot;
                char buffer[NWO_INPUT_SIZE];
                VmVariable* variable;

                if (!vm_read_u32(&vm, &slot))
                    return -1;

                if (slot >= NWO_VARIABLES)
                {
                    print("[NWO VM] Invalid variable slot.\n");
                    return -1;
                }

                read_line(buffer, NWO_INPUT_SIZE);

                if (!vm.variables[slot].active)
                {
                    if (!vm_bind_slot(&vm, slot))
                        return -1;

                    vm.variables[slot].declared_type = 1;
                }

                variable = &vm.variables[slot];

                if (vm_type_base(variable->declared_type) == 7 ||
                    variable->is_array)
                {
                    unsigned int length = 0;

                    while (buffer[length] != '\0' &&
                           length < NWO_INPUT_SIZE - 1)
                    {
                        vm_string_storage[slot][length] =
                            buffer[length];
                        length++;
                    }

                    vm_string_storage[slot][length] = '\0';

                    variable->value.type = VM_STRING;
                    variable->value.string_length = length;
                    variable->value.as.string =
                        vm_string_storage[slot];
                }
                else
                {
                    int result = 0;
                    int sign = 1;
                    int pos = 0;

                    if (buffer[0] == '-')
                    {
                        sign = -1;
                        pos = 1;
                    }

                    while (buffer[pos] >= '0' &&
                           buffer[pos] <= '9')
                    {
                        result = result * 10 +
                            (buffer[pos] - '0');
                        pos++;
                    }

                    variable->value.type = VM_INT;
                    variable->value.string_length = 0;
                    variable->value.as.integer =
                        result * sign;
                }

                break;
            }

            case OP_LINE_IN:
            {
                unsigned int count;
                unsigned int item;

                static char line_storage[NWO_INPUT_SIZE];

                if (!vm_read_u32(&vm, &count))
                {
                    return -1;
                }

                for (item = 0;
                     item < count;
                     item++)
                {
                    unsigned int slot;
                    VmVariable* variable;

                    if (!vm_read_u32(&vm, &slot))
                        return -1;

                    if (slot >= NWO_VARIABLES)
                    {
                        print("[NWO VM] Invalid variable slot.\n");
                        return -1;
                    }

                    read_line(
                        line_storage,
                        NWO_INPUT_SIZE);

                    if (!vm.variables[slot].active)
                    {
                        if (!vm_bind_slot(&vm, slot))
                            return -1;

                        vm.variables[slot].declared_type = 7;
                    }

                    variable = &vm.variables[slot];

                    variable->value.type =
                        VM_STRING;

                    {
                        unsigned int length = 0;

                        while (line_storage[length] != '\0' &&
                               length < NWO_INPUT_SIZE - 1)
                        {
                            length++;
                        }

                        variable->value.string_length =
                            length;
                    }

                    variable->value.as.string =
                        line_storage;
                }

                break;
            }
            case OP_RECT:
            {
                VmValue color;
                VmValue height;
                VmValue width;
                VmValue y;
                VmValue x;

                if (!vm_pop(&vm, &color))
                    return -1;

                if (!vm_pop(&vm, &height))
                    return -1;

                if (!vm_pop(&vm, &width))
                    return -1;

                if (!vm_pop(&vm, &y))
                    return -1;

                if (!vm_pop(&vm, &x))
                    return -1;

                graphics_begin();

                fb_draw_rect(
                    vm_to_int(&x),
                    vm_to_int(&y),
                    vm_to_int(&width),
                    vm_to_int(&height),
                    (unsigned int)vm_to_int(&color));

                break;
            }

            case OP_SHI:
            case OP_SHS:
            {
                VmValue sop, sarg;
                VmValue res;

                if (!vm_pop(&vm, &sarg)) return -1;
                if (!vm_pop(&vm, &sop)) return -1;

                if (opcode == OP_SHI)
                {
                    res.type = VM_INT;
                    res.string_length = 0;
                    int code = vm_to_int(&sop);
                    res.as.integer = code >= 100
                        ? desk_shi(code, vm_to_int(&sarg))
                        : gui_term_shi(code, vm_to_int(&sarg));
                }
                else
                {
                    int code = vm_to_int(&sop);
                    const char* str = code >= 100
                        ? desk_shs(code, vm_to_int(&sarg))
                        : gui_term_shs(code, vm_to_int(&sarg));
                    unsigned int n = 0;

                    while (str[n]) n++;
                    res.type = VM_STRING;
                    res.string_length = n;
                    res.as.string = str;
                }

                if (!vm_push(&vm, res)) return -1;
                break;
            }

            case OP_CIRCLE:
            case OP_GRADIENT:
            case OP_RGRAD:
            case OP_GLASS:
            case OP_ORB:
            case OP_ELLIPSE:
            case OP_BUBBLE:
            {
                VmValue a[8];
                int n = (opcode == OP_CIRCLE)   ? 4 :
                        (opcode == OP_GRADIENT) ? 6 :
                        (opcode == OP_RGRAD)    ? 7 :
                        (opcode == OP_GLASS)    ? 7 :
                        (opcode == OP_ELLIPSE)  ? 7 : 4;
                int k;

                for (k = n - 1; k >= 0; k--)
                    if (!vm_pop(&vm, &a[k]))
                        return -1;

                graphics_begin();

                if (opcode == OP_CIRCLE)
                {
                    int cx = vm_to_int(&a[0]);
                    int cy = vm_to_int(&a[1]);
                    int r = vm_to_int(&a[2]);
                    unsigned int color = (unsigned int)vm_to_int(&a[3]);
                    fb_draw_ellipse(cx - r, cy - r, r * 2, r * 2,
                                    color, color, 255);
                }
                else if (opcode == OP_GRADIENT)
                    fb_draw_gradient(vm_to_int(&a[0]), vm_to_int(&a[1]),
                                     vm_to_int(&a[2]), vm_to_int(&a[3]),
                                     (unsigned int)vm_to_int(&a[4]),
                                     (unsigned int)vm_to_int(&a[5]));
                else if (opcode == OP_RGRAD)
                    fb_draw_rgrad(vm_to_int(&a[0]), vm_to_int(&a[1]),
                                  vm_to_int(&a[2]), vm_to_int(&a[3]),
                                  vm_to_int(&a[4]),
                                  (unsigned int)vm_to_int(&a[5]),
                                  (unsigned int)vm_to_int(&a[6]));
                else if (opcode == OP_GLASS)
                    fb_draw_glass(vm_to_int(&a[0]), vm_to_int(&a[1]),
                                  vm_to_int(&a[2]), vm_to_int(&a[3]),
                                  vm_to_int(&a[4]),
                                  (unsigned int)vm_to_int(&a[5]),
                                  vm_to_int(&a[6]));
                else if (opcode == OP_ELLIPSE)
                    fb_draw_ellipse(vm_to_int(&a[0]), vm_to_int(&a[1]),
                                    vm_to_int(&a[2]), vm_to_int(&a[3]),
                                    (unsigned int)vm_to_int(&a[4]),
                                    (unsigned int)vm_to_int(&a[5]),
                                    vm_to_int(&a[6]));
                else if (opcode == OP_BUBBLE)
                    fb_draw_bubble(vm_to_int(&a[0]), vm_to_int(&a[1]),
                                   vm_to_int(&a[2]), vm_to_int(&a[3]));
                else
                    fb_draw_orb(vm_to_int(&a[0]), vm_to_int(&a[1]),
                                vm_to_int(&a[2]),
                                (unsigned int)vm_to_int(&a[3]));

                break;
            }

            case OP_DRAW_FRAME:
            {
                VmValue color;
                VmValue height;
                VmValue width;
                VmValue y;
                VmValue x;

                if (!vm_pop(&vm, &color))
                    return -1;
                if (!vm_pop(&vm, &height))
                    return -1;
                if (!vm_pop(&vm, &width))
                    return -1;
                if (!vm_pop(&vm, &y))
                    return -1;
                if (!vm_pop(&vm, &x))
                    return -1;

                graphics_begin();

                fb_draw_frame(
                    vm_to_int(&x),
                    vm_to_int(&y),
                    vm_to_int(&width),
                    vm_to_int(&height),
                    (unsigned int)vm_to_int(&color));

                break;
            }

            case OP_DRAW_CUBE:
            {
                VmValue color;
                VmValue size;

                if (!vm_pop(&vm, &color))
                    return -1;
                if (!vm_pop(&vm, &size))
                    return -1;

                (void)size;

                graphics_begin();
                fb_draw_cube_default((unsigned int)vm_to_int(&color));

                break;
            }

            /* ---- 3D / geometry primitives ---- */
            case OP_DRAW_LINE:
            {
                VmValue color, y2, x2, y, x;
                if (!vm_pop(&vm, &color) || !vm_pop(&vm, &y2) ||
                    !vm_pop(&vm, &x2) || !vm_pop(&vm, &y) ||
                    !vm_pop(&vm, &x)) return -1;
                graphics_begin();
                fb_draw_line(vm_to_int(&x), vm_to_int(&y),
                             vm_to_int(&x2), vm_to_int(&y2),
                             (unsigned int)vm_to_int(&color));
                break;
            }
            case OP_GFX3D:
            {
                unsigned char sub;
                VmValue v;
                int a[10];
                int n, k;

                if (!vm_read_u8(&vm, &sub)) return -1;

                if (sub == G3D_CHR)
                {
                    static char chr[8][2];
                    static int next = 0;
                    VmValue s;
                    if (!vm_pop(&vm, &v)) return -1;
                    next = (next + 1) & 7;
                    chr[next][0] = (char)vm_to_int(&v);
                    chr[next][1] = '\0';
                    s.type = VM_STRING;
                    s.as.string = chr[next];
                    s.string_length = chr[next][0] ? 1 : 0;
                    if (!vm_push(&vm, s)) return -1;
                    break;
                }

                if (sub == G3D_ARGSTR)
                {
                    VmValue s;
                    int i;
                    unsigned int len = 0;
                    if (!vm_pop(&vm, &v)) return -1;
                    i = vm_to_int(&v);
                    s.type = VM_STRING;
                    s.as.string = (i >= 0 && i < vm_argc) ? vm_args[i] : "";
                    while (s.as.string[len]) len++;
                    s.string_length = len;
                    if (!vm_push(&vm, s)) return -1;
                    break;
                }

                if (sub >= G3D_APP_FIRST)
                {
                    if (!vm_app_op(&vm, sub)) return -1;
                    break;
                }

                if (sub >= G3D_KEYDOWN)
                {
                    VmValue r;
                    int result = 0;

                    if (sub == G3D_ARGC)
                        result = vm_argc;
                    else if (sub == G3D_TIME_MS)
                        result = (int)timer_ms();
                    else if (sub == G3D_NE_LOAD)
                    {
                        char path[256];
                        if (!vm_pop_string(&vm, path, sizeof(path))) return -1;
                        result = nw_game_load(path);
                    }
                    else if (sub == G3D_SOUND)
                    {
                        if (!vm_pop(&vm, &v)) return -1;
                        result = game_sfx_play(vm_to_int(&v));
                    }
                    else if (sub == G3D_FOPEN)
                    {
                        char path[256];
                        if (!vm_pop_string(&vm, path, sizeof(path))) return -1;
                        vm_file_size = vm_hc_open(path);
                        vm_cache_at = -1;
                        result = vm_file_size;
                    }
                    else if (sub == G3D_FBYTE)
                    {
                        int off;
                        if (!vm_pop(&vm, &v)) return -1;
                        off = vm_to_int(&v);
                        result = -1;
                        if (off >= 0 && off < vm_file_size)
                        {
                            int page = off & ~511;
                            if (page != vm_cache_at)
                            {
                                unsigned int n = (unsigned int)(vm_file_size - page);
                                if (n > 512) n = 512;
                                vm_cache_at = vm_hc_read(vm_file_index, (unsigned int)page,
                                                         vm_cache, n) ? page : -1;
                            }
                            if (page == vm_cache_at)
                                result = vm_cache[off - page];
                        }
                    }
                    else if (sub == G3D_KEYDOWN)
                    {
                        if (!vm_pop(&vm, &v)) return -1;
                        keyboard_poll_hw();
                        result = keyboard_key_down(vm_to_int(&v));
                    }
                    else if (sub == G3D_FORWARD)
                    {
                        if (!vm_pop(&vm, &v)) return -1;
                        result = g3d_forward(vm_to_int(&v));
                    }
                    else if (sub == G3D_WIDTH)
                        result = (int)fb_get_width();
                    else if (sub == G3D_HEIGHT)
                        result = (int)fb_get_height();
                    else if (sub == G3D_BUTTON)
                    {
                        char label[HC_LABEL];
                        VmValue site, color;
                        int box[4];

                        if (!vm_pop(&vm, &site)) return -1;
                        if (!vm_pop_string(&vm, label, sizeof(label))) return -1;
                        if (!vm_pop(&vm, &color)) return -1;
                        for (k = 3; k >= 0; k--)
                        {
                            if (!vm_pop(&vm, &v)) return -1;
                            box[k] = vm_to_int(&v);
                        }
                        graphics_begin();
                        result = hc_button(vm_to_int(&site), box,
                                           (unsigned int)vm_to_int(&color), label);
                    }
                    else if (sub == G3D_BTN_TAKE)
                    {
                        if (!vm_pop(&vm, &v)) return -1;
                        result = hc_button_pending == vm_to_int(&v);
                        if (result) hc_button_pending = -1;
                    }
                    else if (sub == G3D_BTN_WAIT)
                    {
                        unsigned int seen = hc_click_seq;

                        vm_cancel_enabled = 1;
                        graphics_begin();
                        hc_buttons_redraw();
                        if (vm_window_active)
                            fb_subsurface_present();
                        else
                            fb_present();
                        while (vm.running && !hc_close_requested)
                        {
                            int key = keyboard_pollkey();
                            if (vm_cancel_requested || key == 3 || vm_take_ctrl_c())
                            {
                                vm_cancel_requested = 1;
                                vm.running = 0;
                                vm.result = -2;
                                break;
                            }
                            if (key == 255)        /* Esc */
                                break;
                            hc_mouse_update();
                            if (seen != hc_click_seq)
                            {
                                seen = hc_click_seq;
                                if (hc_button_hit()) { result = 1; break; }
                            }
                            sleep(10);
                        }
                        hc_close_requested = 0;
                    }
                    else
                    {
                        print("[NWO VM] Unknown 3D operation.\n");
                        return -1;
                    }
                    vm_set_int(&r, result);
                    if (!vm_push(&vm, r)) return -1;
                    break;
                }

                n = sub == G3D_TRI ? 10 : sub == G3D_CAMERA ? 6 :
                    sub == G3D_CLEAR || sub == G3D_MOUSE ||
                    sub == G3D_FOV ? 1 :
                    sub == G3D_CAMERA_AT || sub == G3D_ROTATE ? 3 :
                    sub == G3D_NE_DRAW ? 6 : sub == G3D_NE_FREE ? 1 : 0;
                for (k = n - 1; k >= 0; k--)
                {
                    if (!vm_pop(&vm, &v)) return -1;
                    a[k] = vm_to_int(&v);
                }

                switch (sub)
                {
                    case G3D_MESH_BEGIN: g3d_mesh_begin(); break;
                    case G3D_MESH_END:   g3d_mesh_end(); break;
                    case G3D_TRI:        g3d_tri(a, (unsigned int)a[9]); break;
                    case G3D_CAMERA:     g3d_camera(a[0], a[1], a[2], a[3], a[4], a[5]); break;
                    case G3D_CLEAR:      g3d_clear((unsigned int)a[0]); break;
                    case G3D_CAMERA_AT:  g3d_camera_at(a[0], a[1], a[2]); break;
                    case G3D_ROTATE:     g3d_rotate(a[0], a[1], a[2]); break;
                    case G3D_FOV:        g3d_set_fov(a[0]); break;
                    case G3D_MOUSE:      fb_set_program_mouse(a[0]); break;
                    case G3D_DRAW_MESH:  g3d_draw_mesh(); break;
                    case G3D_SHOW:       graphics_begin(); g3d_show(); break;
                    case G3D_CLOSE:      hc_close_requested = 1; break;
                    case G3D_NE_DRAW:    nw_game_draw(a[0], a[1], a[2], a[3], a[4], a[5]); break;
                    case G3D_NE_FREE:    nw_game_free(a[0]); break;
                    default:
                        print("[NWO VM] Unknown 3D operation.\n");
                        return -1;
                }
                break;
            }

            case OP_DRAW_TRI:
            {
                VmValue color, y2, x2, y1, x1, y0, x0;
                if (!vm_pop(&vm, &color) || !vm_pop(&vm, &y2) ||
                    !vm_pop(&vm, &x2) || !vm_pop(&vm, &y1) ||
                    !vm_pop(&vm, &x1) || !vm_pop(&vm, &y0) ||
                    !vm_pop(&vm, &x0)) return -1;
                graphics_begin();
                fb_draw_tri(vm_to_int(&x0), vm_to_int(&y0),
                            vm_to_int(&x1), vm_to_int(&y1),
                            vm_to_int(&x2), vm_to_int(&y2),
                            (unsigned int)vm_to_int(&color));
                break;
            }
            case OP_DRAW_CUBE3D:
            {
                VmValue color, depth, ry, rx, size, cy, cx;
                if (!vm_pop(&vm, &color) || !vm_pop(&vm, &depth) ||
                    !vm_pop(&vm, &ry) || !vm_pop(&vm, &rx) ||
                    !vm_pop(&vm, &size) || !vm_pop(&vm, &cy) ||
                    !vm_pop(&vm, &cx)) return -1;
                graphics_begin();
                fb_draw_cube3d(vm_to_int(&cx), vm_to_int(&cy),
                               vm_to_int(&size), vm_to_int(&rx),
                               vm_to_int(&ry), vm_to_int(&depth),
                               (unsigned int)vm_to_int(&color));
                break;
            }
            case OP_DRAW_LINE3D:
            {
                VmValue color, scale, cy, cx, z1, y1, x1, z0, y0, x0;
                if (!vm_pop(&vm, &color) || !vm_pop(&vm, &scale) ||
                    !vm_pop(&vm, &cy) || !vm_pop(&vm, &cx) ||
                    !vm_pop(&vm, &z1) || !vm_pop(&vm, &y1) ||
                    !vm_pop(&vm, &x1) || !vm_pop(&vm, &z0) ||
                    !vm_pop(&vm, &y0) || !vm_pop(&vm, &x0)) return -1;
                graphics_begin();
                fb_draw_line3d(vm_to_int(&x0), vm_to_int(&y0), vm_to_int(&z0),
                               vm_to_int(&x1), vm_to_int(&y1), vm_to_int(&z1),
                               vm_to_int(&cx), vm_to_int(&cy),
                               vm_to_int(&scale),
                               (unsigned int)vm_to_int(&color));
                break;
            }
            case OP_DRAW_PYRAMID:
            {
                VmValue color, depth, ry, rx, size, cy, cx;
                if (!vm_pop(&vm, &color) || !vm_pop(&vm, &depth) ||
                    !vm_pop(&vm, &ry) || !vm_pop(&vm, &rx) ||
                    !vm_pop(&vm, &size) || !vm_pop(&vm, &cy) ||
                    !vm_pop(&vm, &cx)) return -1;
                graphics_begin();
                fb_draw_pyramid3d(vm_to_int(&cx), vm_to_int(&cy),
                                  vm_to_int(&size), vm_to_int(&rx),
                                  vm_to_int(&ry), vm_to_int(&depth),
                                  (unsigned int)vm_to_int(&color));
                break;
            }

            case OP_SIN:
            case OP_COS:
            {
                VmValue angle;
                if (!vm_pop(&vm, &angle)) return -1;
                VmValue result;
                result.type = VM_INT;
                result.as.integer = (opcode == OP_SIN)
                    ? fb_sin_deg(vm_to_int(&angle))
                    : fb_cos_deg(vm_to_int(&angle));
                if (!vm_push(&vm, result)) return -1;
                break;
            }

            case OP_TEX_LOAD:
            {
                VmValue slot;
                VmValue path;
                char file[128];
                unsigned int w = 0, h = 0;
                int ok = 0;
                int index;

                if (!vm_pop(&vm, &slot)) return -1;
                if (!vm_pop_string(&vm, file, sizeof(file))) return -1;

                index = vm_to_int(&slot);
                if (index >= 0 && index < VM_TEX_SLOTS)
                {
                    if (vm_image_decode_file(file, vm_image_pixels,
                                             NW_IMAGE_MAX_WIDTH * NW_IMAGE_MAX_HEIGHT,
                                             &w, &h) == 0)
                    {
                        vm_image_resize(vm_tex_pixels[index], VM_TEX_DIM, VM_TEX_DIM,
                                        vm_image_pixels, w, h);
                        vm_tex_ready[index] = 1;
                        ok = 1;
                    }
                }

                { VmValue v; v.type = VM_INT; v.as.integer = ok;
                  if (!vm_push(&vm, v)) return -1; }
                break;
            }

            case OP_TEX_RECT:
            {
                VmValue h, w, y, x, slot;
                int index;

                if (!vm_pop(&vm, &h) || !vm_pop(&vm, &w) ||
                    !vm_pop(&vm, &y) || !vm_pop(&vm, &x) ||
                    !vm_pop(&vm, &slot)) return -1;

                index = vm_to_int(&slot);
                if (index >= 0 && index < VM_TEX_SLOTS && vm_tex_ready[index])
                {
                    graphics_begin();
                    fb_draw_tex_rect(vm_to_int(&x), vm_to_int(&y),
                                     vm_to_int(&w), vm_to_int(&h),
                                     vm_tex_pixels[index], VM_TEX_DIM, VM_TEX_DIM);
                }
                break;
            }

            case OP_TEX_COLUMN:
            {
                VmValue shade, h, y, x, u, slot;
                int index;

                if (!vm_pop(&vm, &shade) || !vm_pop(&vm, &h) ||
                    !vm_pop(&vm, &y) || !vm_pop(&vm, &x) ||
                    !vm_pop(&vm, &u) || !vm_pop(&vm, &slot)) return -1;

                index = vm_to_int(&slot);
                if (index >= 0 && index < VM_TEX_SLOTS && vm_tex_ready[index])
                {
                    graphics_begin();
                    fb_draw_tex_column(vm_to_int(&x), vm_to_int(&y),
                                       vm_to_int(&h), vm_tex_pixels[index],
                                       vm_to_int(&u), vm_to_int(&shade));
                }
                break;
            }

            case OP_TEX_COLUMN_W:
            {
                VmValue shade, h, w, y, x, u, slot;
                int index;

                if (!vm_pop(&vm, &shade) || !vm_pop(&vm, &h) ||
                    !vm_pop(&vm, &w) || !vm_pop(&vm, &y) ||
                    !vm_pop(&vm, &x) || !vm_pop(&vm, &u) ||
                    !vm_pop(&vm, &slot)) return -1;

                index = vm_to_int(&slot);
                if (index >= 0 && index < VM_TEX_SLOTS && vm_tex_ready[index])
                {
                    graphics_begin();
                    fb_draw_tex_column_w(vm_to_int(&x), vm_to_int(&y),
                                         vm_to_int(&w), vm_to_int(&h),
                                         vm_tex_pixels[index],
                                         vm_to_int(&u), vm_to_int(&shade));
                }
                break;
            }

            case OP_DRAW_WINDOW:
            {
                VmValue title;
                VmValue color;
                VmValue height;
                VmValue width;
                VmValue y;
                VmValue x;

                if (!vm_pop(&vm, &title))
                    return -1;
                if (!vm_pop(&vm, &color))
                    return -1;
                if (!vm_pop(&vm, &height))
                    return -1;
                if (!vm_pop(&vm, &width))
                    return -1;
                if (!vm_pop(&vm, &y))
                    return -1;
                if (!vm_pop(&vm, &x))
                    return -1;

                graphics_begin();

                fb_draw_window(
                    vm_to_int(&x),
                    vm_to_int(&y),
                    vm_to_int(&width),
                    vm_to_int(&height),
                    (unsigned int)vm_to_int(&color),
                    title.type == VM_STRING ? title.as.string : "");

                break;
            }

            case OP_DRAW_TEXT:
            {
                VmValue text;
                VmValue color;
                VmValue y;
                VmValue x;

                if (!vm_pop(&vm, &text))
                    return -1;
                if (!vm_pop(&vm, &color))
                    return -1;
                if (!vm_pop(&vm, &y))
                    return -1;
                if (!vm_pop(&vm, &x))
                    return -1;

                graphics_begin();

                fb_draw_text(
                    vm_to_int(&x),
                    vm_to_int(&y),
                    text.type == VM_STRING ? text.as.string : "",
                    (unsigned int)vm_to_int(&color));

                break;
            }

            case OP_COLOR_PUSH:
            {
                VmValue value;

                value.type = VM_INT;
                value.string_length = 0;
                value.as.integer = (int)vm.text_color;

                if (!vm_push(&vm, value))
                    return -1;

                break;
            }

            case OP_COLOR_POP:
            {
                VmValue value;

                if (!vm_pop(&vm, &value))
                    return -1;

                vm.text_color =
                    (unsigned char)vm_to_int(&value);

                set_color(vm.text_color);

                break;
            }

            case OP_COLOR:
            {
                VmValue value;

                if (!vm_pop(
                        &vm,
                        &value))
                {
                    return -1;
                }

                vm.text_color =
                    (unsigned char)vm_to_int(&value);

                set_color(vm.text_color);

                break;
            }

            case OP_CLEAR:
                hc_button_count = 0;   /* Cls() removes the buttons too */
                /* a program that is drawing clears its canvas, not the terminal */
                if (vm_window_active || fb_graphics_mode)
                    fb_clear(0x000000);
                else
                    clear();
                break;

            case OP_SLEEP:
            {
                VmValue value;

                if (!vm_pop(&vm, &value))
                    return -1;

                game_sfx_service();
                sleep((unsigned int)vm_to_int(&value));

                break;
            }

            case OP_GETKEY:
            {
                VmValue value;

                value.type =
                    VM_INT;

                value.as.integer =
                    keyboard_getkey();

                if (vm_cancel_enabled &&
                    value.as.integer == 3)
                {
                    vm_cancel_requested = 1;
                    value.as.integer = 0;
                }

                if (!vm_push(
                        &vm,
                        value))
                {
                    return -1;
                }

                break;
            }

            case OP_DRAW_INT:
            {
                VmValue value;
                VmValue color;
                VmValue y;
                VmValue x;

                if (!vm_pop(&vm, &value))
                    return -1;
                if (!vm_pop(&vm, &color))
                    return -1;
                if (!vm_pop(&vm, &y))
                    return -1;
                if (!vm_pop(&vm, &x))
                    return -1;

                graphics_begin();

                fb_draw_int(
                    vm_to_int(&x),
                    vm_to_int(&y),
                    vm_to_int(&value),
                    (unsigned int)vm_to_int(&color));

                break;
            }

            case OP_FLUSH:
                if (vm_window_active)
                    fb_subsurface_present();
                else
                    fb_present();
                break;

            case OP_WINDOW_LOOP:
                vm_cancel_enabled = 1;
                if (vm_window_active)
                    fb_subsurface_present();
                else
                    fb_present();
                while (vm.running) {
                    keyboard_poll_hw();   /* without this Ctrl+C is never decoded */
                    if (vm_cancel_requested || vm_take_ctrl_c()) {
                        vm_cancel_requested = 1;
                        vm.running = 0;
                        vm.result = -2;
                        break;
                    }
                    sleep(10);
                }
                break;


            case OP_WALLPAPER:
                graphics_begin();
                fb_draw_wallpaper();
                break;

            case OP_ABS: {
                VmValue a,r; if(!vm_pop(&vm,&a)) return -1;
                if(a.type==VM_FLOAT){ vm_set_float(&r, a.as.floating<0?-a.as.floating:a.as.floating); }
                else { int v=vm_to_int(&a); vm_set_int(&r, v<0?-v:v); }
                if(!vm_push(&vm,r)) return -1; break; }
            case OP_SQRT: {
                VmValue a,r; if(!vm_pop(&vm,&a)) return -1;
                double x=vm_to_float(&a); if(x<0) x=0;
                double g = x>0?x:0;
                if(g==0 && x>0) g=1;
                for(int i=0;i<20;i++){ if(g==0) break; g = 0.5*(g + x/g); }
                vm_set_float(&r,g); if(!vm_push(&vm,r)) return -1; break; }
            case OP_POW: {
                VmValue b,a,r; if(!vm_pop(&vm,&b)||!vm_pop(&vm,&a)) return -1;
                double base=vm_to_float(&a); int exp=vm_to_int(&b);
                double res=1.0; int e=exp<0?-exp:exp;
                for(int i=0;i<e;i++) res*=base;
                if(exp<0) res = (res!=0.0)?(1.0/res):0.0;
                if(a.type==VM_FLOAT || b.type==VM_FLOAT) vm_set_float(&r,res); else vm_set_int(&r,(int)res);
                if(!vm_push(&vm,r)) return -1; break; }
            case OP_TO_INT: { VmValue a,r; if(!vm_pop(&vm,&a)) return -1; vm_set_int(&r, vm_to_int(&a)); if(!vm_push(&vm,r)) return -1; break; }
            case OP_TO_FLOAT: { VmValue a,r; if(!vm_pop(&vm,&a)) return -1; vm_set_float(&r, vm_to_float(&a)); if(!vm_push(&vm,r)) return -1; break; }
            case OP_TO_BOOL: { VmValue a,r; if(!vm_pop(&vm,&a)) return -1; r.type=VM_BOOL; r.string_length=0; r.as.boolean = vm_to_int(&a)?1:0; if(!vm_push(&vm,r)) return -1; break; }
            case OP_STRLEN: {
                VmValue a,r; if(!vm_pop(&vm,&a)) return -1;
                char tmp[64]; const char* s = vm_to_cstr(&a,tmp,sizeof(tmp));
                unsigned int n=0; while(s[n]) n++; vm_set_int(&r,(int)n); if(!vm_push(&vm,r)) return -1; break; }
            case OP_STRCOPY: {
                VmValue src,dst,r; if(!vm_pop(&vm,&src)||!vm_pop(&vm,&dst)) return -1;
                char tmp[128]; const char* sv=vm_to_cstr(&src,tmp,sizeof(tmp));
                int ok=0; unsigned char* p = hc_ptr(vm_to_int(&dst), &ok, 1);
                int n=0;
                if(ok && p){ while(sv[n] && (unsigned int)(n+1) < (unsigned int)hc_msize(vm_to_int(&dst))){ p[n]=(unsigned char)sv[n]; n++; } p[n]=0; }
                vm_set_int(&r, vm_to_int(&dst)); if(!vm_push(&vm,r)) return -1; break; }
            case OP_STRCAT: {
                VmValue b,a,r; if(!vm_pop(&vm,&b)||!vm_pop(&vm,&a)) return -1;
                char ta[128], tb[128]; const char* sa=vm_to_cstr(&a,ta,sizeof(ta)); const char* sb=vm_to_cstr(&b,tb,sizeof(tb));
                char* out=hc_tmpstr(); unsigned int p=0; while(sa[p] && p+1<NWO_INPUT_SIZE){ out[p]=sa[p]; p++; }
                unsigned int q=0; while(sb[q] && p+1<NWO_INPUT_SIZE){ out[p++]=sb[q++]; } out[p]=0;
                r.type=VM_STRING; r.string_length=p; r.as.string=out; if(!vm_push(&vm,r)) return -1; break; }
            case OP_STRFIND: {
                VmValue sub,sv,r; if(!vm_pop(&vm,&sub)||!vm_pop(&vm,&sv)) return -1;
                char ts[128], tsub[128]; const char* ss=vm_to_cstr(&sv,ts,sizeof(ts)); const char* needle=vm_to_cstr(&sub,tsub,sizeof(tsub));
                int pos=-1; if(!needle[0]) pos=0; else {
                    for(int i=0; ss[i]; i++){ int j=0; while(needle[j] && ss[i+j]==needle[j]) j++; if(!needle[j]){ pos=i; break; } }
                }
                vm_set_int(&r,pos); if(!vm_push(&vm,r)) return -1; break; }
            case OP_MALLOC: {
                VmValue sz,r; if(!vm_pop(&vm,&sz)) return -1; vm_set_int(&r, hc_alloc(vm_to_int(&sz))); if(!vm_push(&vm,r)) return -1; break; }
            case OP_FREE: { VmValue p; if(!vm_pop(&vm,&p)) return -1; hc_free_ptr(vm_to_int(&p)); break; }
            case OP_MSIZE: { VmValue p,r; if(!vm_pop(&vm,&p)) return -1; vm_set_int(&r, hc_msize(vm_to_int(&p))); if(!vm_push(&vm,r)) return -1; break; }
            case OP_MEMSET: {
                VmValue size,val,ptr; if(!vm_pop(&vm,&size)||!vm_pop(&vm,&val)||!vm_pop(&vm,&ptr)) return -1;
                int ok=0; unsigned int n=(unsigned int)vm_to_int(&size); unsigned char* p=hc_ptr(vm_to_int(&ptr),&ok,n);
                if(ok && p){ unsigned char vv=(unsigned char)vm_to_int(&val); for(unsigned int i=0;i<n;i++) p[i]=vv; }
                break; }
            case OP_MEMCPY: {
                VmValue size,src,dst; if(!vm_pop(&vm,&size)||!vm_pop(&vm,&src)||!vm_pop(&vm,&dst)) return -1;
                int okd=0, oks=0; unsigned int n=(unsigned int)vm_to_int(&size);
                unsigned char* dp=hc_ptr(vm_to_int(&dst),&okd,n); unsigned char* sp=hc_ptr(vm_to_int(&src),&oks,n);
                if(okd&&oks&&dp&&sp){ for(unsigned int i=0;i<n;i++) dp[i]=sp[i]; }
                break; }
            case OP_MIN: { VmValue b,a,r; if(!vm_pop(&vm,&b)||!vm_pop(&vm,&a)) return -1; if(a.type==VM_FLOAT||b.type==VM_FLOAT){ double da=vm_to_float(&a),db=vm_to_float(&b); vm_set_float(&r, da<db?da:db);} else { int ia=vm_to_int(&a),ib=vm_to_int(&b); vm_set_int(&r, ia<ib?ia:ib);} if(!vm_push(&vm,r)) return -1; break; }
            case OP_MAX: { VmValue b,a,r; if(!vm_pop(&vm,&b)||!vm_pop(&vm,&a)) return -1; if(a.type==VM_FLOAT||b.type==VM_FLOAT){ double da=vm_to_float(&a),db=vm_to_float(&b); vm_set_float(&r, da>db?da:db);} else { int ia=vm_to_int(&a),ib=vm_to_int(&b); vm_set_int(&r, ia>ib?ia:ib);} if(!vm_push(&vm,r)) return -1; break; }
            case OP_CLAMP: { VmValue hi,lo,v,r; if(!vm_pop(&vm,&hi)||!vm_pop(&vm,&lo)||!vm_pop(&vm,&v)) return -1; int iv=vm_to_int(&v), ilo=vm_to_int(&lo), ihi=vm_to_int(&hi); if(iv<ilo) iv=ilo; if(iv>ihi) iv=ihi; vm_set_int(&r,iv); if(!vm_push(&vm,r)) return -1; break; }
            case OP_RAND: { VmValue maxv,r; if(!vm_pop(&vm,&maxv)) return -1; int m=vm_to_int(&maxv); if(m<=0) m=1; static unsigned int hc_rand_state=2463534242u; hc_rand_state ^= hc_rand_state<<13; hc_rand_state ^= hc_rand_state>>17; hc_rand_state ^= hc_rand_state<<5; vm_set_int(&r,(int)(hc_rand_state % (unsigned int)m)); if(!vm_push(&vm,r)) return -1; break; }
            case OP_STREQ: { VmValue b,a,r; if(!vm_pop(&vm,&b)||!vm_pop(&vm,&a)) return -1; char ta[128],tb[128]; const char* sa=vm_to_cstr(&a,ta,sizeof(ta)); const char* sb=vm_to_cstr(&b,tb,sizeof(tb)); int eq=1; unsigned int i=0; while(sa[i]||sb[i]){ if(sa[i]!=sb[i]){eq=0;break;} i++; } r.type=VM_BOOL; r.string_length=0; r.as.boolean=eq; if(!vm_push(&vm,r)) return -1; break; }
            case OP_SGN: { VmValue a,r; if(!vm_pop(&vm,&a)) return -1; int v=vm_to_int(&a); vm_set_int(&r, v>0?1:(v<0?-1:0)); if(!vm_push(&vm,r)) return -1; break; }

            case OP_MOUSE_X:
            case OP_MOUSE_Y:
            case OP_MOUSE_BUTTONS:
            {
                VmValue value;
                int result = 0;

                if (opcode == OP_MOUSE_X)
                {
                    if (vm_window_active)
                    {
                        result = ((mouse_x() - vm_window_dx) *
                                  1280) / vm_window_dw;
                        if (result < 0) result = 0;
                        if (result > 1279) result = 1279;
                    }
                    else
                        result = mouse_x();
                }
                else if (opcode == OP_MOUSE_Y)
                {
                    if (vm_window_active)
                    {
                        result = ((mouse_y() - vm_window_dy) *
                                  720) / vm_window_dh;
                        if (result < 0) result = 0;
                        if (result > 719) result = 719;
                    }
                    else
                        result = mouse_y();
                }
                else
                    result = mouse_buttons();

                value.type = VM_INT;
                value.as.integer = result;

                if (!vm_push(&vm, value))
                    return -1;

                break;
            }

            case OP_POWEROFF:
                poweroff();
                break;

            case OP_REBOOT:
                reboot();
                break;

            case OP_GETKEY_FILTER:
            {
                VmValue filter;
                VmValue value;
                int key;

                if (!vm_pop(&vm, &filter))
                    return -1;

                do
                {
                    key = keyboard_getkey();
                    if (vm_cancel_enabled && key == 3)
                    {
                        vm_cancel_requested = 1;
                        vm.running = 0;
                        vm.result = -2;
                        return -2;
                    }
                }
                while (key != vm_to_int(&filter));

                value.type = VM_INT;
                value.as.integer = key;

                if (!vm_push(&vm, value))
                    return -1;

                break;
            }

            case OP_ASM_HLT:
#ifdef NWC_HOST_TEST
                print("[hlt]");
#else
                __asm__ volatile("hlt");
#endif
                break;

            case OP_TIME:
            {
                int hour;
                int minute;
                int second;

                get_time(
                    &hour,
                    &minute,
                    &second);

                if (hour < 10)
                    putchar_os('0');
                print_int(hour);
                putchar_os(':');

                if (minute < 10)
                    putchar_os('0');
                print_int(minute);
                putchar_os(':');

                if (second < 10)
                    putchar_os('0');
                print_int(second);
                putchar_os('\n');

                break;
            }

            case OP_CALL:
            {
                unsigned int func_index;
                unsigned int argc;
                unsigned int i;
                VmFunctionEntry* func;

                if (!vm_read_u32(&vm, &func_index))
                    return -1;

                if (!vm_read_u32(&vm, &argc))
                    return -1;

                if (func_index >= (unsigned int)vm_function_count)
                {
                    print("[NWO VM] Unknown function index.\n");
                    return -1;
                }

                func = &vm_functions[func_index];

                if (argc != func->param_count)
                {
                    print("[NWO VM] Wrong argument count for ");
                    print(func->name);
                    putchar_os('\n');
                    return -1;
                }

                if (vm.call_sp >= NWO_MAX_CALL_DEPTH)
                {
                    print("[NWO VM] Call stack overflow.\n");
                    return -1;
                }

                vm.call_stack[vm.call_sp].return_ip = vm.ip;
                vm.call_stack[vm.call_sp].array_pool_mark = vm_array_pool_used;
                vm.call_stack[vm.call_sp].array_string_mark = vm_array_string_used;
                vm.call_stack[vm.call_sp].shadow_mark = vm_shadow_used;
                vm.call_sp++;

                for (i = func->param_count; i > 0; i--)
                {
                    VmValue value;
                    unsigned int slot = func->param_slots[i - 1];

                    if (!vm_pop(&vm, &value))
                        return -1;

                    if (!vm_bind_slot(&vm, slot))
                        return -1;

                    vm.variables[slot].declared_type =
                        func->param_types[i - 1];
                    vm.variables[slot].is_array =
                        func->param_arrays[i - 1];
                    vm_keep_string(slot, &value);
                    vm.variables[slot].value = value;
                }

                vm.ip = func->body_ip;

                break;
            }


            case OP_JUMP:
            {
                unsigned int target;

                if (!vm_read_u32(&vm, &target))
                    return -1;

                if (target > program->code_size)
                    return -1;

                vm.ip = target;

                break;
            }

            case OP_JUMP_FALSE:
            {
                unsigned int target;
                VmValue value;

                if (!vm_read_u32(&vm, &target))
                    return -1;

                if (!vm_pop(&vm, &value))
                    return -1;

                if (target > program->code_size)
                    return -1;

                if (!vm_to_int(&value))
                    vm.ip = target;

                break;
            }

            case OP_JUMP_NOT_ZERO:
            {
                unsigned int target;
                VmValue value;

                if (!vm_read_u32(&vm, &target))
                    return -1;

                if (!vm_pop(&vm, &value))
                    return -1;

                if (target > program->code_size)
                    return -1;

                if (vm_to_int(&value))
                    vm.ip = target;

                break;
            }

            case OP_FUNC_END:
            {
                VmValue value;

                value.type = VM_INT;
                value.as.integer = 0;

                if (vm.call_sp > 0)
                {
                    vm.call_sp--;
                    vm_restore_shadows(&vm, vm.call_stack[vm.call_sp].shadow_mark);
                    vm_array_pool_used = vm.call_stack[vm.call_sp].array_pool_mark;
                    vm_array_string_used = vm.call_stack[vm.call_sp].array_string_mark;
                    vm.ip = vm.call_stack[vm.call_sp].return_ip;

                    if (!vm_push(&vm, value))
                        return -1;
                }
                else
                {
                    vm.result = 0;
                    if (vm_gui_root_active) { vm_gui_draw(); vm.ip = program->code_size; }
                    else vm.running = 0;
                }

                break;
            }


            case OP_RETURN:
            {
                VmValue value;
                VmValue result;

                if (!vm_pop(
                        &vm,
                        &value))
                {
                    return -1;
                }

                result.type = VM_INT;
                result.as.integer = vm_to_int(&value);

                /* strings are returned as strings, in a buffer that stays
                 * valid after the callee's variables are gone */
                if (value.type == VM_STRING && value.as.string)
                {
                    char* out = hc_tmpstr();
                    unsigned int n = 0;
                    while (value.as.string[n] && n + 1 < NWO_INPUT_SIZE)
                    {
                        out[n] = value.as.string[n];
                        n++;
                    }
                    out[n] = '\0';
                    result.type = VM_STRING;
                    result.as.string = out;
                    result.string_length = n;
                }

                if (vm.call_sp > 0)
                {
                    vm.call_sp--;
                    vm_restore_shadows(&vm, vm.call_stack[vm.call_sp].shadow_mark);
                    vm_array_pool_used = vm.call_stack[vm.call_sp].array_pool_mark;
                    vm_array_string_used = vm.call_stack[vm.call_sp].array_string_mark;
                    vm.ip = vm.call_stack[vm.call_sp].return_ip;

                    if (!vm_push(&vm, result))
                        return -1;
                }
                else
                {
                    vm.result = result.as.integer;
                    if (vm_gui_root_active) { vm_gui_draw(); vm.ip = program->code_size; }
                    else vm.running = 0;
                }

                break;
            }

            case OP_RETURN_VOID:
            {
                VmValue value;

                value.type = VM_INT;
                value.as.integer = 0;

                if (vm.call_sp > 0)
                {
                    vm.call_sp--;
                    vm_restore_shadows(&vm, vm.call_stack[vm.call_sp].shadow_mark);
                    vm_array_pool_used = vm.call_stack[vm.call_sp].array_pool_mark;
                    vm_array_string_used = vm.call_stack[vm.call_sp].array_string_mark;
                    vm.ip = vm.call_stack[vm.call_sp].return_ip;

                    if (!vm_push(&vm, value))
                        return -1;
                }
                else
                {
                    vm.result = 0;
                    if (vm_gui_root_active) { vm_gui_draw(); vm.ip = program->code_size; }
                    else vm.running = 0;
                }

                break;
            }

            case OP_HALT:

                vm.result = 0;
                vm.running = 0;

                break;

            default:

                print("[NWO VM] Unknown opcode: ");
                print_int((int)opcode);
                print(" ip=");
                print_int((int)vm.ip - 1);
                putchar_os('\n');
                return -1;
        }
    }

    return vm.result;
}