#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "holyc.h"

static void usage(void)
{
    printf("HolyC compiler for NwOS (subset) -> .nwo\n");
    printf("Usage:\n");
    printf("  holyc [--native] <input.HC> [-o <output.nwo>]\n");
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

static char* read_file(const char* path, unsigned int* out_size)
{
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f,0,SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    fseek(f,0,SEEK_SET);
    char* buf = (char*)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t rd = fread(buf,1,(size_t)sz,f);
    fclose(f);
    buf[rd] = '\0';
    if (out_size) *out_size = (unsigned int)rd;
    return buf;
}

int main(int argc, char** argv)
{
    const char* in = NULL;
    const char* out = NULL;
    char defout[512];

    int native = 0;
    for (int i=1;i<argc;i++) {
        if (strcmp(argv[i],"-o")==0 && i+1<argc) { out = argv[++i]; }
        else if (strcmp(argv[i],"--native")==0 || strcmp(argv[i],"-native")==0) { native = 1; }
        else if (strcmp(argv[i],"--help")==0 || strcmp(argv[i],"-h")==0) { usage(); return 0; }
        else if (argv[i][0]=='-') { fprintf(stderr,"Unknown option: %s\n", argv[i]); return 1; }
        else if (!in) in = argv[i];
        else { fprintf(stderr,"Unexpected arg: %s\n", argv[i]); return 1; }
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

    unsigned int src_size = 0;
    char* src = read_file(in, &src_size);
    if (!src) { fprintf(stderr,"HolyC: cannot read '%s'\n", in); return 1; }

    unsigned char* nwo = (unsigned char*)malloc(1024*1024);
    if (!nwo) { fprintf(stderr,"HolyC: out of memory\n"); free(src); return 1; }
    unsigned int nwo_size = 0;




    int ok = native
        ? holyc_compile_native_source(src, src_size, nwo, 1024*1024, &nwo_size)
        : holyc_compile_source(src, src_size, nwo, 1024*1024, &nwo_size);
    free(src);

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
