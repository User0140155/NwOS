#include "../sys/kernel/desk/desk.h"
#include "mouse.h"
#include "touchpad.h"

unsigned int fb_get_width(void);
unsigned int fb_get_height(void);

#define PS2_DATA_PORT          0x60
#define PS2_STATUS_PORT        0x64
#define PS2_COMMAND_PORT       0x64

#define PS2_STATUS_OUTPUT      0x01
#define PS2_STATUS_INPUT       0x02
#define PS2_STATUS_AUX         0x20

#define PS2_CMD_ENABLE_AUX     0xA8
#define PS2_CMD_READ_CONFIG    0x20
#define PS2_CMD_WRITE_CONFIG   0x60
#define PS2_CMD_WRITE_AUX      0xD4

#define PS2_MOUSE_DEFAULTS     0xF6
#define PS2_MOUSE_ENABLE       0xF4

static int mouse_pos_x = 320;
static int mouse_pos_y = 200;
static int mouse_max_x = 639;
static int mouse_max_y = 399;
static int mouse_button_state = 0;
static int mouse_cycle = 0;
static int usb_button_state = 0;
static unsigned char mouse_packet[4];
static int mouse_packet_len = 3;    /* 4 once the wheel is switched on */
static int mouse_wheel;             /* notches, positive = away from you */

static unsigned char ps2_inb(unsigned short port)
{
    unsigned char value;

    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));

    return value;
}

