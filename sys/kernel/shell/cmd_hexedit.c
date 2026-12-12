#include "nwos_internal.h"

#define HEXEDIT_MAX_BYTES 4096u
#define HEXEDIT_BYTES_PER_ROW 16u
#define HEXEDIT_OFFSET_X 0
#define HEXEDIT_BYTES_X 6
#define HEXEDIT_ASCII_X 57
#define HEXEDIT_ATTR_SELECT ((TERM_COLOR_WHITE << 4) | TERM_COLOR_BLACK)

static unsigned char hexedit_data[HEXEDIT_MAX_BYTES];
static unsigned int hexedit_size = 0;
static unsigned int hexedit_cursor = 0;
static int hexedit_mode = 0; /* 0 = hex, 1 = ASCII */
static int hexedit_nibble = 0; /* 0 = high nibble, 1 = low nibble */
static int hexedit_modified = 0;
static int hexedit_read_only = 0;
static char hexedit_name[MAX_FILENAME];
static char hexedit_status[80] = "Ready";

static char hexedit_digit(unsigned int value)
{
    value &= 0x0Fu;
    return (char)(value < 10u ? ('0' + value) : ('A' + value - 10u));
}

static void hexedit_draw_char(int x, int y, char c, unsigned char color)
{
    if (x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT)
        fb_draw_char(x, y, c, color);
}

static void hexedit_fill_row(int row, char c, unsigned char color)
{
    int x;
    for (x = 0; x < WIDTH; x++)
        hexedit_draw_char(x, row, c, color);
}

static void hexedit_puts(int x, int y, const char* text, unsigned char color)
{
    int i = 0;
    if (text == 0) return;
    while (text[i] != '\0' && x + i < WIDTH)
    {
        hexedit_draw_char(x + i, y, text[i], color);
        i++;
    }
}

static void hexedit_set_status(const char* text)
{
    int i = 0;
    if (text == 0) text = "";
    while (text[i] != '\0' && i < (int)sizeof(hexedit_status) - 1)
    {
        hexedit_status[i] = text[i];
        i++;
    }
    hexedit_status[i] = '\0';
}

static void hexedit_put_uint(int x, int y, unsigned int value,
                             int digits, unsigned char color)
{
    char text[12];
    int i;

    if (digits > (int)sizeof(text) - 1)
        digits = (int)sizeof(text) - 1;

    text[digits] = '\0';
    for (i = digits - 1; i >= 0; i--)
    {
        text[i] = (char)('0' + (value % 10u));
        value /= 10u;
    }

    hexedit_puts(x, y, text, color);
}

static void hexedit_put_hex(int x, int y, unsigned int value,
                            int digits, unsigned char color)
{
    char text[12];
    int i;

    if (digits > (int)sizeof(text) - 1)
        digits = (int)sizeof(text) - 1;

    text[digits] = '\0';
    for (i = digits - 1; i >= 0; i--)
    {
        text[i] = hexedit_digit(value);
        value >>= 4;
    }

    hexedit_puts(x, y, text, color);
}

static int hexedit_data_rows(void)
{
    int rows = HEIGHT - 8;
    return rows > 1 ? rows : 1;
}

static int hexedit_first_row(void)
{
    int rows = hexedit_data_rows();
    int total = (int)((hexedit_size + HEXEDIT_BYTES_PER_ROW - 1u) /
                      HEXEDIT_BYTES_PER_ROW);
    int first = (int)(hexedit_cursor / HEXEDIT_BYTES_PER_ROW) - rows / 2;

    if (first < 0) first = 0;
    if (total > rows && first > total - rows)
        first = total - rows;
    if (total <= rows) first = 0;

    return first;
}

static void hexedit_draw_byte(int x, int y, unsigned int value,
                              int selected)
{
    unsigned char color = selected ? HEXEDIT_ATTR_SELECT : TERM_COLOR_LIGHT_GRAY;

    hexedit_draw_char(x, y, hexedit_digit(value >> 4), color);
    hexedit_draw_char(x + 1, y, hexedit_digit(value), color);
}

