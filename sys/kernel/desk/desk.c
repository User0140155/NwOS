/* NwDesk task switcher and compositor. See desk.h.
 *
 * This file must stay OUT of the swapped region: everything here is shared
 * between the desktop and the tasks. */
#include "../nwos_internal.h"
#include "../fb.h"
#include "../memory/pmm.h"
#include "../memory/mmu.h"
#include "desk.h"
#include "shell_apps.h"
#include "../usbfs/usbfs.h"
#include "../../../drivers/usb/msd.h"
#include "../../../drivers/mouse.h"
#include "../../../drivers/keyboard.h"
#include "../network/net.h"
#include "../network/rtl8822.h"
#include "../audio/audio.h"
#include "../audio/game_sfx.h"
#include "../term/theme.h"
#include "../../../drivers/disk.h"
#include "../../../include/LogoNwOS.h"

static int logout_wanted;       /* `logout` typed in a window */

extern char __task_start[], __task_end[];

int shell_execute(const char* command);
unsigned long long timer_ms(void);
const char* shell_prompt_text(void);
void graphics_end(void);
void game_sfx_stop(void);
void cursor_service(void);
int keyboard_key_down(int key);
uint8_t keyboard_get_last_event_modifiers(void);
int mouse_x(void);
int mouse_y(void);
int mouse_buttons(void);
void terminal_console_defaults(int rows);
void terminal_save_screen(void);
void terminal_restore_screen(void);

int desktop_taskbar_count(void);
int desktop_taskbar_kind(int index);
const char* desktop_taskbar_title(int index);
const char* desktop_taskbar_command(int index);
const char* desktop_taskbar_cwd(int index);
void desktop_taskbar_move(int from, int to);
void desktop_taskbar_remove(int index);
int desktop_taskbar_toggle(int kind, const char* title,
                           const char* command, const char* cwd);
int desktop_taskbar_has(int kind, const char* title,
                        const char* command, const char* cwd);

#define HUGE_PAGE   0x200000ull
#define STACK_PAGES 256             /* 1 MiB */
#define TEXT_W      640
#define TEXT_H      480
#define TEXT_ROWS   30
#define GFX_W       1280
#define GFX_H       720
#define KEYS        64
#define TRACKS      64
#define SLICE_MS    12

enum { T_FREE, T_NEW, T_LIVE, T_DONE };

typedef struct {
    int state;
    uint64_t rsp;
    uint8_t* stack;
    uint8_t* memory;                /* private copy of the swapped region */
    uint32_t* text;
    uint32_t* gfx;                  /* drawing buffer, allocated on demand */
    uint32_t* front;                /* last presented graphics frame */
    int gfx_on;
    uint16_t cwd;
    char title[40];
    char cmd[2][160];
    int keys[KEYS];
    uint8_t mods[KEYS];
    int key_head, key_tail;
    uint8_t last_mods;
    int ctrl_c;
    int close_gfx;
    unsigned long long close_at;
    int mx, my, mb, focused;
    int wheel;
    int owns_audio;
    unsigned long long wake;
    int terminate_pending;
    unsigned long long terminate_at;
    unsigned int dirty;             /* bit 0 text, bit 1 graphics */
    uint32_t text_hash, gfx_hash;
    unsigned long long presented, scanned;
    unsigned long long cycles;      /* CPU time since the last sample */
    int cpu;                        /* percent of the last sample */
    unsigned long long disk_io_bytes;
    int disk_percent;
    struct { uintptr_t addr; size_t pages; } alloc[TRACKS];
} desk_task;

static desk_task tasks[DESK_SLOTS];
static desk_task* current;          /* 0 while the desktop runs */
static int running;                 /* the graphical shell is up */
static uint8_t* pristine;           /* program state as it was before the GUI */
static uint64_t main_rsp;
static size_t region_size;
static unsigned long long resumed_at;
static int focus_slot = -1;
static int rect_x, rect_y, rect_w, rect_h;

/* ---------- memory ------------------------------------------------------ */

static void* pages_alloc(size_t bytes, size_t align_pages)
{
    size_t pages = (bytes + 4095u) / 4096u;
    uintptr_t p = pmm_alloc_contiguous_pages(pages, align_pages, 0);
    desk_track_free(p);             /* the compositor's own, freed by release() */
    return (void*)p;
}

static void pages_free(void* p, size_t bytes)
{
    if (p) pmm_free_pages((uintptr_t)p, (bytes + 4095u) / 4096u);
}

/* The boot page tables map memory with 2 MiB entries.  Pointing the entries
 * of the swapped region at another block swaps every global at once. */
static uint64_t* pde_of(uint64_t va)
{
    uint64_t* table = (uint64_t*)(uintptr_t)(mmu_read_cr3() & ~0xFFFull);
    uint64_t entry = table[(va >> 39) & 511u];

    table = (uint64_t*)(uintptr_t)(entry & 0x000FFFFFFFFFF000ull);
    entry = table[(va >> 30) & 511u];
    table = (uint64_t*)(uintptr_t)(entry & 0x000FFFFFFFFFF000ull);
    return &table[(va >> 21) & 511u];
}

static void region_map(uint8_t* memory)   /* 0 = the desktop's own pages */
{
    uint64_t start = (uint64_t)(uintptr_t)__task_start;

    for (size_t off = 0; off < region_size; off += HUGE_PAGE)
    {
        uint64_t* pde = pde_of(start + off);
        uint64_t flags = *pde & 0xFFFull;
        uint64_t phys = memory ? (uint64_t)(uintptr_t)(memory + off) : start + off;
        *pde = phys | flags;
    }
    mmu_write_cr3(mmu_read_cr3());
}

static void copy64(void* dst, const void* src, size_t bytes)
{
    uint64_t* d = dst;
    const uint64_t* s = src;
    for (size_t i = 0; i < bytes / 8u; i++) d[i] = s[i];
}

/* ---------- context switch ---------------------------------------------- */

__attribute__((naked, noinline))
static void desk_switch(uint64_t* save, uint64_t load)
{
    __asm__ volatile (
        "push %rbp\n push %rbx\n push %r12\n push %r13\n push %r14\n push %r15\n"
        "mov %rsp, (%rdi)\n"
        "mov %rsi, %rsp\n"
        "pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbx\n pop %rbp\n"
        "ret\n");
}

static unsigned long long cycle_count(void)
{
    uint32_t low, high;
    __asm__ volatile ("rdtsc" : "=a"(low), "=d"(high));
    return (unsigned long long)high << 32 | low;
}

