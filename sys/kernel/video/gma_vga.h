#ifndef NWOS_GMA_VGA_H
#define NWOS_GMA_VGA_H

typedef enum {
    DISPLAY_LAPTOP = 0,
    DISPLAY_BOTH,
    DISPLAY_VGA
} display_mode_t;

void display_autodetect(void);
int  display_set(display_mode_t mode);
void display_cycle(void);
void display_command(const char* args);

#endif
