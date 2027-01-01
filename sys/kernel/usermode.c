#include "desk/desk.h"
#include "nwos_internal.h"
#include "memory/mmu.h"
#include "memory/pmm.h"
#include "usermode.h"
#include "network/timer.h"
#include <stdint.h>

#include "user_shell_blob.h"

#define GDT_KERNEL_CODE 0x08
#define GDT_KERNEL_DATA 0x10
#define GDT_USER_DATA   0x1B
#define GDT_USER_CODE   0x23
#define GDT_TSS         0x28

#define IDT_INTERRUPT_GATE 0x8E
#define IDT_USER_GATE      0xEE

#define USER_SHELL_BLOCK_SIZE 0x200000u

#define NATIVE_BLOCK_VA   0x400000ull
#define NATIVE_BLOCK_SIZE 0xC00000ull
#define NATIVE_STACK_SIZE 0x100000ull
#define NATIVE_MAX_FDS    16
#define NATIVE_PATH_MAX   256

#define SYS_WRITE    0
#define SYS_READLINE 1
#define SYS_EXEC     2
#define SYS_EXIT     3
#define SYS_PROMPT   4

#define SYS_LINUX_READ       0
#define SYS_LINUX_WRITE      1
#define SYS_LINUX_EXIT       60
#define SYS_LINUX_EXIT_GROUP 231

#define LINUX_O_WRONLY 00000001u
#define LINUX_O_RDWR   00000002u
#define LINUX_O_ACCMODE 00000003u
#define LINUX_O_CREAT  00000100u
#define LINUX_O_TRUNC  00001000u
#define LINUX_O_APPEND 00002000u

#define LINUX_AT_FDCWD (-100)

#define LINUX_EPERM    1
#define LINUX_ENOENT   2
#define LINUX_EIO      5
#define LINUX_EBADF    9
#define LINUX_EFAULT   14
#define LINUX_EEXIST   17
#define LINUX_ENOTDIR  20
#define LINUX_EISDIR   21
#define LINUX_EINVAL   22
#define LINUX_EMFILE   24
#define LINUX_ENOSPC   28
#define LINUX_ENOSYS   38
#define LINUX_ENAMETOOLONG 36
#define LINUX_ETIMEDOUT 110

#define LINUX_AT_SYMLINK_NOFOLLOW 0x100
#define LINUX_MAP_FIXED 0x10
#define LINUX_MAP_ANONYMOUS 0x20

#define LINUX_ARCH_SET_GS 0x1001
#define LINUX_ARCH_SET_FS 0x1002
#define LINUX_ARCH_GET_FS 0x1003
#define LINUX_ARCH_GET_GS 0x1004

#define MSR_FS_BASE  0xC0000100ull
#define MSR_GS_BASE  0xC0000101ull
#define MSR_EFER     0xC0000080ull
#define MSR_STAR     0xC0000081ull
#define MSR_LSTAR    0xC0000082ull
#define MSR_SFMASK   0xC0000084ull

typedef struct
{
    uint8_t e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} __attribute__((packed)) elf64_ehdr_t;

typedef struct
{
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} __attribute__((packed)) elf64_phdr_t;

#define ELF_PT_LOAD 1
#define ELF_PT_PHDR 6

typedef struct
{
    int used;
    int writable;
    int dirty;
    int append;
    unsigned int size;
    unsigned int capacity;
    unsigned int position;
    unsigned int flags;
    char path[NATIVE_PATH_MAX];
    unsigned char* data;
} native_fd_t;

typedef struct
{
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t base_middle;
    uint8_t access;
    uint8_t granularity;
    uint8_t base_high;
} __attribute__((packed)) gdt_entry_t;

typedef struct
{
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) gdt_ptr_t;

typedef struct
{
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist[7];
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
} __attribute__((packed)) tss_entry_t;

typedef struct
{
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} __attribute__((packed)) idt_entry_t;

typedef struct
{
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) idt_ptr_t;

typedef struct
{
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t rbp;
    uint64_t rbx;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rax;
    uint64_t vector;
    uint64_t error;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} interrupt_frame_t;

extern void *isr_stub_table[32];
extern void isr128(void);
extern void syscall_entry(void);
extern uint64_t syscall_kernel_rsp;
extern void usermode_enter(uint64_t entry, uint64_t stack, uint64_t arg);
extern void usermode_enter_user(uint64_t entry, uint64_t stack);

static uint64_t user_write(uint64_t address, uint64_t length);

volatile uint64_t usermode_exit_pending = 0;

static gdt_entry_t gdt[7];
static gdt_ptr_t gdt_ptr;
static tss_entry_t tss;
static idt_entry_t idt[256];
static idt_ptr_t idt_ptr;

static uint8_t syscall_stack[128 * 1024] __attribute__((aligned(16)));
static uint8_t native_syscall_stack[128 * 1024] __attribute__((aligned(16)));
static uint64_t user_block_base;
static uint64_t user_block_end;
static uint64_t native_block_base;
static uint64_t native_block_size;
static uint64_t native_heap_start;
static uint64_t native_heap_current;
static uint64_t native_heap_limit;
static uint64_t native_fs_base;
static int native_active;
static int native_abi;
static uint64_t native_exit_code;
static uint64_t kernel_cr3;
static uint64_t user_shell_cr3;
static uint64_t native_user_cr3;
static native_fd_t native_files[NATIVE_MAX_FDS];
static int native_syscall_ready;

static void gdt_set_gate(int index, uint32_t base, uint32_t limit,
                         uint8_t access, uint8_t granularity)
{
    gdt[index].base_low = (uint16_t)(base & 0xFFFFu);
    gdt[index].base_middle = (uint8_t)((base >> 16) & 0xFFu);
    gdt[index].base_high = (uint8_t)((base >> 24) & 0xFFu);
    gdt[index].limit_low = (uint16_t)(limit & 0xFFFFu);
    gdt[index].granularity = (uint8_t)(((limit >> 16) & 0x0Fu) |
                                       (granularity & 0xF0u));
    gdt[index].access = access;
}

static void gdt_init(void)
{
    uint64_t tss_base = (uint64_t)(uintptr_t)&tss;
    uint32_t tss_limit = (uint32_t)(sizeof(tss) - 1u);

    gdt_set_gate(0, 0, 0, 0, 0);
    gdt_set_gate(1, 0, 0, 0x9A, 0xAF);
    gdt_set_gate(2, 0, 0, 0x92, 0xCF);
    gdt_set_gate(3, 0, 0, 0xF2, 0xCF);
    gdt_set_gate(4, 0, 0, 0xFA, 0xAF);
    gdt_set_gate(5, (uint32_t)tss_base, tss_limit, 0x89, 0x00);
    gdt_set_gate(6, (uint32_t)(tss_base >> 32), 0, 0x00, 0x00);

    gdt_ptr.limit = (uint16_t)(sizeof(gdt) - 1u);
    gdt_ptr.base = (uint64_t)(uintptr_t)&gdt;

    __asm__ volatile ("lgdt %0" : : "m"(gdt_ptr) : "memory");
    __asm__ volatile (
        "mov $0x10, %%ax\n"
        "mov %%ax, %%ds\n"
        "mov %%ax, %%es\n"
        "mov %%ax, %%fs\n"
        "mov %%ax, %%gs\n"
        "mov %%ax, %%ss\n"
        : : : "rax", "memory");

    uint16_t tss_selector = GDT_TSS;
    __asm__ volatile ("ltr %0" : : "r"(tss_selector));
}

static void tss_init(void)
{
    uint8_t *bytes = (uint8_t *)&tss;

    for (uint32_t i = 0; i < sizeof(tss); ++i)
        bytes[i] = 0;

    tss.rsp0 = (uint64_t)(uintptr_t)(syscall_stack + sizeof(syscall_stack));
    tss.iomap_base = (uint16_t)sizeof(tss);
}

