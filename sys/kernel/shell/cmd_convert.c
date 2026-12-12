#include "nwos_internal.h"

/*
 * convert -output -iso|-img <input...> -o <output> [-size N] [-info]
 *
 * -output is the mode flag and -o separates the inputs from the output path.
 * A single directory input becomes the image root; with several inputs each
 * one keeps its own name.  -size accepts BY/K/M/G/T/P units and is treated as
 * a minimum: the image grows automatically when the content does not fit.
 * -img writes the same raw ISO9660 image as -iso (mountable with `mount -o
 * loop` on Linux); the extension is simply preserved for the caller.
 */

#define CONVERT_MAX_INPUTS 32
#define CONVERT_PATH_MAX   256

static int convert_strlen(const char* s)
{
    int n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

static int convert_ci_equal(const char* a, const char* b)
{
    while (*a && *b)
    {
        char ca = *a;
        char cb = *b;

        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');

        if (ca != cb) return 0;
        a++;
        b++;
    }

    return *a == *b;
}

static int convert_prefix(const char* text, const char* prefix)
{
    while (*prefix)
    {
        if (*text != *prefix) return 0;
        text++;
        prefix++;
    }
    return 1;
}

static int convert_parse_size(const char* text, unsigned long long* out)
{
    unsigned long long value = 0;
    unsigned long long unit = 1;
    int digits = 0;

    if (!text || !out) return 0;

    while (*text >= '0' && *text <= '9')
    {
        unsigned long long next = value * 10ULL + (unsigned long long)(*text - '0');

        if (next < value)
            return 0;

        value = next;
        text++;
        digits++;
    }

    if (digits == 0)
        return 0;

    while (*text == ' ' || *text == '\t')
        text++;

    if (*text == '\0' || convert_ci_equal(text, "B") ||
        convert_ci_equal(text, "BY") || convert_ci_equal(text, "BYTE") ||
        convert_ci_equal(text, "BYTES"))
    {
        unit = 1ULL;
    }
    else if (convert_ci_equal(text, "K") || convert_ci_equal(text, "KB") ||
             convert_ci_equal(text, "KIB"))
    {
        unit = 1024ULL;
    }
    else if (convert_ci_equal(text, "M") || convert_ci_equal(text, "MB") ||
             convert_ci_equal(text, "MIB"))
    {
        unit = 1024ULL * 1024ULL;
    }
    else if (convert_ci_equal(text, "G") || convert_ci_equal(text, "GB") ||
             convert_ci_equal(text, "GIB"))
    {
        unit = 1024ULL * 1024ULL * 1024ULL;
    }
    else if (convert_ci_equal(text, "T") || convert_ci_equal(text, "TB") ||
             convert_ci_equal(text, "TIB"))
    {
        unit = 1024ULL * 1024ULL * 1024ULL * 1024ULL;
    }
    else if (convert_ci_equal(text, "P") || convert_ci_equal(text, "PB") ||
             convert_ci_equal(text, "PIB"))
    {
        unit = 1024ULL * 1024ULL * 1024ULL * 1024ULL * 1024ULL;
    }
    else
    {
        return 0;
    }

    if (unit != 1ULL && value > 0xFFFFFFFFFFFFFFFFULL / unit)
        return 0;

    *out = value * unit;
    return 1;
}

static void convert_usage(void)
{
    print("Usage: convert -output -iso|-img <input...> -o <output> [-size N] [-info]\n");
    print("  -output          output mode (required)\n");
    print("  -iso             write an ISO9660 image\n");
    print("  -img             write a raw ISO9660 disk image\n");
    print("  -o <file>        output path (inputs must come before -o)\n");
    print("  -size <N>        minimum image size: BY, K, M, G, T, P\n");
    print("  -info            print image information\n");
    print("  directory input  archives its contents at the image root\n");
}

void cmd_convert(const char* args)
{
    static char input_store[CONVERT_MAX_INPUTS][CONVERT_PATH_MAX];
    const char* inputs[CONVERT_MAX_INPUTS];
    char output[CONVERT_PATH_MAX];
    int input_count = 0;
    int format = 0; /* 0 = none, 1 = iso, 2 = img */
    int output_mode = 0;
    int info = 0;
    int have_output = 0;
    unsigned long long requested = 0;
    const char* p;
    iso_create_info_t image_info;

    output[0] = '\0';

    if (!args)
        args = "";

    p = args;

    while (*p)
    {
        char token[CONVERT_PATH_MAX];
        int n = 0;

        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;

        while (*p && *p != ' ' && *p != '\t')
        {
            if (n < (int)sizeof(token) - 1)
                token[n++] = *p;
            p++;
        }
        token[n] = '\0';

        if (strcmp(token, "-output") == 0)
        {
            output_mode = 1;
            continue;
        }

        if (strcmp(token, "-info") == 0)
        {
            info = 1;
            continue;
        }

        if (strcmp(token, "-iso") == 0)
        {
            if (format != 0 && format != 1)
            {
                print_error("convert: choose only one of -iso or -img.\n");
                return;
            }
            format = 1;
            continue;
        }

        if (strcmp(token, "-img") == 0)
        {
            if (format != 0 && format != 2)
            {
                print_error("convert: choose only one of -iso or -img.\n");
                return;
            }
            format = 2;
            continue;
        }

        if (strcmp(token, "-o") == 0)
        {
            while (*p == ' ' || *p == '\t') p++;

            if (!*p)
            {
                print_error("convert: -o needs an output path.\n");
                return;
            }

            n = 0;
            while (*p && *p != ' ' && *p != '\t')
            {
                if (n < (int)sizeof(output) - 1)
                    output[n++] = *p;
                p++;
            }
            output[n] = '\0';

            if (n == 0)
            {
                print_error("convert: empty output path.\n");
                return;
            }

            have_output = 1;
            continue;
        }

        if (strcmp(token, "-size") == 0)
        {
            char size_text[32];
            int sn = 0;

            while (*p == ' ' || *p == '\t') p++;

            while (*p && *p != ' ' && *p != '\t')
            {
                if (sn < (int)sizeof(size_text) - 1)
                    size_text[sn++] = *p;
                p++;
            }
            size_text[sn] = '\0';

            if (!convert_parse_size(size_text, &requested))
            {
                print_error("convert: invalid -size value (use BY, K, M, G, T, P).\n");
                return;
            }
            continue;
        }

        if (convert_prefix(token, "-size="))
        {
            if (!convert_parse_size(token + 6, &requested))
            {
                print_error("convert: invalid -size value (use BY, K, M, G, T, P).\n");
                return;
            }
            continue;
        }

        if (token[0] == '-')
        {
            print_error("convert: unknown option: ");
            print_error(token);
            putchar_os('\n');
            return;
        }

        if (have_output)
        {
            print_error("convert: inputs must appear before -o.\n");
            return;
        }

        if (input_count >= CONVERT_MAX_INPUTS)
        {
            print_error("convert: too many input paths.\n");
            return;
        }

        {
            int length = convert_strlen(token);

            if (length >= CONVERT_PATH_MAX)
            {
                print_error("convert: input path is too long.\n");
                return;
            }

            for (int i = 0; i <= length; i++)
                input_store[input_count][i] = token[i];

            inputs[input_count] = input_store[input_count];
            input_count++;
        }
    }

    if (!output_mode)
    {
        print_error("convert: -output mode flag is required.\n");
        convert_usage();
        return;
    }

    if (format == 0)
    {
        print_error("convert: choose -iso or -img.\n");
        convert_usage();
        return;
    }

    if (input_count == 0)
    {
        print_error("convert: no input files or directories.\n");
        convert_usage();
        return;
    }

    if (!have_output && !info)
    {
        print_error("convert: -o <output> is required.\n");
        convert_usage();
        return;
    }

    if (!iso9660_create(have_output ? output : 0, inputs, input_count,
                        requested, 0, !have_output, &image_info))
    {
        return;
    }

    if (info || have_output)
    {
        print_title(format == 1 ? "\n=== ISO IMAGE ===\n"
                                : "\n=== IMG IMAGE ===\n");
        print("  files:       ");
        print_int(image_info.files);
        print("\n  directories: ");
        print_int(image_info.dirs);
        print("\n  content:     ");
        print_size_human(image_info.content_bytes);
        print("\n  minimum:     ");
        print_size_human(image_info.min_bytes);
        print("\n  output size: ");
        print_size_human(image_info.total_bytes);
        print("\n  sectors:     ");
        print_uint64((unsigned long long)image_info.total_sectors);
        print("\n  filesystem:  ISO9660");
        if (image_info.joliet)
            print(" + Joliet");
        putchar_os('\n');
    }

    if (have_output)
    {
        print_success("convert: image written to ");
        print(output);
        putchar_os('\n');
    }
    else
    {
        print("convert: dry run (-info only); no file written.\n");
    }
}