/* once a second turn the cycles of every program into percent */
static void sample_cpu(void)
{
    static unsigned long long since_ms, since;
    unsigned long long ms = timer_ms(), now = cycle_count();

    if (ms - since_ms < 1000) return;
    unsigned long long whole = (now - since) / 100u;
    unsigned long long disk_total = 0;
    for (int i = 0; i < DESK_SLOTS; i++) disk_total += tasks[i].disk_io_bytes;
    for (int i = 0; i < DESK_SLOTS; i++)
    {
        unsigned long long percent = whole ? tasks[i].cycles / whole : 0;
        tasks[i].cpu = percent > 100 ? 100 : (int)percent;
        tasks[i].disk_percent = disk_total ? (int)(tasks[i].disk_io_bytes * 100ull / disk_total) : 0;
        if (tasks[i].disk_percent > 100) tasks[i].disk_percent = 100;
        tasks[i].cycles = 0;
        tasks[i].disk_io_bytes = 0;
    }
    since_ms = ms;
    since = now;
}

static void enter(desk_task* t)
{
    uint16_t saved_dir = current_dir;

    current = t;
    region_map(t->memory);
    current_dir = t->cwd;
    fb_virtual_enter(t->gfx_on ? t->gfx : t->text,
                     t->gfx_on ? GFX_W : TEXT_W, t->gfx_on ? GFX_H : TEXT_H);
    resumed_at = timer_ms();
    unsigned long long before = cycle_count();
    desk_switch(&main_rsp, t->rsp);
    t->cycles += cycle_count() - before;
    fb_virtual_leave();
    t->cwd = current_dir;
    current_dir = saved_dir;
    region_map(0);
    current = 0;
}

void desk_yield(void)
{
    if (!current) return;
    desk_switch(&current->rsp, main_rsp);
}

void desk_maybe_yield(void)
{
    if (current && timer_ms() - resumed_at >= SLICE_MS) desk_yield();
}

void desk_sleep(unsigned int ms)
{
    if (!current) return;
    current->wake = timer_ms() + ms;
    do desk_yield(); while (timer_ms() < current->wake);
}

/* ---------- the task body ----------------------------------------------- */

static int word_is(const char* s, const char* word)
{
    while (*s == ' ') s++;
    while (*word)
        if (*s++ != *word++) return 0;
    return *s == '\0' || *s == ' ' || *s == '\n';
}

static void prompt(void)
{
    set_color(prompt_color);
    print_shell_p();
    set_color(base_color);
}

/* lives in read_line.o, so every window has its own (see linker.ld) */
char* shell_line_buffer(void);

static void task_main(void)
{
    static const char* const unused = 0;
    desk_task* t = current;
    (void)unused;

    terminal_console_defaults(TEXT_ROWS);
    clear();

    for (int i = 0; i < 2; i++)
    {
        if (!t->cmd[i][0]) continue;
        prompt();
        print(t->cmd[i]);
        putchar_os('\n');
        shell_execute(t->cmd[i]);
    }

    for (;;)
    {
        prompt();
        console_passage_hotkey_enabled = 1;
        console_multiline_enabled = 1;
        char* line = shell_line_buffer();
        read_line(line, 65536);
        console_multiline_enabled = 0;
        console_passage_hotkey_enabled = 0;
        t->ctrl_c = 0;
        if (word_is(line, "exit")) break;
        if (word_is(line, "logout"))
        {
            logout_wanted = 1;          /* leaves the graphical shell */
            continue;
        }
        if (word_is(line, "gui"))
        {
            print_error("The graphical shell is already running.\n");
            continue;
        }
        shell_execute(line);
    }

    t->state = T_DONE;
    for (;;) desk_yield();
}

/* ---------- lifetime ---------------------------------------------------- */

int desk_start(void)
{
    if (running) return 0;
    logout_wanted = 0;
    region_size = (size_t)(__task_end - __task_start);
    pristine = pages_alloc(region_size, 1);
    if (!pristine) return 0;
    copy64(pristine, __task_start, region_size);
    for (int i = 0; i < DESK_SLOTS; i++) tasks[i].state = T_FREE;
    focus_slot = -1;
    running = 1;
    return 1;
}

void desk_task_owns_audio(void)
{
    if (!current) return;
    for (int i = 0; i < DESK_SLOTS; i++) tasks[i].owns_audio = 0;
    current->owns_audio = 1;
}

static void release(desk_task* t)
{
    if (t->owns_audio) { t->owns_audio = 0; audio_player_stop(); }
    for (int i = 0; i < TRACKS; i++)
        if (t->alloc[i].addr)
        {
            pmm_free_pages(t->alloc[i].addr, t->alloc[i].pages);
            t->alloc[i].addr = 0;
        }
    pages_free(t->memory, region_size);
    pages_free(t->stack, STACK_PAGES * 4096u);
    pages_free(t->text, TEXT_W * TEXT_H * 4u);
    pages_free(t->gfx, GFX_W * GFX_H * 4u);
    pages_free(t->front, GFX_W * GFX_H * 4u);
    t->memory = t->stack = 0;
    t->text = t->gfx = t->front = 0;
    t->state = T_FREE;
    game_sfx_stop();
}

void desk_stop(void)
{
    if (!running) return;
    for (int i = 0; i < DESK_SLOTS; i++)
        if (tasks[i].state != T_FREE) release(&tasks[i]);
    pages_free(pristine, region_size);
    pristine = 0;
    running = 0;
}

static void set_string(char* out, int cap, const char* in)
{
    int n = 0;
    while (in && in[n] && n + 1 < cap) { out[n] = in[n]; n++; }
    out[n] = '\0';
}