static void idt_set_gate(int vector, uint64_t handler, uint16_t selector,
                         uint8_t attributes)
{
    idt[vector].offset_low = (uint16_t)(handler & 0xFFFFu);
    idt[vector].selector = selector;
    idt[vector].ist = 0;
    idt[vector].type_attr = attributes;
    idt[vector].offset_mid = (uint16_t)((handler >> 16) & 0xFFFFu);
    idt[vector].offset_high = (uint32_t)((handler >> 32) & 0xFFFFFFFFu);
    idt[vector].zero = 0;
}

static void idt_init(void)
{
    for (int i = 0; i < 256; ++i)
    {
        idt[i].offset_low = 0;
        idt[i].selector = 0;
        idt[i].ist = 0;
        idt[i].type_attr = 0;
        idt[i].offset_mid = 0;
        idt[i].offset_high = 0;
        idt[i].zero = 0;
    }

    for (int i = 0; i < 32; ++i)
        idt_set_gate(i, (uint64_t)(uintptr_t)isr_stub_table[i],
                     GDT_KERNEL_CODE, IDT_INTERRUPT_GATE);

    idt_set_gate(0x80, (uint64_t)(uintptr_t)isr128,
                 GDT_KERNEL_CODE, IDT_USER_GATE);

    idt_ptr.limit = (uint16_t)(sizeof(idt) - 1u);
    idt_ptr.base = (uint64_t)(uintptr_t)&idt;
    __asm__ volatile ("lidt %0" : : "m"(idt_ptr) : "memory");
}

static int user_range_ok(uint64_t address, uint64_t length)
{
    if (address < user_block_base || address > user_block_end)
        return 0;
    if (length > user_block_end - address)
        return 0;
    return 1;
}

static uint64_t native_error(int error)
{
    return (uint64_t)(-(int64_t)error);
}

static int native_copy_user(void* destination, uint64_t source,
                            uint64_t length)
{
    if (!user_range_ok(source, length))
        return 0;

    uint8_t* out = (uint8_t*)destination;
    const uint8_t* in = (const uint8_t*)(uintptr_t)source;

    for (uint64_t i = 0; i < length; ++i)
        out[i] = in[i];

    return 1;
}

static int native_store_user(uint64_t destination, const void* source,
                             uint64_t length)
{
    if (!user_range_ok(destination, length))
        return 0;

    uint8_t* out = (uint8_t*)(uintptr_t)destination;
    const uint8_t* in = (const uint8_t*)source;

    for (uint64_t i = 0; i < length; ++i)
        out[i] = in[i];

    return 1;
}

static int native_user_string(uint64_t address, char* output, int capacity)
{
    if (output == 0 || capacity <= 0)
        return 0;

    for (int i = 0; i < capacity; ++i)
    {
        if (address + (uint64_t)i >= user_block_end)
            return 0;

        char c = *(const char*)(uintptr_t)(address + (uint64_t)i);
        output[i] = c;

        if (c == '\0')
            return 1;
    }

    output[capacity - 1] = '\0';
    return 0;
}

static unsigned int native_align_up(unsigned int value, unsigned int align)
{
    return (value + align - 1u) & ~(align - 1u);
}

static void native_copy_string(char* output, int capacity, const char* text)
{
    int i = 0;

    if (output == 0 || capacity <= 0)
        return;

    if (text != 0)
    {
        while (text[i] != '\0' && i < capacity - 1)
        {
            output[i] = text[i];
            i++;
        }
    }

    output[i] = '\0';
}

static int native_path_append(char* output, int* length, int capacity,
                              const char* part)
{
    int part_length = 0;

    while (part[part_length] != '\0')
        part_length++;

    if (part_length == 0)
        return 1;

    if (*length > 1 && output[*length - 1] != '/')
    {
        if (*length >= capacity - 1)
            return 0;
        output[(*length)++] = '/';
    }

    if (*length + part_length >= capacity)
        return 0;

    for (int i = 0; i < part_length; ++i)
        output[(*length)++] = part[i];

    output[*length] = '\0';
    return 1;
}

static void native_path_pop(char* output, int* length)
{
    while (*length > 1 && output[*length - 1] == '/')
        (*length)--;

    while (*length > 1 && output[*length - 1] != '/')
        (*length)--;

    if (*length > 1)
        (*length)--;

    output[*length] = '\0';
}

static int native_absolute_path(const char* input, char* output, int capacity)
{
    char combined[256];
    int combined_length = 0;
    int length = 0;
    int position = 0;

    if (input == 0 || input[0] == '\0' || output == 0 || capacity < 2)
        return 0;

    if (input[0] == '/')
    {
        output[0] = '/';
        output[1] = '\0';
        length = 1;
    }
    else
    {
        const char* cwd = fs_current_path();

        output[0] = '/';
        output[1] = '\0';
        length = 1;

        while (cwd[position] != '\0' && combined_length < (int)sizeof(combined) - 1)
            combined[combined_length++] = cwd[position++];
        combined[combined_length] = '\0';

        position = 0;

        if (combined_length > 1)
        {
            if (combined[0] != '/')
                output[length++] = combined[0];

            int start = (combined[0] == '/') ? 1 : 0;
            for (int i = start; i < combined_length; ++i)
            {
                if (length >= capacity - 1)
                    return 0;
                output[length++] = combined[i];
            }
        }
    }

    while (input[position] != '\0')
    {
        while (input[position] == '/')
            position++;

        if (input[position] == '\0')
            break;

        char part[NATIVE_PATH_MAX];
        int part_length = 0;

        while (input[position] != '\0' && input[position] != '/')
        {
            if (part_length >= (int)sizeof(part) - 1)
                return 0;
            part[part_length++] = input[position++];
        }
        part[part_length] = '\0';

        if (part[0] == '.' && part[1] == '\0')
            continue;

        if (part[0] == '.' && part[1] == '.' && part[2] == '\0')
        {
            native_path_pop(output, &length);
            continue;
        }

        if (!native_path_append(output, &length, capacity, part))
            return 0;
    }

    if (length == 0)
    {
        output[0] = '/';
        output[1] = '\0';
    }

    return 1;
}

static int native_file_size(const char* path, unsigned int* size_out)
{
    char leaf[MAX_FILENAME];
    uint16_t saved_dir;
    int parent;
    int index;
    int found = 0;

    if (path == 0 || size_out == 0)
        return 0;

    parent = fs_prepare_rootfs_path(path, leaf);
    if (parent < 0)
        return 0;

    saved_dir = current_dir;
    current_dir = (uint16_t)parent;
    index = fs_find(leaf);

    if (index >= 0 && directory[index].type == FS_TYPE_FILE)
    {
        *size_out = directory[index].size;
        found = 1;
    }

    current_dir = saved_dir;
    return found;
}

static void native_fd_release(native_fd_t* file)
{
    if (file == 0)
        return;

    if (file->data != 0 && file->capacity > 0)
        fs_mem_free(file->data, file->capacity);

    file->data = 0;
    file->capacity = 0;
    file->size = 0;
    file->position = 0;
    file->used = 0;
    file->writable = 0;
    file->dirty = 0;
    file->append = 0;
    file->path[0] = '\0';
}

static void native_close_all_files(void)
{
    for (int i = 0; i < NATIVE_MAX_FDS; ++i)
    {
        if (!native_files[i].used)
            continue;

        if (native_files[i].writable && native_files[i].dirty)
            fs_write_binary_path(native_files[i].path,
                                 native_files[i].data,
                                 native_files[i].size);

        native_fd_release(&native_files[i]);
    }
}

static native_fd_t* native_fd_get(uint64_t fd)
{
    if (fd >= NATIVE_MAX_FDS || !native_files[fd].used)
        return 0;

    return &native_files[fd];
}

static int native_fd_alloc(void)
{
    for (int i = 3; i < NATIVE_MAX_FDS; ++i)
    {
        if (!native_files[i].used)
        {
            native_files[i].used = 1;
            native_files[i].writable = 0;
            native_files[i].dirty = 0;
            native_files[i].append = 0;
            native_files[i].size = 0;
            native_files[i].capacity = 0;
            native_files[i].position = 0;
            native_files[i].flags = 0;
            native_files[i].path[0] = '\0';
            native_files[i].data = 0;
            return i;
        }
    }

    return -1;
}

