#ifndef NWOS_USB_MSD_H
#define NWOS_USB_MSD_H

#include <stdint.h>

#define USB_MSD_MAX 4

int      usb_msd_count(void);                       /* drives plugged in now */
uint32_t usb_msd_serial(int index);                 /* changes on every replug */
uint32_t usb_msd_blocks(int index);                 /* 512-byte sectors */
const char* usb_msd_model(int index);
int      usb_msd_read(int index, uint32_t lba, uint32_t count, void* buffer);
int      usb_msd_write(int index, uint32_t lba, uint32_t count, const void* buffer);
void     usb_msd_flush(int index);

#endif
