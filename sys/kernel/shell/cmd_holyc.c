#include "nwos_internal.h"
#include "../../compiler/HolyC/holyc.h"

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

static void holyc_usage(void)
{
    print_error("Usage: holyc [--native] <file.HC> -o <file.nwo>\n");
}

void cmd_holyc(const char* args)
{
    char in_name[MAX_FILENAME];
    char out_name[MAX_FILENAME];
    const char* input = 0;
    const char* output = 0;
    int pos = 0;
    char tok[MAX_FILENAME];
    int got = 0;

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
            if (got) { print_error("HolyC: only one input file is supported for now.\n"); return; }
            int i=0; while (tok[i] && i < MAX_FILENAME-1) { in_name[i]=tok[i]; i++; } in_name[i]='\0';
            input = in_name;
            got = 1;
        }
    }

    if (!input || !output) { holyc_usage(); return; }
    if (!hc_has_suffix(input, ".hc")) { print_error("HolyC: input must be a .HC file.\n"); return; }
    if (!hc_has_suffix(output, ".nwo")) { print_error("HolyC: output must be a .nwo file.\n"); return; }

    {
        int index = fs_find(input);
        unsigned int size;
        static char source_buf[65536 + 1];
        static unsigned char nwo_buf[131072];
        unsigned int nwo_size = 0;

        if (index < 0 || directory[index].type != FS_TYPE_FILE) {
            print_error("HolyC: source file not found.\n"); return;
        }
        size = directory[index].size;
        if (size > 65536) { print_error("HolyC: source too large (max 64 KiB).\n"); return; }
        if (!fs_read_text(input, source_buf, sizeof(source_buf))) {
            print_error("HolyC: could not read source file.\n"); return;
        }

        print("HolyC: compiling "); print(input); print("...\n");
        holyc_set_filename(input);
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
        if (!fs_write_binary(output, nwo_buf, nwo_size)) {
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
