#define NWOS_INCLUDE_LOGONWOS_H
#include "nwos_internal.h"
#include "utf8.h"
#include "audio/audio.h"
#include "../../../include/kernelpanic.h"
#include "recovery/recovery.h"

static int boot_text_width(const char* text);
#include "term/theme.h"

static void boot_splash(void);

static int boot_text_width(const char* text)
{
    const char* cursor = text;
    uint32_t codepoint = 0;
    int cells = 0;

    while (utf8_next(&cursor, &codepoint))
        ++cells;
    return cells * 8;
}

static void boot_splash(void)
{
    int width = (int)fb_get_width();
    int height = (int)fb_get_height();
    int furry = theme_furry_active();
    int logo_w = LOGO_NWOS_WIDTH;
    int logo_h = LOGO_NWOS_HEIGHT;
    uint32_t panel = COLOR_LIGHT_GRAY;

    if (furry)
    {
        int box = height / 3 < 220 ? height / 3 : 220;
        theme_logo_fit(box, box, &logo_w, &logo_h);
        panel = COLOR_WHITE;        /* the picture has a white background */
    }

    int logo_x = (width - logo_w) / 2;
    int logo_y = (height - logo_h) / 2 - 48;
    int bar_width = width / 3;
    int bar_x;
    int bar_y;

    if (bar_width > 420)
        bar_width = 420;
    if (bar_width < 220)
        bar_width = 220;

    fb_clear(COLOR_BLUE); // 0x000A1118
    fb_draw_rect(logo_x - 30, logo_y - 30,
                 logo_w + 60, logo_h + 60, panel);
    fb_draw_frame(logo_x - 30, logo_y - 30,
                  logo_w + 60, logo_h + 60, 0x003B5A6B);
    fb_draw_frame(logo_x - 25, logo_y - 25,
                  logo_w + 50, logo_h + 50, 0x001C3340);

    if (furry)
        theme_logo_draw(logo_x, logo_y, logo_w, logo_h);
    else
        fb_draw_image(logo_x, logo_y, LogoNwOS, LOGO_NWOS_WIDTH, LOGO_NWOS_HEIGHT);

    const char* title = OS_PRODUCT " v" OS_VERSION_STR;
    const char* subtitle = ui_str(UI_BOOT_STARTING);

    fb_draw_text((width - boot_text_width(title)) / 2,
                 logo_y + logo_h + 48, title, COLOR_WHITE);
    fb_draw_text((width - boot_text_width(subtitle)) / 2,
                 logo_y + logo_h + 70, subtitle, COLOR_LIGHT_GRAY);

    startup_sound_start();

    bar_x = (width - bar_width) / 2;
    bar_y = logo_y + logo_h + 108;

    fb_draw_rect(bar_x, bar_y, bar_width, 8, 0x00202B33);
    for (int i = 0; i <= 100; i += 4)
    {
        fb_draw_rect(bar_x, bar_y, (bar_width * i) / 100, 8, 0x003FA9C8);
        audio_service();
        sleep(15);
    }

    fb_draw_text((width - boot_text_width("copyright (c) 2026-2027 User0140155")) / 2,
                 height - 40, "copyright (c) 2026-2027 User0140155", 0x006F8794);
}

static int boot_path_exists_dir(const char* path)
{
    return fs_resolve_dir_path(path) >= 0;
}

void boot_system(void)
{
    print("CLEARING...\n");
    startingNWOS();

    if (!boot_path_exists_dir("/sys") || !boot_path_exists_dir("/bin"))
    {
        recovery_screen("A required system folder is missing (/sys or /bin).");
        reboot(); /* the boot cannot continue from here */
    }

    settings_load();
    print(ui_str(UI_BOOT_STARTING_OS));
    sleep(500);
    print_success(ui_str(UI_BOOT_KERNEL_STARTED));
    print(ui_str(UI_BOOT_CLEARING));

    sleep(1500);

    clear();

    boot_splash();

    sleep(1200);
    audio_wait();

    clear();

    print("================================\n");
    print("        ");
    print(ui_str(UI_WELCOME));
    print(" " OS_PRODUCT " v" OS_VERSION_STR "\n");
    print("================================\n\n");
    set_color(TERM_COLOR_LIGHT_GREEN);
    print("copyright (c) 2026-2027 User0140155\n\n");
    set_color(TERM_COLOR_LIGHT_GRAY);
    print("Github: https://github.com/User0140155/NwOS"); print("\n");
    print(ui_str(UI_SHUTDOWN_HINT));
    print(ui_str(UI_TYPE_HELP));
    set_color(TERM_COLOR_GREEN);
    print("\n================");
    set_color(TERM_COLOR_BLUE);
    print("================\n");
    set_color(TERM_COLOR_LIGHT_GRAY);

    fs_enter_user_home();
    if (!login_prompt())
    {
        KPANIC_FATAL(ERR_BAD_STATE, "Login subsystem failed to start.");
    }
    shell();

    while (1)
    {
        __asm__ volatile ("hlt");
    }
}
