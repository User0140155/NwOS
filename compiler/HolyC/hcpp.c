#include "hcpp.h"

#define PP_MAX_DEPTH   8
#define PP_FILE_CAP    65536
#define PP_MAX_FILES   64
#define PP_MAX_MACROS  256
#define PP_NAME        48
#define PP_BODY        256
#define PP_PARAMS      8
#define PP_LINE        1024
#define PP_EXPAND      8
#define PP_MAP         512
#define PP_COND        16

typedef struct {
    char name[PP_NAME];
    char body[PP_BODY];
    char params[PP_PARAMS][PP_NAME];
    int  argc;          /* -1: object-like */
    int  used;
    int  busy;          /* guards against self-recursion */
} PPMacro;

typedef struct { int out_line, file, src_line; } PPMap;

static PPMacro pp_macros[PP_MAX_MACROS];
static char pp_files[PP_MAX_FILES][HCPP_MAX_PATH];
static int  pp_file_count;
static char pp_src[PP_MAX_DEPTH][PP_FILE_CAP];
static char pp_line[PP_MAX_DEPTH][PP_LINE];
static char pp_args[PP_EXPAND][PP_PARAMS][PP_LINE / 2];
static char pp_subst[PP_EXPAND][PP_LINE];
static PPMap pp_map[PP_MAP];
static int  pp_map_count;
static char pp_err[256];
static char* pp_out;
static unsigned int pp_cap, pp_len;
static int pp_out_line;
static hcpp_read_fn pp_read;
static const char* pp_cur_file = "";
static int pp_cur_line;

const char* hcpp_error(void) { return pp_err; }

static int pp_is_start(int c) { return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='_'; }
static int pp_is_ident(int c) { return pp_is_start(c)||(c>='0'&&c<='9'); }
static int pp_is_space(int c) { return c==' '||c=='\t'||c=='\r'; }

