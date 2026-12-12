#include "nwos_internal.h"

static void append_prompt_token(char* out, int cap, int* pos, const char* token)
{
    char home[80];
    const char* cwd = fs_current_path();
    int home_len = 0;

    if (!fs_build_home_path(home, sizeof(home)))
        cfg_strcpy(home, "/home/user", sizeof(home));
    while (home[home_len] != '\0') home_len++;

    if (strcmp(token, "usr") == 0 || strcmp(token, "user") == 0)
        prompt_append(out, cap, pos, cfg_user);
    else if (strcmp(token, "nwos") == 0 || strcmp(token, "host") == 0 || strcmp(token, "hostname") == 0)
        prompt_append(out, cap, pos, cfg_hostname[0] ? cfg_hostname : "nwos");
    else if (strcmp(token, "~") == 0 || strcmp(token, "path") == 0)
    {
        if (strncmp(cwd, home, home_len) == 0 && (cwd[home_len] == '\0' || cwd[home_len] == '/'))
        {
            prompt_append(out, cap, pos, "~");
            prompt_append(out, cap, pos, cwd + home_len);
        }
        else
        {
            prompt_append(out, cap, pos, cwd);
        }
    }
    else if (strcmp(token, "$") == 0)
        prompt_append(out, cap, pos, "$");
    else
    {
        prompt_append(out, cap, pos, token);
    }
}

const char* shell_prompt_text(void)
{
    static char drive_prompt[8];
    static char unix_prompt[384];

    if (shell_p == 4)
    {
        char home[80];
        const char* cwd = fs_current_path();
        int pos = 0;
        const char* tpl = (cfg_prompt_tpl[0] != '\0') ? cfg_prompt_tpl : "usr@nwos~$";

        unix_prompt[0] = '\0';
        if (!fs_build_home_path(home, sizeof(home)))
            cfg_strcpy(home, "/home/user", sizeof(home));

        /* Template supports tokens: usr, nwos, ~ (or path). Example: usr@nwos~$ */
        /* Parse a small template: read alnum/_ token, else copy char. */
        for (int i = 0; tpl[i] != '\0' && pos < (int)sizeof(unix_prompt) - 2; )
        {
            char c = tpl[i];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_')
            {
                char tok[32];
                int t = 0;
                while (tpl[i] != '\0' && ((tpl[i] >= 'a' && tpl[i] <= 'z') || (tpl[i] >= 'A' && tpl[i] <= 'Z') || (tpl[i] >= '0' && tpl[i] <= '9') || tpl[i] == '_') && t < 31)
                    tok[t++] = tpl[i++];
                tok[t] = '\0';
                /* special-case: 'nwos' is 4 chars but keep as hostname token */
                if (strcmp(tok, "usr") == 0 || strcmp(tok, "user") == 0 ||
                    strcmp(tok, "nwos") == 0 || strcmp(tok, "host") == 0 || strcmp(tok, "hostname") == 0 ||
                    strcmp(tok, "path") == 0)
                {
                    append_prompt_token(unix_prompt, sizeof(unix_prompt), &pos, tok);
                }
                else
                {
                    prompt_append(unix_prompt, sizeof(unix_prompt), &pos, tok);
                }
                continue;
            }
            else if (c == '~')
            {
                append_prompt_token(unix_prompt, sizeof(unix_prompt), &pos, "~");
                i++;
                continue;
            }
            else
            {
                char one[2];
                one[0] = c; one[1] = '\0';
                prompt_append(unix_prompt, sizeof(unix_prompt), &pos, one);
                i++;
                continue;
            }
        }

        /* ensure it ends with space */
        if (pos > 0 && unix_prompt[pos - 1] != ' ')
            prompt_append(unix_prompt, sizeof(unix_prompt), &pos, " ");
        unix_prompt[pos] = '\0';
        (void)cwd; (void)home;
        return unix_prompt;
    }

    if (shell_p == 0)
        return OS_NAME "> ";

    if (shell_p == 1)
        return "D:/> ";

    if (shell_p == 2)
        return "C:/> ";

    if (shell_p == 3)
    {
        drive_prompt[0] = fs_get_drive_letter();
        drive_prompt[1] = ':';
        drive_prompt[2] = '/';
        drive_prompt[3] = '>';
        drive_prompt[4] = ' ';
        drive_prompt[5] = '\0';

        return drive_prompt;
    }

    return invite_user;
}

void cmd_settings(void)
{
    print_title(ui_str(UI_SETTINGS_TITLE));
    print(ui_str(UI_SETTINGS_USER)); print(cfg_user);        putchar_os('\n');
    print(ui_str(UI_SETTINGS_OS)); print(cfg_os);          putchar_os('\n');
    print(ui_str(UI_SETTINGS_VERSION)); print(OS_VERSION_STR);  putchar_os('\n');
    print(ui_str(UI_SETTINGS_PROMPT)); print(shell_prompt_text()); putchar_os('\n');
    print(ui_str(UI_SETTINGS_PROMPT_COLOR)); print(color_names[prompt_color & 0x0F]); putchar_os('\n');
    print(ui_str(UI_SETTINGS_COLOR)); print(color_names[base_color & 0x0F]);   putchar_os('\n');
    print(ui_str(UI_SETTINGS_HELP_COLOR)); print(color_names[text_color & 0x0F]);   putchar_os('\n');
    print(ui_str(UI_SETTINGS_DISK)); putchar_os(fs_get_drive_letter());      putchar_os('\n');
    print(ui_str(UI_SETTINGS_HOSTNAME)); print(cfg_hostname);    putchar_os('\n');
    print(ui_str(UI_SETTINGS_LANGUAGE)); print(cfg_lang);    putchar_os('\n'); putchar_os('\n');
}
