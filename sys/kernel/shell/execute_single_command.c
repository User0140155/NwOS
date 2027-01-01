#include "../usbfs/usbfs.h"
#include "../engine/nwengine.h"
#include "nwos_internal.h"
#include "term/theme.h"
#include "../fb.h"
#include "../video/gma_vga.h"
#include "../recovery/recovery.h"
#include "../desk/desk.h"

typedef struct
{
    const char* name;
    void (*run)(void);
    void (*run_arg)(const char* args);
    const char* help;
} Command;

#define CMD(name, fn, help)     { name, fn, 0, help }
#define CMD_ARG(name, fn, help) { name, 0, fn, help }

#define COMMAND_COUNT (sizeof(commands) / sizeof(commands[0]))

static void cmd_help(void);
static void cmd_talons(void);
int read_line_key(void);
static void cmd_usb_list(void) { cmd_usb(""); }
static void cmd_openas(const char* args);

static void cmd_taskkill(const char* args)
{
    const char* p = args ? args : "";
    char name[64]; int n = 0, force = 0, result;
    while (*p == ' ' || *p == '\t') p++;
    if (p[0] == '-' && p[1] == 'n' && (p[2] == 0 || p[2] == ' ' || p[2] == '\t'))
    {
        force = 1; p += 2;
        while (*p == ' ' || *p == '\t') p++;
    }
    while (*p && *p != ' ' && *p != '\t' && n < (int)sizeof(name) - 1)
        name[n++] = *p++;
    name[n] = 0;
    while (*p == ' ' || *p == '\t') p++;
    if (!n || *p)
    {
        print("Usage: taskkill <process> | taskkill -n <process>\n");
        return;
    }
    result = desk_terminate_name(name, force, cmd_sudo);
    if (result == 1)
    {
        print("Termination requested: "); print(name); print(" (Ctrl+C, 1.5 s grace period).\n");
    }
    else if (result == 2)
    {
        print("Force-terminated: "); print(name); print("\n");
    }
    else if (result == 3)
    {
        print("Force termination scheduled for current task: "); print(name); print("\n");
    }
    else if (result == -2)
    {
        print_error("Protected process/service. Use sudo taskkill -n <process> for an eligible managed process.\n");
    }
    else if (result == -4)
    {
        print_error("This is a kernel subsystem, not an independently terminable process.\n");
    }
    else
    {
        print_error("Process not found: "); print_error(name); print_error("\n");
    }
}

void cmd_mv(const char* args);
void cmd_cp(const char* args);

void nwo_run_app(const char* filename, int argc, const char* const* argv);

static void hc_app(const char* path, const char* args)
{
    static char arg[128];
    const char* argv[1];
    int n = 0;

    while (args && *args == ' ') args++;
    while (args && args[n] && n < (int)sizeof(arg) - 1) { arg[n] = args[n]; n++; }
    while (n > 0 && arg[n - 1] == ' ') n--;
    arg[n] = '\0';
    argv[0] = arg;
    nwo_run_app(path, n ? 1 : 0, argv);
}
#define HC_APP(n) "/sys/nwsys/apps/bin/" n
static void cmd_disasm(const char* a) { hc_app(HC_APP("Disasm.nwo"), a); }
static void cmd_wc(const char* a)     { hc_app(HC_APP("Wc.nwo"), a); }
static void cmd_calc(void)            { hc_app(HC_APP("Calc.nwo"), ""); }
static void cmd_clock(void)           { hc_app(HC_APP("Clock.nwo"), ""); }
static void cmd_varoom(void)          { run_nwo_from_dir("/sys/nwsys/games/bin", "Varoom.nwo"); }

static void cmd_castle(void)          { run_nwo_from_dir("/sys/nwsys/games/bin", "CastleFrankenstein.nwo"); }

/* mouse -cursor = true|false */
static void cmd_mouse(const char* args)
{
    const char* p = args ? args : "";
    const char* k = "-cursor";

    while (*p == ' ') p++;
    while (*k && *p == *k) { p++; k++; }
    if (!*k) {
        while (*p == ' ' || *p == '=') p++;
        if (strcmp(p, "true") == 0 || strcmp(p, "1") == 0) { cursor_set_mouse(1); return; }
        if (strcmp(p, "false") == 0 || strcmp(p, "0") == 0) { cursor_set_mouse(0); return; }
    }
    print("Usage: mouse -cursor = true|false   (now: ");
    print(fb_mouse_visible() ? "true" : "false");
    print(")\n");
}