static int pp_eq(const char* a, const char* b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

static void pp_cat(char* d, unsigned cap, const char* s)
{
    unsigned n = 0;
    while (d[n]) n++;
    while (*s && n + 1 < cap) d[n++] = *s++;
    d[n] = '\0';
}

static void pp_cat_int(char* d, unsigned cap, int v)
{
    char t[16]; int n = 15;
    t[15] = '\0';
    do { t[--n] = (char)('0' + v % 10); v /= 10; } while (v > 0 && n > 0);
    pp_cat(d, cap, t + n);
}

static int pp_fail(const char* msg, const char* arg)
{
    if (pp_err[0]) return 0;
    pp_cat(pp_err, sizeof(pp_err), pp_cur_file);
    if (pp_cur_line > 0) {
        pp_cat(pp_err, sizeof(pp_err), ":");
        pp_cat_int(pp_err, sizeof(pp_err), pp_cur_line);
    }
    pp_cat(pp_err, sizeof(pp_err), ": ");
    pp_cat(pp_err, sizeof(pp_err), msg);
    if (arg) pp_cat(pp_err, sizeof(pp_err), arg);
    return 0;
}

static int pp_putc(char ch)
{
    if (pp_len + 1 >= pp_cap) return pp_fail("expanded source is too large", 0);
    pp_out[pp_len++] = ch;
    if (ch == '\n') pp_out_line++;
    return 1;
}

static void pp_mark(int file, int src_line)
{
    if (pp_map_count < PP_MAP) {
        pp_map[pp_map_count].out_line = pp_out_line;
        pp_map[pp_map_count].file = file;
        pp_map[pp_map_count].src_line = src_line;
        pp_map_count++;
    }
}

int hcpp_map_line(int line, const char** file, int* src_line)
{
    int i, best = -1;
    for (i = 0; i < pp_map_count; i++)
        if (pp_map[i].out_line <= line) best = i;
    if (best < 0) return 0;
    *file = pp_files[pp_map[best].file];
    *src_line = pp_map[best].src_line + (line - pp_map[best].out_line);
    return 1;
}

static PPMacro* pp_find(const char* name)
{
    int i;
    for (i = 0; i < PP_MAX_MACROS; i++)
        if (pp_macros[i].used && pp_eq(pp_macros[i].name, name)) return &pp_macros[i];
    return 0;
}

/* Copy an identifier; returns its end. */
static const char* pp_ident(const char* p, char* out)
{
    int n = 0;
    while (pp_is_ident((unsigned char)*p)) {
        if (n < PP_NAME - 1) out[n++] = *p;
        p++;
    }
    out[n] = '\0';
    return p;
}

/* End of a string or character literal that starts at p. */
static const char* pp_skip_literal(const char* p)
{
    char q = *p++;
    while (*p && *p != q) {
        if (*p == '\\' && p[1]) p++;
        p++;
    }
    if (*p) p++;
    return p;
}

typedef struct { char* buf; unsigned cap, len; int to_output; } PPSink;

static int pp_emit(PPSink* s, char ch)
{
    if (s->to_output) return pp_putc(ch);
    if (s->len + 1 >= s->cap) return pp_fail("macro expansion is too long", 0);
    s->buf[s->len++] = ch;
    s->buf[s->len] = '\0';
    return 1;
}

static int pp_emit_range(PPSink* s, const char* a, const char* b)
{
    while (a < b) if (!pp_emit(s, *a++)) return 0;
    return 1;
}

static int pp_expand(const char* p, PPSink* s, int depth)
{
    while (*p) {
        if (*p == '"' || *p == '\'') {
            const char* e = pp_skip_literal(p);
            if (!pp_emit_range(s, p, e)) return 0;
            p = e;
        } else if (*p >= '0' && *p <= '9') {
            const char* e = p;
            while (pp_is_ident((unsigned char)*e) || *e == '.') e++;
            if (!pp_emit_range(s, p, e)) return 0;
            p = e;
        } else if (pp_is_start((unsigned char)*p)) {
            char name[PP_NAME];
            const char* e = pp_ident(p, name);
            PPMacro* m = pp_find(name);
            const char* a;
            int argc = 0, i, nest;
            PPSink sub;

            if (!m || m->busy) {
                if (!pp_emit_range(s, p, e)) return 0;
                p = e;
                continue;
            }
            if (depth >= PP_EXPAND) return pp_fail("macros nested too deeply at ", name);

            if (m->argc < 0) {
                m->busy = 1;
                if (!pp_expand(m->body, s, depth + 1)) { m->busy = 0; return 0; }
                m->busy = 0;
                p = e;
                continue;
            }

            a = e;
            while (pp_is_space((unsigned char)*a)) a++;
            if (*a != '(') {            /* not a macro call */
                if (!pp_emit_range(s, p, e)) return 0;
                p = e;
                continue;
            }
            a++;
            for (;;) {
                const char* start;
                const char* stop;
                unsigned n = 0;

                while (pp_is_space((unsigned char)*a)) a++;
                start = a;
                nest = 0;
                while (*a && (nest > 0 || (*a != ',' && *a != ')'))) {
                    if (*a == '"' || *a == '\'') { a = pp_skip_literal(a); continue; }
                    if (*a == '(') nest++;
                    if (*a == ')') nest--;
                    a++;
                }
                if (!*a) return pp_fail("macro call must fit on one line: ", name);
                stop = a;
                while (stop > start && pp_is_space((unsigned char)stop[-1])) stop--;
                if (argc >= PP_PARAMS) return pp_fail("too many macro arguments: ", name);
                while (start < stop && n + 1 < sizeof(pp_args[0][0]))
                    pp_args[depth][argc][n++] = *start++;
                pp_args[depth][argc][n] = '\0';
                argc++;
                if (*a++ == ')') break;
            }
            if (m->argc == 0 && argc == 1 && !pp_args[depth][0][0]) argc = 0;
            if (argc != m->argc) return pp_fail("wrong number of macro arguments: ", name);

            sub.buf = pp_subst[depth];
            sub.cap = PP_LINE;
            sub.len = 0;
            sub.to_output = 0;
            sub.buf[0] = '\0';
            a = m->body;
            while (*a) {
                if (*a == '"' || *a == '\'') {
                    const char* z = pp_skip_literal(a);
                    if (!pp_emit_range(&sub, a, z)) return 0;
                    a = z;
                } else if (pp_is_start((unsigned char)*a)) {
                    char id[PP_NAME];
                    const char* z = pp_ident(a, id);
                    for (i = 0; i < m->argc; i++)
                        if (pp_eq(id, m->params[i])) break;
                    if (i < m->argc) {
                        const char* v = pp_args[depth][i];
                        while (*v) if (!pp_emit(&sub, *v++)) return 0;
                    } else if (!pp_emit_range(&sub, a, z)) return 0;
                    a = z;
                } else if (!pp_emit(&sub, *a++)) return 0;
            }
            m->busy = 1;
            if (!pp_expand(sub.buf, s, depth + 1)) { m->busy = 0; return 0; }
            m->busy = 0;
            p = e;
            while (pp_is_space((unsigned char)*p)) p++;
            /* skip the argument list in the input */
            nest = 0;
            do {
                if (*p == '"' || *p == '\'') { p = pp_skip_literal(p); continue; }
                if (*p == '(') nest++;
                if (*p == ')') nest--;
                p++;
            } while (*p && nest > 0);
        } else {
            if (!pp_emit(s, *p++)) return 0;
        }
    }
    return 1;
}

static int pp_define(const char* p)
{
    PPMacro* m;
    char name[PP_NAME];
    int i, n = 0;

    while (pp_is_space((unsigned char)*p)) p++;
    if (!pp_is_start((unsigned char)*p)) return pp_fail("#define needs a name", 0);
    p = pp_ident(p, name);

    m = pp_find(name);
    if (!m) {
        for (i = 0; i < PP_MAX_MACROS && pp_macros[i].used; i++) {}
        if (i == PP_MAX_MACROS) return pp_fail("too many macros", 0);
        m = &pp_macros[i];
    }
    m->used = 1;
    m->busy = 0;
    m->argc = -1;
    m->name[0] = '\0';
    pp_cat(m->name, PP_NAME, name);

    if (*p == '(') {
        p++;
        m->argc = 0;
        for (;;) {
            while (pp_is_space((unsigned char)*p)) p++;
            if (*p == ')') { p++; break; }
            if (!pp_is_start((unsigned char)*p) || m->argc >= PP_PARAMS)
                return pp_fail("bad parameter list of macro ", name);
            p = pp_ident(p, m->params[m->argc++]);
            while (pp_is_space((unsigned char)*p)) p++;
            if (*p == ',') p++;
        }
    }
    while (pp_is_space((unsigned char)*p)) p++;
    while (*p && n + 1 < PP_BODY) m->body[n++] = *p++;
    if (*p) return pp_fail("macro body is too long: ", name);
    while (n > 0 && pp_is_space((unsigned char)m->body[n - 1])) n--;
    m->body[n] = '\0';
    return 1;
}

static int pp_next_line(const char** src, int* in_comment, char* out)
{
    const char* p = *src;
    unsigned n = 0;
    int lines = 1;

    if (!*p) return 0;
    while (*p && *p != '\n') {
        if (*in_comment) {
            if (p[0] == '*' && p[1] == '/') { *in_comment = 0; p += 2; }
            else p++;
            continue;
        }
        if (p[0] == '/' && p[1] == '/') {
            while (*p && *p != '\n') p++;
            break;
        }
        if (p[0] == '/' && p[1] == '*') { *in_comment = 1; p += 2; if (n + 1 < PP_LINE) out[n++] = ' '; continue; }
        if (*p == '"' || *p == '\'') {
            const char* e = p + 1;
            while (*e && *e != '\n' && *e != *p) {
                if (*e == '\\' && e[1] && e[1] != '\n') e++;
                e++;
            }
            if (*e == *p) e++;
            while (p < e) {
                if (n + 1 >= PP_LINE) return -1;
                out[n++] = *p++;
            }
            continue;
        }
        if (*p == '\\' && (p[1] == '\n' || (p[1] == '\r' && p[2] == '\n'))) {
            p += p[1] == '\r' ? 3 : 2;
            lines++;
            continue;
        }
        if (n + 1 >= PP_LINE) return -1;
        out[n++] = *p++;
    }
    if (*p == '\n') p++;
    while (n > 0 && out[n - 1] == '\r') n--;
    out[n] = '\0';
    *src = p;
    return lines;
}

/* base dir of `from` + name */
static void pp_resolve(const char* from, const char* name, char* out)
{
    int slash = -1, i;
    out[0] = '\0';
    if (!(name[0] == '/' || (name[0] && name[1] == ':'))) {
        for (i = 0; from[i]; i++) if (from[i] == '/') slash = i;
        for (i = 0; i <= slash && i < HCPP_MAX_PATH - 1; i++) out[i] = from[i];
        out[i] = '\0';
    }
    while (name[0] == '.' && name[1] == '/') name += 2;
    pp_cat(out, HCPP_MAX_PATH, name);
}

static int pp_file(const char* path, int depth)
{
    int fi, i, in_comment = 0, line = 1, used, skip = 0, cond = 0;
    unsigned char state[PP_COND];   /* 1 emitting, 0 skipping, +2 else seen */
    unsigned int len = 0;
    const char* src;
    char* text;

    for (i = 0; i < pp_file_count; i++)
        if (pp_eq(pp_files[i], path)) return 1;              /* include once */

    if (depth >= PP_MAX_DEPTH) return pp_fail("#include nested too deeply: ", path);
    if (pp_file_count >= PP_MAX_FILES) return pp_fail("too many files", 0);
    if (!pp_read(path, pp_src[depth], PP_FILE_CAP - 1, &len))
        return pp_fail("cannot read file ", path);
    if (len > PP_FILE_CAP - 1) return pp_fail("file is larger than 64 KiB: ", path);
    pp_src[depth][len] = '\0';

    fi = pp_file_count++;
    pp_files[fi][0] = '\0';
    pp_cat(pp_files[fi], HCPP_MAX_PATH, path);
    pp_mark(fi, 1);

    src = pp_src[depth];
    text = pp_line[depth];
    for (;;) {
        const char* p;
        pp_cur_file = pp_files[fi];
        pp_cur_line = line;
        used = pp_next_line(&src, &in_comment, text);
        if (used == 0) break;
        if (used < 0) return pp_fail("line is too long", 0);

        p = text;
        while (pp_is_space((unsigned char)*p)) p++;

        if (*p == '#') {
            char word[PP_NAME], name[PP_NAME];
            p++;
            while (pp_is_space((unsigned char)*p)) p++;
            p = pp_ident(p, word);
            while (pp_is_space((unsigned char)*p)) p++;

            if (pp_eq(word, "ifdef") || pp_eq(word, "ifndef") || pp_eq(word, "if")) {
                int yes;
                if (cond >= PP_COND) return pp_fail("too many nested #if", 0);
                if (pp_eq(word, "if")) {
                    PPMacro* m;
                    if (pp_is_start((unsigned char)*p)) {
                        pp_ident(p, name);
                        m = pp_find(name);
                        yes = m && !(m->body[0] == '0' && !m->body[1]);
                    } else yes = !(*p == '0' && !pp_is_ident((unsigned char)p[1]));
                } else {
                    pp_ident(p, name);
                    yes = pp_find(name) != 0;
                    if (word[2] == 'n') yes = !yes;
                }
                state[cond++] = (unsigned char)(yes ? 1 : 0);
                if (!yes) skip++;
            } else if (pp_eq(word, "else")) {
                if (!cond || (state[cond - 1] & 2)) return pp_fail("unexpected #else", 0);
                if (state[cond - 1] & 1) skip++; else skip--;
                state[cond - 1] = (unsigned char)((state[cond - 1] ^ 1) | 2);
            } else if (pp_eq(word, "endif")) {
                if (!cond) return pp_fail("unexpected #endif", 0);
                if (!(state[--cond] & 1)) skip--;
            } else if (skip) {
                /* ignore everything else in a disabled block */
            } else if (pp_eq(word, "define")) {
                if (!pp_define(p)) return 0;
            } else if (pp_eq(word, "undef")) {
                PPMacro* m;
                pp_ident(p, name);
                m = pp_find(name);
                if (m) m->used = 0;
            } else if (pp_eq(word, "include")) {
                char inc[HCPP_MAX_PATH], full[HCPP_MAX_PATH];
                char close = *p == '<' ? '>' : '"';
                int n = 0;
                if (*p != '"' && *p != '<') return pp_fail("#include needs \"file\"", 0);
                p++;
                while (*p && *p != close && n < HCPP_MAX_PATH - 1) inc[n++] = *p++;
                inc[n] = '\0';
                if (*p != close || !n) return pp_fail("bad #include", 0);
                pp_resolve(pp_files[fi], inc, full);
                if (!pp_file(full, depth + 1)) return 0;
                pp_mark(fi, line + used);
                line += used;
                continue;
            } else {
                return pp_fail("unknown directive #", word);
            }
            for (i = 0; i < used; i++) if (!pp_putc('\n')) return 0;
        } else {
            if (!skip) {
                PPSink out;
                out.buf = 0; out.cap = 0; out.len = 0; out.to_output = 1;
                if (!pp_expand(text, &out, 0)) return 0;
            }
            for (i = 0; i < used; i++) if (!pp_putc('\n')) return 0;
        }
        line += used;
    }
    if (cond) return pp_fail("missing #endif", 0);
    return 1;
}

int hcpp_run(const char* const* files, int file_count, hcpp_read_fn read,
             char* out, unsigned int out_cap, unsigned int* out_len)
{
    int i;
    for (i = 0; i < PP_MAX_MACROS; i++) pp_macros[i].used = 0;
    pp_file_count = 0;
    pp_map_count = 0;
    pp_err[0] = '\0';
    pp_out = out;
    pp_cap = out_cap;
    pp_len = 0;
    pp_out_line = 1;
    pp_read = read;

    for (i = 0; i < file_count; i++) {
        pp_cur_file = files[i];
        pp_cur_line = 0;
        if (!pp_file(files[i], 0)) return 0;
    }
    if (out_cap) out[pp_len] = '\0';
    if (out_len) *out_len = pp_len;
    return 1;
}
