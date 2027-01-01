#ifndef NWOS_DESK_H
#define NWOS_DESK_H

#include <stdint.h>
#include <stddef.h>

/* NwDesk: programs that run side by side inside the graphical shell.
 *
 * Every window program is a cooperative kernel task.  A task owns a private
 * copy of the program state (the linker region __task_start..__task_end), a
 * virtual screen for text and, once it draws graphics, a second one. */

#define DESK_SLOTS 6

/* desktop side */
int  desk_start(void);                  /* before gui.nwo; 0 = not enough memory */
void desk_stop(void);                   /* kill every task */
unsigned int desk_run(void);            /* one time slice each; changed-window mask */
int  desk_spawn(const char* cmd1, const char* cmd2, const char* title);
int  desk_open_file(const char* name, int how);

/* the programs the desktop starts by itself; `path` is optional */
enum { DESK_APP_PROMPT, DESK_APP_ENGINE, DESK_APP_PAINT, DESK_APP_PLAYER,
       DESK_APP_PHOTOS };
int  desk_app(int kind, const char* path);
int  desk_launch(int category, int index);
int  desk_list_count(int category);     /* 0 games, 1 apps */
const char* desk_list_name(int category, int index);
int  desk_state(int slot);              /* 0 free, 1 alive, 3 alive with graphics */
const char* desk_title(int slot);
void desk_close(int window);            /* window = slot * 2 + graphics */

/* Persistent taskbar pins (saved in the current user's home directory). */
int  desk_taskbar_count(void);
int  desk_taskbar_kind(int index);
const char* desk_taskbar_title(int index);
int  desk_taskbar_launch(int index);
void desk_taskbar_move(int from, int to);
void desk_taskbar_remove(int index);
int  desk_taskbar_toggle_window(int window);
int  desk_taskbar_is_window_pinned(int window);
int  desk_taskbar_find_window(int index);
void desk_send_key(int slot, int key);
void desk_set_rect(int x, int y, int w, int h);
void desk_blit(int window);
void desk_present(int window);          /* blit and show only this rectangle */
void desk_mouse(int window, int allow_buttons);
int  desk_shi(int op, int a);           /* the same calls, from gui.nw */
const char* desk_shs(int op, int a);

/* the Task Manager */
typedef struct {
    const char* title;
    int graphics;
    int cpu;                            /* percent of the last second */
    int disk;                           /* share of observed disk I/O in the sample */
    unsigned long long bytes;           /* memory the program holds */
} desk_proc;
int  desk_proc_info(int slot, desk_proc* out);  /* 0 = slot is free */
int  desk_task_name(int slot, char* out, size_t cap); /* canonical, no spaces */
int  desk_terminate_slot(int slot, int force, int privileged);
int  desk_terminate_name(const char* name, int force, int privileged);
void desk_track_disk_io(unsigned int bytes);
void desk_kill(int slot); /* immediate compositor cleanup; internal use */
void taskmgr_windows(int mask);
void taskmgr_draw(int x, int y, int w, int h);
int  taskmgr_click(int mx, int my);
int  taskmgr_key(int key);

/* called from the rest of the kernel; all cheap no-ops outside NwDesk */
int  desk_active(void);                 /* the shell is running */
int  desk_in_task(void);
void desk_yield(void);
void desk_maybe_yield(void);
void desk_sleep(unsigned int ms);
int  desk_task_pollkey(void);
int  desk_task_ctrl_c(void);
int  desk_task_focused(void);
uint8_t desk_task_modifiers(void);
int  desk_task_mouse_x(void);
int  desk_task_mouse_y(void);
int  desk_task_mouse_buttons(void);
int  desk_task_take_wheel(void);
void desk_wheel(int slot, int notches);
void desk_task_present(void);
void desk_task_graphics_begin(void);
void desk_task_graphics_end(void);
void desk_track_alloc(uintptr_t addr, size_t pages);
void desk_track_free(uintptr_t addr);
/* memory taken between these two calls belongs to a driver, not to a window */
/* music started by a window stops when that window is closed */
void desk_task_owns_audio(void);
void desk_track_pause(void);
void desk_track_resume(void);
/* a program asks the desktop to open a file with another application */
void desk_request_open(const char* command, const char* title);

#endif
