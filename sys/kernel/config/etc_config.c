#include "nwos_internal.h"

static void trim_newline(char* s)
{
    int n = 0;
    while (s[n] != '\0') n++;
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = '\0';
}

static int read_text_path(const char* path, char* out, int out_max)
{
    char dir_path[256];
    char leaf[MAX_FILENAME];
    uint16_t saved_dir;
    int parent;
    int idx;
    unsigned int size;
    unsigned int copy;

    if (!out || out_max <= 0) return 0;
    out[0] = '\0';
    if (!fs_split_file_path(path, dir_path, sizeof(dir_path), leaf))
        return 0;
    parent = fs_resolve_dir_path(dir_path);
    if (parent < 0) return 0;
    saved_dir = current_dir;
    current_dir = (uint16_t)parent;
    idx = fs_find(leaf);
    if (idx < 0 || directory[idx].type != FS_TYPE_FILE)
    {
        current_dir = saved_dir;
        return 0;
    }
    size = directory[idx].size;
    copy = size;
    if (copy > (unsigned int)out_max - 1) copy = (unsigned int)out_max - 1;
    if (copy > 0 && !fs_file_read(idx, 0, (unsigned char*)out, copy))
    {
        current_dir = saved_dir;
        return 0;
    }
    out[copy] = '\0';
    current_dir = saved_dir;
    trim_newline(out);
    return 1;
}

