#include "nwos_internal.h"
#include "../../compiler/HolyC/holyc.h"
#include "../../compiler/HolyC/hcpp.h"

static int hc_has_suffix(const char* name, const char* suffix)
{
    int n=0,slen=0;
    while (name[n]) n++;
    while (suffix[slen]) slen++;
    if (n<slen) return 0;
    name += n-slen;
    for (int i=0;i<slen;i++) {
        char a=name[i], b=suffix[i];
        if (a>='A'&&a<='Z') a=(char)(a-'A'+'a');
        if (b>='A'&&b<='Z') b=(char)(b-'A'+'a');
        if (a!=b) return 0;
    }
    return 1;
}

#define HC_MAX_INPUTS 16

static int hc_read_source(const char* path, char* buf, unsigned int cap,
                          unsigned int* len)
{
    unsigned int size = fs_get_file_size_path(path);
    unsigned int got = 0;

    if (!fs_read_binary_path(path, (unsigned char*)buf, cap, &got)) return 0;
    *len = size > got ? size : got;
    return 1;
}

/* Write next to the current folder: "bin/x.nwo" must not mean "/bin". */
static int hc_write_output(const char* path, const unsigned char* data,
                           unsigned int size)
{
    char dir[MAX_FILENAME];
    int slash = -1, i, parent, ok;
    uint16_t saved;

    for (i = 0; path[i]; i++) if (path[i] == '/') slash = i;
    if (slash < 0) return fs_write_binary(path, data, size);
    for (i = 0; i < (slash ? slash : 1); i++) dir[i] = path[i];
    dir[i] = '\0';
    parent = fs_resolve_dir_path(dir);
    if (parent < 0 || !path[slash + 1]) return 0;
    saved = current_dir;
    current_dir = (uint16_t)parent;
    ok = fs_write_binary(path + slash + 1, data, size);
    current_dir = saved;
    return ok;
}

static void holyc_usage(void)
{
    print_error("Usage: holyc [--native] <file.HC> [more.HC ...] [-o <file.nwo>]\n");
}

void cmd_holyc(const char* args)
{
    static char in_names[HC_MAX_INPUTS][MAX_FILENAME];
    const char* inputs[HC_MAX_INPUTS];
    char out_name[MAX_FILENAME];
    const char* output = 0;
    int count = 0;
    int pos = 0;
    char tok[MAX_FILENAME];

    script_command_failed = 1;
    if (!args) args = "";

    int native = 0;
    while (1) {
        int r = nwc_next_token(args, &pos, tok, MAX_FILENAME);
        if (r == 0) break;
        if (r < 0) { print_error("HolyC: bad arguments.\n"); return; }
        if (strcmp(tok, "-o") == 0) {
            r = nwc_next_token(args, &pos, out_name, MAX_FILENAME);
            if (r <= 0) { print_error("HolyC: -o needs output file.\n"); return; }
            output = out_name;
        } else if (strcmp(tok, "--native") == 0 || strcmp(tok, "-native") == 0) {
            native = 1;
        } else if (tok[0] == '-') {
            print_error("HolyC: unknown option.\n"); holyc_usage(); return;
        } else {
            if (count >= HC_MAX_INPUTS) { print_error("HolyC: too many input files.\n"); return; }
            if (!hc_has_suffix(tok, ".hc")) { print_error("HolyC: input must be a .HC file.\n"); return; }
            int i=0; while (tok[i] && i < MAX_FILENAME-1) { in_names[count][i]=tok[i]; i++; }
            in_names[count][i]='\0';
            inputs[count] = in_names[count];
            count++;
        }
    }

    if (count == 0) { holyc_usage(); return; }
    if (!output) {
        /* default: <first input>.nwo */
        int n = 0;
        while (inputs[0][n] && n < MAX_FILENAME-1) { out_name[n] = inputs[0][n]; n++; }
        n -= 3;
        const char* ext = ".nwo";
        while (*ext && n < MAX_FILENAME-1) out_name[n++] = *ext++;
        out_name[n] = '\0';
        output = out_name;
    }
    if (!hc_has_suffix(output, ".nwo")) { print_error("HolyC: output must be a .nwo file.\n"); return; }

    {
        unsigned int size = 0;
        static char source_buf[262144];
        static unsigned char nwo_buf[131072];
        unsigned int nwo_size = 0;

        print("HolyC: compiling "); print(inputs[0]); print("...\n");
        if (!hcpp_run(inputs, count, hc_read_source, source_buf, sizeof(source_buf), &size)) {
            print_error("HolyC: "); print_error(hcpp_error()); print_error("\n");
            return;
        }
        holyc_set_filename(inputs[0]);
        int ok = native
            ? holyc_compile_native_source(source_buf, size, nwo_buf, sizeof(nwo_buf), &nwo_size)
            : holyc_compile_source(source_buf, size, nwo_buf, sizeof(nwo_buf), &nwo_size);
        if (!ok) {
            const char* err = holyc_last_error();
            print_error("HolyC: ");
            print_error(err ? err : "compilation failed");
            print_error("\n");
            return;
        }
        if (nwo_size == 0 || nwo_size > sizeof(nwo_buf)) { print_error("HolyC: invalid output.\n"); return; }
        if (!hc_write_output(output, nwo_buf, nwo_size)) {
            print_error("HolyC: could not write output file.\n"); return;
        }
        print_success("HolyC: created ");
        print(output);
        print(" (");
        print_int((int)nwo_size);
        print(" bytes).\n");
        script_command_failed = 0;
    }
}