int desk_spawn(const char* cmd1, const char* cmd2, const char* title)
{
    desk_task* t = 0;
    int slot;

    if (!running || current) return -1;
    for (slot = 0; slot < DESK_SLOTS; slot++)
        if (tasks[slot].state == T_FREE) { t = &tasks[slot]; break; }
    if (!t) return -1;

    t->memory = pages_alloc(region_size, HUGE_PAGE / 4096u);
    t->stack = pages_alloc(STACK_PAGES * 4096u, 1);
    t->text = pages_alloc(TEXT_W * TEXT_H * 4u, 1);
    t->gfx = t->front = 0;
    if (!t->memory || !t->stack || !t->text)
    {
        release(t);
        return -1;
    }
    copy64(t->memory, pristine, region_size);
    for (int i = 0; i < TEXT_W * TEXT_H; i++) t->text[i] = 0;

    set_string(t->cmd[0], sizeof(t->cmd[0]), cmd1);
    set_string(t->cmd[1], sizeof(t->cmd[1]), cmd2);
    set_string(t->title, sizeof(t->title), title);
    t->gfx_on = 0;
    t->cwd = current_dir;
    t->key_head = t->key_tail = 0;
    t->last_mods = 0;
    t->ctrl_c = t->close_gfx = 0;
    t->mx = t->my = t->mb = t->focused = 0;
    t->wheel = 0;
    t->owns_audio = 0;
    t->wake = 0;
    t->terminate_pending = 0;
    t->terminate_at = 0;
    t->dirty = 1;
    t->text_hash = 0;
    t->cycles = 0;
    t->cpu = 0;
    t->disk_io_bytes = 0;
    t->disk_percent = 0;

    /* first switch "returns" into task_main with the ABI's stack alignment */
    uint64_t* sp = (uint64_t*)(t->stack + STACK_PAGES * 4096u);
    *--sp = 0;
    *--sp = (uint64_t)(uintptr_t)task_main;
    for (int i = 0; i < 6; i++) *--sp = 0;
    t->rsp = (uint64_t)(uintptr_t)sp;
    t->state = T_LIVE;
    return slot;
}

static char request_cmd[200], request_title[40];
static uint16_t request_dir;

void desk_request_open(const char* command, const char* title)
{
    if (!current) return;
    set_string(request_cmd, sizeof(request_cmd), command);
    set_string(request_title, sizeof(request_title), title);
    request_dir = current_dir;
}

unsigned int desk_run(void)
{
    unsigned int changed = 0;
    unsigned long long now;

    if (!running || current) return 0;
    if (request_cmd[0])
    {
        uint16_t saved = current_dir;
        current_dir = request_dir;
        desk_spawn(request_cmd, 0, request_title);
        current_dir = saved;
        request_cmd[0] = '\0';
    }
    sample_cpu();
    for (int i = 0; i < DESK_SLOTS; i++)
    {
        desk_task* t = &tasks[i];
        if (t->state != T_LIVE) continue;

        now = timer_ms();
        /* A normal taskkill first raises Ctrl+C; unresponsive tasks are
         * reclaimed after a bounded grace period so they cannot leak memory. */
        if (t->terminate_pending && now >= t->terminate_at) { release(t); continue; }
        /* a graphics window was closed and the program ignored Ctrl+C */
        if (t->close_gfx && !t->gfx_on) t->close_gfx = 0;
        if (t->close_gfx && now >= t->close_at) { release(t); continue; }

        if (now >= t->wake) enter(t);
        if (t->state == T_DONE) { release(t); continue; }

        /* text is drawn in place: look for a change */
        uint32_t hash = 2166136261u;
        for (int p = 0; p < TEXT_W * TEXT_H; p += 3)
            hash = (hash ^ t->text[p]) * 16777619u;
        if (hash != t->text_hash) { t->text_hash = hash; t->dirty |= 1u; }

        /* a program that draws straight to the screen never presents */
        now = timer_ms();
        if (t->gfx_on && now - t->presented > 250 && now - t->scanned > 40)
        {
            t->scanned = now;
            hash = 2166136261u;
            for (int p = 0; p < GFX_W * GFX_H; p += 3)
                hash = (hash ^ t->gfx[p]) * 16777619u;
            if (hash != t->gfx_hash)
            {
                t->gfx_hash = hash;
                copy64(t->front, t->gfx, GFX_W * GFX_H * 4u);
                t->dirty |= 2u;
            }
        }

        changed |= t->dirty << (i * 2);
        t->dirty = 0;
    }
    return changed;
}

/* ---------- desktop queries and events ---------------------------------- */

int desk_state(int slot)
{
    if (slot < 0 || slot >= DESK_SLOTS || tasks[slot].state != T_LIVE) return 0;
    return tasks[slot].gfx_on ? 3 : 1;
}

const char* desk_title(int slot)
{
    if (slot < 0 || slot >= DESK_SLOTS || tasks[slot].state == T_FREE) return "";
    return tasks[slot].title;
}

int desk_proc_info(int slot, desk_proc* out)
{
    if (desk_state(slot) == 0) return 0;
    desk_task* t = &tasks[slot];
    out->title = t->title;
    out->graphics = t->gfx_on;
    out->cpu = t->cpu;
    out->disk = t->disk_percent;
    out->bytes = region_size + STACK_PAGES * 4096ull + TEXT_W * TEXT_H * 4ull;
    if (t->gfx) out->bytes += GFX_W * GFX_H * 4ull;
    if (t->front) out->bytes += GFX_W * GFX_H * 4ull;
    for (int i = 0; i < TRACKS; i++)
        if (t->alloc[i].addr) out->bytes += t->alloc[i].pages * 4096ull;
    return 1;
}

static int name_char(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
}

static int canonical_name(const char* in, char* out, size_t cap)
{
    size_t n = 0;
    if (!in || !out || cap == 0) return 0;
    while (*in && n + 1 < cap)
    {
        unsigned char c = (unsigned char)*in++;
        if (!name_char(c)) continue; /* titles become one token: "NwOS Prompt" -> "NwOSPrompt" */
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + ('a' - 'A'));
        out[n++] = (char)c;
    }
    out[n] = '\0';
    return n != 0;
}

int desk_task_name(int slot, char* out, size_t cap)
{
    if (slot < 0 || slot >= DESK_SLOTS || desk_state(slot) == 0) return 0;
    return canonical_name(tasks[slot].title, out, cap);
}

static int is_protected_service_name(const char* name)
{
    static const char* const protected_names[] = {
        "kernel", "nwoskernel", "init", "idle", "scheduler",
        "memorymanager", "filesystem", "desktop", "display",
        "input", "network", "audio", "shellruntime", "compositor", 0
    };
    char key[48];
    if (!canonical_name(name, key, sizeof(key))) return 0;
    for (int i = 0; protected_names[i]; i++)
        if (strcmp(key, protected_names[i]) == 0) return 1;
    return 0;
}

/* 1 = graceful request, 2 = immediate force, 3 = force current task after it returns,
 * -1 = not found, -2 = privilege required. */
