/* The system clipboard: one for the console, the editor and every window.
 * (Not listed in .taskdata, so NwDesk windows share it.) */
#include "clipboard.h"

static char clip[CLIPBOARD_CAP];
static unsigned int clip_len;

void clipboard_begin(void)
{
    clip_len = 0;
}

void clipboard_add(char c)
{
    if (clip_len < CLIPBOARD_CAP)
        clip[clip_len++] = c;
}

const char* clipboard_get(unsigned int* length)
{
    *length = clip_len;
    return clip;
}
