#ifndef PACKAGE_H
#define PACKAGE_H

void package_handler(const char* args);
int package_run_command(const char* command);
int package_find_executable(const char* name, char* path, int capacity);
int package_run_package(const char* name, int argc,
                        const char* const* argv);
int package_split_argv(const char* text, char* storage, int storage_capacity,
                       const char* argv_out[], int max_args);

#endif
