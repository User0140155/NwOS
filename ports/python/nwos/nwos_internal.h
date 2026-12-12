#ifndef NWOS_INTERNAL_H
#define NWOS_INTERNAL_H

/*
 * Host shim used when the NwOS Python runtime is built as a normal static
 * ELF64 program instead of being linked into the kernel. Every function below
 * is implemented in shim.c on top of Linux-compatible syscalls.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FS_TYPE_FILE 0
#define FS_TYPE_DIR  1

#define TERM_COLOR_GREEN      2
#define TERM_COLOR_LIGHT_GRAY 7
#define TERM_COLOR_LIGHT_RED  12
#define TERM_COLOR_LIGHT_CYAN 14

#define MAX_FILENAME 64

extern int console_passage_hotkey_enabled;

void print(const char* text);
void print_error(const char* text);
void print_int(int number);
void print_success(const char* text);
void putchar_os(uint32_t c);
void read_line(char* buffer, int max);
void set_color(int color);
unsigned int sleep(unsigned int ms);

int keyboard_take_ctrl_c(void);

void* fs_mem_alloc(unsigned long size);
void fs_mem_free(void* ptr, unsigned long size);

int fs_read_binary_path(const char* path, unsigned char* buffer,
                        unsigned int max_size, unsigned int* out_size);
int fs_write_binary_path(const char* path, const unsigned char* data,
                         unsigned int size);
unsigned int fs_get_file_size_path(const char* path);
int fs_path_is_file(const char* path);
int fs_delete_file_path(const char* path);
int fs_ensure_dir_path(const char* path);
const char* fs_current_path(void);
int fs_dir_count(void);
int fs_dir_entry(int index, const char** name, int* type, unsigned int* size);
int nwf_fs_rename(const char* old_name, const char* new_name);

#endif
