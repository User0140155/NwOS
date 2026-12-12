// NwOS - optional COM1 serial mirror used for headless smoke testing.
//
// Disabled by default. Rebuild with SERIAL_DEBUG=1 to mirror terminal output
// to the first serial port:
//     make SERIAL_DEBUG=1 kernel && make SERIAL_DEBUG=1 iso
#include "nwos_internal.h"

#if NWOS_DEBUG_SERIAL

void debug_serial_init(void)
{
    port_outb(0x3F9, 0x00);
    port_outb(0x3FB, 0x80);
    port_outb(0x3F8, 0x01);
    port_outb(0x3F9, 0x00);
    port_outb(0x3FB, 0x03);
    port_outb(0x3FA, 0xC7);
    port_outb(0x3FC, 0x0B);
}

void debug_serial_putc(char c)
{
    while ((port_inb(0x3FD) & 0x20) == 0) {
    }
    port_outb(0x3F8, (unsigned char)c);
}

#endif /* NWOS_DEBUG_SERIAL */
