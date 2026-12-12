/*
 * NwOS Python runtime host shim.
 *
 * The Python subset is compiled as an ordinary static ELF64 program. This
 * file provides the small kernel-facing API the runtime expects, implemented
 * with Linux-compatible syscalls provided by the NwOS native ELF loader.
 */

#include "nwos_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int console_passage_hotkey_enabled = 0;

static void write_all(int fd, const void* data, size_t length)
{
    const unsigned char* bytes = (const unsigned char*)data;

    while (length > 0)
    {
        ssize_t written = write(fd, bytes, length);

        if (written <= 0)
            return;

        bytes += written;
        length -= (size_t)written;
    }
}

void print(const char* text)
{
    size_t length = 0;

    if (text == 0)
        return;

    while (text[length] != '\0')
        length++;

    write_all(STDOUT_FILENO, text, length);
}

void print_error(const char* text)
{
    print(text);
}

void print_success(const char* text)
{
    print(text);
}

void print_int(int number)
{
    char buffer[32];
    int length = 0;
    unsigned int value;
    int negative = number < 0;

    if (negative)
        value = (unsigned int)(-(long long)number);
    else
        value = (unsigned int)number;

    do
    {
        buffer[length++] = (char)('0' + (value % 10u));
        value /= 10u;
    } while (value != 0);

    if (negative)
        buffer[length++] = '-';

    for (int i = 0; i < length / 2; i++)
    {
        char tmp = buffer[i];
        buffer[i] = buffer[length - 1 - i];
        buffer[length - 1 - i] = tmp;
    }

    write_all(STDOUT_FILENO, buffer, (size_t)length);
}

void putchar_os(uint32_t c)
{
    unsigned char out[4];
    int length = 0;

    if (c < 0x80u)
    {
        out[length++] = (unsigned char)c;
    }
    else if (c < 0x800u)
    {
        out[length++] = (unsigned char)(0xC0u | (c >> 6));
        out[length++] = (unsigned char)(0x80u | (c & 0x3Fu));
    }
    else if (c < 0x10000u)
    {
        out[length++] = (unsigned char)(0xE0u | (c >> 12));
        out[length++] = (unsigned char)(0x80u | ((c >> 6) & 0x3Fu));
        out[length++] = (unsigned char)(0x80u | (c & 0x3Fu));
    }
    else
    {
        out[length++] = (unsigned char)(0xF0u | (c >> 18));
        out[length++] = (unsigned char)(0x80u | ((c >> 12) & 0x3Fu));
        out[length++] = (unsigned char)(0x80u | ((c >> 6) & 0x3Fu));
        out[length++] = (unsigned char)(0x80u | (c & 0x3Fu));
    }

    write_all(STDOUT_FILENO, out, (size_t)length);
}

void read_line(char* buffer, int max)
{
    if (buffer == 0 || max <= 0)
        return;

    buffer[0] = '\0';

    if (max == 1)
        return;

    ssize_t got = read(STDIN_FILENO, buffer, (size_t)(max - 1));

    if (got <= 0)
        return;

    int length = (int)got;

    while (length > 0 &&
           (buffer[length - 1] == '\n' || buffer[length - 1] == '\r'))
        length--;

    buffer[length] = '\0';
}

void set_color(int color)
{
    (void)color;
}

int keyboard_take_ctrl_c(void)
{
    return 0;
}