static int native_fd_reserve(native_fd_t* file, unsigned int wanted)
{
    unsigned int capacity;
    unsigned char* fresh;
    unsigned int copy;

    if (file == 0)
        return 0;

    if (wanted <= file->capacity)
        return 1;

    capacity = file->capacity ? file->capacity : 4096u;
    while (capacity < wanted)
    {
        unsigned int next = capacity * 2u;

        if (next <= capacity)
            return 0;
        capacity = next;
    }

    fresh = (unsigned char*)fs_mem_alloc(capacity);
    if (fresh == 0)
        return 0;

    copy = file->size < capacity ? file->size : capacity;
    for (unsigned int i = 0; i < copy; ++i)
        fresh[i] = file->data[i];

    if (file->data != 0 && file->capacity > 0)
        fs_mem_free(file->data, file->capacity);

    file->data = fresh;
    file->capacity = capacity;
    return 1;
}

static int native_fd_open(const char* path, unsigned int flags)
{
    char absolute[NATIVE_PATH_MAX];
    unsigned int size = 0;
    int exists;
    int fd;
    native_fd_t* file;

    if (!native_absolute_path(path, absolute, sizeof(absolute)))
        return -LINUX_ENAMETOOLONG;

    exists = native_file_size(absolute, &size);

    if (!exists && !(flags & LINUX_O_CREAT))
        return -LINUX_ENOENT;

    fd = native_fd_alloc();
    if (fd < 0)
        return -LINUX_EMFILE;

    file = &native_files[fd];
    file->writable = (flags & LINUX_O_ACCMODE) != 0;
    file->append = (flags & LINUX_O_APPEND) != 0;
    file->flags = flags;
    native_copy_string(file->path, sizeof(file->path), absolute);

    if (exists && !(flags & LINUX_O_TRUNC))
    {
        if (!native_fd_reserve(file, size + 1u))
        {
            native_fd_release(file);
            return -LINUX_ENOSPC;
        }

        unsigned int got = 0;
        if (size > 0 &&
            !fs_read_binary_path(absolute, file->data, file->capacity, &got))
        {
            native_fd_release(file);
            return -LINUX_EIO;
        }

        file->size = size;
    }
    else
    {
        if (!native_fd_reserve(file, 4096u))
        {
            native_fd_release(file);
            return -LINUX_ENOSPC;
        }
        file->size = 0;
        file->dirty = exists || (flags & LINUX_O_CREAT);
    }

    file->position = file->append ? file->size : 0;
    return fd;
}

static int native_fd_read(native_fd_t* file, uint64_t address,
                          uint64_t length)
{
    uint64_t available;
    uint64_t copy;

    if (file == 0)
        return -LINUX_EBADF;

    if (!user_range_ok(address, length))
        return -LINUX_EFAULT;

    if (file->position >= file->size)
        return 0;

    available = (uint64_t)file->size - file->position;
    copy = available < length ? available : length;

    if (!native_store_user(address, file->data + file->position, copy))
        return -LINUX_EFAULT;

    file->position += (unsigned int)copy;
    return (int)copy;
}

static int native_fd_write(native_fd_t* file, uint64_t address,
                           uint64_t length)
{
    if (file == 0)
        return -LINUX_EBADF;

    if (!file->writable)
        return -LINUX_EBADF;

    if (length > 0x7FFFFFFFu)
        return -LINUX_EINVAL;

    if (!native_fd_reserve(file, file->position + (unsigned int)length + 1u))
        return -LINUX_ENOSPC;

    if (file->position > file->size)
    {
        for (unsigned int i = file->size; i < file->position; ++i)
            file->data[i] = 0;
    }

    if (!native_copy_user(file->data + file->position, address, length))
        return -LINUX_EFAULT;

    file->position += (unsigned int)length;

    if (file->position > file->size)
        file->size = file->position;

    file->dirty = 1;
    return (int)length;
}

static void native_stat_fill(unsigned char* buffer, unsigned int mode,
                             unsigned int size)
{
    for (int i = 0; i < 144; ++i)
        buffer[i] = 0;

    *(uint64_t*)(buffer + 0) = 1;
    *(uint64_t*)(buffer + 8) = 1;
    *(uint64_t*)(buffer + 16) = 1;
    *(uint32_t*)(buffer + 24) = mode;
    *(uint32_t*)(buffer + 28) = 0;
    *(uint32_t*)(buffer + 32) = 0;
    *(uint64_t*)(buffer + 40) = 0;
    *(int64_t*)(buffer + 48) = (int64_t)size;
    *(int64_t*)(buffer + 56) = 4096;
    *(int64_t*)(buffer + 64) = ((int64_t)size + 511) / 512;
}

static uint64_t native_stat_path(uint64_t path_address, uint64_t buffer)
{
    char path[NATIVE_PATH_MAX];
    char absolute[NATIVE_PATH_MAX];
    unsigned int size = 0;
    unsigned char stat_buffer[144];

    if (!native_user_string(path_address, path, sizeof(path)))
        return native_error(LINUX_EFAULT);

    if (!native_absolute_path(path, absolute, sizeof(absolute)))
        return native_error(LINUX_ENAMETOOLONG);

    if (!native_file_size(absolute, &size))
        return native_error(LINUX_ENOENT);

    native_stat_fill(stat_buffer, 0100644u, size);

    if (!native_store_user(buffer, stat_buffer, sizeof(stat_buffer)))
        return native_error(LINUX_EFAULT);

    return 0;
}

static uint64_t native_sys_read(uint64_t fd, uint64_t buffer, uint64_t count)
{
    if (fd == 0)
    {
        char line[1024];
        uint64_t copied;

        if (count == 0)
            return 0;

        if (count < 2)
            return native_error(LINUX_EINVAL);

        if (!user_range_ok(buffer, count))
            return native_error(LINUX_EFAULT);

        console_passage_hotkey_enabled = 1;
        read_line(line, count < (uint64_t)sizeof(line) - 1u
                        ? (int)count
                        : (int)sizeof(line) - 1);
        console_passage_hotkey_enabled = 0;

        int length = 0;
        while (line[length] != '\0')
            length++;

        copied = (uint64_t)length;
        if (copied + 1u <= count)
        {
            line[length] = '\n';
            length++;
            copied++;
        }

        if (!native_store_user(buffer, line, copied))
            return native_error(LINUX_EFAULT);

        return copied;
    }

    native_fd_t* file = native_fd_get(fd);
    if (file == 0)
        return native_error(LINUX_EBADF);

    int result = native_fd_read(file, buffer, count);
    if (result < 0)
        return native_error(-result);
    return (uint64_t)result;
}

static uint64_t native_sys_write(uint64_t fd, uint64_t buffer,
                                 uint64_t count)
{
    if (fd == 1 || fd == 2)
        return user_write(buffer, count);

    native_fd_t* file = native_fd_get(fd);
    if (file == 0)
        return native_error(LINUX_EBADF);

    int result = native_fd_write(file, buffer, count);
    if (result < 0)
        return native_error(-result);
    return (uint64_t)result;
}

static uint64_t native_sys_writev(uint64_t fd, uint64_t iov_address,
                                  uint64_t iov_count)
{
    uint64_t total = 0;

    if (iov_count > 16)
        iov_count = 16;

    for (uint64_t i = 0; i < iov_count; ++i)
    {
        uint64_t entry[2];

        if (!native_copy_user(entry, iov_address + i * 16, sizeof(entry)))
            return total > 0 ? total : native_error(LINUX_EFAULT);

        uint64_t result = native_sys_write(fd, entry[0], entry[1]);

        if ((int64_t)result < 0)
            return total > 0 ? total : result;

        total += result;
    }

    return total;
}

