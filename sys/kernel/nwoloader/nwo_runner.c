#include "../desk/desk.h"
#include "../audio/game_sfx.h"
#include "../nwo_loader.h"
#include "nwo_vm.h"
#include "nwo_native.h"
#include "nwo_runner.h"
#include "../fb.h"
#include "../../../include/kernelpanic.h"

void graphics_begin(void);
void fb_hide_cursor(void);
void fb_set_program_mouse(int visible);
void graphics_end(void);
void mouse_set_bounds(int width, int height);
void print(const char* text);
void print_int(int number);
void putchar_os(uint32_t c);

void print_error(const char* text);
void print_success(const char* text);

int fs_read_binary(const char* name, unsigned char* buffer, unsigned int max_size);
unsigned int fs_get_file_size(const char* name);

extern uint16_t current_dir;
int fs_resolve_dir_path(const char* path);

/* "bin/x.nwo" or "/dir/x.nwo": step into the folder while the file is
   loaded. Returns the file name to use from there. */
static const char* nwo_enter_parent(const char* path)
{
    static char dir[192];
    int slash = -1, i, parent;

    for (i = 0; path[i]; i++) if (path[i] == '/') slash = i;
    if (slash < 0 || slash >= (int)sizeof(dir) - 1) return path;
    for (i = 0; i < (slash ? slash : 1); i++) dir[i] = path[i];
    dir[i] = '\0';
    parent = fs_resolve_dir_path(dir);
    if (parent < 0) return path;
    current_dir = (uint16_t)parent;
    return path + slash + 1;
}

static int nwo_str_eq(const char* a, const char* b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++; b++;
    }
    return *a == *b;
}

static int nwo_starts_with(const char* s, const char* p)
{
    if (!s || !p) return 0;
    while (*p) {
        if (*s++ != *p++) return 0;
    }
    return 1;
}

static const char* nwo_base_name(const char* filename)
{
    const char* base = filename ? filename : "";
    const char* p = base;
    while (*p) {
        if (*p == '/' || *p == '\\')
            base = p + 1;
        ++p;
    }
    return base;
}

static int nwo_is_system_app(const char* filename)
{
    const char* base = nwo_base_name(filename);

    if (!filename) return 0;
    if (nwo_starts_with(filename, "/sys/") || nwo_starts_with(filename, "/bin/"))
        return 1;
    if (nwo_starts_with(filename, "sys/") || nwo_starts_with(filename, "bin/"))
        return 1;

    if (nwo_str_eq(base, "gui.nwo") ||
        nwo_str_eq(base, "testgui.nwo") ||
        nwo_str_eq(base, "shell.nwo") ||
        nwo_str_eq(base, "calculator.nwo"))
        return 1;

    return 0;
}

static int nwo_contains_bytes(const unsigned char* buf, unsigned int size, const char* needle)
{
    unsigned int nlen = 0;
    if (!buf || !needle) return 0;
    while (needle[nlen]) nlen++;
    if (nlen == 0 || size < nlen) return 0;
    for (unsigned int i = 0; i + nlen <= size; i++) {
        unsigned int j = 0;
        while (j < nlen && buf[i + j] == (unsigned char)needle[j]) j++;
        if (j == nlen) return 1;
    }
    return 0;
}

static int nwo_is_suspicious(const char* filename, const unsigned char* buf, unsigned int size)
{
    if (nwo_is_system_app(filename))
        return 0;
    if (!buf || size == 0)
        return 0;

    if (nwo_contains_bytes(buf, size, "/sys/kernel.elf") ||
        nwo_contains_bytes(buf, size, "kernel.elf") ||
        nwo_contains_bytes(buf, size, "EFI/BOOT/KERNEL.ELF") ||
        nwo_contains_bytes(buf, size, "format_disk") ||
        nwo_contains_bytes(buf, size, "fs_format") ||
        nwo_contains_bytes(buf, size, "wipefs") ||
        nwo_contains_bytes(buf, size, "MALWARE") ||
        nwo_contains_bytes(buf, size, "virus"))
        return 1;

    if (nwo_contains_bytes(buf, size, "/sys/") &&
        nwo_contains_bytes(buf, size, "delete"))
        return 1;

    return 0;
}

static void nwo_security_check(const char* filename)
{
    unsigned char header_scan[4096];
    unsigned int size = fs_get_file_size(filename);
    unsigned int read_size = size;

    if (nwo_is_system_app(filename))
        return;
    if (size == 0)
        return;

    if (read_size > sizeof(header_scan))
        read_size = sizeof(header_scan);

    for (unsigned int i = 0; i < read_size; i++)
        header_scan[i] = 0;

    if (!fs_read_binary(filename, header_scan, read_size))
        return;

    if (nwo_is_suspicious(filename, header_scan, read_size))
    {
        KPANIC_CRITICAL(ERR_SUSPICIOUS_APP,
            "Highly suspicious NWO application blocked before execution.");
    }
}

