#include "nwos_internal.h"

void fs_mkdir(const char* name) {
    if (name[0] == '\0') {
        print_error("Directory name is empty.\n");
        return;
    }

    for (int i = 0; i < fs_dir_cap; i++) {
        if (directory[i].used && directory[i].parent == current_dir && strcmp(directory[i].name, name) == 0) {
            print_error("Directory already exists.\n");
            return;
        }
    }

    int slot = fs_dir_alloc_slot();

    if (slot < 0) {
        print_error("No free file slots.\n");
        return;
    }

    fs_entry_clear(slot);
    directory[slot].used = 1;
    directory[slot].type = FS_TYPE_DIR;
    directory[slot].parent = current_dir;
    strcpy(directory[slot].name, name);

    fs_save_directory();
    if (!fs_quiet) print_success("Directory created.\n");
}

static void fs_print_size(unsigned long long bytes) {
    static const unsigned long long units[3] = { SIZE_GB, SIZE_MB, SIZE_KB };
    static const char* suffixes[3] = { "Gib", "Mib", "Kib" };

    for (int i = 0; i < 3; i++) {
        unsigned long long unit = units[i];
        if (bytes >= unit) {
            unsigned long long whole = bytes / unit;
            unsigned long long tenths =
                ((bytes % unit) * 10ULL + unit / 2ULL) / unit;

            if (tenths >= 10ULL) {
                whole++;
                tenths = 0;
            }

            print_uint64(whole);
            if (tenths != 0) {
                putchar_os('.');
                putchar_os((char)('0' + (int)tenths));
            }
            print(" ");
            print(suffixes[i]);
            return;
        }
    }

    print_uint64(bytes);
    print(" bytes");
}

void fs_ls(void) {
    print_title("\n=== DIRECTORY ===\n\n");
    int found = 0;
    for (int i = 0; i < fs_dir_cap; i++) {
        if (directory[i].used && directory[i].parent == current_dir && i != 0 &&
            !fs_entry_hidden(i)) {
            if (directory[i].type == FS_TYPE_DIR) {
                set_color(TERM_COLOR_LIGHT_BLUE);
                print("  [DIR]  ");
                print(directory[i].name);
                print("/\n");
                set_color(base_color);
            } else {
                print("  [FILE] ");
                print(directory[i].name);
                print(" (");
                fs_print_size((unsigned long long)directory[i].size);
                print(")\n");
            }
            found = 1;
        }
    }
    if (!found) print("  (empty)\n");
    putchar_os('\n');
}

void fs_cd(const char* name) {
    int dir;

    if (name == 0 || name[0] == '\0')
        return;

    dir = fs_resolve_dir_path(name);

    if (dir >= 0)
        current_dir = (uint16_t)dir;
}

int fs_dir_count(void)
{
    int n = 0;
    for (int i = 0; i < fs_dir_cap; i++)
        if (directory[i].used && directory[i].parent == current_dir &&
            i != 0 && !fs_entry_hidden(i)) n++;
    return n;
}

int fs_dir_entry(int index, const char** name, int* type, unsigned int* size)
{
    int n = 0;
    for (int i = 0; i < fs_dir_cap; i++)
    {
        if (directory[i].used && directory[i].parent == current_dir &&
            i != 0 && !fs_entry_hidden(i))
        {
            if (n == index)
            {
                if (name) *name = directory[i].name;
                if (type) *type = directory[i].type;
                if (size) *size = directory[i].size;
                return i;
            }
            n++;
        }
    }
    return -1;
}