static uint64_t native_fd_close(uint64_t fd)
{
    native_fd_t* file = native_fd_get(fd);
    if (file == 0)
        return native_error(LINUX_EBADF);

    if (file->writable && file->dirty &&
        !fs_write_binary_path(file->path, file->data, file->size))
        return native_error(LINUX_EIO);

    native_fd_release(file);
    return 0;
}

static uint64_t native_sys_openat(uint64_t dirfd, uint64_t path_address,
                                  uint64_t flags, uint64_t mode)
{
    char path[NATIVE_PATH_MAX];

    (void)dirfd;
    (void)mode;

    if (!native_user_string(path_address, path, sizeof(path)))
        return native_error(LINUX_EFAULT);

    int fd = native_fd_open(path, (unsigned int)flags);
    if (fd < 0)
        return native_error(-fd);

    return (uint64_t)fd;
}

static uint64_t native_sys_lseek(uint64_t fd, uint64_t offset, uint64_t whence)
{
    native_fd_t* file = native_fd_get(fd);
    int64_t base;
    int64_t target;

    if (file == 0)
        return native_error(LINUX_EBADF);

    if (whence == 0)
        base = 0;
    else if (whence == 1)
        base = (int64_t)file->position;
    else if (whence == 2)
        base = (int64_t)file->size;
    else
        return native_error(LINUX_EINVAL);

    target = base + (int64_t)offset;

    if (target < 0 || target > 0x7FFFFFFF)
        return native_error(LINUX_EINVAL);

    file->position = (unsigned int)target;
    return (uint64_t)target;
}

static uint64_t native_sys_fstat(uint64_t fd, uint64_t buffer)
{
    unsigned char stat_buffer[144];

    if (fd <= 2)
    {
        native_stat_fill(stat_buffer, 0020600u, 0);
        if (!native_store_user(buffer, stat_buffer, sizeof(stat_buffer)))
            return native_error(LINUX_EFAULT);
        return 0;
    }

    native_fd_t* file = native_fd_get(fd);
    if (file == 0)
        return native_error(LINUX_EBADF);

    native_stat_fill(stat_buffer, 0100644u, file->size);

    if (!native_store_user(buffer, stat_buffer, sizeof(stat_buffer)))
        return native_error(LINUX_EFAULT);

    return 0;
}

static uint64_t native_sys_brk(uint64_t requested)
{
    if (requested == 0)
        return native_heap_current;

    if (requested <= native_heap_current ||
        requested > native_heap_limit)
        return native_heap_current;

    native_heap_current = (requested + 0xFFFu) & ~0xFFFull;
    return native_heap_current;
}

static uint64_t native_sys_mmap(uint64_t address, uint64_t length,
                                uint64_t prot, uint64_t flags,
                                uint64_t fd, uint64_t offset)
{
    uint64_t result;

    (void)prot;
    (void)fd;
    (void)offset;

    if (length == 0 || length > (uint64_t)NATIVE_BLOCK_SIZE)
        return native_error(LINUX_EINVAL);

    length = (length + 0xFFFu) & ~0xFFFull;

    if (flags & LINUX_MAP_FIXED)
    {
        if (address < native_heap_start ||
            address + length > native_heap_limit)
            return native_error(LINUX_EINVAL);

        result = address;
    }
    else
    {
        result = (native_heap_current + 0xFFFu) & ~0xFFFull;

        if (result + length > native_heap_limit)
            return native_error(LINUX_ENOSPC);

        native_heap_current = result + length;
    }

    unsigned char* bytes = (unsigned char*)(uintptr_t)result;
    for (uint64_t i = 0; i < length; ++i)
        bytes[i] = 0;

    return result;
}

static uint64_t native_sys_arch_prctl(uint64_t code, uint64_t value)
{
    switch (code)
    {
        case LINUX_ARCH_SET_FS:
            native_fs_base = value;
            __asm__ volatile ("wrmsr" : :
                              "c"(MSR_FS_BASE),
                              "a"((uint32_t)value),
                              "d"((uint32_t)(value >> 32)));
            return 0;
        case LINUX_ARCH_GET_FS:
            if (!native_store_user(value, &native_fs_base, sizeof(uint64_t)))
                return native_error(LINUX_EFAULT);
            return 0;
        case LINUX_ARCH_SET_GS:
        case LINUX_ARCH_GET_GS:
            return native_error(LINUX_EINVAL);
        default:
            return native_error(LINUX_EINVAL);
    }
}

static uint64_t native_sys_uname(uint64_t address)
{
    char uts[6 * 65];

    for (int i = 0; i < (int)sizeof(uts); ++i)
        uts[i] = 0;

    native_copy_string(uts + 0 * 65, 65, "NwOS");
    native_copy_string(uts + 1 * 65, 65, "nwos");
    native_copy_string(uts + 2 * 65, 65, "2.5.1");
    native_copy_string(uts + 3 * 65, 65, "NwOS 2 2.5.1");
    native_copy_string(uts + 4 * 65, 65, "x86_64");
    native_copy_string(uts + 5 * 65, 65, "(none)");

    if (!native_store_user(address, uts, sizeof(uts)))
        return native_error(LINUX_EFAULT);

    return 0;
}

static uint64_t native_sys_getcwd(uint64_t address, uint64_t size)
{
    const char* path = fs_current_path();
    int length = 0;

    while (path[length] != '\0')
        length++;

    if (size < (uint64_t)length + 1u)
        return native_error(LINUX_EINVAL);

    if (!native_store_user(address, path, (uint64_t)length + 1u))
        return native_error(LINUX_EFAULT);

    return (uint64_t)length + 1u;
}

static uint64_t native_sys_chdir(uint64_t path_address)
{
    char path[NATIVE_PATH_MAX];
    char absolute[NATIVE_PATH_MAX];
    int dir;

    if (!native_user_string(path_address, path, sizeof(path)))
        return native_error(LINUX_EFAULT);

    if (!native_absolute_path(path, absolute, sizeof(absolute)))
        return native_error(LINUX_ENAMETOOLONG);

    dir = fs_resolve_dir_path(absolute);

    if (dir < 0)
        return native_error(LINUX_ENOENT);

    current_dir = (uint16_t)dir;
    return 0;
}

static uint64_t native_sys_clock_gettime(uint64_t clock_id, uint64_t address)
{
    int64_t seconds = 0;
    int64_t nanoseconds = 0;

    if (clock_id == 0)
    {
        int hour = 0;
        int minute = 0;
        int second = 0;
        int day = 1;
        int month = 1;
        int year = 1970;

        get_time(&hour, &minute, &second);
        get_date(&day, &month, &year);

        seconds = (int64_t)(year - 1970) * 31536000ll +
                  (int64_t)(month - 1) * 2592000ll +
                  (int64_t)(day - 1) * 86400ll +
                  (int64_t)hour * 3600ll +
                  (int64_t)minute * 60ll +
                  (int64_t)second;
        nanoseconds = (int64_t)(timer_us() % 1000000ull) * 1000ll;
    }
    else if (clock_id == 1 || clock_id == 4)
    {
        unsigned long long microseconds = timer_us();
        seconds = (int64_t)(microseconds / 1000000ull);
        nanoseconds = (int64_t)(microseconds % 1000000ull) * 1000ll;
    }
    else
    {
        return native_error(LINUX_EINVAL);
    }

    uint64_t value[2] = { (uint64_t)seconds, (uint64_t)nanoseconds };

    if (!native_store_user(address, value, sizeof(value)))
        return native_error(LINUX_EFAULT);

    return 0;
}

static uint64_t native_sys_gettimeofday(uint64_t address, uint64_t timezone)
{
    int hour = 0;
    int minute = 0;
    int second = 0;
    int day = 1;
    int month = 1;
    int year = 1970;
    uint64_t value[2];

    (void)timezone;

    get_time(&hour, &minute, &second);
    get_date(&day, &month, &year);

    uint64_t seconds = (uint64_t)((year - 1970) * 31536000ll +
                                 (month - 1) * 2592000ll +
                                 (day - 1) * 86400ll +
                                 hour * 3600ll +
                                 minute * 60ll +
                                 second);

    value[0] = seconds;
    value[1] = (uint64_t)(timer_us() % 1000000ull);

    if (!native_store_user(address, value, sizeof(value)))
        return native_error(LINUX_EFAULT);

    return 0;
}