static void hexedit_draw(void)
{
    int row;
    int first = hexedit_first_row();
    int rows = hexedit_data_rows();
    int total = (int)((hexedit_size + HEXEDIT_BYTES_PER_ROW - 1u) /
                      HEXEDIT_BYTES_PER_ROW);
    int cursor_row = (int)(hexedit_cursor / HEXEDIT_BYTES_PER_ROW);
    int cursor_col = (int)(hexedit_cursor % HEXEDIT_BYTES_PER_ROW);

    hexedit_fill_row(0, ' ', TERM_COLOR_WHITE);
    hexedit_puts(0, 0,
        "NwOS hexedit   Tab: hex/ascii   Arrows: move   Ctrl+S: save   Esc: exit",
        TERM_COLOR_WHITE);

    hexedit_fill_row(1, ' ', TERM_COLOR_LIGHT_GRAY);
    hexedit_puts(0, 1, "File: ", TERM_COLOR_LIGHT_GRAY);
    hexedit_puts(6, 1, hexedit_name, TERM_COLOR_LIGHT_GRAY);
    hexedit_puts(40, 1, "Size: ", TERM_COLOR_LIGHT_GRAY);
    hexedit_put_uint(46, 1, hexedit_size, 4, TERM_COLOR_LIGHT_GRAY);
    hexedit_puts(51, 1, "Mode: ", TERM_COLOR_LIGHT_GRAY);
    hexedit_puts(57, 1, hexedit_mode ? "ASCII" : "HEX  ",
                 TERM_COLOR_LIGHT_GRAY);
    if (hexedit_read_only)
        hexedit_puts(64, 1, "[RO]", TERM_COLOR_WHITE);

    hexedit_fill_row(2, '-', TERM_COLOR_LIGHT_GRAY);

    hexedit_fill_row(3, ' ', TERM_COLOR_LIGHT_GRAY);
    hexedit_puts(HEXEDIT_OFFSET_X, 3, "OFFS  ", TERM_COLOR_LIGHT_GRAY);
    {
        int j;
        for (j = 0; j < (int)HEXEDIT_BYTES_PER_ROW; j++)
            hexedit_put_hex(HEXEDIT_BYTES_X + j * 3, 3, (unsigned int)j,
                            2, TERM_COLOR_LIGHT_GRAY);
    }
    hexedit_puts(HEXEDIT_ASCII_X - 2, 3, "|", TERM_COLOR_LIGHT_GRAY);

    for (row = 0; row < rows; row++)
    {
        int line = first + row;
        int y = 4 + row;
        int j;

        hexedit_fill_row(y, ' ', TERM_COLOR_LIGHT_GRAY);
        if (line >= total)
            continue;

        hexedit_put_hex(HEXEDIT_OFFSET_X, y,
                        (unsigned int)line * HEXEDIT_BYTES_PER_ROW,
                        4, TERM_COLOR_LIGHT_GRAY);
        hexedit_draw_char(HEXEDIT_OFFSET_X + 4, y, ':',
                          TERM_COLOR_LIGHT_GRAY);

        for (j = 0; j < (int)HEXEDIT_BYTES_PER_ROW; j++)
        {
            unsigned int offset = (unsigned int)line * HEXEDIT_BYTES_PER_ROW +
                                  (unsigned int)j;
            if (offset >= hexedit_size)
                break;

            hexedit_draw_byte(HEXEDIT_BYTES_X + j * 3, y,
                              hexedit_data[offset],
                              hexedit_mode == 0 && line == cursor_row &&
                              j == cursor_col);

            {
                unsigned char c = hexedit_data[offset];
                int ascii_selected = hexedit_mode == 1 && line == cursor_row &&
                                     j == cursor_col;
                hexedit_draw_char(HEXEDIT_ASCII_X + j, y,
                                  (c >= 32 && c <= 126) ? (char)c : '.',
                                  ascii_selected ? HEXEDIT_ATTR_SELECT
                                                 : TERM_COLOR_LIGHT_GRAY);
            }
        }

        hexedit_draw_char(HEXEDIT_ASCII_X - 2, y, '|',
                          TERM_COLOR_LIGHT_GRAY);
    }

    hexedit_fill_row(HEIGHT - 3, '-', TERM_COLOR_LIGHT_GRAY);
    hexedit_fill_row(HEIGHT - 2, ' ', TERM_COLOR_LIGHT_GRAY);
    hexedit_puts(0, HEIGHT - 2,
        "Type hex digits or ASCII text   Backspace: left   PgUp/PgDn: page",
        TERM_COLOR_LIGHT_GRAY);

    hexedit_fill_row(HEIGHT - 1, ' ', TERM_COLOR_WHITE);
    hexedit_puts(0, HEIGHT - 1, "Status: ", TERM_COLOR_WHITE);
    hexedit_puts(8, HEIGHT - 1, hexedit_status, TERM_COLOR_WHITE);
    if (hexedit_modified)
        hexedit_puts(WIDTH - 10, HEIGHT - 1, "[Modified]", TERM_COLOR_WHITE);
}