int desk_terminate_slot(int slot, int force, int privileged)
{
    desk_task* t;
    char key[48];
    if (slot < 0 || slot >= DESK_SLOTS || desk_state(slot) == 0) return -1;
    t = &tasks[slot];
    (void)canonical_name(t->title, key, sizeof(key));

    /* The graphical shell prompt is user-visible but system-managed. */
    if (strcmp(key, "nwosprompt") == 0 && (!force || !privileged))
        return -2;
    if (force && strcmp(key, "nwosprompt") == 0 && !privileged)
        return -2;

    if (current == t)
    {
        /* Never free the stack currently executing taskkill. Raise the task-local
         * cancel flag and let the VM unwind; the deadline is a fallback for native
         * tasks that do not poll for cancellation. */
        t->ctrl_c = 1;
        t->terminate_pending = 1;
        t->terminate_at = timer_ms() + 1500;
        t->wake = 0;
        return force ? 3 : 1;
    }

    if (force)
    {
        if (is_protected_service_name(key) && !privileged) return -2;
        release(t);
        return 2;
    }

    if (!t->terminate_pending)
    {
        t->ctrl_c = 1;
        t->terminate_pending = 1;
        t->terminate_at = timer_ms() + 1500;
        t->wake = 0;
    }
    return 1;
}

int desk_terminate_name(const char* name, int force, int privileged)
{
    char wanted[48], found[48];
    if (!canonical_name(name, wanted, sizeof(wanted))) return -1;
    if (is_protected_service_name(wanted)) return privileged ? -4 : -2;
    for (int i = 0; i < DESK_SLOTS; i++)
    {
        if (!desk_task_name(i, found, sizeof(found))) continue;
        if (strcmp(wanted, found) == 0)
            return desk_terminate_slot(i, force, privileged);
    }
    return -1;
}

void desk_track_disk_io(unsigned int bytes)
{
    if (!current || bytes == 0) return;
    if (current->disk_io_bytes <= 0xFFFFFFFFFFFFFFFFull - bytes)
        current->disk_io_bytes += bytes;
}

void desk_kill(int slot)
{
    if (desk_state(slot) == 0 || current) return;
    release(&tasks[slot]);
}

void desk_close(int window)
{
    int slot = window >> 1;
    if (desk_state(slot) == 0 || current) return;
    desk_task* t = &tasks[slot];
    if (window & 1)
    {
        if (!t->gfx_on) return;
        t->ctrl_c = 1;
        t->close_gfx = 1;
        t->close_at = timer_ms() + 1500;
        t->wake = 0;
    }
    else
        release(t);
}

void desk_send_key(int slot, int key)
{
    if (desk_state(slot) == 0) return;
    desk_task* t = &tasks[slot];
    if (key == 3) t->ctrl_c = 1;
    int next = (t->key_head + 1) % KEYS;
    if (next == t->key_tail) return;
    t->keys[t->key_head] = key;
    t->mods[t->key_head] = keyboard_get_last_event_modifiers();
    t->key_head = next;
}

void desk_wheel(int slot, int notches)
{
    if (desk_state(slot) == 0) return;
    tasks[slot].wheel += notches;
    tasks[slot].wake = 0;
}

int desk_task_take_wheel(void)
{
    int value = current->wheel;
    current->wheel = 0;
    return value;
}

void desk_set_rect(int x, int y, int w, int h)
{
    rect_x = x; rect_y = y; rect_w = w; rect_h = h;
}

static const uint32_t* window_pixels(int window, int* w, int* h)
{
    int slot = window >> 1;
    if (desk_state(slot) == 0) return 0;
    desk_task* t = &tasks[slot];
    if (window & 1)
    {
        if (!t->gfx_on) return 0;
        *w = GFX_W; *h = GFX_H;
        return t->front;
    }
    *w = TEXT_W; *h = TEXT_H;
    return t->text;
}

void desk_blit(int window)
{
    int w, h;
    const uint32_t* src = window_pixels(window, &w, &h);
    if (src) fb_blit_surface(src, w, h, rect_x, rect_y, rect_w, rect_h);
}

void desk_present(int window)
{
    desk_blit(window);
    fb_present_rect(rect_x, rect_y, rect_w, rect_h);
}

/* Tell the focused program where the pointer is, in its own coordinates. */
void desk_mouse(int window, int allow_buttons)
{
    int slot = window >> 1;
    int w, h;

    for (int i = 0; i < DESK_SLOTS; i++) { tasks[i].focused = 0; tasks[i].mb = 0; }
    focus_slot = -1;
    if (window < 0 || !window_pixels(window, &w, &h) || rect_w <= 0 || rect_h <= 0)
        return;

    desk_task* t = &tasks[slot];
    focus_slot = slot;
    t->focused = 1;
    /* only the window that shows the program's current screen has the mouse */
    if ((window & 1) != (t->gfx_on ? 1 : 0)) return;
    int x = (mouse_x() - rect_x) * w / rect_w;
    int y = (mouse_y() - rect_y) * h / rect_h;
    int inside = x >= 0 && y >= 0 && x < w && y < h;
    t->mx = x < 0 ? 0 : x >= w ? w - 1 : x;
    t->my = y < 0 ? 0 : y >= h ? h - 1 : y;
    t->mb = allow_buttons && inside ? mouse_buttons() : 0;
}

/* ---------- services for the running task ------------------------------- */

int desk_active(void) { return running; }
int desk_in_task(void) { return current != 0; }

int desk_task_pollkey(void)
{
    desk_task* t = current;

    cursor_service();           /* blinking block cursor */
    if (t->key_head == t->key_tail)
    {
        desk_yield();
        if (t->key_head == t->key_tail) return 0;
    }
    int key = t->keys[t->key_tail];
    t->last_mods = t->mods[t->key_tail];
    t->key_tail = (t->key_tail + 1) % KEYS;
    return key;
}

int desk_task_ctrl_c(void)
{
    int value = current->ctrl_c;
    current->ctrl_c = 0;
    return value;
}

int desk_task_focused(void) { return current->focused; }
uint8_t desk_task_modifiers(void) { return current->last_mods; }
int desk_task_mouse_x(void) { return current->mx; }
int desk_task_mouse_y(void) { return current->my; }
int desk_task_mouse_buttons(void) { return current->mb; }

void desk_task_present(void)
{
    desk_task* t = current;
    if (t->gfx_on)
    {
        copy64(t->front, t->gfx, GFX_W * GFX_H * 4u);
        t->presented = timer_ms();
        t->dirty |= 2u;
    }
    else
        t->dirty |= 1u;
    desk_yield();
}

void desk_task_graphics_begin(void)
{
    desk_task* t = current;
    if (t->gfx_on) return;
    if (!t->gfx) t->gfx = pages_alloc(GFX_W * GFX_H * 4u, 1);
    if (!t->front) t->front = pages_alloc(GFX_W * GFX_H * 4u, 1);
    if (!t->gfx || !t->front) return;       /* draw over the text instead */
    for (int i = 0; i < GFX_W * GFX_H; i++) t->gfx[i] = t->front[i] = 0;
    terminal_save_screen();
    t->gfx_on = 1;
    t->gfx_hash = 0;
    t->presented = timer_ms();
    t->dirty |= 2u;
    fb_virtual_target(t->gfx, GFX_W, GFX_H);
}

