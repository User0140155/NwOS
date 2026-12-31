#ifndef NET_H
#define NET_H

void net_info(void);                 /* "net"            MAC / link / addresses */
void net_ping(const char* target);   /* "ping <host|ip>"                        */
void net_lspci(void);                /* "lspci"          list PCI devices       */
void net_http_get(const char* url);  /* "get -html <url>" HTTP page fetch       */

int net_detect(void);
int net_is_ready(void);
const char *net_active_driver_name(void);
const char *net_detected_adapter_name(void);
const unsigned char *net_mac_addr(void);
int net_link_status(void);
void net_format_mac(char *out, unsigned int out_sz);

#endif