/* Games written in HolyC are stored under /sys/nwsys/games/bin. */
static void hc_game(const char* nwo) { run_nwo_from_dir("/sys/nwsys/games/bin", nwo); }
/* keeps the caller's folder: relative save names land where the user is */
static void cmd_paint(void) { nwo_run_app("/sys/nwsys/bin/Paint.nwo", 0, 0); }
static void cmd_g_guess(void)   { hc_game("Guess.nwo"); }
static void cmd_g_guessh(void)  { hc_game("GuessHard.nwo"); }
static void cmd_g_coin(void)    { hc_game("Coin.nwo"); }
static void cmd_g_dice(void)    { hc_game("Dice.nwo"); }
static void cmd_g_highlow(void) { hc_game("HigherLower.nwo"); }
static void cmd_g_math(void)    { hc_game("MathQuiz.nwo"); }
static void cmd_g_rps(void)     { hc_game("Rps.nwo"); }
static void cmd_g_ttt(void)     { hc_game("TicTacToe.nwo"); }
static void cmd_g_slots(void)   { hc_game("Slots.nwo"); }

static void nwengine_start(const char* args)
{
    static char path[128];
    int n = 0;

    while (args[n] && n < (int)sizeof(path) - 1) { path[n] = args[n]; n++; }
    while (n > 0 && (path[n - 1] == ' ' || path[n - 1] == '\t')) n--;
    path[n] = '\0';
    nwengine_run(n ? path : 0);
}
static void cmd_nwengine(void) { nwengine_start(""); }