void* fs_mem_alloc(unsigned long size)
{
    void* memory;

    if (size == 0)
        return 0;

    memory = mmap(0, size, PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (memory == MAP_FAILED)
        return 0;

    return memory;
}

void fs_mem_free(void* ptr, unsigned long size)
{
    if (ptr != 0 && size != 0)
        munmap(ptr, size);
}

static int read_full(int fd, unsigned char* buffer, unsigned int want,
                     unsigned int* got)
{
    unsigned int total = 0;

    while (total < want)
    {
        ssize_t chunk = read(fd, buffer + total, want - total);

        if (chunk < 0)
        {
            if (errno == EINTR)
                continue;
            break;
        }

        if (chunk == 0)
            break;

        total += (unsigned int)chunk;
    }

    *got = total;
    return 1;
}

int fs_read_binary_path(const char* path, unsigned char* buffer,
                        unsigned int max_size, unsigned int* out_size)
{
    struct stat info;
    int fd;
    unsigned int size;

    if (path == 0 || buffer == 0 || out_size == 0)
        return 0;

    *out_size = 0;

    fd = open(path, O_RDONLY);

    if (fd < 0)
        return 0;

    if (fstat(fd, &info) != 0)
    {
        close(fd);
        return 0;
    }

    size = info.st_size < 0 ? 0 : (unsigned int)info.st_size;

    if (size > max_size)
    {
        close(fd);
        return 0;
    }

    read_full(fd, buffer, size, out_size);
    close(fd);
    return 1;
}

static int ensure_parent_dir(const char* path)
{
    char copy[512];
    int length = 0;
    int last_slash = -1;

    if (path == 0 || path[0] == '\0')
        return 0;

    while (path[length] != '\0' && length < (int)sizeof(copy) - 1)
    {
        copy[length] = path[length];
        if (copy[length] == '/')
            last_slash = length;
        length++;
    }

    copy[length] = '\0';

    if (last_slash <= 0)
        return 1;

    copy[last_slash] = '\0';
    return fs_ensure_dir_path(copy);
}

int fs_write_binary_path(const char* path, const unsigned char* data,
                         unsigned int size)
{
    int fd;
    unsigned int sent = 0;

    if (path == 0)
        return 0;

    ensure_parent_dir(path);

    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);

    if (fd < 0)
        return 0;

    while (sent < size)
    {
        ssize_t chunk = write(fd, data + sent, size - sent);

        if (chunk < 0)
        {
            if (errno == EINTR)
                continue;
            close(fd);
            return 0;
        }

        if (chunk == 0)
        {
            close(fd);
            return 0;
        }

        sent += (unsigned int)chunk;
    }

    close(fd);
    return 1;
}

unsigned int fs_get_file_size_path(const char* path)
{
    struct stat info;

    if (path == 0 || stat(path, &info) != 0)
        return 0;

    return info.st_size < 0 ? 0 : (unsigned int)info.st_size;
}

int fs_path_is_file(const char* path)
{
    struct stat info;

    return path != 0 && stat(path, &info) == 0;
}

int fs_delete_file_path(const char* path)
{
    return path != 0 && unlink(path) == 0;
}

int fs_ensure_dir_path(const char* path)
{
    char copy[512];
    int length = 0;

    if (path == 0 || path[0] == '\0')
        return 0;

    while (path[length] != '\0' && length < (int)sizeof(copy) - 1)
    {
        copy[length] = path[length];
        length++;
    }

    copy[length] = '\0';

    for (int i = 1; i <= length; i++)
    {
        if (copy[i] != '/' && copy[i] != '\0')
            continue;

        copy[i] = '\0';

        if (copy[0] != '\0' && mkdir(copy, 0755) != 0 && errno != EEXIST)
            return 0;

        if (path[i] != '\0')
            copy[i] = '/';
    }

    return 1;
}

const char* fs_current_path(void)
{
    static char current[512];

    if (getcwd(current, sizeof(current)) == 0)
        return "/";

    return current;
}

int nwf_fs_rename(const char* old_name, const char* new_name)
{
    if (old_name == 0 || new_name == 0)
        return 0;

    return rename(old_name, new_name) == 0;
}

/* Directory enumeration is optional for the current Python subset. */
int fs_dir_count(void)
{
    return 0;
}

int fs_dir_entry(int index, const char** name, int* type, unsigned int* size)
{
    (void)index;
    (void)name;
    (void)type;
    (void)size;
    return 0;
}
