#ifndef HOLYC_PREPROCESSOR_H
#define HOLYC_PREPROCESSOR_H

#define HCPP_MAX_PATH 192

typedef int (*hcpp_read_fn)(const char* path, char* buf, unsigned int cap,
                            unsigned int* len);

int hcpp_run(const char* const* files, int file_count, hcpp_read_fn read,
             char* out, unsigned int out_cap, unsigned int* out_len);

const char* hcpp_error(void);

int hcpp_map_line(int line, const char** file, int* src_line);

#endif