void desk_task_graphics_end(void)
{
    desk_task* t = current;
    if (!t->gfx_on) return;
    t->gfx_on = 0;
    t->close_gfx = 0;
    t->ctrl_c = 0;
    t->dirty |= 1u;
    fb_virtual_target(t->text, TEXT_W, TEXT_H);
    terminal_restore_screen();
}

static int track_paused;
void desk_track_pause(void) { track_paused++; }
void desk_track_resume(void) { track_paused--; }

/* Physical pages a task asked for are returned if its window is closed. */
void desk_track_alloc(uintptr_t addr, size_t pages)
{
    if (!current || !addr || track_paused) return;
    for (int i = 0; i < TRACKS; i++)
        if (!current->alloc[i].addr)
        {
            current->alloc[i].addr = addr;
            current->alloc[i].pages = pages;
            return;
        }
}

void desk_track_free(uintptr_t addr)
{
    if (!current || track_paused) return;
    for (int i = 0; i < TRACKS; i++)
        if (current->alloc[i].addr == addr) current->alloc[i].addr = 0;
}

/* ---------- launching ---------------------------------------------------- */

static const char* const app_dirs[2] = { "/sys/nwsys/games", "/sys/nwsys/apps" };

static int ends_with(const char* s, const char* ext)
{
    int n = 0, e = 0;
    while (s[n]) n++;
    while (ext[e]) e++;
    if (n <= e) return 0;
    for (int i = 0; i < e; i++)
    {
        char c = s[n - e + i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != ext[i]) return 0;
    }
    return 1;
}

static void append(char* out, int cap, const char* s)
{
    int n = 0;
    while (out[n]) n++;
    while (*s && n + 1 < cap) out[n++] = *s++;
    out[n] = '\0';
}

/* The index-th .HC source (alphabetically) of a Start menu folder. */
static const char* hc_entry(int category, int index, int* count)
{
    const char* found[48];
    int n = 0;
    int dir;

    if (category < 0 || category > 1) return "";
    dir = fs_resolve_dir_path(app_dirs[category]);
    for (int i = 1; dir >= 0 && i < fs_dir_cap && n < 48; i++)
    {
        if (!directory[i].used || directory[i].type != FS_TYPE_FILE ||
            directory[i].parent != dir || !ends_with(directory[i].name, ".hc"))
            continue;
        int at = n++;
        while (at > 0 && strcmp(found[at - 1], directory[i].name) > 0)
        {
            found[at] = found[at - 1];
            at--;
        }
        found[at] = directory[i].name;
    }
    if (count) *count = n;
    return index >= 0 && index < n ? found[index] : "";
}

int desk_list_count(int category)
{
    int count = 0;
    hc_entry(category, -1, &count);
    return count;
}

const char* desk_list_name(int category, int index)
{
    static char name[32];
    const char* file = hc_entry(category, index, 0);
    int n = 0;

    while (file[n] && n + 1 < (int)sizeof(name)) { name[n] = file[n]; n++; }
    name[n > 3 ? n - 3 : n] = '\0';     /* drop ".HC" */
    return name;
}

/* "compile into /tmp, then run": the terminal shows the compiler first and a
   graphics window appears once the program draws. */
static int spawn_hc(const char* file, const char* run_in, const char* title)
{
    char cmd[160] = "";
    char base[48];
    int n = 0;

    while (file[n] && n + 1 < (int)sizeof(base)) { base[n] = file[n]; n++; }
    base[n > 3 ? n - 3 : n] = '\0';

    fs_ensure_dir_path("/tmp");
    append(cmd, sizeof(cmd), "holyc ");
    append(cmd, sizeof(cmd), file);
    append(cmd, sizeof(cmd), " -o /tmp/");
    append(cmd, sizeof(cmd), base);
    append(cmd, sizeof(cmd), ".nwo && ");
    if (run_in)
    {
        append(cmd, sizeof(cmd), "cd ");
        append(cmd, sizeof(cmd), run_in);
        append(cmd, sizeof(cmd), " && ");
    }
    append(cmd, sizeof(cmd), "run /tmp/");
    append(cmd, sizeof(cmd), base);
    append(cmd, sizeof(cmd), ".nwo");
    return desk_spawn(cmd, 0, title ? title : base);
}

int desk_launch(int category, int index)
{
    char file[48];
    char title[40];
    const char* name = hc_entry(category, index, 0);
    uint16_t saved = current_dir;
    int dir, slot, n = 0;

    if (!name[0] || current) return -1;
    while (name[n] && n + 1 < (int)sizeof(file)) { file[n] = name[n]; n++; }
    file[n] = '\0';
    set_string(title, sizeof(title), desk_list_name(category, index));

    dir = fs_resolve_dir_path(app_dirs[category]);
    if (dir < 0) return -1;
    current_dir = (uint16_t)dir;    /* sources include files next to them */
    /* apps save where the user can find the files; games stay with their data */
    slot = spawn_hc(file, category == 1 ? "~" : 0, title);
    current_dir = saved;
    return slot;
}

/* Compile a program of /sys/nwsys/apps and run it in `folder`. */
static int spawn_viewer(const char* source, const char* file)
{
    char cmd[160] = "";
    char folder[96];
    char base[32];
    int n = 0;

    set_string(folder, sizeof(folder), fs_current_path());
    while (source[n] && source[n] != '.' && n + 1 < (int)sizeof(base))
    { base[n] = source[n]; n++; }
    base[n] = '\0';

    fs_ensure_dir_path("/tmp");
    append(cmd, sizeof(cmd), "cd /sys/nwsys/apps && holyc ");
    append(cmd, sizeof(cmd), source);
    append(cmd, sizeof(cmd), " -o /tmp/");
    append(cmd, sizeof(cmd), base);
    append(cmd, sizeof(cmd), ".nwo && cd ");
    append(cmd, sizeof(cmd), folder);
    append(cmd, sizeof(cmd), " && run /tmp/");
    append(cmd, sizeof(cmd), base);
    append(cmd, sizeof(cmd), ".nwo");
    /* `run` starts a program in the folder of the .nwo (/tmp), so hand over
       a full path: the file, or else the folder to look into */
    append(cmd, sizeof(cmd), " \"");
    append(cmd, sizeof(cmd), folder);
    if (file)
    {
        if (folder[1]) append(cmd, sizeof(cmd), "/");
        append(cmd, sizeof(cmd), file);
    }
    append(cmd, sizeof(cmd), "\"");
    return desk_spawn(cmd, 0, base);
}

