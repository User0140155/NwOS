#include "nwos_internal.h"
#include "../../compiler/HolyC/holyc.h"

/* '.'/'/' launcher: "./program.nwo" runs directly, "./source.HC" is
 * compiled into /tmp, executed and removed when it exits.  Keeping the
 * generated file is controlled by /etc/tmphc/save.conf (save=1). */

static int dot_lower(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A' + 'a';
    return c;
}

static int dot_suffix(const char* name, const char* suffix)
{
    int n = 0;
    int s = 0;

    while (name[n] != '\0') n++;
    while (suffix[s] != '\0') s++;

    if (s > n) return 0;
    name += n - s;

    for (int i = 0; i < s; i++)
    {
        if (dot_lower(name[i]) != dot_lower(suffix[i]))
            return 0;
    }
    return 1;
}

static int dot_word_eq(const char* text, int len, const char* word)
{
    int i = 0;

    while (i < len && word[i] != '\0')
    {
        if (dot_lower(text[i]) != dot_lower(word[i]))
            return 0;
        i++;
    }
    return i == len && word[i] == '\0';
}

static int dot_truthy(const char* value, int len)
{
    return dot_word_eq(value, len, "1") ||
           dot_word_eq(value, len, "true") ||
           dot_word_eq(value, len, "yes") ||
           dot_word_eq(value, len, "on");
}

static int dot_keep_compiled(void)
{
    unsigned char raw[512];
    unsigned int size = 0;
    int i = 0;

    if (!fs_read_binary_path("/etc/tmphc/save.conf", raw,
                             sizeof(raw) - 1, &size))
        return 0;
    raw[size] = '\0';

    while (i < (int)size)
    {
        int start = i;
        int end;
        int eq = -1;

        while (i < (int)size && raw[i] != '\n' && raw[i] != '\r') i++;
        end = i;
        while (i < (int)size && (raw[i] == '\n' || raw[i] == '\r')) i++;

        while (start < end && (raw[start] == ' ' || raw[start] == '\t'))
            start++;
        while (end > start && (raw[end - 1] == ' ' || raw[end - 1] == '\t'))
            end--;

        if (start >= end) continue;

        for (int j = start; j < end; j++)
        {
            if (raw[j] == '=') { eq = j; break; }
        }

        if (eq < 0)
        {
            /* Accept a bare value too, but key=value is the /etc format. */
            if (dot_truthy((const char*)raw + start, end - start))
                return 1;
            continue;
        }

        int vs = eq + 1;
        while (vs < end && (raw[vs] == ' ' || raw[vs] == '\t')) vs++;

        if (dot_word_eq((const char*)raw + start, eq - start, "save") ||
            dot_word_eq((const char*)raw + start, eq - start, "keep"))
        {
            if (dot_truthy((const char*)raw + vs, end - vs))
                return 1;
        }
    }

    return 0;
}

static void dot_next_temp_path(char* out, int cap)
{
    static unsigned int counter = 0;
    char leaf[MAX_FILENAME];

    for (;;)
    {
        counter++;

        int len = 0;
        const char* prefix = "/tmp/holyc_";
        while (*prefix && len < cap - 1) out[len++] = *prefix++;
        len += int_to_string((int)counter, out + len, cap - len);
        if (len > cap - 6) len = cap - 6;
        const char* suffix = ".nwo";
        while (*suffix && len < cap - 1) out[len++] = *suffix++;
        out[len] = '\0';

        if (!fs_split_file_path(out, out, cap, leaf) ||
            !fs_path_is_file(out))
            return;
    }
}

static void dot_run_holyc(const char* source_path)
{
    static unsigned char source[65536 + 1];
    static unsigned char nwo[131072];
    unsigned int source_size = 0;
    unsigned int nwo_size = 0;
    char temp_path[128];
    char dir[256];
    char leaf[MAX_FILENAME];

    if (!fs_read_binary_path(source_path, source,
                             sizeof(source) - 1, &source_size))
    {
        print_error("./: cannot read ");
        print_error(source_path);
        print_error("\n");
        return;
    }
    source[source_size] = '\0';

    print("HolyC: compiling ");
    print(source_path);
    print("...\n");

    holyc_set_filename(source_path);
    if (!holyc_compile_source((const char*)source, source_size,
                              nwo, sizeof(nwo), &nwo_size))
    {
        const char* err = holyc_last_error();
        print_error("HolyC: ");
        print_error(err ? err : "compilation failed");
        print_error("\n");
        return;
    }

    dot_next_temp_path(temp_path, sizeof(temp_path));
    if (!fs_write_binary_path(temp_path, nwo, nwo_size))
    {
        print_error("./: cannot write temporary file ");
        print_error(temp_path);
        print_error("\n");
        return;
    }

    if (!fs_split_file_path(temp_path, dir, sizeof(dir), leaf))
    {
        fs_delete_file_path(temp_path);
        print_error("./: bad temporary path.\n");
        return;
    }

    run_nwo_from_dir(dir, leaf);

    if (dot_keep_compiled())
    {
        print("Saved compiled program: ");
        print(temp_path);
        putchar_os('\n');
    }
    else
    {
        fs_delete_file_path(temp_path);
    }
}

static void dot_run_nwo(const char* path)
{
    char dir[256];
    char leaf[MAX_FILENAME];

    if (!fs_split_file_path(path, dir, sizeof(dir), leaf))
    {
        print_error("./: bad path.\n");
        return;
    }

    if (!fs_path_is_file(path))
    {
        print_error("./: file not found: ");
        print_error(path);
        print_error("\n");
        return;
    }

    run_nwo_from_dir(dir, leaf);
}

int dot_run_command(const char* command)
{
    const char* path;

    if (command == 0 || command[0] != '.' || command[1] != '/')
        return 0;

    path = command + 2;
    while (*path == ' ' || *path == '\t') path++;

    if (*path == '\0')
    {
        print_error("Usage: ./file.HC or ./file.nwo\n");
        return 1;
    }

    /* Extra arguments are not forwarded yet; the runner takes no input. */
    for (char* p = (char*)path; *p != '\0'; p++)
    {
        if (*p == ' ' || *p == '\t')
        {
            *p = '\0';
            break;
        }
    }

    if (dot_suffix(path, ".hc"))
        dot_run_holyc(path);
    else if (dot_suffix(path, ".nwo"))
        dot_run_nwo(path);
    else
    {
        print_error("./: unsupported file type (use .HC or .nwo): ");
        print_error(path);
        print_error("\n");
    }

    return 1;
}
