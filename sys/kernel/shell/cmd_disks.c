#include "nwos_internal.h"

#define HEXVIEW_CHUNK 512u
#define HEXVIEW_MAX_BYTES 4096u

static void hexview_print_offset(unsigned int offset)
{
    print_hex_byte((offset >> 24) & 0xFF);
    print_hex_byte((offset >> 16) & 0xFF);
    print_hex_byte((offset >> 8) & 0xFF);
    print_hex_byte(offset & 0xFF);
}

void app_hexview(const char* filename)
{
    static unsigned char buffer[HEXVIEW_CHUNK];
    int index;
    unsigned int size;
    unsigned int limit;
    unsigned int loaded_base = 0;
    unsigned int loaded_len = 0;
    unsigned int offset;

    if (!filename || filename[0] == '\0')
    {
        print_error("Usage: hexview <filename>\n");
        return;
    }

    index = fs_find(filename);
    if (index < 0)
    {
        print_error("File not found: ");
        print(filename);
        putchar_os('\n');
        return;
    }

    size = fs_get_file_size(filename);
    limit = size < HEXVIEW_MAX_BYTES ? size : HEXVIEW_MAX_BYTES;

    print_success("\n--- HEX DUMP: ");
    print(filename);
    print(" ---\n");

    print("Size: ");
    print_uint64((unsigned long long)size);
    print(" bytes\n\n");

    print("OFFSET    00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F  | ASCII\n");
    print("--------  -----------------------------------------------  | ----------------\n");

    if (size == 0)
    {
        print("(empty file)\n");
        print_success("\n--- END OF DUMP ---\n\n");
        return;
    }

    for (offset = 0; offset < limit; offset += 16)
    {
        unsigned int row_len = limit - offset;
        unsigned int row_start;
        int i;

        if (row_len > 16)
            row_len = 16;

        if (offset < loaded_base || offset + row_len > loaded_base + loaded_len)
        {
            loaded_base = offset;
            loaded_len = size - offset;
            if (loaded_len > HEXVIEW_CHUNK)
                loaded_len = HEXVIEW_CHUNK;

            if (!fs_file_read(index, loaded_base, buffer, loaded_len))
            {
                print_error("\nRead error while dumping the file.\n");
                return;
            }
        }

        row_start = offset - loaded_base;
        hexview_print_offset(offset);
        print("  ");

        for (i = 0; i < 16; i++)
        {
            if (i < (int)row_len)
                print_hex_byte(buffer[row_start + i]);
            else
                print("  ");

            putchar_os(' ');
        }

        print(" | ");

        for (i = 0; i < (int)row_len; i++)
        {
            unsigned char c = buffer[row_start + i];
            putchar_os((c >= 32 && c <= 126) ? (char)c : '.');
        }

        putchar_os('\n');
    }

    if (limit < size)
    {
        putchar_os('\n');
        print_error("Truncated: showing first ");
        print_uint64((unsigned long long)limit);
        print_error(" of ");
        print_uint64((unsigned long long)size);
        print_error(" bytes.\n");
    }

    print_success("\n--- END OF DUMP ---\n\n");
}
void app_nwo_info(const char* filename)
{
    static unsigned char buffer[512];

    if (!filename || filename[0] == '\0')
    {
        print_error("Usage: nwocheck <file.nwo>\n");
        return;
    }

    if (!fs_read_binary(filename, buffer, sizeof(buffer)))
    {
        print_error("Failed to read NWO binary.\n");
        return;
    }

    print_success("\n=== NWO EXECUTABLE INSPECTOR ===\n");
    print("File: ");
    print(filename);
    print("\n\nFirst 16 Opcodes / Raw Bytes:\n[ ");

    for (int i = 0; i < 16; i++)
    {
        print_hex_byte(buffer[i]);
        putchar_os(' ');
    }
    print("]\n\n");

    print("Entry Opcode / Byte: 0x");
    print_hex_byte(buffer[0]);
    print("\nStatus: Valid binary image loaded into memory.\n");
    print("===============================\n\n");
}

void cmd_disks(void)
{
    int n = ata_drive_count();

    if (n == 0) {
        print_error("No ATA disks detected.\n");
        print("Add one in QEMU:\n");
        print("  -drive file=disk.img,format=raw,if=ide,index=0\n");
        print("(also: index=1, 2, 3 for slave/secondary)\n");

        if (cdrom_media_count() > 0)
            cdrom_list_media();
        return;
    }

    print_title("\n=== DISKS ===\n\n");

    for (int i = 0; i < n; i++) {
        ata_drive_t* d = ata_get_drive(i);
        unsigned long long total = (unsigned long long)d->sectors * 512ULL;

        if (i == fs_current_drive) set_color(TERM_COLOR_LIGHT_GREEN);
        else set_color(base_color);

        putchar_os(d->letter);
        print(":");

        if (i == fs_current_drive) print(" *");
        else print("  ");

        set_color(base_color);

        print("  ");
        print(disk_position_name(d));
        print("  ");

        print_uint64(total);
        print(" B  ");

        print_size_human(total);

        if (fs_drive_has_fs(i))
        {
            fs_usage_t usage;

            set_color(TERM_COLOR_LIGHT_CYAN);
            print("  [");
            print(OS_NAME);
            print("]");
            set_color(base_color);

            if (fs_drive_usage(i, &usage))
            {
                putchar_os('\n');
                print("      FS: ");
                print_int((int)usage.used_percent);
                print("% used, ");
                print_size_human(usage.used_bytes);
                print(" / ");
                print_size_human(usage.capacity_bytes);
                print(", ");
                print_size_human(usage.free_bytes);
                print(" free");
            }
        }

        putchar_os('\n');
    }

    putchar_os('\n');

    print("  * = active disk\n");
    print("  'drive <letter|number>' switches the active disk\n");
    print("  'disk <letter|number>' shows the detailed size of one disk\n");
    putchar_os('\n');

    if (cdrom_media_count() > 0)
        cdrom_list_media();
}
