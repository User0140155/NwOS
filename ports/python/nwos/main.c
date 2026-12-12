/*
 * Entry point for the installable NwOS Python runtime.
 *
 * Usage:
 *   python                 interactive REPL
 *   python file.py [args]  run a script
 *   python -c "code"       run a one-line program
 */

#include "runtime/python_internal.h"

#define PY_SOURCE_MAX (1024u * 1024u)

static int run_file(const char* path, int argc, char** argv)
{
    unsigned int size = fs_get_file_size_path(path);
    unsigned char* source;

    if (size == 0 || size >= PY_SOURCE_MAX)
    {
        print_error("python: cannot open ");
        print(path);
        putchar_os('\n');
        return 0;
    }

    source = (unsigned char*)fs_mem_alloc(size + 1u);

    if (source == 0)
    {
        print_error("python: out of memory\n");
        return 0;
    }

    if (!fs_read_binary_path(path, source, size, &size))
    {
        print_error("python: cannot read ");
        print(path);
        putchar_os('\n');
        fs_mem_free(source, size + 1u);
        return 0;
    }

    source[size] = '\0';

    int ok = py_run_source((const char*)source, (int)size, path, argc, argv);

    fs_mem_free(source, size + 1u);
    return ok;
}

static void repl(void)
{
    char line[PY_LINE_MAX];

    py_runtime_begin();
    py_active_file = "<stdin>";

    print("NwOS Python 3.12 subset (type exit() to leave)\n");

    for (;;)
    {
        print(">>> ");

        line[0] = '\0';
        read_line(line, sizeof(line));

        if (line[0] == '\0')
        {
            putchar_os('\n');
            break;
        }

        if (py_streq(line, "exit()") || py_streq(line, "quit()") ||
            py_streq(line, "exit") || py_streq(line, "quit"))
            break;

        py_execute_repl_line(line, py_strlen(line));
    }

    py_runtime_end();
}

int main(int argc, char** argv)
{
    const char* first = argc > 1 ? argv[1] : 0;

    if (first != 0 &&
        (py_streq(first, "--version") || py_streq(first, "-V")))
    {
        print("Python 3.12.0 (NwOS native subset)\n");
        return 0;
    }

    if (first != 0 &&
        (py_streq(first, "--help") || py_streq(first, "-h") ||
         py_streq(first, "help")))
    {
        print("Usage: python [file.py] [args...]\n");
        print("       python            - interactive REPL\n");
        print("       python file.py    - run a Python 3 subset script\n");
        print("       python -c \"code\"  - run a one-line program\n");
        return 0;
    }

    if (first != 0 && py_streq(first, "-c"))
    {
        const char* code = argc > 2 ? argv[2] : "";

        return py_run_source(code, py_strlen(code), "<string>",
                             argc - 1, argv + 1) ? 0 : 1;
    }

    if (first == 0)
    {
        repl();
        return 0;
    }

    return run_file(first, argc - 1, argv + 1) ? 0 : 1;
}
