#ifndef RTL8125_H
#define RTL8125_H

#include "nic.h"

int rtl8125_probe(void);
int rtl8125_link_up(void);
const unsigned char *rtl8125_mac(void);
int rtl8125_send(const void *frame, unsigned int len);
int rtl8125_recv(void *buf, unsigned int max);

extern const nic_driver_t rtl8125_driver;

#endif