int desk_app(int kind, const char* path)
{
    uint16_t saved = current_dir;
    char dir[160];
    const char* file = 0;
    int slot = -1;

    if (path && path[0])
    {
        /* run next to the file */
        int cut = 0;
        set_string(dir, sizeof(dir), path);
        for (int i = 0; dir[i]; i++)
            if (dir[i] == '/') cut = i;
        file = path + cut + 1;
        dir[cut ? cut : 1] = '\0';
        int at = fs_resolve_dir_path(dir);
        if (at < 0) return -1;
        current_dir = (uint16_t)at;
    }
    else
        fs_enter_user_home();

    if (kind == DESK_APP_PROMPT) slot = desk_spawn(0, 0, "NwOS Prompt");
    else if (kind == DESK_APP_ENGINE)
        slot = desk_spawn("NwEngine", 0, "NwEngine");
    else if (kind == DESK_APP_PAINT)
    {
        char cmd[160] = "Paint";
        if (file)
        {
            cmd[0] = '\0';
            append(cmd, sizeof(cmd), "openAs \"");
            append(cmd, sizeof(cmd), file);
            append(cmd, sizeof(cmd), "\" Paint");
        }
        slot = desk_spawn(cmd, 0, "Paint");
    }
    else if (kind == DESK_APP_PLAYER)
        slot = spawn_viewer("MediaPlayer.HC", file);
    else if (kind == DESK_APP_PHOTOS)
        slot = spawn_viewer("Photos.HC", file);
    current_dir = saved;
    return slot;
}

/* Open a file of the current folder with whatever handles its type. */
int desk_open_file(const char* name, int how)
{
    char cmd[160] = "";

    (void)how;
    if (!name || !name[0]) return -1;
    if (ends_with(name, ".hc")) return spawn_hc(name, 0, 0);
    if (ends_with(name, ".png") || ends_with(name, ".jpg") ||
        ends_with(name, ".jpeg"))
        return spawn_viewer("Photos.HC", name);
    if (ends_with(name, ".wav")) return spawn_viewer("MediaPlayer.HC", name);
    if (ends_with(name, ".nwo")) append(cmd, sizeof(cmd), "run ");
    else if (ends_with(name, ".obj")) append(cmd, sizeof(cmd), "NwEngine ");
    else append(cmd, sizeof(cmd), "cat ");
    append(cmd, sizeof(cmd), name);
    return desk_spawn(cmd, 0, name);
}

/* ---------- persistent taskbar pins ------------------------------------- */

enum { TB_EXPLORER = 1, TB_PROMPT, TB_TASKMGR, TB_SETTINGS,
       TB_NOTEPAD, TB_CALCULATOR, TB_CUSTOM = 8 };

static int taskbar_window_identity(int window, char* title, int title_cap,
                                   char* command, int command_cap,
                                   char* cwd, int cwd_cap)
{
    if (title && title_cap) title[0] = '\0';
    if (command && command_cap) command[0] = '\0';
    if (cwd && cwd_cap) cwd[0] = '\0';

    if (window == 1) return TB_EXPLORER;
    if (window == 2) return TB_NOTEPAD;
    if (window == 3) return TB_CALCULATOR;
    if (window == 4) return TB_SETTINGS;
    if (window == 5) return TB_TASKMGR;
    if (window < 6) return 0;

    int slot = (window - 6) / 2;
    if (slot < 0 || slot >= DESK_SLOTS || desk_state(slot) == 0) return 0;
    desk_task* t = &tasks[slot];
    if (strcmp(t->title, "NwOS Prompt") == 0) return TB_PROMPT;
    if (!t->cmd[0][0]) return 0;

    if (title && title_cap) set_string(title, title_cap, t->title);
    if (command && command_cap) set_string(command, command_cap, t->cmd[0]);
    if (cwd && cwd_cap)
    {
        uint16_t saved = current_dir;
        current_dir = t->cwd;
        set_string(cwd, cwd_cap, fs_current_path());
        current_dir = saved;
    }
    return TB_CUSTOM;
}

int desk_taskbar_count(void) { return desktop_taskbar_count(); }
int desk_taskbar_kind(int index) { return desktop_taskbar_kind(index); }
const char* desk_taskbar_title(int index) { return desktop_taskbar_title(index); }
void desk_taskbar_move(int from, int to) { desktop_taskbar_move(from, to); }
void desk_taskbar_remove(int index) { desktop_taskbar_remove(index); }

int desk_taskbar_toggle_window(int window)
{
    char title[40], command[160], cwd[128];
    int kind = taskbar_window_identity(window, title, sizeof(title),
                                       command, sizeof(command), cwd, sizeof(cwd));
    if (!kind) return 0;
    return desktop_taskbar_toggle(kind, title, command, cwd);
}

int desk_taskbar_is_window_pinned(int window)
{
    char title[40], command[160], cwd[128];
    int kind = taskbar_window_identity(window, title, sizeof(title),
                                       command, sizeof(command), cwd, sizeof(cwd));
    if (!kind) return 0;
    return desktop_taskbar_has(kind, title, command, cwd);
}

int desk_taskbar_find_window(int index)
{
    int kind = desktop_taskbar_kind(index);
    if (kind == TB_EXPLORER) return 1;
    if (kind == TB_NOTEPAD) return 2;
    if (kind == TB_CALCULATOR) return 3;
    if (kind == TB_SETTINGS) return 4;
    if (kind == TB_TASKMGR) return 5;

    for (int slot = 0; slot < DESK_SLOTS; slot++)
    {
        if (desk_state(slot) == 0) continue;
        desk_task* t = &tasks[slot];
        if (kind == TB_PROMPT && strcmp(t->title, "NwOS Prompt") == 0)
            return 6 + slot * 2;
        if (kind == TB_CUSTOM &&
            strcmp(t->title, desktop_taskbar_title(index)) == 0 &&
            strcmp(t->cmd[0], desktop_taskbar_command(index)) == 0)
        {
            char cwd[128];
            uint16_t saved = current_dir;
            current_dir = t->cwd;
            set_string(cwd, sizeof(cwd), fs_current_path());
            current_dir = saved;
            if (strcmp(cwd, desktop_taskbar_cwd(index)) == 0)
                return 6 + slot * 2;
        }
    }
    return -1;
}