static int nwo_is_gui_name(const char* filename)
{
    const char* base = nwo_base_name(filename);

    return base[0] == 'g' && base[1] == 'u' && base[2] == 'i' &&
           base[3] == '.' && base[4] == 'n' && base[5] == 'w' &&
           base[6] == 'o' && base[7] == '\0';
}

int nwo_program_is_gui(const char* filename)
{
    unsigned char header[8];

    if (filename == 0 || filename[0] == '\0')
        return 0;
    if (nwo_is_gui_name(filename))
        return 1;

    for (int i = 0; i < 8; i++)
        header[i] = 0;

    if (!fs_read_binary(filename, header, sizeof(header)))
        return 0;

    if (header[0] != 'N' || header[1] != 'W' ||
        header[2] != 'O' || header[3] != 'B')
        return 0;

    return (header[5] & 0x02) != 0;
}

int nwo_default_window(const char* filename, const char* title);

/* Programs launched from the GUI terminal run a nested VM. Only the outermost
 * program may tear down the backbuffer, otherwise the suspended GUI would
 * come back with drawing still directed at an un-presented buffer. */
int keyboard_pollkey(void);
static int nwo_run_depth = 0;

static void nwo_run_enter(void) { nwo_run_depth++; }

static void nwo_run_leave(void)
{
    if (nwo_run_depth <= 0)
        return;
    if (--nwo_run_depth == 0) {
        graphics_end();
        fb_set_program_mouse(1);   /* undo MouseCursor(0) */
        fb_hide_cursor();
    }
}

static int nwo_quiet = 0;

/* run a system application: arguments are passed, no loader messages */
void nwo_run_app(const char* filename, int argc, const char* const* argv)
{
    nwo_quiet = 1;
    nwo_run_argv(filename, argc, argv);
    nwo_quiet = 0;
}

void nwo_run(const char* filename)
{
    nwo_run_argv(filename, 0, 0);
}

void nwo_run_argv(const char* filename, int argc, const char* const* argv)
{
    NwoProgram program;
    int result;
    int use_gui_canvas;
    uint32_t saved_canvas_width;
    uint32_t saved_canvas_height;

    if (filename == 0 || filename[0] == '\0')
    {
        print_error("Usage: run <file.nwo>\n");
        return;
    }

    nwo_run_enter();
    uint16_t caller_dir = current_dir;
    filename = nwo_enter_parent(filename);
    nwo_security_check(filename);

    use_gui_canvas = nwo_program_is_gui(filename) && fb_is_available();
    saved_canvas_width = fb_get_width();
    saved_canvas_height = fb_get_height();

    if (use_gui_canvas) {
        if (!fb_set_canvas_mode(1280, 720)) {
            print_error("GUI: logical 1280x720 canvas is unavailable.\n");
            current_dir = caller_dir;
            nwo_run_leave();
            return;
        }
        mouse_set_bounds((int)fb_get_width(), (int)fb_get_height());
    }

    if (use_gui_canvas && !desk_in_task())
    {
        /* Run GUI program inside its own window while keeping caller context. */
        int rc = nwo_default_window(filename, filename);
        current_dir = caller_dir;
        nwo_run_leave();   /* restore terminal drawing before touching canvas */
        fb_set_canvas_mode(saved_canvas_width, saved_canvas_height);
        fb_clear(0x000000);
        mouse_set_bounds((int)fb_get_width(), (int)fb_get_height());
        if (rc < 0) print_error("\nNWO program failed.\n");
        return;
    }

    if (nwo_native_try_run(filename, argc, argv))
    {
        current_dir = caller_dir;
        nwo_run_leave();
        return;
    }

    if (!nwo_quiet)
    {
        print("NWO: loading ");
        print(filename);
        print("...\n");
    }

    if (!nwo_load(filename, &program))
    {
        current_dir = caller_dir;
        print_error("Cannot load NWO program: ");
        print(nwo_load_error());
        putchar_os('\n');
        nwo_run_leave();
        return;
    }

    current_dir = caller_dir;

    if (!nwo_quiet)
        print("NWO: executing (Ctrl+C stops)...\n\n");
    nwo_vm_set_args(argc, argv);

    int cancelled;
    if (use_gui_canvas)
        graphics_begin();       /* NwDesk: the widgets get their own window */
    nwo_vm_cancel_begin();
    result = nwo_execute(&program);
    cancelled = nwo_vm_cancelled();
    nwo_vm_cancel_end();
    game_sfx_stop();   /* also after Ctrl+C */
    /* keys pressed while the program ran must not land on the shell line */
    for (int i = 0; i < 64 && keyboard_pollkey() != 0; i++) { }

    nwo_unload(&program);
    nwo_run_leave();
    if (use_gui_canvas) {
        fb_set_canvas_mode(saved_canvas_width, saved_canvas_height);
        fb_clear(0x000000);
        mouse_set_bounds((int)fb_get_width(), (int)fb_get_height());
    }

    if (cancelled)
    {
        print("\nStopped by Ctrl+C.\n");
        return;
    }

    if (result < 0)
    {
        print_error("\nNWO program failed.\n");
        return;
    }

    if (nwo_quiet)
        return;

    print("\n");
    print_success("Program finished. Return code: ");
    print_int(result);
    putchar_os('\n');
}

