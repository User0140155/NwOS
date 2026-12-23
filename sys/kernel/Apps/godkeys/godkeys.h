#ifndef NWOS_GODKEYS_H
#define NWOS_GODKEYS_H

#include <stdint.h>

#define GODKEY_NONE  0
#define GODKEY_WORDS 1   /* F7 or Alt+7 */
#define GODKEY_SONG  2   /* Shift+F7 or Alt+8 */

int godkeys_kind(int key, uint8_t modifiers);
void godkeys_phrase(char* out, int cap);   /* random words + trailing space */
void godkeys_song(void);                   /* plays until a key is pressed */

#endif