static void hexedit_save(const char* filename)
{
    if (hexedit_read_only)
    {
        hexedit_set_status("Read-only: file is larger than 4096 bytes");
        return;
    }

    if (!fs_write_binary(filename, hexedit_data, hexedit_size))
    {
        hexedit_set_status("Save failed");
        return;
    }

    hexedit_modified = 0;
    hexedit_set_status("File saved");
}

static int hexedit_confirm_exit(const char* filename)
{
    int key;

    if (!hexedit_modified)
        return 1;

    hexedit_set_status("Save changes? Y=save N=discard other=cancel");
    hexedit_draw();
    key = keyboard_getkey();

    if (key == 'y' || key == 'Y')
    {
        hexedit_save(filename);
        return !hexedit_modified;
    }
    if (key == 'n' || key == 'N')
        return 1;

    hexedit_set_status("Exit cancelled");
    return 0;
}

void app_hexedit(const char* filename)
{
    unsigned int file_size;
    int key;
    int length = 0;

    if (!filename || filename[0] == '\0')
    {
        print_error("Usage: hexedit <filename>\n");
        return;
    }

    while (filename[length] != '\0' && length < MAX_FILENAME - 1)
    {
        if (filename[length] == '/' || filename[length] == '\\')
        {
            print_error("hexedit works on files in the current directory only.\n");
            return;
        }
        hexedit_name[length] = filename[length];
        length++;
    }
    hexedit_name[length] = '\0';

    if (fs_find(filename) < 0)
    {
        print_error("File not found: ");
        print(filename);
        putchar_os('\n');
        return;
    }

    file_size = fs_get_file_size(filename);
    hexedit_read_only = file_size > HEXEDIT_MAX_BYTES;
    hexedit_size = file_size < HEXEDIT_MAX_BYTES ? file_size : HEXEDIT_MAX_BYTES;

    if (hexedit_size != 0 &&
        !fs_read_binary(filename, hexedit_data, hexedit_size))
    {
        print_error("Read error while loading the file.\n");
        return;
    }

    hexedit_cursor = 0;
    hexedit_mode = 0;
    hexedit_nibble = 0;
    hexedit_modified = 0;

    if (hexedit_read_only)
        hexedit_set_status("Loaded first 4096 bytes (read-only)");
    else if (hexedit_size == 0)
        hexedit_set_status("Empty file");
    else
        hexedit_set_status("Loaded");

    clear();
    hexedit_draw();

    while (1)
    {
        key = keyboard_getkey();

        if (key == KEY_ESC || (key == 24))
        {
            if (hexedit_confirm_exit(filename))
            {
                clear();
                print("hexedit closed.\n");
                return;
            }
            hexedit_draw();
            continue;
        }

        if (key == 19)
        {
            hexedit_save(filename);
            hexedit_draw();
            continue;
        }

        if (key == KEY_TAB)
        {
            hexedit_mode = !hexedit_mode;
            hexedit_nibble = 0;
            hexedit_draw();
            continue;
        }

        if (key == KEY_LEFT)
        {
            if (hexedit_cursor > 0) hexedit_cursor--;
        }
        else if (key == KEY_RIGHT)
        {
            if (hexedit_size != 0 && hexedit_cursor + 1u < hexedit_size)
                hexedit_cursor++;
        }
        else if (key == KEY_UP)
        {
            if (hexedit_cursor >= HEXEDIT_BYTES_PER_ROW)
                hexedit_cursor -= HEXEDIT_BYTES_PER_ROW;
            else
                hexedit_cursor = 0;
        }
        else if (key == KEY_DOWN)
        {
            if (hexedit_size != 0 &&
                hexedit_cursor + HEXEDIT_BYTES_PER_ROW < hexedit_size)
                hexedit_cursor += HEXEDIT_BYTES_PER_ROW;
        }
        else if (key == KEY_PAGE_UP)
        {
            unsigned int step = (unsigned int)hexedit_data_rows() *
                                HEXEDIT_BYTES_PER_ROW;
            if (hexedit_cursor > step) hexedit_cursor -= step;
            else hexedit_cursor = 0;
        }
        else if (key == KEY_PAGE_DOWN)
        {
            unsigned int step = (unsigned int)hexedit_data_rows() *
                                HEXEDIT_BYTES_PER_ROW;
            if (hexedit_size != 0 && hexedit_cursor + step < hexedit_size)
                hexedit_cursor += step;
        }
        else if (key == KEY_HOME)
        {
            hexedit_cursor -= hexedit_cursor % HEXEDIT_BYTES_PER_ROW;
        }
        else if (key == KEY_END)
        {
            unsigned int end = hexedit_cursor -
                               (hexedit_cursor % HEXEDIT_BYTES_PER_ROW) +
                               (HEXEDIT_BYTES_PER_ROW - 1u);
            if (hexedit_size == 0) end = 0;
            else if (end >= hexedit_size) end = hexedit_size - 1u;
            hexedit_cursor = end;
        }
        else if (key == KEY_BACKSPACE)
        {
            if (hexedit_cursor > 0) hexedit_cursor--;
        }
        else if (hexedit_read_only || hexedit_size == 0)
        {
            hexedit_set_status(hexedit_read_only
                ? "Read-only: file is larger than 4096 bytes"
                : "Empty file: nothing to edit");
        }
        else if (hexedit_mode == 0)
        {
            int value = -1;
            if (key >= '0' && key <= '9') value = key - '0';
            else if (key >= 'a' && key <= 'f') value = key - 'a' + 10;
            else if (key >= 'A' && key <= 'F') value = key - 'A' + 10;

            if (value >= 0)
            {
                unsigned char byte = hexedit_data[hexedit_cursor];

                if (hexedit_nibble == 0)
                {
                    byte = (unsigned char)((byte & 0x0Fu) |
                                           ((unsigned int)value << 4));
                    hexedit_data[hexedit_cursor] = byte;
                    hexedit_nibble = 1;
                }
                else
                {
                    byte = (unsigned char)((byte & 0xF0u) |
                                           (unsigned int)value);
                    hexedit_data[hexedit_cursor] = byte;
                    hexedit_nibble = 0;
                    if (hexedit_cursor + 1u < hexedit_size)
                        hexedit_cursor++;
                }

                hexedit_modified = 1;
                hexedit_set_status("Modified");
            }
        }
        else if (key >= 32 && key <= 126)
        {
            hexedit_data[hexedit_cursor] = (unsigned char)key;
            if (hexedit_cursor + 1u < hexedit_size)
                hexedit_cursor++;
            hexedit_modified = 1;
            hexedit_set_status("Modified");
        }

        hexedit_draw();
    }
}