static uint64_t native_sys_getrlimit(uint64_t resource, uint64_t address)
{
    uint64_t limits[2];

    if (resource == 3)  /* RLIMIT_STACK */
    {
        limits[0] = 8ull * 1024ull * 1024ull;
        limits[1] = 8ull * 1024ull * 1024ull;
    }
    else
    {
        limits[0] = UINT64_MAX;
        limits[1] = UINT64_MAX;
    }

    if (address == 0)
        return native_error(LINUX_EFAULT);

    if (!native_store_user(address, limits, sizeof(limits)))
        return native_error(LINUX_EFAULT);

    return 0;
}

static uint64_t native_sys_prlimit(uint64_t resource, uint64_t old_address)
{
    if (old_address == 0)
        return 0;

    return native_sys_getrlimit(resource, old_address);
}

static uint64_t native_sys_getrandom(uint64_t address, uint64_t length,
                                     uint64_t flags)
{
    unsigned char buffer[256];

    (void)flags;

    if (length > sizeof(buffer))
        length = sizeof(buffer);

    for (uint64_t i = 0; i < length; ++i)
        buffer[i] = (unsigned char)(rand_simple() >> ((i & 3u) * 8u));

    if (!native_store_user(address, buffer, length))
        return native_error(LINUX_EFAULT);

    return length;
}

static uint64_t native_sys_readlink(uint64_t path_address, uint64_t buffer,
                                    uint64_t size)
{
    char path[NATIVE_PATH_MAX];
    const char* target = 0;

    if (!native_user_string(path_address, path, sizeof(path)))
        return native_error(LINUX_EFAULT);

    if (strcmp(path, "/proc/self/exe") == 0)
        target = "/home/pkg/nasm.nwo";

    if (target == 0)
        return native_error(LINUX_ENOENT);

    int length = 0;
    while (target[length] != '\0')
        length++;

    if (size < (uint64_t)length)
        length = (int)size;

    if (!native_store_user(buffer, target, (uint64_t)length))
        return native_error(LINUX_EFAULT);

    return (uint64_t)length;
}

static uint64_t native_sys_unlink(uint64_t path_address)
{
    char path[NATIVE_PATH_MAX];
    char absolute[NATIVE_PATH_MAX];

    if (!native_user_string(path_address, path, sizeof(path)))
        return native_error(LINUX_EFAULT);

    if (!native_absolute_path(path, absolute, sizeof(absolute)))
        return native_error(LINUX_ENAMETOOLONG);

    if (!fs_delete_file_path(absolute))
        return native_error(LINUX_ENOENT);

    return 0;
}

static uint64_t native_sys_rename(uint64_t old_address, uint64_t new_address)
{
    char old_path[NATIVE_PATH_MAX];
    char new_path[NATIVE_PATH_MAX];
    char old_absolute[NATIVE_PATH_MAX];
    char new_absolute[NATIVE_PATH_MAX];
    unsigned int size = 0;
    unsigned char* data;
    uint64_t result;

    if (!native_user_string(old_address, old_path, sizeof(old_path)) ||
        !native_user_string(new_address, new_path, sizeof(new_path)))
        return native_error(LINUX_EFAULT);

    if (!native_absolute_path(old_path, old_absolute, sizeof(old_absolute)) ||
        !native_absolute_path(new_path, new_absolute, sizeof(new_absolute)))
        return native_error(LINUX_ENAMETOOLONG);

    if (!native_file_size(old_absolute, &size))
        return native_error(LINUX_ENOENT);

    data = (unsigned char*)fs_mem_alloc(size ? size : 1u);
    if (data == 0)
        return native_error(LINUX_ENOSPC);

    unsigned int got = 0;
    if (size > 0 &&
        !fs_read_binary_path(old_absolute, data, size, &got))
    {
        fs_mem_free(data, size ? size : 1u);
        return native_error(LINUX_EIO);
    }

    if (!fs_write_binary_path(new_absolute, data, size))
        result = native_error(LINUX_EIO);
    else if (!fs_delete_file_path(old_absolute))
        result = native_error(LINUX_EIO);
    else
        result = 0;

    fs_mem_free(data, size ? size : 1u);
    return result;
}

