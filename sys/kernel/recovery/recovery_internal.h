#ifndef NWOS_RECOVERY_INTERNAL_H
#define NWOS_RECOVERY_INTERNAL_H

#include "../nwos_internal.h"
#include "recovery.h"

typedef struct
{
    int ram_mode;
    int drive;
    unsigned int part_lba;
    fs_sb_t sb;
    int sb_ok;
    int sb_committed;
} volume_t;

void vol_capture(volume_t* v);
void vol_use(const volume_t* v);
int vol_open(volume_t* v, int drive, unsigned int base);
void session_begin(void);
void session_end(void);

unsigned int recovery_partition_lba(int drive);
int recovery_has_root_dir(const char* name);
int recovery_find_system(int exclude_drive, unsigned int* base_out);
int recovery_pick_drive(const char* prompt, const int* drives, int count);
void recovery_print_drive(int drive);
int recovery_confirm(const char* word);

int sysback_create(void);
int sysback_restore(void);
void sysback_list(void);

#endif