static const Command commands[] =
{
    CMD    ("help",         cmd_help,        "help   - show commands"),
    CMD_ARG("echo",         cmd_echo,        "echo <text> - print text"),
    CMD_ARG("Switch-theme", theme_command,   "Switch-theme furry|default - change the logo theme"),
    CMD_ARG("switch-theme", theme_command,   0),
    CMD    ("clear",        clear,           "clear  - clear screen"),
    CMD    ("about",        cmd_about,       "about  - OS information"),
    CMD    ("nwfetch",      nwfetch,         "nwfetch - system info"),
    CMD_ARG("display",      display_command, "display [laptop|both|vga] - switch monitors (Ctrl+Alt+M)"),
    CMD    ("games",        games_menu,      "games  - list games"),
    CMD_ARG("mouse",       cmd_mouse,       "mouse -cursor = true|false - show the mouse pointer"),
    CMD    ("Talons",       cmd_talons,       "Talons - fly and catch fish"),
    CMD    ("talons",       cmd_talons,       0),
    CMD    ("Paint",        cmd_paint,        "Paint  - draw and save PNG/JPG images"),
    CMD    ("paint",        cmd_paint,        0),
    CMD_ARG("openAs",       cmd_openas,       "openAs <file.png|file.jpg> Paint - open an image in Paint"),
    CMD_ARG("openas",       cmd_openas,       0),
    CMD    ("NwEngine",     cmd_nwengine,     "NwEngine [file.obj] - 3D model and texture editor"),
    CMD_ARG("NwEngine",     nwengine_start,   0),
    CMD    ("nwengine",     cmd_nwengine,     0),
    CMD_ARG("nwengine",     nwengine_start,   0),
    CMD_ARG("taskkill",     cmd_taskkill,    "taskkill <process> | taskkill -n <process> - stop or force-stop a desktop task"),
    CMD_ARG("mv",           cmd_mv,           "mv <src> <dst> - move or rename"),
    CMD_ARG("cp",           cmd_cp,           "cp <src> <dst> - copy files and folders"),
    CMD    ("calc",         run_calc,        "calc   - Calculator"),
    CMD    ("color",        t_colorsetter,   "color  - change color"),
    CMD    ("format",       cmd_format,       "format  - erase all files"),
    CMD    ("panic safe",   cmd_panic_safe,  "panic safe|fatal - test kernel panic"),
    CMD    ("panic fatal",  cmd_panic_fatal, 0),
    CMD    ("passwd",       cmd_passwd,       "passwd - set or change the root password"),
    CMD_ARG("touch",       cmd_touch,       "touch <file1> [file2 ...] - create files"),
    CMD_ARG("bash",        cmd_bash,        "bash <file.sh> - run NwSH script"),
    CMD_ARG("bat",         cmd_bat,         "bat <file.bat> - run NwBAT script"),
    CMD_ARG("nwc",         cmd_nwc,        "nwc <file.nw> [...] -o <file.nwo> | -h <file.nwh> [...] -o <file.set>"),
    CMD_ARG("holyc",       cmd_holyc,      "holyc <file.HC> -o <file.nwo> - compile HolyC"),
    CMD_ARG("link",        cmd_link,       "link <file.set> [...] <file.nw> [...] -o <file.nwo> | link <file.o> [...] -o <file.nwo|file.elf>"),
    CMD_ARG("nw",          package_handler, "nw list|install|remove|update|run - local package manager"),
    CMD_ARG("cat",         fs_read,         "cat <file> - read file"),
    CMD_ARG("listen",      cmd_listen,      "listen <file.wav> - play a WAV file and wait"),
    CMD_ARG("vibelisten",  cmd_vibelisten,  "vibelisten <file.wav>|stop - background WAV player"),
    CMD    ("sound",       cmd_audio,       "sound - show the active audio device and volume"),
    CMD_ARG("soundvolume", cmd_soundvolume, "soundvolume <0-100> - set volume (default 50), plays test sound"),
    CMD    ("pwd",         cmd_pwd,           "pwd - print the current directory"),
    CMD_ARG("write",        cmd_write,       "write <file> <text> - write text to file"),
    CMD_ARG("edit",         redactor,        "edit <file> - edit a file"),

    CMD    ("rm -rf /",     death_screen,    0),
    CMD    ("rm -fr /",     death_screen,    0),
    CMD    ("rm /",         death_screen,    0),
    CMD    ("rm disk/",     disk_death,      0),
    CMD_ARG("rm",           fs_rm,           "rm [-r] <file1> [file2 ...] - remove files (-r = directories)"),
    CMD_ARG("rmdir",        fs_rmdir,        "rmdir <dir> - remove directory with its content"),
    CMD    ("backup-before", cmd_backup_before, "sudo backup-before - compressed system backup to another disk"),
    CMD    ("restore",      cmd_restore,     "sudo restore - restore the system from a .sysback"),
    CMD    ("backups",      cmd_backups,     "backups - list .sysback files"),
    CMD    ("recovery",     cmd_recovery,    "sudo recovery - open the recovery screen"),
    CMD    ("reboot",       reboot,          "reboot - restart " OS_NAME),
    CMD_ARG("run",          cmd_run,         "run <file.nwo|file.py> [args...] - run NWO application or Python script"),
    CMD_ARG("python",       python_command,  "python [file.py] [args...] - Python 3 runtime (REPL without a file)"),
    CMD_ARG("python3",      python_command,  "python3 [file.py] [args...] - alias for python"),
    CMD    ("apps",         apps_list,       "apps - List of apps"),
    CMD    ("Varoom",       cmd_varoom,       "Varoom - desert racing in 3D"),
    CMD    ("CastleFrankenstein", cmd_castle, "CastleFrankenstein - 3D monster shooter"),
    CMD    ("castle",       cmd_castle,       0),
    CMD_ARG("disasm",       cmd_disasm,       "disasm <file> - disassemble NWO bytecode or x86-64"),
    CMD_ARG("wc",           cmd_wc,           "wc <file> - count lines, words and bytes"),
    CMD    ("gcalc",        cmd_calc,         "gcalc - calculator with buttons"),
    CMD    ("clock",        cmd_clock,        "clock - analog clock"),
    CMD    ("generate num", generate_num,    "generate num - generate num"),
    CMD_ARG("hexview",      app_hexview,     "hexview <file> - hex byte map"),
    CMD_ARG("hexedit",      app_hexedit,     "hexedit <file> - edit bytes as hex/ASCII (4096 bytes)"),
    CMD_ARG("nwocheck",     app_nwo_info,    "nwocheck <file> - check OPcodes"),
    CMD_ARG("convert",      cmd_convert,     "convert -output -iso|-img <input...> -o <out> [-size N] [-info]"),
    CMD_ARG("connect",      cmd_connect,     "connect -iso <file.iso> - mount an ISO image as a disk view"),
    CMD_ARG("watch",        cmd_watch,       "watch -disk [<view>] - list/switch disk views (e.g. watch -disk cdrom0/)"),
    CMD    ("change invite",set_p_shell,     "change invite - Change invite ('" OS_NAME ">')"),
    CMD    ("change color", change_p_color,  "change color - Change prompt color"),
    CMD    ("settings",     cmd_settings,    "settings - show configuration"),
    CMD    ("mem",          cmd_mem,         "mem    - memory info"),
    CMD    ("cpu",          cmd_cpu,         0                        ),
    CMD    ("uptime",       cmd_uptime,      0                        ),
    CMD    ("time",         cmd_time_cmd,    "time   - show time/date"),
    CMD    ("zones",        cmd_zones,       "zones  - list all time zones"),
    CMD_ARG("timezone",    cmd_timezone,    "timezone <num> - set timezone"),
    CMD_ARG("date",        cmd_date_set,    "date   - set custom date"),
    CMD    ("more",         cmd_more_help,   "more   - additional commands"),
    CMD    ("disks",        cmd_disks,       "disks  - list all ATA disks"),
    CMD    ("drive",        cmd_drive_status, 0),
    CMD_ARG("drive",        cmd_drive,       "drive <C|D|n> - switch the active disk"),
    CMD_ARG("chdrive",      cmd_drive,       0),
    CMD_ARG("disk",         cmd_disk_info,   "disk <C|D|n> - detailed size of one disk"),
    CMD    ("install",      cmd_install,      "install - install system (scratch mode only)"),
    CMD    ("ls",           fs_ls,           "ls     - list files in current dir"),
    CMD_ARG("mkdir",        fs_mkdir,        "mkdir <dir> - create directory"),
    CMD_ARG("rename",       cmd_rename,      "rename <old> <new> - rename a file"),
    CMD_ARG("search",       cmd_search,      "search <name> - find a file on every disk"),
    CMD_ARG("photo",        cmd_photo,       "photo [-watch] <file.png|jpg> - view an image"),
    CMD_ARG("cd",           cmd_cd_path,               "cd <path> - change directory; supports ~, .. and nested paths"),
    CMD    ("gui",          run_gui,         "gui    - launch graphical shell"),

    CMD    ("usb",          cmd_usb_list,     "usb    - USB flash drives"),
    CMD_ARG("usb",          cmd_usb,         "usb [ls|get|put|mkdir|rm] - USB flash drive"),
    CMD_ARG("get",          net_http_get,    "get -html \"http://site\" - fetch a web page"),
    CMD_ARG("ping",         net_ping,        "ping <host or IP> - ICMP echo (e.g. ping 10.0.2.2)"),
    CMD    ("net",          net_info,        "net    - network status (MAC, IP, link)"),
    CMD    ("lspci",        net_lspci,       "lspci  - list PCI devices"),

    CMD    ("datec",        dateCr,          0),
    CMD    ("games old",    games,           0),
    CMD    ("testH",        testH,           0),
    CMD    ("guessh",       cmd_g_guessh,    0),
    CMD    ("game coin",    cmd_g_coin,      0),
    CMD    ("game dice",    cmd_g_dice,      0),
    CMD    ("game highlow", cmd_g_highlow, 0),
    CMD    ("game math",    cmd_g_math,      0),
    CMD    ("word",         game_word,       0),
    CMD    ("guess",        cmd_g_guess,     0),
    CMD    ("rps",          cmd_g_rps,       0),
    CMD    ("hangman",      game_hangman,    0),
    CMD    ("slots",        cmd_g_slots,    0),
    CMD    ("tictactoe",    cmd_g_ttt,        0),
    CMD    ("uname",        uname,          0),
    CMD    ("uname -r",     uname_r,        0),
    CMD    ("uname -p",     uname_p,        0),
    CMD    ("uname -o",     uname_o,        0),
    CMD    ("uname -a",     uname_a,        0),
};