static uint64_t native_syscall_args(uint64_t number, uint64_t arg1,
                                    uint64_t arg2, uint64_t arg3,
                                    uint64_t arg4, uint64_t arg5,
                                    uint64_t arg6)
{
    (void)arg5;
    (void)arg6;

    switch (number)
    {
        case 0:     /* read */
            return native_sys_read(arg1, arg2, arg3);
        case 1:     /* write */
            return native_sys_write(arg1, arg2, arg3);
        case 20:    /* writev */
            return native_sys_writev(arg1, arg2, arg3);
        case 2:     /* open */
            return native_sys_openat((uint64_t)LINUX_AT_FDCWD,
                                     arg1, arg2, arg3);
        case 3:     /* close */
            return native_fd_close(arg1);
        case 4:     /* stat */
        case 6:     /* lstat */
            return native_stat_path(arg1, arg2);
        case 5:     /* fstat */
            return native_sys_fstat(arg1, arg2);
        case 8:     /* lseek */
            return native_sys_lseek(arg1, arg2, arg3);
        case 9:     /* mmap */
            return native_sys_mmap(arg1, arg2, arg3, arg4, arg5, arg6);
        case 10:    /* mprotect */
            return user_range_ok(arg1, arg2) ? 0 : native_error(LINUX_EINVAL);
        case 11:    /* munmap */
            return 0;
        case 12:    /* brk */
            return native_sys_brk(arg1);
        case 13:    /* rt_sigaction */
        case 14:    /* rt_sigprocmask */
        case 131:   /* sigaltstack */
            return 0;
        case 16:    /* ioctl */
            if (arg2 == 0x5413u) /* TIOCGWINSZ */
            {
                unsigned short size[4] = { 80, 25, 0, 0 };
                if (!native_store_user(arg3, size, sizeof(size)))
                    return native_error(LINUX_EFAULT);
                return 0;
            }
            return native_error(LINUX_ETIMEDOUT);
        case 21:    /* access */
            {
                char path[NATIVE_PATH_MAX];
                char absolute[NATIVE_PATH_MAX];
                unsigned int size = 0;

                if (!native_user_string(arg1, path, sizeof(path)))
                    return native_error(LINUX_EFAULT);
                if (!native_absolute_path(path, absolute, sizeof(absolute)))
                    return native_error(LINUX_ENAMETOOLONG);
                return native_file_size(absolute, &size) ? 0 :
                       native_error(LINUX_ENOENT);
            }
        case 24:    /* sched_yield */
            return 0;
        case 35:    /* nanosleep */
            {
                uint64_t request[2];
                if (!native_copy_user(request, arg1, sizeof(request)))
                    return native_error(LINUX_EFAULT);
                if (request[0] > 3600)
                    request[0] = 3600;
                sleep((unsigned int)(request[0] * 1000ull +
                                     request[1] / 1000000ull));
                return 0;
            }
        case 39:    /* getpid */
        case 102:   /* getuid */
        case 104:   /* getgid */
        case 107:   /* geteuid */
        case 108:   /* getegid */
        case 110:   /* getppid */
        case 186:   /* gettid */
            return 1;
        case 63:    /* uname */
            return native_sys_uname(arg1);
        case 72:    /* fcntl */
            if (arg2 == 1 || arg2 == 2 || arg2 == 3)
                return 0;
            if (arg2 == 4 || arg2 == 5 || arg2 == 6)
                return native_fd_get(arg1) ? 0 : native_error(LINUX_EBADF);
            return 0;
        case 74:    /* fsync */
        case 75:    /* fdatasync */
            return 0;
        case 79:    /* getcwd */
            return native_sys_getcwd(arg1, arg2);
        case 80:    /* chdir */
            return native_sys_chdir(arg1);
        case 82:    /* rename */
            return native_sys_rename(arg1, arg2);
        case 83:    /* mkdir */
            {
                char path[NATIVE_PATH_MAX];
                char absolute[NATIVE_PATH_MAX];

                if (!native_user_string(arg1, path, sizeof(path)))
                    return native_error(LINUX_EFAULT);
                if (!native_absolute_path(path, absolute, sizeof(absolute)))
                    return native_error(LINUX_ENAMETOOLONG);
                return fs_ensure_dir_path(absolute) >= 0 ? 0 :
                       native_error(LINUX_EIO);
            }
        case 84:    /* rmdir */
            {
                char path[NATIVE_PATH_MAX];
                char absolute[NATIVE_PATH_MAX];
                int dir;

                if (!native_user_string(arg1, path, sizeof(path)))
                    return native_error(LINUX_EFAULT);
                if (!native_absolute_path(path, absolute, sizeof(absolute)))
                    return native_error(LINUX_ENAMETOOLONG);
                dir = fs_resolve_dir_path(absolute);
                if (dir <= 0)
                    return native_error(LINUX_ENOENT);
                fs_entry_release_tree(dir, 0);
                fs_save_directory();
                return 0;
            }
        case 87:    /* unlink */
            return native_sys_unlink(arg1);
        case 89:    /* readlink */
            return native_sys_readlink(arg1, arg2, arg3);
        case 96:    /* gettimeofday */
            return native_sys_gettimeofday(arg1, arg2);
        case 97:    /* getrlimit */
            return native_sys_getrlimit(arg1, arg2);
        case 158:   /* arch_prctl */
            return native_sys_arch_prctl(arg1, arg2);
        case 201:   /* time */
            {
                uint64_t value[2];
                native_sys_gettimeofday((uint64_t)(uintptr_t)value, 0);
                if (arg1 != 0 && !native_store_user(arg1, value,
                                                    sizeof(uint64_t)))
                    return native_error(LINUX_EFAULT);
                return value[0];
            }
        case 202:   /* futex */
            if (arg2 == 1 || arg2 == 3)
                return 0;
            return native_error(LINUX_ENOSYS);
        case 218:   /* set_tid_address */
        case 273:   /* set_robust_list */
        case 334:   /* rseq */
            return 0;
        case 228:   /* clock_gettime */
            return native_sys_clock_gettime(arg1, arg2);
        case 229:   /* clock_getres */
            {
                uint64_t value[2] = { 0, 1 };
                if (arg2 != 0 &&
                    !native_store_user(arg2, value, sizeof(value)))
                    return native_error(LINUX_EFAULT);
                return 0;
            }
        case 230:   /* clock_nanosleep */
            {
                uint64_t request[2];
                if (!native_copy_user(request, arg3, sizeof(request)))
                    return native_error(LINUX_EFAULT);
                if (request[0] > 3600)
                    request[0] = 3600;
                sleep((unsigned int)(request[0] * 1000ull +
                                     request[1] / 1000000ull));
                return 0;
            }
        case 231:   /* exit_group */
        case 60:    /* exit */
            native_exit_code = arg1;
            usermode_exit_pending = 1;
            return 0;
        case 257:   /* openat */
            return native_sys_openat(arg1, arg2, arg3, arg4);
        case 262:   /* newfstatat */
            return native_stat_path(arg2, arg3);
        case 263:   /* unlinkat */
            return native_sys_unlink(arg2);
        case 264:   /* renameat */
            return native_sys_rename(arg2, arg4);
        case 269:   /* faccessat */
            return native_syscall_args(21, arg2, 0, 0, 0, 0, 0);
        case 280:   /* utimensat */
            return 0;
        case 302:   /* prlimit64 */
            return native_sys_prlimit(arg2, arg4);
        case 318:   /* getrandom */
            return native_sys_getrandom(arg1, arg2, arg3);
        case 324:   /* sched_getaffinity */
            if (arg3 > 0 && native_store_user(arg2, "\x01", 1))
                return 1;
            return native_error(LINUX_EFAULT);
        default:
            return native_error(LINUX_ENOSYS);
    }
}

static uint64_t user_write(uint64_t address, uint64_t length)
{
    if (!user_range_ok(address, length))
        return 0;

    const char *text = (const char *)(uintptr_t)address;
    for (uint64_t i = 0; i < length; ++i)
        putchar_os(text[i]);

    return length;
}

static uint64_t user_readline(uint64_t address, uint64_t capacity)
{
    if (!user_range_ok(address, capacity) || capacity < 2)
        return 0;
    if (capacity > 65536)
        capacity = 65536;

    console_passage_hotkey_enabled = 1;
    console_multiline_enabled = 1;
    read_line((char *)(uintptr_t)address, (int)capacity);
    console_multiline_enabled = 0;
    console_passage_hotkey_enabled = 0;

    const char *text = (const char *)(uintptr_t)address;
    uint64_t length = 0;
    while (length < capacity && text[length] != '\0')
        ++length;
    return length;
}

static uint64_t user_prompt(void)
{
    set_color(prompt_color);
    print(cfg_user[0] ? cfg_user : "user");
    putchar_os('@');
    print(cfg_hostname[0] ? cfg_hostname : "nwos");
    print("~$ ");
    set_color(base_color);
    return 1;
}

static uint64_t user_exec(uint64_t address)
{
    if (address < user_block_base || address >= user_block_end)
        return 0;

    const char *text = (const char *)(uintptr_t)address;
    uint64_t limit = user_block_end - address;
    uint64_t length = 0;

    while (length < limit && text[length] != '\0')
        ++length;
    if (length == limit)
        return 0;

    shell_execute(text);
    return 0;
}

static uint64_t native_syscall(interrupt_frame_t *frame)
{
    return native_syscall_args(frame->rax, frame->rdi, frame->rsi,
                               frame->rdx, frame->r10, frame->r8,
                               frame->r9);
}

uint64_t isr_dispatch(uint64_t vector, interrupt_frame_t *frame)
{
    if (vector == 0x80)
    {
        if (native_abi)
            return native_syscall(frame);

        switch (frame->rax)
        {
            case SYS_WRITE:
                return user_write(frame->rsi, frame->rdx);
            case SYS_READLINE:
                return user_readline(frame->rsi, frame->rdx);
            case SYS_EXEC:
                return user_exec(frame->rsi);
            case SYS_EXIT:
                return 0;
            case SYS_PROMPT:
                return user_prompt();
            default:
                return (uint64_t)-1;
        }
    }

    if (native_active)
    {
        print_error("\n[NWO64] CPU exception ");
        print_int((int)vector);
        if (vector == 14)
        {
            uint64_t cr2;
            __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
            print(" at ");
            print_uint64(cr2);
        }
        print(" error=");
        print_uint64(frame->error);
        print("\n");

        native_exit_code = (uint64_t)-1;
        usermode_exit_pending = 1;
        return 0;
    }

    if (kernel_cr3)
        mmu_write_cr3(kernel_cr3);

    print_error("\n[USER] CPU exception ");
    print_int((int)vector);
    if (vector == 14)
    {
        uint64_t cr2;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        print(" at ");
        print_uint64(cr2);
    }
    print(" error=");
    print_uint64(frame->error);
    print(" rip=");
    print_uint64(frame->rip);
    print(" rsp=");
    print_uint64(frame->rsp);
    print(" cr3=");
    print_uint64(mmu_read_cr3());
    print("\n");

    while (1)
        __asm__ volatile ("cli; hlt");
}

static void native_msr_write(uint64_t msr, uint64_t value)
{
    __asm__ volatile ("wrmsr" : :
                      "c"(msr),
                      "a"((uint32_t)value),
                      "d"((uint32_t)(value >> 32)));
}

