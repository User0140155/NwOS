#include "kernel.h"

void nwo_run_app(const char* filename, int argc, const char* const* argv);
void run_nwo_from_dir(const char* dir_path, const char* filename);

/* applications written in HolyC */
static void apps_hc(const char* nwo, const char* arg)
{
    char path[64] = "/sys/nwsys/apps/bin/";
    const char* argv[1];
    int n = 0, i = 0;

    while (path[n]) n++;
    while (nwo[i] && n < (int)sizeof(path) - 1) path[n++] = nwo[i++];
    path[n] = '\0';
    argv[0] = arg;
    nwo_run_app(path, arg[0] ? 1 : 0, argv);
}

static void apps_hc_file(const char* nwo)
{
    char name[96];

    print("File: ");
    read_line(name, sizeof(name));
    if (name[0])
    {
        apps_hc(nwo, name);
        print("\nPress Enter...");
        read_line(name, sizeof(name));
    }
}

void apps_list() {
    clear();
    print("                 o-------------------------o\n");
    print("                 |                         |\n");
    print("                 |        1.Filestats      |\n");
    print("                 |        2.base converter |\n");
    print("                 |        3.Disassembler   |\n");
    print("                 |        4.Calculator     |\n");
    print("                 |        5.Paint          |\n");
    print("                 |        6.Clock          |\n");
    print("                 |        7.Word count     |\n");
    print("                 |       0.exit            |\n");
    print("                 o-------------------------o\n");
    char choose[5];
    read_line(choose, 5);
    if (strcmp(choose, "1") == 0) { clear(); app_file_stats(); }
    else if (strcmp(choose, "2") == 0) { clear(); app_base_converter(); }
    else if (strcmp(choose, "3") == 0) { clear(); apps_hc_file("Disasm.nwo"); }
    else if (strcmp(choose, "4") == 0) { clear(); apps_hc("Calc.nwo", ""); }
    else if (strcmp(choose, "5") == 0) { clear(); run_nwo_from_dir("/sys/nwsys/bin", "Paint.nwo"); }
    else if (strcmp(choose, "6") == 0) { clear(); apps_hc("Clock.nwo", ""); }
    else if (strcmp(choose, "7") == 0) { clear(); apps_hc_file("Wc.nwo"); }
    else if (strcmp(choose, "0") == 0) {}
}