#include "nwos_internal.h"

static int installer_choose_language(void)
{
    static const char* const names[3] = { "English", "Русский", "Українська" };
    char selected[128];
    char* out = selected;
    const char* src = 0;
    int w = 700, h = 500;
    int x = ((int)fb_get_width() - w) / 2;
    int y = ((int)fb_get_height() - h) / 2;
    int sel = ui_lang_index();

    while (1)
    {
        fb_clear(COLOR_BLUE);
        gui_draw_window(x, y, w, h, ui_str(UI_LANG_TITLE));
        gui_draw_text(x + 24, y + 60, ui_str(UI_LANG_PROMPT), COLOR_BLACK);
        gui_draw_text(x + 24, y + 105, ui_str(UI_LANG_OPTIONS), COLOR_DARK_GRAY);

        out = selected;
        src = ui_str(UI_LANG_SELECTED);
        while (*src) *out++ = *src++;
        *out++ = ' ';
        src = names[sel];
        while (*src) *out++ = *src++;
        *out = '\0';

        gui_draw_text(x + 24, y + 150, selected, COLOR_GREEN);
        gui_draw_text(x + 202, y + 580,
                      "copyright (c) 2026-2027 User0140155", COLOR_WHITE);
        gui_draw_text(x + 276, y + 595, "NwOS", COLOR_WHITE);
        gui_draw_text(x + 24, y + h - 42, ui_str(UI_LANG_KEY), COLOR_DARK_GRAY);

        int key = keyboard_getkey();
        if (key == '1') sel = 0;
        else if (key == '2') sel = 1;
        else if (key == '3') sel = 2;
        else if (key == KEY_ENTER)
        {
            ui_lang_set_index(sel);
            return 1;
        }
        else if (key == KEY_ESC || key == 27)
            return 0;
    }
}

