#ifndef E1000E_H
#define E1000E_H

#include "nic.h"

/* Intel 8257x / I217 / I218 / I219 PCIe Gigabit Ethernet */

int e1000e_probe(void);
int e1000e_link_up(void);
const unsigned char *e1000e_mac(void);
int e1000e_send(const void *frame, unsigned int len);
int e1000e_recv(void *buf, unsigned int max);

extern const nic_driver_t e1000e_driver;

#endif
