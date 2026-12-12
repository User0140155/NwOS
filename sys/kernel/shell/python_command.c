#include "nwos_internal.h"
#include "../package.h"

static int python_ends_with(const char* text, const char* suffix)
{
    int text_len = 0;
    int suffix_len = 0;

    if (text == 0 || suffix == 0)
        return 0;

    while (text[text_len] != '\0')
        text_len++;
    while (suffix[suffix_len] != '\0')
        suffix_len++;

    if (suffix_len > text_len)
        return 0;

    for (int i = 0; i < suffix_len; i++)
    {
        if (text[text_len - suffix_len + i] != suffix[i])
            return 0;
    }

    return 1;
}

static int python_is_word(const char* text, const char* word)
{
    if (text == 0 || word == 0)
        return 0;

    while (*text != '\0' && *word != '\0')
    {
        if (*text != *word)
            return 0;
        text++;
        word++;
    }

    return *text == '\0' && *word == '\0';
}

static void python_missing(void)
{
    print_error("python is not installed. Run 'nw install python'.\n");
}

void python_command(const char* args)
{
    char storage[640];
    const char* split[31];
    const char* argv[33];
    int argc = package_split_argv(args != 0 ? args : "", storage,
                                  sizeof(storage), split, 31);

    argv[0] = "python";

    for (int i = 0; i < argc; i++)
        argv[i + 1] = split[i];

    if (!package_run_package("python", argc + 1, argv))
        python_missing();
}

void cmd_run(const char* args)
{
    char storage[640];
    const char* argv[32];
    int argc = package_split_argv(args != 0 ? args : "", storage,
                                  sizeof(storage), argv, 32);

    if (argc <= 0)
    {
        print_error("Usage: run <file.nwo|file.py>\n");
        return;
    }

    if (python_ends_with(argv[0], ".py"))
    {
        const char* pargv[34];

        pargv[0] = "python";
        for (int i = 0; i < argc; i++)
            pargv[i + 1] = argv[i];

        if (!package_run_package("python", argc + 1, pargv))
            python_missing();
        return;
    }

    nwo_run_argv(argv[0], argc, argv);
}

int python_try_command(const char* command)
{
    char storage[640];
    const char* argv[32];
    char path[256];
    const char* source;
    int argc;
    int length = 0;

    if (command == 0)
        return 0;

    argc = package_split_argv(command, storage, sizeof(storage), argv, 32);

    if (argc <= 0 || !python_ends_with(argv[0], ".py"))
        return 0;

    if (python_is_word(argv[0], "python") ||
        python_is_word(argv[0], "python3") ||
        python_is_word(argv[0], "run"))
        return 0;

    source = argv[0];

    if (source[0] == '.' && source[1] == '/')
        source += 2;

    while (source[length] != '\0' && length < (int)sizeof(path) - 1)
    {
        path[length] = source[length];
        length++;
    }

    path[length] = '\0';

    if (!fs_path_is_file(path))
        return 0;

    {
        const char* pargv[34];

        pargv[0] = "python";
        pargv[1] = path;
        for (int i = 1; i < argc; i++)
            pargv[i + 1] = argv[i];

        if (!package_run_package("python", argc + 1, pargv))
        {
            python_missing();
            return 1;
        }
    }

    return 1;
}
