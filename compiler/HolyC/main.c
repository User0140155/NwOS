#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "holyc.h"
#include "hcpp.h"

static void usage(void)
{
    printf("HolyC compiler for NwOS (subset) -> .nwo\n");
    printf("Usage:\n");
    printf("  holyc [--native] <input.HC> [more.HC ...] [-o <output.nwo>]\n");
}

static int has_suffix_ci(const char* s, const char* suf)
{
    size_t a=strlen(s), b=strlen(suf);
    if (a<b) return 0;
    s += a-b;
    for (size_t i=0;i<b;i++) {
        char ca=s[i], cb=suf[i];
        if (ca>='A'&&ca<='Z') ca = (char)(ca-'A'+'a');
        if (cb>='A'&&cb<='Z') cb = (char)(cb-'A'+'a');
        if (ca!=cb) return 0;
    }
    return 1;
}

static int read_source(const char* path, char* buf, unsigned int cap, unsigned int* len)
{
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    size_t rd = fread(buf,1,cap,f);
    if (rd == cap && fgetc(f) != EOF) rd = cap + 1;   /* too large */
    fclose(f);
    *len = (unsigned int)rd;
    return 1;
}

int main(int argc, char** argv)
{
    const char* in = NULL;
    const char* inputs[16];
    int count = 0;
    const char* out = NULL;
    char defout[512];

    int native = 0;
    for (int i=1;i<argc;i++) {
        if (strcmp(argv[i],"-o")==0 && i+1<argc) { out = argv[++i]; }
        else if (strcmp(argv[i],"--native")==0 || strcmp(argv[i],"-native")==0) { native = 1; }
        else if (strcmp(argv[i],"--help")==0 || strcmp(argv[i],"-h")==0) { usage(); return 0; }
        else if (argv[i][0]=='-') { fprintf(stderr,"Unknown option: %s\n", argv[i]); return 1; }
        else if (count < 16) { inputs[count++] = argv[i]; in = inputs[0]; }
        else { fprintf(stderr,"Too many input files\n"); return 1; }
    }

    if (!in) { usage(); return 1; }

    if (!out) {
        size_t len = strlen(in);

        size_t base = len;
        if (len>3 && (has_suffix_ci(in,".hc"))) base = len-3;
        if (base + 5 >= sizeof(defout)) { fprintf(stderr,"Path too long\n"); return 1; }
        memcpy(defout, in, base);
        defout[base]='\0';
        strcat(defout, ".nwo");
        out = defout;
    }

    static char src[262144];
    unsigned int src_size = 0;
    if (!hcpp_run(inputs, count, read_source, src, sizeof(src), &src_size)) {
        fprintf(stderr,"HolyC: %s\n", hcpp_error());
        return 1;
    }
    holyc_set_filename(in);

    unsigned char* nwo = (unsigned char*)malloc(1024*1024);
    if (!nwo) { fprintf(stderr,"HolyC: out of memory\n"); return 1; }
    unsigned int nwo_size = 0;




    int ok = native
        ? holyc_compile_native_source(src, src_size, nwo, 1024*1024, &nwo_size)
        : holyc_compile_source(src, src_size, nwo, 1024*1024, &nwo_size);

    if (!ok) {
        const char* err = holyc_last_error();

        if (err && strncmp(err, "<source>", 8) == 0) {
            fprintf(stderr, "%s%s\n", in, err+8);
        } else {
            fprintf(stderr, "HolyC: %s\n", err ? err : "compilation failed");
        }
        free(nwo);
        return 1;
    }

    FILE* f = fopen(out, "wb");
    if (!f) { fprintf(stderr,"HolyC: cannot write '%s'\n", out); free(nwo); return 1; }
    fwrite(nwo, 1, nwo_size, f);
    fclose(f);
    free(nwo);

    printf("HolyC: compiled %s -> %s (%u bytes)%s\n", in, out, nwo_size, native ? " [native NWO64]" : "");
    return 0;
}