int installer_collect_setup(void)
{
    char input[64];
    char password[64];
    char confirm[64];
    char old_user[32];
    char old_hostname[64];
    char old_salt[17];
    char old_hash[65];
    char old_invite[28];
    char old_lang[UI_LANG_MAX];
    int old_shell_p = shell_p;
    int old_setup_complete = cfg_setup_complete;
    int old_require_login = cfg_require_login;
    int w = 700, h = 500;
    int x = ((int)fb_get_width() - w) / 2;
    int y = ((int)fb_get_height() - h) / 2;

    cfg_strcpy(old_user, cfg_user, sizeof(old_user));
    cfg_strcpy(old_hostname, cfg_hostname, sizeof(old_hostname));
    cfg_strcpy(old_salt, cfg_root_salt, sizeof(old_salt));
    cfg_strcpy(old_hash, cfg_root_hash, sizeof(old_hash));
    cfg_strcpy(old_invite, invite_user, sizeof(old_invite));
    cfg_strcpy(old_lang, cfg_lang, sizeof(old_lang));

    if (!installer_choose_language())
        goto cancel_setup;

    while (1)
    {
        if (!installer_read_setup_field(
                ui_str(UI_SETUP_HOST_TITLE),
                ui_str(UI_SETUP_HOST_PROMPT), input, sizeof(input),
                ui_str(UI_SETUP_HOST_HINT)))
            goto cancel_setup;

        gui_draw_text(x + 202, y + 580,
                      "copyright (c) 2026-2027 User0140155", COLOR_WHITE);
        gui_draw_text(x + 276, y + 595, "NwOS", COLOR_WHITE);

        if (input[0] == '\0')
        {
            cfg_strcpy(cfg_hostname, "nwos", sizeof(cfg_hostname));
            break;
        }
        if (normalize_hostname(input))
        {
            cfg_strcpy(cfg_hostname, input, sizeof(cfg_hostname));
            break;
        }
        installer_setup_error(ui_str(UI_SETUP_HOST_INVALID));
    }

    while (1)
    {
        gui_draw_text(x + 202, y + 580,
                      "copyright (c) 2026-2027 User0140155", COLOR_WHITE);
        gui_draw_text(x + 276, y + 595, "NwOS", COLOR_WHITE);
        if (!installer_read_setup_field(
                ui_str(UI_SETUP_USER_TITLE),
                ui_str(UI_SETUP_USER_PROMPT), input, sizeof(input),
                ui_str(UI_SETUP_USER_HINT)))
            goto cancel_setup;

        if (input[0] == '\0')
        {
            cfg_strcpy(cfg_user, "user", sizeof(cfg_user));
            break;
        }
        if (normalize_username(input))
        {
            cfg_strcpy(cfg_user, input, sizeof(cfg_user));
            break;
        }
        installer_setup_error(ui_str(UI_SETUP_USER_INVALID));
    }

    while (1)
    {
        gui_draw_text(x + 202, y + 580,
                      "copyright (c) 2026-2027 User0140155", COLOR_WHITE);
        gui_draw_text(x + 276, y + 595, "NwOS", COLOR_WHITE);
        if (!installer_read_secret_field(
                ui_str(UI_SETUP_PASS_TITLE),
                ui_str(UI_SETUP_PASS_PROMPT), password,
                sizeof(password),
                ui_str(UI_SETUP_PASS_HINT)))
        {
            wipe_secret(password, sizeof(password));
            goto cancel_setup;
        }

        if (password[0] == '\0')
        {
            installer_setup_error(ui_str(UI_SETUP_PASS_EMPTY));
            continue;
        }

        if (!installer_read_secret_field(
                ui_str(UI_SETUP_CONFIRM_TITLE),
                ui_str(UI_SETUP_CONFIRM_PROMPT), confirm, sizeof(confirm),
                ui_str(UI_SETUP_CONFIRM_HINT)))
        {
            wipe_secret(password, sizeof(password));
            wipe_secret(confirm, sizeof(confirm));
            goto cancel_setup;
        }

        if (strcmp(password, confirm) == 0)
            break;

        wipe_secret(password, sizeof(password));
        wipe_secret(confirm, sizeof(confirm));
        installer_setup_error(ui_str(UI_SETUP_PASS_MISMATCH));
    }

    if (!installer_choose_login_requirement())
    {
        wipe_secret(password, sizeof(password));
        wipe_secret(confirm, sizeof(confirm));
        goto cancel_setup;
    }

    make_root_salt(cfg_root_salt);
    nw_password_hash(password, cfg_root_salt, cfg_root_hash);
    if (!verify_root_password(password))
    {
        wipe_secret(password, sizeof(password));
        wipe_secret(confirm, sizeof(confirm));
        installer_setup_error(ui_str(UI_SETUP_PASS_VERIFY_FAIL));
        goto cancel_setup;
    }
    wipe_secret(password, sizeof(password));
    wipe_secret(confirm, sizeof(confirm));

    cfg_setup_complete = 1;
    shell_p = 4;

    fb_clear(COLOR_BLUE);
    {
        int w = 700;
        int h = 500;
        int x = ((int)fb_get_width() - w) / 2;
        int y = ((int)fb_get_height() - h) / 2;
        char prompt_preview[128];
        int prompt_pos = 0;

        prompt_preview[0] = '\0';
        prompt_append(prompt_preview, sizeof(prompt_preview), &prompt_pos, cfg_user);
        prompt_append(prompt_preview, sizeof(prompt_preview), &prompt_pos, "@");
        prompt_append(prompt_preview, sizeof(prompt_preview), &prompt_pos, cfg_hostname);
        prompt_append(prompt_preview, sizeof(prompt_preview), &prompt_pos, ":~/path$ ");

        gui_draw_window(x, y, w, h, ui_str(UI_SETUP_COMPLETE_TITLE));
        gui_draw_text(x + 202, y + 580,
                      "copyright (c) 2026-2027 User0140155", COLOR_WHITE);
        gui_draw_text(x + 276, y + 595, "NwOS", COLOR_WHITE);
        gui_draw_text(x + 24, y + 65, ui_str(UI_SETUP_LABEL_HOST), COLOR_DARK_GRAY);
        gui_draw_text(x + 160, y + 65, cfg_hostname, COLOR_BLACK);
        gui_draw_text(x + 24, y + 100, ui_str(UI_SETUP_LABEL_USER), COLOR_DARK_GRAY);
        gui_draw_text(x + 160, y + 100, cfg_user, COLOR_BLACK);
        gui_draw_text(x + 24, y + 145, ui_str(UI_SETUP_LABEL_PROMPT), COLOR_DARK_GRAY);
        gui_draw_text(x + 160, y + 145, prompt_preview, COLOR_GREEN);
        gui_draw_text(x + 24, y + 185, ui_str(UI_SETUP_LABEL_LOGIN), COLOR_DARK_GRAY);
        gui_draw_text(x + 160, y + 185,
                      cfg_require_login ? ui_str(UI_SETUP_ENABLED) :
                                          ui_str(UI_SETUP_DISABLED),
                      cfg_require_login ? COLOR_GREEN : COLOR_BLACK);
        gui_draw_text(x + 24, y + h - 42,
                      ui_str(UI_SETUP_CONTINUE_DISK), COLOR_DARK_GRAY);
    }
    (void)keyboard_getkey();
    wipe_secret(old_salt, sizeof(old_salt));
    wipe_secret(old_hash, sizeof(old_hash));
    return 1;

cancel_setup:
    cfg_strcpy(cfg_user, old_user, sizeof(cfg_user));
    cfg_strcpy(cfg_hostname, old_hostname, sizeof(cfg_hostname));
    cfg_strcpy(cfg_root_salt, old_salt, sizeof(cfg_root_salt));
    cfg_strcpy(cfg_root_hash, old_hash, sizeof(cfg_root_hash));
    cfg_strcpy(invite_user, old_invite, sizeof(invite_user));
    cfg_strcpy(cfg_lang, old_lang, sizeof(cfg_lang));
    shell_p = old_shell_p;
    cfg_setup_complete = old_setup_complete;
    cfg_require_login = old_require_login;
    wipe_secret(old_salt, sizeof(old_salt));
    wipe_secret(old_hash, sizeof(old_hash));
    wipe_secret(password, sizeof(password));
    wipe_secret(confirm, sizeof(confirm));
    return 0;
}