int nwo_run_console(const char* filename)
{
    return nwo_run_console_argv(filename, 0, 0);
}

int nwo_run_console_argv(const char* filename, int argc,
                         const char* const* argv)
{
    NwoProgram program;
    int result;

    if (filename == 0 || filename[0] == '\0')
        return -1;

    nwo_run_enter();
    nwo_security_check(filename);

    if (nwo_native_try_run(filename, argc, argv))
    {
        nwo_run_leave();
        return 1;
    }

    print("NWO: loading ");
    print(filename);
    print("...\n");

    if (!nwo_load(filename, &program))
    {
        print_error("Cannot load NWO program: ");
        print(nwo_load_error());
        putchar_os('\n');
        nwo_run_leave();
        return -1;
    }

    print("NWO: executing (Ctrl+C stops)...\n\n");
    nwo_vm_set_args(argc, argv);
    nwo_vm_cancel_begin();   /* enable Ctrl+C in console mode too */
    result = nwo_execute(&program);
    nwo_vm_cancel_end();
    nwo_unload(&program);
    nwo_run_leave();
    return result;
}

int nwo_run_in_window_argv(const char* filename, int argc,
                           const char* const* argv,
                           int x, int y, int w, int h,
                           uint16_t runtime_dir)
{
    NwoProgram program;
    int result;
    int cancelled;
    int cx;
    int cy;
    int cw;
    int ch;
    int is_gui;

    if (filename == 0 || filename[0] == '\0')
        return -1;

    nwo_security_check(filename);

    if (!fb_is_available())
        return nwo_run_console_argv(filename, argc, argv);

    is_gui = nwo_program_is_gui(filename);
    nwo_run_enter();
    if (is_gui)
    {
        /* GUI-spawn programs manage their own window/widgets. */
        if (!nwo_load(filename, &program))
        {
            current_dir = runtime_dir;
            nwo_run_leave();
            return -1;
        }
        /* Loading needs the application's parent directory, but relative file
           operations performed by the app must stay in the caller's directory. */
        current_dir = runtime_dir;
        nwo_vm_set_args(argc, argv);
        nwo_vm_cancel_begin();
        result = nwo_execute(&program);
        nwo_unload(&program);
        nwo_vm_cancel_end();
        nwo_run_leave();
        return result;
    }

    cx = x + 4;
    cy = y + 26;
    cw = w - 8;
    ch = h - 30;

    graphics_begin();
    fb_draw_window(x, y, w, h, 0x002BA3E6, filename);

    if (!fb_subsurface_begin(cx, cy, cw, ch))
    {
        nwo_run_leave();
        return -1;
    }

    nwo_vm_window_begin(cx, cy, cw, ch);
    nwo_vm_set_args(argc, argv);
    nwo_vm_cancel_begin();

    if (!nwo_load(filename, &program))
    {
        current_dir = runtime_dir;
        nwo_vm_cancel_end();
        nwo_vm_window_end();
        fb_subsurface_end();
        fb_draw_text(x + 20, y + 46, "Cannot load NWO program.", 0x00FF8F8F);
        fb_draw_text(x + 20, y + 66, nwo_load_error(), 0x00EAF6FF);
        nwo_run_leave();
        return -1;
    }

    current_dir = runtime_dir;
    result = nwo_execute(&program);
    cancelled = nwo_vm_cancelled();
    nwo_unload(&program);

    nwo_vm_cancel_end();
    nwo_vm_window_end();
    fb_subsurface_end();

    if (cancelled)
        fb_draw_text(cx + 12, cy + 12, "Stopped by Ctrl+C.", 0x00FFD07A);

    nwo_run_leave();
    return result;
}

int nwo_run_in_window(const char* filename, int x, int y, int w, int h)
{
    return nwo_run_in_window_argv(filename, 0, 0, x, y, w, h, current_dir);
}

int nwo_run_app_window(const char* filename, int argc, const char* const* argv)
{
    uint16_t caller_dir;
    const char* leaf;
    int result;

    if (filename == 0 || filename[0] == '\0')
        return -1;

    /* Without a framebuffer, use the normal runner, which restores the
       caller's working directory before the program starts. */
    if (!fb_is_available()) {
        nwo_run_app(filename, argc, argv);
        return 0;
    }

    caller_dir = current_dir;
    leaf = nwo_enter_parent(filename);
    result = nwo_run_in_window_argv(leaf, argc, argv,
                                    140, 30, 1000, 590, caller_dir);
    current_dir = caller_dir;
    if (result < 0)
        print_error("\nNWO program failed (window runner).\n");
    return result;
}

int nwo_default_window(const char* filename, const char* title)
{
    (void)title;
    return nwo_run_in_window(filename, 140, 30, 1000, 590);
}