static uint64_t native_msr_read(uint64_t msr)
{
    uint32_t low;
    uint32_t high;

    __asm__ volatile ("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return ((uint64_t)high << 32) | low;
}

static void native_syscall_init(void)
{
    if (native_syscall_ready)
        return;

    native_msr_write(MSR_STAR, ((uint64_t)GDT_KERNEL_CODE << 32));
    native_msr_write(MSR_LSTAR, (uint64_t)(uintptr_t)syscall_entry);
    native_msr_write(MSR_SFMASK, 0x200ull);

    /* Enable the SYSCALL/SYSRET instructions (EFER.SCE). */
    native_msr_write(MSR_EFER, native_msr_read(MSR_EFER) | 1ull);

    native_syscall_ready = 1;
}

static uint64_t native_phys_address(uint64_t virtual_address)
{
    return native_block_base + (virtual_address - NATIVE_BLOCK_VA);
}

static int native_prepare_block(void)
{
    uint64_t phys = 0;

    if (!pmm_is_ready())
        return 0;

    if (native_block_base != 0)
        return 1;

    void* block = pmm_alloc_dma32(NATIVE_BLOCK_SIZE, 4096, &phys);

    if (block == 0 || phys == 0)
        return 0;

    native_block_base = phys;
    native_block_size = NATIVE_BLOCK_SIZE;

    if (kernel_cr3 == 0)
        kernel_cr3 = mmu_read_cr3();

    native_user_cr3 = mmu_create_user_space_at(phys, NATIVE_BLOCK_SIZE,
                                               NATIVE_BLOCK_VA);

    if (native_user_cr3 == 0)
    {
        pmm_free_pages((uintptr_t)phys,
                       (NATIVE_BLOCK_SIZE + 4095u) / 4096u);
        native_block_base = 0;
        native_block_size = 0;
        return 0;
    }

    return 1;
}

static void native_clear_block(void)
{
    uint8_t* base = (uint8_t*)(uintptr_t)native_block_base;

    for (uint64_t i = 0; i < native_block_size; ++i)
        base[i] = 0;
}

static int native_elf_load(const uint8_t* image, uint32_t image_size,
                           uint64_t* entry_out, uint64_t* phdr_out,
                           uint64_t* image_end_out)
{
    const elf64_ehdr_t* header = (const elf64_ehdr_t*)image;
    uint64_t image_end = NATIVE_BLOCK_VA;
    uint64_t phdr_address = 0;
    int load_count = 0;

    if (image_size < sizeof(elf64_ehdr_t))
        return 0;

    if (header->e_ident[0] != 0x7F || header->e_ident[1] != 'E' ||
        header->e_ident[2] != 'L' || header->e_ident[3] != 'F' ||
        header->e_ident[4] != 2 || header->e_ident[5] != 1 ||
        header->e_type != 2 || header->e_machine != 62 ||
        header->e_phentsize != sizeof(elf64_phdr_t) ||
        header->e_phnum == 0 || header->e_phnum > 64)
        return 0;

    if (header->e_phoff > image_size ||
        (uint64_t)header->e_phnum * sizeof(elf64_phdr_t) >
            (uint64_t)image_size - header->e_phoff)
        return 0;

    const elf64_phdr_t* phdr =
        (const elf64_phdr_t*)(image + header->e_phoff);

    for (uint16_t i = 0; i < header->e_phnum; ++i)
    {
        const elf64_phdr_t* segment = &phdr[i];

        if (segment->p_type == ELF_PT_PHDR)
        {
            phdr_address = segment->p_vaddr;
            continue;
        }

        if (segment->p_type != ELF_PT_LOAD || segment->p_memsz == 0)
            continue;

        if (segment->p_filesz > segment->p_memsz ||
            segment->p_offset > image_size ||
            segment->p_filesz > (uint64_t)image_size - segment->p_offset)
            return 0;

        if (segment->p_vaddr < NATIVE_BLOCK_VA ||
            segment->p_memsz > NATIVE_BLOCK_SIZE ||
            segment->p_vaddr - NATIVE_BLOCK_VA >
                NATIVE_BLOCK_SIZE - segment->p_memsz)
            return 0;

        uint64_t end = segment->p_vaddr + segment->p_memsz;
        if (end > image_end)
            image_end = end;

        if (phdr_address == 0 &&
            header->e_phoff >= segment->p_offset &&
            header->e_phoff < segment->p_offset + segment->p_filesz)
        {
            phdr_address = segment->p_vaddr +
                           (header->e_phoff - segment->p_offset);
        }

        uint8_t* destination =
            (uint8_t*)(uintptr_t)native_phys_address(segment->p_vaddr);
        const uint8_t* source = image + segment->p_offset;

        for (uint64_t j = 0; j < segment->p_filesz; ++j)
            destination[j] = source[j];

        for (uint64_t j = segment->p_filesz; j < segment->p_memsz; ++j)
            destination[j] = 0;

        load_count++;
    }

    if (load_count == 0)
        return 0;

    if (header->e_entry < NATIVE_BLOCK_VA ||
        header->e_entry >= NATIVE_BLOCK_VA + NATIVE_BLOCK_SIZE)
        return 0;

    *entry_out = header->e_entry;
    *phdr_out = phdr_address;
    *image_end_out = image_end;
    return 1;
}

static int native_push_bytes(uint64_t* stack_pointer, const void* source,
                             uint64_t length)
{
    if (length > *stack_pointer - NATIVE_BLOCK_VA)
        return 0;

    *stack_pointer -= length;

    uint8_t* destination =
        (uint8_t*)(uintptr_t)native_phys_address(*stack_pointer);

    const uint8_t* bytes = (const uint8_t*)source;

    for (uint64_t i = 0; i < length; ++i)
        destination[i] = bytes[i];

    return 1;
}

static int native_push_string(uint64_t* stack_pointer, const char* text,
                              uint64_t* address_out)
{
    uint64_t length = 0;

    while (text != 0 && text[length] != '\0')
        length++;

    if (!native_push_bytes(stack_pointer, text != 0 ? text : "", length + 1u))
        return 0;

    *address_out = *stack_pointer;
    return 1;
}

static int native_build_stack(uint64_t* stack_out, int argc,
                              const char* const* argv, uint64_t entry,
                              uint64_t phdr_address, uint64_t image_end)
{
    static const char* environment[] = {
        "HOME=/home",
        "PATH=/bin:/usr/bin:/home/pkg",
        "TERM=nwos",
        "LANG=C",
        "TMPDIR=/home",
        0
    };

    uint64_t stack = NATIVE_BLOCK_VA + NATIVE_BLOCK_SIZE;
    uint64_t argument_addresses[64];
    uint64_t environment_addresses[16];
    int argument_count = argc;
    int environment_count = 0;

    if (argument_count < 0)
        argument_count = 0;
    if (argument_count > 63)
        argument_count = 63;

    for (int i = argument_count - 1; i >= 0; --i)
    {
        if (!native_push_string(&stack, argv[i], &argument_addresses[i]))
            return 0;
    }

    while (environment[environment_count] != 0 &&
           environment_count < 15)
    {
        if (!native_push_string(&stack, environment[environment_count],
                                &environment_addresses[environment_count]))
            return 0;
        environment_count++;
    }

    uint64_t platform_address = 0;
    uint64_t execfn_address = argument_count > 0 ? argument_addresses[0] : 0;

    if (!native_push_string(&stack, "x86_64", &platform_address))
        return 0;

    stack = (stack - 16u) & ~0xFull;
    unsigned char random_bytes[16];

    for (int i = 0; i < 16; ++i)
        random_bytes[i] = (unsigned char)(rand_simple() >> ((i & 3) * 8));

    uint64_t random_address = stack;
    if (!native_push_bytes(&stack, random_bytes, sizeof(random_bytes)))
        return 0;

    uint64_t auxv[][2] = {
        { 3, phdr_address },
        { 4, sizeof(elf64_phdr_t) },
        { 5, 1 },
        { 6, 4096 },
        { 7, 0 },
        { 8, 0 },
        { 9, entry },
        { 11, 0 },
        { 12, 0 },
        { 13, 0 },
        { 14, 0 },
        { 23, 0 },
        { 25, random_address },
        { 31, execfn_address },
        { 15, platform_address },
        { 16, 0 },
        { 17, 100 },
        { 0, 0 }
    };

    int auxv_count = (int)(sizeof(auxv) / sizeof(auxv[0]));
    uint64_t words = 1u + (uint64_t)(argument_count + 1) +
                     (uint64_t)(environment_count + 1) +
                     (uint64_t)auxv_count * 2u;

    stack -= words * sizeof(uint64_t);
    stack &= ~0xFull;

    if (stack < NATIVE_BLOCK_VA + NATIVE_BLOCK_SIZE - NATIVE_STACK_SIZE)
        return 0;

    uint64_t* values = (uint64_t*)(uintptr_t)native_phys_address(stack);
    uint64_t position = 0;

    values[position++] = (uint64_t)argument_count;

    for (int i = 0; i < argument_count; ++i)
        values[position++] = argument_addresses[i];
    values[position++] = 0;

    for (int i = 0; i < environment_count; ++i)
        values[position++] = environment_addresses[i];
    values[position++] = 0;

    for (int i = 0; i < auxv_count; ++i)
    {
        values[position++] = auxv[i][0];
        values[position++] = auxv[i][1];
    }

    if (image_end >= NATIVE_BLOCK_VA + NATIVE_BLOCK_SIZE)
        return 0;

    *stack_out = stack;
    return 1;
}

static int native_enter(uint64_t entry, uint64_t stack, uint64_t heap_start,
                        uint64_t* exit_code)
{
    uint64_t caller_cr3 = mmu_read_cr3();
    uint64_t saved_block_base = user_block_base;
    uint64_t saved_block_end = user_block_end;
    uint64_t saved_rsp0 = tss.rsp0;
    uint64_t saved_fs_base = native_msr_read(MSR_FS_BASE);

    native_heap_start = (heap_start + 0xFFFu) & ~0xFFFull;
    if (native_heap_start < NATIVE_BLOCK_VA + 0x1000u)
        native_heap_start = NATIVE_BLOCK_VA + 0x1000u;

    native_heap_current = native_heap_start;
    native_heap_limit = NATIVE_BLOCK_VA + NATIVE_BLOCK_SIZE - NATIVE_STACK_SIZE;

    if (native_heap_start >= native_heap_limit)
        return 0;

    native_close_all_files();
    native_syscall_init();

    user_block_base = NATIVE_BLOCK_VA;
    user_block_end = NATIVE_BLOCK_VA + NATIVE_BLOCK_SIZE;

    syscall_kernel_rsp = (uint64_t)(uintptr_t)(native_syscall_stack +
                                               sizeof(native_syscall_stack));
    tss.rsp0 = syscall_kernel_rsp;

    native_active = 1;
    native_abi = 1;
    native_exit_code = 0;
    usermode_exit_pending = 0;
    native_fs_base = 0;

    native_msr_write(MSR_FS_BASE, 0);

    if (native_user_cr3 && native_user_cr3 != caller_cr3)
        mmu_write_cr3(native_user_cr3);

    usermode_enter_user(entry, stack);

    native_active = 0;
    native_abi = 0;
    usermode_exit_pending = 0;

    if (caller_cr3)
        mmu_write_cr3(caller_cr3);

    native_close_all_files();

    native_msr_write(MSR_FS_BASE, saved_fs_base);

    tss.rsp0 = saved_rsp0;
    user_block_base = saved_block_base;
    user_block_end = saved_block_end;

    if (exit_code)
        *exit_code = native_exit_code;

    return 1;
}

int usermode_run_native(const uint8_t *image, uint32_t image_size,
                        uint32_t bss_size, uint32_t entry,
                        const uint32_t *relocs, uint32_t reloc_count,
                        uint64_t *exit_code)
{
    if (desk_in_task())
    {
        print_error("Native programs cannot run in a window; exit the GUI first.\n");
        return -1;
    }
    uint64_t load_size;

    if (image == 0 || image_size == 0)
        return 0;

    load_size = (uint64_t)image_size + bss_size;

    if (load_size > NATIVE_BLOCK_SIZE || entry >= image_size)
        return 0;

    if (!native_prepare_block())
        return 0;

    native_clear_block();

    uint8_t* base = (uint8_t*)(uintptr_t)native_block_base;

    for (uint32_t i = 0; i < image_size; ++i)
        base[i] = image[i];

    for (uint32_t i = 0; i < reloc_count; ++i)
    {
        uint32_t type = relocs[i] >> 30;
        uint32_t offset = relocs[i] & 0x3FFFFFFFu;

        if (type == 1)
        {
            if ((uint64_t)offset + 8u > load_size)
                return 0;

            uint64_t *value = (uint64_t *)(uintptr_t)(base + offset);
            *value += NATIVE_BLOCK_VA;
        }
        else if (type == 2)
        {
            if ((uint64_t)offset + 4u > load_size)
                return 0;

            uint32_t *value = (uint32_t *)(uintptr_t)(base + offset);
            *value += (uint32_t)NATIVE_BLOCK_VA;
        }
        else
        {
            return 0;
        }
    }

    uint64_t stack = NATIVE_BLOCK_VA + NATIVE_BLOCK_SIZE;

    return native_enter(NATIVE_BLOCK_VA + entry, stack,
                        NATIVE_BLOCK_VA + load_size, exit_code);
}

int usermode_run_elf(const uint8_t *image, uint32_t image_size, int argc,
                     const char *const *argv, uint64_t *exit_code)
{
    if (desk_in_task())
    {
        print_error("Native programs cannot run in a window; exit the GUI first.\n");
        return -1;
    }
    uint64_t entry = 0;
    uint64_t phdr_address = 0;
    uint64_t image_end = 0;
    uint64_t stack = 0;

    if (image == 0 || image_size == 0)
        return 0;

    if (!native_prepare_block())
        return 0;

    native_clear_block();

    if (!native_elf_load(image, image_size, &entry, &phdr_address,
                         &image_end))
        return 0;

    if (!native_build_stack(&stack, argc, argv, entry, phdr_address,
                            image_end))
        return 0;

    return native_enter(entry, stack, image_end, exit_code);
}

int usermode_enter_shell(void){
    uint64_t phys = 0;
    void *block;

    if (!pmm_is_ready())
        return 0;

    block = pmm_alloc_dma32(USER_SHELL_BLOCK_SIZE, USER_SHELL_BLOCK_SIZE, &phys);
    if (!block || phys == 0)
        return 0;

    uint8_t *bytes = (uint8_t *)(uintptr_t)phys;
    for (uint32_t i = 0; i < USER_SHELL_BLOCK_SIZE; ++i)
        bytes[i] = 0;

    for (uint32_t i = 0; i < user_shell_blob_len; ++i)
        bytes[i] = user_shell_blob[i];

    user_block_base = phys;
    user_block_end = phys + USER_SHELL_BLOCK_SIZE;

    kernel_cr3 = mmu_read_cr3();
    user_shell_cr3 = mmu_create_user_space(phys, USER_SHELL_BLOCK_SIZE);
    if (!user_shell_cr3)
    {
        /* fallback: mark pages user in current address space */
        mmu_mark_user(phys, USER_SHELL_BLOCK_SIZE);
        user_shell_cr3 = kernel_cr3;
    }

    tss_init();
    gdt_init();
    idt_init();

    if (user_shell_cr3 && user_shell_cr3 != kernel_cr3)
        mmu_write_cr3(user_shell_cr3);

    uint64_t entry = phys;
    uint64_t stack = phys + USER_SHELL_BLOCK_SIZE;

    usermode_enter(entry, stack, 0);
    return 0;
}