static unsigned int etc_strlen(const char* s)
{
    unsigned int n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

static void write_text_path(const char* path, const char* text)
{
    if (!path || !text) return;
    (void)fs_write_binary_path(path, (const unsigned char*)text, etc_strlen(text));
}

static int parse_color_value(const char* value)
{
    if (!value || value[0] == '\0') return TERM_COLOR_LIGHT_GRAY;
    /* "0" means default light gray as requested */
    if (value[0] == '0' && value[1] == '\0') return TERM_COLOR_LIGHT_GRAY;
    /* numeric 1-15 */
    if (value[0] >= '0' && value[0] <= '9')
    {
        int n = 0;
        for (int i = 0; value[i] >= '0' && value[i] <= '9'; i++)
            n = n * 10 + (value[i] - '0');
        if (n >= 0 && n <= 15) return n;
    }
    return (int)color_from_name(value);
}

static void color_to_value(int color, char* out, int cap)
{
    /* store as numeric for /etc/color (0 = default light gray) */
    if (!out || cap < 2) return;
    if ((color & 0x0F) == TERM_COLOR_LIGHT_GRAY)
    {
        out[0] = '0'; out[1] = '\0';
        return;
    }
    /* write numeric */
    int v = color & 0x0F;
    if (v >= 10) { out[0] = '1'; out[1] = (char)('0' + (v - 10)); out[2] = '\0'; }
    else { out[0] = (char)('0' + v); out[1] = '\0'; }
}

void etc_config_load(void)
{
    char buf[256];
    char key[80];
    char val[192];

    if (read_text_path("/etc/hostname/hostname", buf, sizeof(buf)) ||
        read_text_path("/etc/hostname", buf, sizeof(buf)))
    {
        if (buf[0] != '\0')
            cfg_strcpy(cfg_hostname, buf, sizeof(cfg_hostname));
    }

    if (read_text_path("/etc/lang/lang", buf, sizeof(buf)) ||
        read_text_path("/etc/lang", buf, sizeof(buf)))
    {
        if (buf[0] != '\0')
            ui_lang_set(buf);
    }

    if (read_text_path("/etc/color/color", buf, sizeof(buf)) ||
        read_text_path("/etc/color", buf, sizeof(buf)))
    {
        int c = parse_color_value(buf);
        base_color = (unsigned char)(c & 0x0F);
        if ((base_color & 0x0F) == TERM_COLOR_BLACK && buf[0] != '\0' &&
            !(buf[0] == '0' && buf[1] == '\0'))
        {
            /* allow explicit black only by name/number "black"/"0"? 0 is light gray per spec */
        }
        if (base_color == TERM_COLOR_BLACK) base_color = TERM_COLOR_LIGHT_GRAY;
    }

    if (read_text_path("/etc/prompt/prompt", buf, sizeof(buf)) ||
        read_text_path("/etc/prompt", buf, sizeof(buf)))
    {
        if (buf[0] != '\0')
        {
            cfg_strcpy(cfg_prompt_tpl, buf, sizeof(cfg_prompt_tpl));
            shell_p = 4; /* template-driven unix-like prompt */
        }
    }

    /* passwd: key=value lines */
    if (read_text_path("/etc/passwd/passwd", buf, sizeof(buf)) ||
        read_text_path("/etc/passwd", buf, sizeof(buf)))
    {
        /* parse lines */
        int i = 0;
        while (buf[i] != '\0')
        {
            int start = i;
            while (buf[i] != '\0' && buf[i] != '\n') i++;
            int end = i;
            if (buf[i] == '\n') i++;
            /* parse key=value */
            int eq = -1;
            for (int j = start; j < end; j++) if (buf[j] == '=') { eq = j; break; }
            if (eq < 0) continue;
            int klen = 0;
            for (int j = start; j < eq && klen < (int)sizeof(key) - 1; j++) key[klen++] = buf[j];
            key[klen] = '\0';
            int vlen = 0;
            for (int j = eq + 1; j < end && vlen < (int)sizeof(val) - 1; j++) val[vlen++] = buf[j];
            val[vlen] = '\0';
            trim_newline(key); trim_newline(val);
            if (strcmp(key, "user") == 0 || strcmp(key, "name") == 0)
                cfg_strcpy(cfg_user, val, sizeof(cfg_user));
            else if (strcmp(key, "root_salt") == 0)
                cfg_strcpy(cfg_root_salt, val, sizeof(cfg_root_salt));
            else if (strcmp(key, "root_hash") == 0)
                cfg_strcpy(cfg_root_hash, val, sizeof(cfg_root_hash));
            else if (strcmp(key, "require_login") == 0)
                cfg_require_login = (strcmp(val, "1") == 0);
        }
    }

    /* fallback: also read legacy sys.conf for missing fields */
}

void etc_config_save(void)
{
    char buf[256];
    char colorbuf[8];

    /* hostname */
    {
        char path[64];
        cfg_strcpy(path, "/etc/hostname/hostname", sizeof(path));
        /* ensure dir exists by writing path */
        write_text_path("/etc/hostname/hostname", cfg_hostname);
    }
    write_text_path("/etc/lang/lang", cfg_lang);
    color_to_value(base_color & 0x0F, colorbuf, sizeof(colorbuf));
    write_text_path("/etc/color/color", colorbuf);

    /* prompt template */
    if (cfg_prompt_tpl[0] == '\0')
        cfg_strcpy(cfg_prompt_tpl, "usr@nwos~$", sizeof(cfg_prompt_tpl));
    write_text_path("/etc/prompt/prompt", cfg_prompt_tpl);

    /* passwd */
    buf[0] = '\0';
    {
        int p = 0;
        const char* k;
        const char* v;
        k = "user="; v = cfg_user;
        while (*k && p < (int)sizeof(buf)-1) buf[p++] = *k++;
        while (*v && p < (int)sizeof(buf)-1) buf[p++] = *v++;
        buf[p++] = '\n';
        k = "root_salt="; v = cfg_root_salt;
        while (*k && p < (int)sizeof(buf)-1) buf[p++] = *k++;
        while (*v && p < (int)sizeof(buf)-1) buf[p++] = *v++;
        buf[p++] = '\n';
        k = "root_hash="; v = cfg_root_hash;
        while (*k && p < (int)sizeof(buf)-1) buf[p++] = *k++;
        while (*v && p < (int)sizeof(buf)-1) buf[p++] = *v++;
        buf[p++] = '\n';
        k = "require_login="; v = cfg_require_login ? "1" : "0";
        while (*k && p < (int)sizeof(buf)-1) buf[p++] = *k++;
        while (*v && p < (int)sizeof(buf)-1) buf[p++] = *v++;
        buf[p++] = '\n';
        buf[p] = '\0';
    }
    write_text_path("/etc/passwd/passwd", buf);
}

int etc_config_available(void)
{
    char buf[16];
    return read_text_path("/etc/hostname/hostname", buf, sizeof(buf)) ||
           read_text_path("/etc/lang/lang", buf, sizeof(buf)) ||
           read_text_path("/etc/prompt/prompt", buf, sizeof(buf));
}
