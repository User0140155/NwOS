#ifndef NWOS_CLIPBOARD_H
#define NWOS_CLIPBOARD_H

#define CLIPBOARD_CAP 65536u

void clipboard_begin(void);              /* empty it */
void clipboard_add(char c);              /* append one byte */
const char* clipboard_get(unsigned int* length);

#endif
