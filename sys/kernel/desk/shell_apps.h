#ifndef NWOS_SHELL_APPS_H
#define NWOS_SHELL_APPS_H

/* The desktop's own pieces that are written in C: the icons and Notepad.
 * Return values of the "open" functions tell gui.nw what to show:
 * -1 nothing to do, 1..5 one of its own windows (Computer, Notepad, ...). */

#define GUI_NONE     (-1)
#define GUI_COMPUTER 1
#define GUI_NOTEPAD  2

/* desktop.c */
int         shell_open(const char* name);       /* file of the current folder */
int         desktop_scan(void);                 /* number of icons */
const char* desktop_label(int i);
int         desktop_info(int i);                /* kind*2^24 + x*4096 + y */
void        desktop_move(int i, int x, int y);
int         desktop_open(int i);
int         desktop_flags(int i);               /* 1 file, 2 picture, 4 folder */
void        desktop_action(int i, int what);    /* 0 folder 1 text file
                                   2 rename 3 delete 4 paint 5 arrange */
int         desktop_open_notepad(int i);
int         desktop_open_paint(const char* name);

/* usbview.c */
void        usbview_open(int drive);
void        usbview_draw(int x, int y, int w, int h);
int         usbview_click(int mx, int my);     /* 100 = back */
void        usbview_wheel(int notches);

/* notepad.c */
void        notepad_open(const char* path);     /* 0 keeps what is there */
void        notepad_draw(int x, int y, int w, int h);
void        notepad_click(int mx, int my);
void        notepad_key(int key);
void        notepad_wheel(int notches);
const char* notepad_title(void);

#endif
