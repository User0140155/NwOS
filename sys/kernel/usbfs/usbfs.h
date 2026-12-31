#ifndef NWOS_USBFS_H
#define NWOS_USBFS_H

#include "fat.h"
#include "ntfs.h"

/* Flash drives as the shell and the desktop see them. */

/* A "volume" is a flash drive (FAT or NTFS, numbers 0..usb-1) or, after
 * those, an NTFS partition of an internal disk.  NTFS is read-only. */
enum { USBFS_NONE = 0, USBFS_FAT16 = 16, USBFS_FAT32 = 32, USBFS_NTFS = 64 };

int         usbfs_count(void);                  /* all volumes */
int         usbfs_usb_count(void);              /* flash drives only */
int         usbfs_kind(int volume);             /* USBFS_* */
const char* usbfs_label(int volume);
const char* usbfs_model(int volume);
uint64_t    usbfs_bytes(int volume);            /* size */
uint64_t    usbfs_free_bytes(int volume);
int         usbfs_lookup(int volume, const char* path, fat_entry* out);
int         usbfs_list(int volume, const char* dir, int index, fat_entry* out);
long        usbfs_read(int volume, const fat_entry* file, uint32_t offset,
                       void* buffer, uint32_t length);
fat_volume* usbfs_volume(int volume);           /* for writing; 0 = not FAT */

/* copy one file; 1 on success, else 0 and *error says why */
int usbfs_import(int drive, const char* usb_path, const char* to, const char** error);
int usbfs_export(int drive, const char* from, const char* usb_path, const char** error);
int usbfs_save(int drive, const char* usb_path, const void* data, uint32_t size,
               const char** error);

/* a NwOS file name (31 characters) made from any name, extension kept */
void usbfs_short_name(const char* in, char* out, int cap);

void cmd_usb(const char* args);

#endif