int desk_taskbar_launch(int index)
{
    int kind = desktop_taskbar_kind(index);
    if (kind == TB_EXPLORER) return 1;
    if (kind == TB_TASKMGR) return 5;
    if (kind == TB_SETTINGS) return 4;
    if (kind == TB_NOTEPAD) return 2;
    if (kind == TB_CALCULATOR) return 3;

    if (kind == TB_PROMPT)
    {
        int slot = desk_app(DESK_APP_PROMPT, 0);
        return slot < 0 ? -1 : 6 + slot * 2;
    }
    if (kind == TB_CUSTOM)
    {
        const char* cwd = desktop_taskbar_cwd(index);
        const char* command = desktop_taskbar_command(index);
        const char* title = desktop_taskbar_title(index);
        int dir = fs_resolve_dir_path(cwd);
        if (dir < 0 || !command[0]) return -1;
        uint16_t saved = current_dir;
        current_dir = (uint16_t)dir;
        int slot = desk_spawn(command, 0, title);
        current_dir = saved;
        return slot < 0 ? -1 : 6 + slot * 2;
    }
    return -1;
}

/* ---------- nw::shi / nw::shs operations from gui.nw --------------------- */

/* The NwOS sword (or the furry picture) at the current rectangle's corner. */
static void draw_logo(int size)
{
    if (size <= 0 || size > 256) return;

    if (theme_furry_active())
    {
        int w, h;
        theme_logo_fit(size, size, &w, &h);
        theme_logo_draw(rect_x + (size - w) / 2, rect_y + (size - h) / 2, w, h);
        return;
    }

    if (size < 32)      /* a tiny sword: the lettering would be unreadable */
    {
        int u = size / 16 ? size / 16 : 1;
        fb_draw_rect(rect_x + u * 7, rect_y, u * 2, u, 0x00FFFFFF);
        fb_draw_rect(rect_x + u * 6, rect_y + u, u * 4, u * 9, 0x00404040);
        fb_draw_rect(rect_x + u * 7, rect_y + u, u * 2, u * 9, 0x00F0F0F0);
        fb_draw_rect(rect_x + u * 3, rect_y + u * 10, u * 10, u * 2, 0x00603000);
        fb_draw_rect(rect_x + u * 4, rect_y + u * 10, u * 8, u, 0x00E09020);
        fb_draw_rect(rect_x + u * 7, rect_y + u * 12, u * 2, u * 3, 0x00A06000);
        fb_draw_rect(rect_x + u * 6, rect_y + u * 15, u * 4, u, 0x00603000);
        return;
    }

    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
        {
            unsigned int p = LogoNwOS[(y * 64 / size) * 64 + x * 64 / size];
            unsigned int r = (p >> 11) & 31u, g = (p >> 5) & 63u, b = p & 31u;
            if (r < 3 && g < 6 && b < 3) continue;     /* its black backdrop */
            fb_draw_rect(rect_x + x, rect_y + y, 1, 1,
                         (r * 255 / 31) << 16 | (g * 255 / 63) << 8 |
                         (b * 255 / 31));
        }
}

#define DISK_ROWS 8

static struct
{
    char title[32], detail[48], space[48];
    int percent;            /* -1: no NwOS file system */
    int current;            /* the volume the files window shows */
} disks[DISK_ROWS];

static void put_size(char* out, int cap, unsigned long long bytes)
{
    char number[24];
    format_size_buf(bytes, number, sizeof(number));
    append(out, cap, number);
}

static void add_disk(int row, const char* name, char letter,
                     const char* detail, unsigned long long size,
                     const fs_usage_t* usage, int is_current)
{
    char drive[5] = { ' ', '(', letter, ':', 0 };

    set_string(disks[row].title, sizeof(disks[row].title), name);
    if (letter)
    {
        append(disks[row].title, sizeof(disks[row].title), drive);
        append(disks[row].title, sizeof(disks[row].title), ")");
    }
    set_string(disks[row].detail, sizeof(disks[row].detail), detail);
    disks[row].space[0] = 0;
    disks[row].current = is_current;
    if (usage)
    {
        disks[row].percent = (int)usage->used_percent;
        put_size(disks[row].space, 48, usage->free_bytes);
        append(disks[row].space, 48, " free of ");
        put_size(disks[row].space, 48, usage->capacity_bytes);
    }
    else
    {
        disks[row].percent = -1;
        put_size(disks[row].space, 48, size);
        append(disks[row].space, 48, ", no NwOS files");
    }
}

static int disk_usb[DISK_ROWS];    /* flash drive + 1, 0 = not one */

/* a flash drive, or an NTFS partition of an internal disk */
static void add_usb(int row, int drive)
{
    int kind = usbfs_kind(drive);
    int usb = drive < usbfs_usb_count();

    set_string(disks[row].title, sizeof(disks[row].title),
               usb ? "USB Drive: " : "NTFS Disk: ");
    append(disks[row].title, sizeof(disks[row].title), usbfs_label(drive));
    set_string(disks[row].detail, sizeof(disks[row].detail), usbfs_model(drive));
    if (kind == USBFS_NTFS)
        append(disks[row].detail, sizeof(disks[row].detail), ", NTFS read-only");
    disks[row].space[0] = 0;
    disks[row].current = 0;
    disks[row].percent = -1;
    disk_usb[row] = drive + 1;
    unsigned long long total = usbfs_bytes(drive);
    if (!kind || !total)
    {
        put_size(disks[row].space, 48, total);
        append(disks[row].space, 48, ", unknown file system");
        return;
    }
    unsigned long long free_bytes = usbfs_free_bytes(drive);
    if (free_bytes > total) free_bytes = total;
    disks[row].percent = (int)((total - free_bytes) / (total / 100 + 1));
    put_size(disks[row].space, 48, free_bytes);
    append(disks[row].space, 48, " free of ");
    put_size(disks[row].space, 48, total);
}

static int scan_disks(void)
{
    int rows = 0;
    for (int i = 0; i < DISK_ROWS; i++) disk_usb[i] = 0;
    fs_usage_t usage;

    if (fs_ram_mode && fs_usage_current(&usage))
        add_disk(rows++, "RAM disk", 0, "Live system, cleared on restart",
                 0, &usage, 1);
    for (int i = 0; i < ata_drive_count() && rows < DISK_ROWS; i++)
    {
        ata_drive_t* drive = ata_get_drive(i);
        if (!drive) continue;
        int has = fs_drive_has_fs(i) && fs_drive_usage(i, &usage);
        add_disk(rows++, "Local Disk", drive->letter, drive->model,
                 (unsigned long long)drive->sectors * 512ULL,
                 has ? &usage : 0, !fs_ram_mode && i == fs_current_drive);
    }
    for (int i = 0; i < usbfs_count() && rows < DISK_ROWS; i++)
        add_usb(rows++, i);
    return rows;
}

