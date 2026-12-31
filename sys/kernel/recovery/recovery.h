#ifndef NWOS_RECOVERY_H
#define NWOS_RECOVERY_H

#define NWOS_PARTITION_TYPE 0x7Fu
#define NWOS_RECOVERY_MODULE "nwos-recovery"

void cmd_backup_before(void);
void cmd_restore(void);
void cmd_backups(void);
void cmd_recovery(void);

void recovery_screen(const char* reason);
int recovery_broken_install(void);
int recovery_requested(void);

#endif
