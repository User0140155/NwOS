#ifndef NWO_RUNNER_H
#define NWO_RUNNER_H

#include <stdint.h>

void nwo_run(const char* filename);
void nwo_run_argv(const char* filename, int argc, const char* const* argv);
int nwo_run_console(const char* filename);
int nwo_run_console_argv(const char* filename, int argc,
                         const char* const* argv);
int nwo_run_in_window(const char* filename, int x, int y, int w, int h);
int nwo_run_in_window_argv(const char* filename, int argc,
                           const char* const* argv,
                           int x, int y, int w, int h,
                           uint16_t runtime_dir);
int nwo_run_app_window(const char* filename, int argc, const char* const* argv);
int nwo_default_window(const char* filename, const char* title);
int nwo_program_is_gui(const char* filename);

#endif