static void cmd_help(void)
{
    set_color(TERM_COLOR_GREEN);
    print(ui_str(UI_HELP_TITLE));
    int lines_on_screen = 1;

    for (unsigned int i = 0; i < COMMAND_COUNT; i++)
    {
        if (commands[i].help)
        {
            if (lines_on_screen >= term_rows - 5)
            {
                set_color(TERM_COLOR_YELLOW);
                print(ui_str(UI_HELP_MORE));
                set_color(TERM_COLOR_GREEN);

                int advance = 0;
                while (!advance)
                {
                    int k = read_line_key();    /* the wheel scrolls */

                    if (k == 27 || k == 3 || k == KEY_ESC)
                    {
                        set_color(base_color);
                        return;
                    }
                    else if (k == KEY_ENTER)
                    {
                        lines_on_screen = term_rows - 6;
                        advance = 1;
                    }
                    else if (k == ' ')
                    {
                        lines_on_screen = 0;
                        advance = 1;
                    }
                }

                set_color(TERM_COLOR_DARK_GRAY);
                print(ui_str(UI_HELP_CONTINUED));
                set_color(TERM_COLOR_GREEN);
                lines_on_screen++;
            }

            print("  ");
            print(commands[i].help);
            putchar_os('\n');
            lines_on_screen++;
        }
    }
    set_color(base_color);
    print(ui_str(UI_HELP_TAIL));
}