static void ps2_outb(unsigned short port, unsigned char value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static int ps2_wait_input(void)
{
    for (unsigned int i = 0; i < 100000; i++)
    {
        if (!(ps2_inb(PS2_STATUS_PORT) & PS2_STATUS_INPUT))
            return 1;
    }

    return 0;
}

static int ps2_wait_output(void)
{
    for (unsigned int i = 0; i < 100000; i++)
    {
        if (ps2_inb(PS2_STATUS_PORT) & PS2_STATUS_OUTPUT)
            return 1;
    }

    return 0;
}

static void mouse_write(unsigned char value)
{
    ps2_wait_input();
    ps2_outb(PS2_COMMAND_PORT, PS2_CMD_WRITE_AUX);
    ps2_wait_input();
    ps2_outb(PS2_DATA_PORT, value);
}

static int mouse_read_ack(void)
{
    if (!ps2_wait_output())
        return 0;

    return ps2_inb(PS2_DATA_PORT) == 0xFA;
}

void mouse_set_bounds(int width, int height)
{
    if (desk_in_task())
        return;
    if (width <= 0 || height <= 0)
        return;

    mouse_max_x = width - 1;
    mouse_max_y = height - 1;
    mouse_pos_x = width / 2;
    mouse_pos_y = height / 2;
    mouse_cycle = 0;

    touchpad_set_bounds(width, height);
}

void mouse_set_state(int x, int y, int buttons)
{
    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (x > mouse_max_x)
        x = mouse_max_x;
    if (y > mouse_max_y)
        y = mouse_max_y;

    mouse_pos_x = x;
    mouse_pos_y = y;
    mouse_button_state = buttons & 0x07;
}

/* Relative movement from a USB HID mouse; positive dy is downwards. */
void mouse_usb_report(int dx, int dy, int buttons)
{
    int x = mouse_pos_x + dx;
    int y = mouse_pos_y + dy;

    if (x < 0)
        x = 0;
    if (y < 0)
        y = 0;
    if (x > mouse_max_x)
        x = mouse_max_x;
    if (y > mouse_max_y)
        y = mouse_max_y;

    mouse_pos_x = x;
    mouse_pos_y = y;
    usb_button_state = buttons & 0x07;
}

void mouse_set_buttons(int buttons)
{
    mouse_button_state = buttons & 0x07;
}

void mouse_init(void)
{
    unsigned char config;

    unsigned int width = fb_get_width();
    unsigned int height = fb_get_height();

    if (width == 0 || height == 0) {
        width = 640;
        height = 400;
    }

    mouse_cycle = 0;
    mouse_button_state = 0;
    mouse_set_bounds((int)width, (int)height);

    /* No i8042 (common with USB-only desktops): every bit reads as set. */
    if (ps2_inb(PS2_STATUS_PORT) == 0xFF)
        return;

    /* Bounded: a stuck controller must never hang the kernel. */
    for (int i = 0; i < 64 && (ps2_inb(PS2_STATUS_PORT) & PS2_STATUS_OUTPUT); i++)
        (void)ps2_inb(PS2_DATA_PORT);

    ps2_wait_input();
    ps2_outb(PS2_COMMAND_PORT, PS2_CMD_ENABLE_AUX);

    ps2_wait_input();
    ps2_outb(PS2_COMMAND_PORT, PS2_CMD_READ_CONFIG);

    if (!ps2_wait_output())
        return;

    config = ps2_inb(PS2_DATA_PORT);
    config &= (unsigned char)~0x02;
    config &= (unsigned char)~PS2_STATUS_AUX;
    config &= (unsigned char)~0x10;
    config |= 0x40;

    ps2_wait_input();
    ps2_outb(PS2_COMMAND_PORT, PS2_CMD_WRITE_CONFIG);
    ps2_wait_input();
    ps2_outb(PS2_DATA_PORT, config);

    ps2_wait_input();
    ps2_outb(PS2_COMMAND_PORT, 0xAE);

    if (touchpad_init((int)width, (int)height))
    {
        mouse_cycle = 0;
        return;
    }

    mouse_write(PS2_MOUSE_DEFAULTS);
    mouse_read_ack();

    /* IntelliMouse knock: a wheel mouse changes its id to 3. */
    extern int nwos_safe_mode;
    if (!nwos_safe_mode)
    {
        static const unsigned char rates[3] = { 200, 100, 80 };
        for (int i = 0; i < 3; i++)
        {
            mouse_write(0xF3);
            mouse_read_ack();
            mouse_write(rates[i]);
            mouse_read_ack();
        }
        mouse_write(0xF2);
        mouse_read_ack();
        if (ps2_wait_output() && ps2_inb(PS2_DATA_PORT) >= 3)
            mouse_packet_len = 4;
    }

    mouse_write(PS2_MOUSE_ENABLE);
    mouse_read_ack();

    /* Bounded: a stuck controller must never hang the kernel. */
    for (int i = 0; i < 64 && (ps2_inb(PS2_STATUS_PORT) & PS2_STATUS_OUTPUT); i++)
        (void)ps2_inb(PS2_DATA_PORT);

    mouse_cycle = 0;
}

void mouse_add_wheel(int notches);

void mouse_handle_byte(unsigned char byte)
{
    if (touchpad_active())
    {
        touchpad_handle_byte(byte);
        return;
    }

    if (mouse_cycle == 0 && !(byte & 0x08))
        return;

    mouse_packet[mouse_cycle++] = byte;

    if (mouse_cycle < mouse_packet_len)
        return;

    mouse_cycle = 0;

    if (!(mouse_packet[0] & 0x08))
        return;

    int dx = mouse_packet[1];
    int dy = mouse_packet[2];

    if (mouse_packet[0] & 0x10)
        dx -= 256;

    if (mouse_packet[0] & 0x20)
        dy -= 256;

    mouse_pos_x += dx;
    mouse_pos_y -= dy;

    if (mouse_pos_x < 0)
        mouse_pos_x = 0;
    if (mouse_pos_y < 0)
        mouse_pos_y = 0;
    if (mouse_pos_x > mouse_max_x)
        mouse_pos_x = mouse_max_x;
    if (mouse_pos_y > mouse_max_y)
        mouse_pos_y = mouse_max_y;

    mouse_button_state = mouse_packet[0] & 0x07;

    if (mouse_packet_len == 4)
    {
        int z = mouse_packet[3] & 0x0F;
        mouse_add_wheel(z >= 8 ? 16 - z : -z);
    }
}

void mouse_add_wheel(int notches)
{
    mouse_wheel += notches;
    if (mouse_wheel > 50) mouse_wheel = 50;
    if (mouse_wheel < -50) mouse_wheel = -50;
}

/* Wheel movement since the last call. */
int mouse_take_wheel(void)
{
    int value;

    if (desk_in_task()) return desk_task_take_wheel();
    mouse_poll();
    value = mouse_wheel;
    mouse_wheel = 0;
    return value;
}

int mouse_poll(void)
{
    int updated = 0;

    for (int i = 0; i < 64; i++)
    {
        unsigned char status = ps2_inb(PS2_STATUS_PORT);

        if (status == 0xFF || !(status & PS2_STATUS_OUTPUT) ||
            !(status & PS2_STATUS_AUX))
            break;

        mouse_handle_byte(ps2_inb(PS2_DATA_PORT));
        updated = 1;
    }

    return updated;
}

int mouse_x(void)
{
    if (desk_in_task()) return desk_task_mouse_x();
    mouse_poll();
    return mouse_pos_x;
}

int mouse_y(void)
{
    if (desk_in_task()) return desk_task_mouse_y();
    mouse_poll();
    return mouse_pos_y;
}

int mouse_buttons(void)
{
    if (desk_in_task()) return desk_task_mouse_buttons();
    int buttons;

    mouse_poll();
    buttons = mouse_button_state | usb_button_state;
    touchpad_clear_tap();

    return buttons;
}

int mouse_is_touchpad(void)
{
    return touchpad_active();
}

const char* mouse_device_name(void)
{
    if (touchpad_active())
        return "Synaptics touchpad";

    return "PS/2 mouse";
}