/* a terminal that starts in a folder: the one the Computer window shows
 * (0) or the Desktop (1) */
static void open_prompt(int which)
{
    char command[160] = "cd ", path[150];
    uint16_t saved = current_dir;

    if (which == 1)
    {
        fs_enter_user_home();
        set_string(path, sizeof(path), fs_current_path());
        append(path, sizeof(path), "/Desktop");
        current_dir = saved;
    }
    else
        set_string(path, sizeof(path), fs_current_path());
    append(command, sizeof(command), path);
    desk_spawn(command, 0, "NwOS Prompt");
}

int desk_shi(int op, int a)
{
    switch (op)
    {
        case 100: return (int)desk_run();
        case 101: return desk_state(a);
        case 102: desk_close(a); return 0;
        case 103: desk_send_key(a >> 21, a & 0x1FFFFF); return 0;
        case 104: rect_x = (a >> 16) - 4096; rect_y = (a & 0xFFFF) - 4096; return 0;
        case 105: rect_w = a >> 16; rect_h = a & 0xFFFF; return 0;
        case 106: desk_blit(a); return 0;
        case 107: desk_present(a); return 0;
        case 108: desk_mouse(a < 0 ? -1 : a >> 1, a < 0 ? 0 : a & 1); return 0;
        case 109: return desk_app(DESK_APP_PROMPT, 0);
        case 110: return desk_launch(a / 1000, a % 1000);
        case 111: return desk_list_count(a);
        case 114: { int wanted = logout_wanted; logout_wanted = 0; return wanted; }
        case 115: return audio_volume();
        case 116: audio_set_volume(a); return 0;
        case 117: if (audio_init()) game_sfx_play(5); return 0;
        case 118:
        {
            int day, month, year;
            get_date(&day, &month, &year);
            return year * 10000 + month * 100 + day;
        }
        case 119: draw_logo(a); return 0;
        case 120: return theme_furry_active();
        case 121: return scan_disks();
        case 122: return a >= 0 && a < DISK_ROWS ? disks[a].percent : -1;
        case 123: return a >= 0 && a < DISK_ROWS ? disks[a].current : 0;
        case 124: return mouse_take_wheel();
        case 125: desk_wheel(a >> 8, (a & 0xFF) - 128); return 0;
        /* desktop icons */
        case 148: desk_app(a, 0); return 0;
        case 150: open_prompt(a); return 0;
        case 151: taskmgr_windows(a); taskmgr_draw(rect_x, rect_y, rect_w, rect_h); return 0;
        case 152: return taskmgr_click((a >> 16) - 4096, (a & 0xFFFF) - 4096);
        case 153: return taskmgr_key(a);
        case 149:
        {
            const char* label = desktop_label(a);
            int n = 0;
            while (label[n]) n++;
            return n;
        }
        case 130: return desktop_scan();
        case 131: return desktop_info(a);
        case 132: desktop_move(a >> 24, (a >> 12) & 0xFFF, a & 0xFFF); return 0;
        case 133: return desktop_open(a);
        case 134: return desktop_flags(a);
        case 135: desktop_action(a >> 8, a & 0xFF); return 0;
        case 136: return desktop_open_notepad(a);
        /* a file of the Computer window */
        case 137:
        case 138:
        case 139:
        {
            const char* name = 0;
            int type = 0;
            unsigned int size = 0;
            if (!fs_dir_entry(a, &name, &type, &size) || !name) return GUI_NONE;
            if (op == 138) return desktop_open_paint(name);
            if (op == 139)
            {
                char path[256];
                set_string(path, sizeof(path), fs_current_path());
                if (path[1]) append(path, sizeof(path), "/");
                append(path, sizeof(path), name);
                notepad_open(path);
                return GUI_NOTEPAD;
            }
            return shell_open(name);
        }
        case 140: notepad_draw(rect_x, rect_y, rect_w, rect_h); return 0;
        case 141: notepad_click((a >> 16) - 4096, (a & 0xFFFF) - 4096); return 0;
        case 142: notepad_key(a); return 0;
        case 143: notepad_wheel(a - 128); return 0;
        case 144:
            if (a >= 0 && a < DISK_ROWS && disk_usb[a])
            {
                usbview_open(disk_usb[a] - 1);
                return 1;
            }
            return 0;
        case 145: usbview_draw(rect_x, rect_y, rect_w, rect_h); return 0;
        case 146: return usbview_click((a >> 16) - 4096, (a & 0xFFFF) - 4096);
        case 147: usbview_wheel(a - 128); return 0;
        /* keyboard modifiers, taskbar pins and network tray */
        case 154:
        {
            uint8_t mods = keyboard_get_modifiers();
            return ((mods & (KEY_MOD_LCTRL | KEY_MOD_RCTRL)) ? 1 : 0) |
                   ((mods & (KEY_MOD_LSHIFT | KEY_MOD_RSHIFT)) ? 2 : 0);
        }
        case 160: return desk_taskbar_count();
        case 161: return desk_taskbar_kind(a);
        case 162: desk_taskbar_move(a >> 8, a & 0xFF); return 0;
        case 163: return desk_taskbar_toggle_window(a);
        case 164: return desk_taskbar_launch(a);
        case 165: return desk_taskbar_is_window_pinned(a);
        case 166: return desk_taskbar_find_window(a);
        case 167: desk_taskbar_remove(a); return 0;
        case 170: return net_detect();
        case 171: return net_link_status();
        case 172: return net_is_ready();
        case 174: return rtl8822_present();
        case 175: return rtl8822_initialized();
        case 173:
        {
            int slot = desk_spawn("net", 0, "Network details");
            return slot < 0 ? -1 : 6 + slot * 2;
        }
        default: return 0;
    }
}

const char* desk_shs(int op, int a)
{
    if (op == 112) return desktop_taskbar_title(a);
    if (op == 113) return net_active_driver_name();
    if (op == 114) return net_detected_adapter_name();
    if (op == 100) return desk_title(a);
    if (op == 101) return desk_list_name(a / 1000, a % 1000);
    if (op == 110) return desktop_label(a);
    if (op == 111) return notepad_title();
    if (a >= 0 && a < DISK_ROWS)
    {
        if (op == 102) return disks[a].title;
        if (op == 103) return disks[a].space;
        if (op == 104) return disks[a].detail;
    }
    return "";
}