static void cmd_talons(void)
{
    run_nwo_from_dir("/sys/nwsys/games/bin", "Talons.nwo");
}

static int openas_lower(int c)
{
    return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
}

static int openas_ci(const char* a, const char* b)
{
    while (*a && *b)
    {
        if (openas_lower(*a) != openas_lower(*b)) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int openas_has_ext(const char* path)
{
    int n = 0;
    while (path[n]) n++;

    if (n >= 4 && openas_ci(path + n - 4, ".png")) return 1;
    if (n >= 4 && openas_ci(path + n - 4, ".jpg")) return 1;
    if (n >= 5 && openas_ci(path + n - 5, ".jpeg")) return 1;
    return 0;
}

static int openas_is_image(const char* path)
{
    unsigned char head[8];
    unsigned int size = 0;
    int is_png, is_jpeg;

    if (!openas_has_ext(path)) return 0;
    if (!fs_read_binary_path(path, head, sizeof(head), &size) || size < 4)
        return 0;

    is_png = head[0] == 0x89 && head[1] == 'P' &&
             head[2] == 'N' && head[3] == 'G';
    is_jpeg = head[0] == 0xFF && head[1] == 0xD8 &&
              head[2] == 0xFF;
    return is_png || is_jpeg;
}

static void openas_join(const char* dir, const char* leaf, char* out, int cap)
{
    int n = 0, i = 0;

    while (dir[n] && n < cap - 1) { out[n] = dir[n]; n++; }
    if (n > 0 && out[n - 1] != '/' && n < cap - 1) out[n++] = '/';
    while (leaf[i] && n < cap - 1) out[n++] = leaf[i++];
    out[n] = '\0';
}

static int openas_resolve(const char* input, char* out, int cap)
{
    static const char* const prefixes[] = { "/", "/sys/", "/sys/images/" };
    const char* cwd;
    unsigned int i;

    if (input[0] == '/' ||
        ((input[0] >= 'A' && input[0] <= 'Z') ||
         (input[0] >= 'a' && input[0] <= 'z')) && input[1] == ':')
    {
        int n = 0;
        while (input[n] && n < cap - 1) { out[n] = input[n]; n++; }
        out[n] = '\0';
        return openas_is_image(out);
    }

    cwd = fs_current_path();
    openas_join(cwd ? cwd : "/", input, out, cap);
    if (openas_is_image(out)) return 1;

    for (i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++)
    {
        openas_join(prefixes[i], input, out, cap);
        if (openas_is_image(out)) return 1;
    }
    return 0;
}

static int openas_token(const char** p, char* dst, int cap)
{
    int n = 0;
    const char* s = *p;

    while (*s == ' ' || *s == '\t') s++;
    if (*s == '"' || *s == '\'')
    {
        char quote = *s++;
        while (*s && *s != quote && n < cap - 1) dst[n++] = *s++;
        if (*s == quote) s++;
    }
    else
    {
        while (*s && *s != ' ' && *s != '\t' && n < cap - 1) dst[n++] = *s++;
    }
    dst[n] = '\0';
    *p = s;
    return n;
}

static void cmd_openas(const char* args)
{
    char file[256], app[64], resolved[300];
    char app_path[128] = "/sys/nwsys/bin/Paint.nwo";
    unsigned char head[4];
    unsigned int size = 0;
    const char* p = args ? args : "";
    const char* argv[1];

    if (!openas_token(&p, file, sizeof(file)) || !openas_token(&p, app, sizeof(app)))
    {
        print_error("Usage: openAs <file.png|file.jpg> Paint\n");
        script_command_failed = 1;
        return;
    }

    if (!openas_ci(app, "Paint") && !openas_ci(app, "Paint.nwo"))
    {
        print_error("openAs: unsupported application '");
        print_error(app);
        print_error("' (try Paint)\n");
        script_command_failed = 1;
        return;
    }

    if (!fs_read_binary_path(app_path, head, sizeof(head), &size) ||
        size < 4 || head[0] != 'N' || head[1] != 'W' ||
        head[2] != 'O' || head[3] != 'B')
    {
        print_error("openAs: Paint application not found.\n");
        script_command_failed = 1;
        return;
    }

    if (!openas_resolve(file, resolved, sizeof(resolved)))
    {
        print_error("openAs: cannot open '");
        print_error(file);
        print_error("' (expected an existing .png or .jpg file).\n");
        script_command_failed = 1;
        return;
    }

    argv[0] = resolved;
    nwo_run_app(app_path, 1, argv);
}

int execute_single_command(char* command)
{
    if (command[0] == '\0')
        return 1;

    if (strcmp(command, "sudo") == 0)
    {
        print_error("Usage: sudo <command>\n");
        return 0;
    }

    if (strncmp(command, "sudo ", 5) == 0)
    {
        if (cmd_sudo)
        {
            print_error("Nested sudo is not supported.\n");
            return 0;
        }

        char* nested = command + 5;

        while (*nested == ' ' || *nested == '\t')
            nested++;

        int length = command_name_length(nested);

        while (length > 0 &&
            (nested[length - 1] == ' ' ||
                nested[length - 1] == '\t'))
        {
            length--;
        }

        nested[length] = '\0';

        if (length == 0)
        {
            print_error("Usage: sudo <command>\n");
            return 0;
        }

        if (!authenticate_root_password())
            return 0;

        int previous_sudo = cmd_sudo;

        cmd_sudo = 1;

        int result = execute_single_command(nested);

        cmd_sudo = previous_sudo;

        return result;
    }

    /* Typing has no limit, but only these take their text at any length;
       the others copy arguments into small fixed buffers. */
    if (command_name_length(command) > 255 &&
        strncmp(command, "echo ", 5) != 0 && strncmp(command, "write ", 6) != 0)
    {
        print_error("Arguments are too long for this command (echo and write take any length).\n");
        return 0;
    }

    for (unsigned int i = 0; i < COMMAND_COUNT; i++)
    {
        const Command* c = &commands[i];

        if (c->run != 0)
        {

            if (strcmp(command, c->name) == 0)
            {
                script_command_failed = 0;
                c->run();
                return script_command_failed ? 0 : 1;
            }

            continue;
        }

        int n = command_name_length(c->name);

        if (strncmp(command, c->name, n) != 0)
            continue;

        if (command[n] == ' ' || command[n] == '\t')
        {
            const char* args = command + n;
            while (*args == ' ' || *args == '\t') args++;
            script_command_failed = 0;
            c->run_arg(args);
            return script_command_failed ? 0 : 1;
        }

        if (command[n] == '\0')
        {
            /* python/python3 are the only argument commands with a no-arg mode. */
            if (strcmp(command, "python") == 0 ||
                strcmp(command, "python3") == 0)
            {
                script_command_failed = 0;
                c->run_arg("");
                return script_command_failed ? 0 : 1;
            }

            print_error(ui_str(UI_USAGE));
            print_error(c->help ? c->help : c->name);
            putchar_os('\n');
            return 0;
        }
    }

    if (python_try_command(command))
        return 1;

    if (package_run_command(command))
        return 1;

    print_error(ui_str(UI_UNKNOWN_PREFIX));
    print_error(command);
    print_error(ui_str(UI_UNKNOWN_COMMAND));
    return 0;
}
