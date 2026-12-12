#include "python_internal.h"

#define PY_FILE_MAX (256u * 1024u)

static PyValue py_make_file(const char* path, int mode, int line)
{
    PyValue value;
    PyFile* file = (PyFile*)py_alloc(sizeof(PyFile));

    value.type = PV_FILE;
    value.as.file = file;

    if (file == 0)
    {
        py_raise(line, "MemoryError", "could not allocate file object");
        return py_make_none();
    }

    file->path = py_strndup(path, py_strlen(path));
    file->mode = mode;
    file->buf = 0;
    file->len = 0;
    file->cap = 0;
    file->pos = 0;
    file->closed = 0;
    return value;
}

static int py_file_reserve(PyFile* file, int needed, int line)
{
    int cap;
    char* buffer;

    if (file == 0)
        return 0;

    if (needed <= file->cap)
        return 1;

    cap = file->cap == 0 ? 256 : file->cap;
    while (cap < needed)
        cap *= 2;

    buffer = (char*)py_alloc((unsigned long)cap);
    if (buffer == 0)
    {
        py_raise(line, "MemoryError", "file buffer exhausted");
        return 0;
    }

    for (int i = 0; i < file->len; i++)
        buffer[i] = file->buf[i];

    file->buf = buffer;
    file->cap = cap;
    return 1;
}

static int py_file_flush(PyFile* file, int line)
{
    if (file == 0 || file->closed)
        return 1;

    if (file->mode == 0)
        return 1;

    if (!fs_write_binary_path(file->path,
                              (const unsigned char*)file->buf,
                              (unsigned int)file->len))
    {
        py_raise(line, "OSError", "could not write file");
        return 0;
    }

    return 1;
}

PyValue py_open_file(PyValue* args, int nargs, int line)
{
    char path[256];
    char mode[12];
    int write_mode = 0;
    int append_mode = 0;
    PyValue handle;
    PyFile* file;

    if (nargs < 1 || args[0].type != PV_STR)
    {
        py_raise(line, "TypeError", "open() expects a file name");
        return py_make_none();
    }

    py_to_string(args[0], 0, path, sizeof(path));
    if (nargs >= 2 && args[1].type == PV_STR)
        py_to_string(args[1], 0, mode, sizeof(mode));
    else
        py_to_string(py_make_str("r"), 0, mode, sizeof(mode));

    if (py_streq(mode, "w") || py_streq(mode, "wb") || py_streq(mode, "wt"))
        write_mode = 1;
    else if (py_streq(mode, "a") || py_streq(mode, "ab") || py_streq(mode, "at"))
    {
        write_mode = 1;
        append_mode = 1;
    }
    else if (!py_streq(mode, "r") && !py_streq(mode, "rb") &&
             !py_streq(mode, "rt"))
    {
        py_raise(line, "ValueError", "unsupported file mode");
        return py_make_none();
    }

    handle = py_make_file(path, write_mode, line);
    if (py_signal != PYSIG_NONE)
        return py_make_none();

    file = handle.as.file;

    if (!write_mode || append_mode)
    {
        unsigned int size = 0;

        file->cap = (int)PY_FILE_MAX;
        file->buf = (char*)py_alloc(PY_FILE_MAX);

        if (file->buf == 0)
        {
            py_raise(line, "MemoryError", "file buffer exhausted");
            return py_make_none();
        }

        if (fs_read_binary_path(path, (unsigned char*)file->buf,
                                PY_FILE_MAX, &size))
            file->len = (int)size;
        else if (!append_mode)
        {
            py_raise(line, "FileNotFoundError", "file not found");
            return py_make_none();
        }
    }

    return handle;
}

static int py_file_argument(PyValue value, const char* what, int line)
{
    if (value.type != PV_STR)
    {
        char message[128];
        snprintf(message, sizeof(message), "%s must be a string", what);
        py_raise(line, "TypeError", message);
        return 0;
    }
    return 1;
}

static PyValue py_file_method(PyFile* file, const char* name,
                              PyValue* args, int nargs, int line)
{
    if (file->closed)
    {
        py_raise(line, "ValueError", "I/O operation on closed file");
        return py_make_none();
    }

    if (py_streq(name, "read"))
    {
        long long count = file->len - file->pos;
        PyValue result;

        if (nargs > 0 && !py_value_to_int(args[0], &count))
        {
            py_raise(line, "TypeError", "read() size must be an integer");
            return py_make_none();
        }

        if (count < 0 || count > file->len - file->pos)
            count = file->len - file->pos;

        result = py_make_str_len(file->buf + file->pos, (int)count);
        file->pos += (int)count;
        return result;
    }

    if (py_streq(name, "readline"))
    {
        int start = file->pos;
        int end = start;

        while (end < file->len && file->buf[end] != '\n')
            end++;
        if (end < file->len)
            end++;

        file->pos = end;
        return py_make_str_len(file->buf + start, end - start);
    }

    if (py_streq(name, "readlines"))
    {
        PyValue result = py_make_list();

        while (file->pos < file->len)
        {
            PyValue text = py_file_method(file, "readline", 0, 0, line);
            if (py_signal != PYSIG_NONE)
                return py_make_none();
            py_list_append(result.as.l, text);
        }

        return result;
    }

    if (py_streq(name, "write") || py_streq(name, "writelines"))
    {
        int total = 0;

        if (file->mode == 0)
        {
            py_raise(line, "OSError", "file not open for writing");
            return py_make_none();
        }

        if (!py_file_reserve(file, file->len + 1, line))
            return py_make_none();

        if (py_streq(name, "write"))
        {
            if (nargs < 1 || !py_file_argument(args[0], "write() argument", line))
                return py_make_none();

            if (!py_file_reserve(file, file->len + args[0].as.s->len, line))
                return py_make_none();

            for (int i = 0; i < args[0].as.s->len; i++)
                file->buf[file->len++] = args[0].as.s->data[i];
            total = args[0].as.s->len;
        }
        else
        {
            PyValue list;
            if (nargs < 1)
            {
                py_raise(line, "TypeError", "writelines() expects a list");
                return py_make_none();
            }
            list = args[0].type == PV_LIST ? args[0] : py_make_list();
            for (int i = 0; i < list.as.l->len; i++)
            {
                PyValue item = list.as.l->items[i];
                if (!py_file_argument(item, "writelines() item", line))
                    return py_make_none();
                if (!py_file_reserve(file, file->len + item.as.s->len, line))
                    return py_make_none();
                for (int k = 0; k < item.as.s->len; k++)
                    file->buf[file->len++] = item.as.s->data[k];
                total += item.as.s->len;
            }
        }

        return py_make_int(total);
    }

    if (py_streq(name, "close"))
    {
        if (!py_file_flush(file, line))
            return py_make_none();
        file->closed = 1;
        return py_make_none();
    }

    if (py_streq(name, "flush"))
    {
        py_file_flush(file, line);
        return py_make_none();
    }

    if (py_streq(name, "seek"))
    {
        long long pos = 0;
        if (nargs > 0) py_value_to_int(args[0], &pos);
        if (pos < 0) pos = 0;
        if (pos > file->len) pos = file->len;
        file->pos = (int)pos;
        return py_make_none();
    }

    if (py_streq(name, "tell"))
        return py_make_int(file->pos);

    if (py_streq(name, "readable"))
        return py_make_bool(file->mode == 0);

    if (py_streq(name, "writable"))
        return py_make_bool(file->mode != 0);

    if (py_streq(name, "closed"))
        return py_make_bool(file->closed);

    if (py_streq(name, "__enter__"))
        return py_make_none();

    if (py_streq(name, "__exit__"))
    {
        py_file_flush(file, line);
        file->closed = 1;
        return py_make_none();
    }

    py_raise(line, "AttributeError", "file object has no such method");
    return py_make_none();
}

static int py_is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
           c == '\v' || c == '\f';
}

static int py_char_in(char c, PyStr* chars)
{
    for (int i = 0; i < chars->len; i++)
        if (chars->data[i] == c)
            return 1;
    return 0;
}

static PyValue py_string_method(PyStr* self, const char* name,
                                PyValue* args, int nargs, int line)
{
    if (py_streq(name, "upper") || py_streq(name, "lower") ||
        py_streq(name, "title") || py_streq(name, "capitalize") ||
        py_streq(name, "swapcase"))
    {
        PyValue result = py_make_str_len("", self->len);
        int word_start = 1;

        if (result.type != PV_STR)
            return py_make_none();

        for (int i = 0; i < self->len; i++)
        {
            char c = self->data[i];
            if (py_streq(name, "upper"))
                c = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
            else if (py_streq(name, "lower"))
                c = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
            else if (py_streq(name, "capitalize"))
                c = i == 0 && c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
            else if (py_streq(name, "swapcase"))
            {
                if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
                else if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            }
            else
            {
                int space = py_is_space(c);
                if (word_start && c >= 'a' && c <= 'z')
                    c = (char)(c - 'a' + 'A');
                else if (!word_start && c >= 'A' && c <= 'Z')
                    c = (char)(c - 'A' + 'a');
                word_start = space;
            }
            result.as.s->data[i] = c;
        }
        result.as.s->len = self->len;
        return result;
    }

    if (py_streq(name, "strip") || py_streq(name, "lstrip") ||
        py_streq(name, "rstrip"))
    {
        int start = 0;
        int end = self->len;
        int is_strip = py_streq(name, "strip");
        PyStr* chars = 0;

        if (nargs > 0 && args[0].type == PV_STR)
            chars = args[0].as.s;

        if (py_streq(name, "strip") || py_streq(name, "lstrip"))
        {
            while (start < end &&
                   (chars ? py_char_in(self->data[start], chars) :
                            py_is_space(self->data[start])))
                start++;
        }

        if (is_strip || py_streq(name, "rstrip"))
        {
            while (end > start &&
                   (chars ? py_char_in(self->data[end - 1], chars) :
                            py_is_space(self->data[end - 1])))
                end--;
        }

        return py_make_str_len(self->data + start, end - start);
    }

    if (py_streq(name, "split") || py_streq(name, "rsplit"))
    {
        PyValue result = py_make_list();
        int start = 0;
        int limit = -1;

        if (nargs > 0 && args[0].type == PV_STR && args[0].as.s->len == 0)
        {
            py_raise(line, "ValueError", "empty separator");
            return py_make_none();
        }

        if (nargs > 1)
        {
            long long l;
            py_value_to_int(args[1], &l);
            limit = (int)l;
        }

        if (nargs == 0 || args[0].type == PV_NONE)
        {
            while (start < self->len)
            {
                int end;
                while (start < self->len && py_is_space(self->data[start]))
                    start++;
                end = start;
                while (end < self->len && !py_is_space(self->data[end]))
                    end++;
                if (end > start)
                    py_list_append(result.as.l, py_make_str_len(self->data + start, end - start));
                start = end;
            }
        }
        else
        {
            PyStr* sep = args[0].as.s;
            while (start <= self->len)
            {
                int end = start;
                int found = 0;

                while (end + sep->len <= self->len)
                {
                    if ((limit >= 0 && result.as.l->len >= limit) ||
                        self->data[end] != sep->data[0])
                    {
                        if (limit >= 0 && result.as.l->len >= limit)
                            break;
                        end++;
                        continue;
                    }

                    found = 1;
                    for (int k = 1; k < sep->len; k++)
                        if (self->data[end + k] != sep->data[k])
                        {
                            found = 0;
                            break;
                        }
                    if (found)
                        break;
                    end++;
                }

                if (found)
                {
                    py_list_append(result.as.l, py_make_str_len(self->data + start, end - start));
                    start = end + sep->len;
                }
                else
                {
                    py_list_append(result.as.l, py_make_str_len(self->data + start, self->len - start));
                    break;
                }
            }
        }

        return result;
    }

    if (py_streq(name, "splitlines"))
    {
        PyValue result = py_make_list();
        int start = 0;
        for (int i = 0; i <= self->len; i++)
        {
            if (i == self->len || self->data[i] == '\n')
            {
                int end = i;
                if (end > start && self->data[end - 1] == '\r')
                    end--;
                if (i < self->len || end > start)
                    py_list_append(result.as.l, py_make_str_len(self->data + start, end - start));
                start = i + 1;
            }
        }
        return result;
    }

    if (py_streq(name, "join"))
    {
        PyValue list;
        int total = 0;
        PyValue result;

        if (nargs < 1)
        {
            py_raise(line, "TypeError", "join() expects an iterable");
            return py_make_none();
        }

        list = args[0].type == PV_LIST ? args[0] :
               (args[0].type == PV_STR ? py_make_list() : py_make_list());

        if (args[0].type == PV_STR)
        {
            for (int i = 0; i < args[0].as.s->len; i++)
                py_list_append(list.as.l, py_make_str_len(args[0].as.s->data + i, 1));
        }

        for (int i = 0; i < list.as.l->len; i++)
        {
            if (!py_file_argument(list.as.l->items[i], "sequence item", line))
                return py_make_none();
            total += list.as.l->items[i].as.s->len;
        }
        if (list.as.l->len > 1)
            total += self->len * (list.as.l->len - 1);

        result = py_make_str_len("", total);
        if (result.type != PV_STR) return py_make_none();

        {
            int pos = 0;
            for (int i = 0; i < list.as.l->len; i++)
            {
                PyStr* item = list.as.l->items[i].as.s;
                if (i != 0)
                    for (int k = 0; k < self->len; k++)
                        result.as.s->data[pos++] = self->data[k];
                for (int k = 0; k < item->len; k++)
                    result.as.s->data[pos++] = item->data[k];
            }
        }

        return result;
    }

    if (py_streq(name, "replace"))
    {
        PyStr* old;
        PyStr* new_text;
        long long limit = -1;
        int count = 0;
        int matches = 0;
        int total;
        PyValue result;

        if (nargs < 2 || args[0].type != PV_STR || args[1].type != PV_STR)
        {
            py_raise(line, "TypeError", "replace() expects two strings");
            return py_make_none();
        }

        old = args[0].as.s;
        new_text = args[1].as.s;
        if (nargs > 2) py_value_to_int(args[2], &limit);

        if (old->len == 0)
        {
            py_raise(line, "ValueError", "empty pattern");
            return py_make_none();
        }

        for (int i = 0; i + old->len <= self->len; )
        {
            int found = 1;
            for (int k = 0; k < old->len; k++)
                if (self->data[i + k] != old->data[k]) { found = 0; break; }
            if (found && (limit < 0 || matches < limit))
            {
                matches++;
                i += old->len;
            }
            else i++;
        }

        total = self->len + matches * (new_text->len - old->len);
        if (total < 0) total = 0;
        result = py_make_str_len("", total);
        if (result.type != PV_STR) return py_make_none();
        result.as.s->len = 0;

        for (int i = 0; i < self->len; )
        {
            int found = i + old->len <= self->len;
            if (found)
                for (int k = 0; k < old->len; k++)
                    if (self->data[i + k] != old->data[k]) { found = 0; break; }

            if (found && (limit < 0 || count < limit))
            {
                for (int k = 0; k < new_text->len; k++)
                    result.as.s->data[result.as.s->len++] = new_text->data[k];
                i += old->len;
                count++;
            }
            else
            {
                result.as.s->data[result.as.s->len++] = self->data[i++];
            }
        }

        return result;
    }

    if (py_streq(name, "find") || py_streq(name, "rfind") ||
        py_streq(name, "index") || py_streq(name, "rindex") ||
        py_streq(name, "count"))
    {
        PyStr* needle;
        int start = 0;
        int end = self->len;
        int found = -1;
        int count = 0;

        if (nargs < 1 || args[0].type != PV_STR)
        {
            py_raise(line, "TypeError", "expected a string argument");
            return py_make_none();
        }

        needle = args[0].as.s;
        if (nargs > 1) { long long v; py_value_to_int(args[1], &v); start = (int)v; }
        if (nargs > 2) { long long v; py_value_to_int(args[2], &v); end = (int)v; }
        if (start < 0) start += self->len;
        if (end < 0) end += self->len;
        if (start < 0) start = 0;
        if (end > self->len) end = self->len;

        for (int i = start; i + needle->len <= end; i++)
        {
            int match = 1;
            for (int k = 0; k < needle->len; k++)
                if (self->data[i + k] != needle->data[k]) { match = 0; break; }
            if (match)
            {
                count++;
                if (found < 0) found = i;
                found = i;
                if (needle->len == 0) i++;
            }
        }

        if (py_streq(name, "count"))
            return py_make_int(count);
        if ((py_streq(name, "index") || py_streq(name, "rindex")) && found < 0)
        {
            py_raise(line, "ValueError", "substring not found");
            return py_make_none();
        }
        return py_make_int(found);
    }

    if (py_streq(name, "startswith") || py_streq(name, "endswith"))
    {
        int start = 0;
        int end = self->len;
        int found = 0;

        if (nargs < 1)
            return py_make_bool(0);
        if (nargs > 1) { long long v; py_value_to_int(args[1], &v); start = (int)v; }
        if (nargs > 2) { long long v; py_value_to_int(args[2], &v); end = (int)v; }
        if (start < 0) start += self->len;
        if (end < 0) end += self->len;
        if (start < 0) start = 0;
        if (end > self->len) end = self->len;

        if (args[0].type == PV_STR)
        {
            PyStr* needle = args[0].as.s;
            int pos = py_streq(name, "startswith") ? start : end - needle->len;
            if (pos >= 0 && pos + needle->len <= self->len)
            {
                found = 1;
                for (int k = 0; k < needle->len; k++)
                    if (self->data[pos + k] != needle->data[k]) { found = 0; break; }
            }
        }
        else if (args[0].type == PV_LIST)
        {
            for (int i = 0; i < args[0].as.l->len && !found; i++)
            {
                PyValue pair[1];
                PyValue single[1];
                if (args[0].as.l->items[i].type != PV_STR)
                    continue;
                pair[0] = args[0].as.l->items[i];
                (void)single;
                found = py_truthy(py_string_method(self, name, pair, 1, line));
                if (py_signal != PYSIG_NONE) return py_make_none();
            }
        }

        return py_make_bool(found);
    }

    if (py_streq(name, "isdigit") || py_streq(name, "isalpha") ||
        py_streq(name, "isspace") || py_streq(name, "isalnum") ||
        py_streq(name, "islower") || py_streq(name, "isupper") ||
        py_streq(name, "isidentifier"))
    {
        int result = self->len > 0;

        for (int i = 0; i < self->len && result; i++)
        {
            char c = self->data[i];
            if (py_streq(name, "isdigit"))
                result = c >= '0' && c <= '9';
            else if (py_streq(name, "isalpha"))
                result = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
            else if (py_streq(name, "isalnum"))
                result = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                         (c >= '0' && c <= '9');
            else if (py_streq(name, "isspace"))
                result = py_is_space(c);
            else if (py_streq(name, "islower"))
                result = !(c >= 'A' && c <= 'Z');
            else if (py_streq(name, "isupper"))
                result = !(c >= 'a' && c <= 'z');
            else
                result = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                         (c >= '0' && c <= '9') || c == '_';
        }

        if (py_streq(name, "islower") || py_streq(name, "isupper"))
        {
            int has_case = 0;
            for (int i = 0; i < self->len; i++)
                if (self->data[i] >= 'A' && self->data[i] <= 'z')
                    has_case = 1;
            if (!has_case) result = 0;
        }

        return py_make_bool(result);
    }

    if (py_streq(name, "zfill"))
    {
        long long width = 0;
        int pad;
        int sign = 0;
        PyValue result;

        if (nargs > 0) py_value_to_int(args[0], &width);
        if (width <= self->len)
            return py_make_str_len(self->data, self->len);
        pad = (int)width - self->len;
        if (self->len > 0 && (self->data[0] == '+' || self->data[0] == '-'))
            sign = 1;

        result = py_make_str_len("", (int)width);
        if (result.type != PV_STR) return py_make_none();
        result.as.s->len = 0;

        if (sign)
            result.as.s->data[result.as.s->len++] = self->data[0];
        for (int i = 0; i < pad; i++)
            result.as.s->data[result.as.s->len++] = '0';
        for (int i = sign; i < self->len; i++)
            result.as.s->data[result.as.s->len++] = self->data[i];
        return result;
    }

    if (py_streq(name, "format"))
    {
        int cap = self->len + 512;
        char* buffer;
        int out = 0;
        int arg_index = 0;

        for (int i = 0; i < nargs; i++)
        {
            char temp[256];
            py_to_string(args[i], i == 0 ? 0 : 0, temp, sizeof(temp));
            cap += py_strlen(temp);
        }

        buffer = (char*)py_alloc((unsigned long)cap);
        if (buffer == 0) return py_make_none();

        for (int i = 0; i < self->len; i++)
        {
            if (self->data[i] == '{')
            {
                if (i + 1 < self->len && self->data[i + 1] == '{')
                {
                    buffer[out++] = '{';
                    i++;
                    continue;
                }

                {
                    int end = i + 1;
                    int index = -1;
                    while (end < self->len && self->data[end] != '}') end++;
                    if (end >= self->len) break;

                    if (end > i + 1)
                    {
                        int digits = 1;
                        index = 0;
                        for (int k = i + 1; k < end; k++)
                        {
                            if (self->data[k] < '0' || self->data[k] > '9')
                            {
                                digits = 0;
                                break;
                            }
                            index = index * 10 + (self->data[k] - '0');
                        }
                        if (!digits) index = -1;
                    }
                    else index = arg_index;

                    if (index < 0 || index >= nargs)
                    {
                        py_raise(line, "IndexError", "format argument index out of range");
                        return py_make_none();
                    }

                    {
                        char temp[256];
                        py_to_string(args[index], 0, temp, sizeof(temp));
                        for (int k = 0; temp[k] != '\0'; k++)
                            buffer[out++] = temp[k];
                    }
                    arg_index = index + 1;
                    i = end;
                }
            }
            else if (self->data[i] == '}' && i + 1 < self->len &&
                     self->data[i + 1] == '}')
            {
                buffer[out++] = '}';
                i++;
            }
            else buffer[out++] = self->data[i];
        }

        return py_make_str_len(buffer, out);
    }

    if (py_streq(name, "encode"))
        return py_make_str_len(self->data, self->len);

    if (py_streq(name, "center") || py_streq(name, "ljust") ||
        py_streq(name, "rjust"))
    {
        long long width = 0;
        char fill = ' ';
        int pad;
        PyValue result;
        int left = 0;
        int right = 0;

        if (nargs > 0) py_value_to_int(args[0], &width);
        if (nargs > 1 && args[1].type == PV_STR && args[1].as.s->len > 0)
            fill = args[1].as.s->data[0];

        if (width <= self->len)
            return py_make_str_len(self->data, self->len);

        pad = (int)width - self->len;
        if (py_streq(name, "rjust")) left = pad;
        else if (py_streq(name, "ljust")) right = pad;
        else { left = pad / 2; right = pad - left; }

        result = py_make_str_len("", (int)width);
        if (result.type != PV_STR) return py_make_none();
        result.as.s->len = 0;

        for (int i = 0; i < left; i++) result.as.s->data[result.as.s->len++] = fill;
        for (int i = 0; i < self->len; i++) result.as.s->data[result.as.s->len++] = self->data[i];
        for (int i = 0; i < right; i++) result.as.s->data[result.as.s->len++] = fill;
        return result;
    }

    py_raise(line, "AttributeError", "string object has no such method");
    return py_make_none();
}

/* ---------------------------------------------------------------------- */
/* List methods                                                            */
/* ---------------------------------------------------------------------- */

static PyValue py_list_method(PyList* list, const char* name,
                              PyValue* args, int nargs, int line)
{
    if (py_streq(name, "append"))
    {
        if (nargs < 1)
        {
            py_raise(line, "TypeError", "append() takes one argument");
            return py_make_none();
        }
        py_list_append(list, args[0]);
        return py_make_none();
    }

    if (py_streq(name, "extend"))
    {
        PyValue source;
        if (nargs < 1)
            return py_make_none();
        source = args[0].type == PV_LIST ? args[0] :
                 (args[0].type == PV_STR ? args[0] : py_make_list());
        if (source.type == PV_LIST)
        {
            for (int i = 0; i < source.as.l->len; i++)
                py_list_append(list, source.as.l->items[i]);
        }
        else if (source.type == PV_STR)
        {
            for (int i = 0; i < source.as.s->len; i++)
                py_list_append(list, py_make_str_len(source.as.s->data + i, 1));
        }
        return py_make_none();
    }

    if (py_streq(name, "insert"))
    {
        long long index;
        if (nargs < 2 || !py_value_to_int(args[0], &index))
        {
            py_raise(line, "TypeError", "insert() expects an index and a value");
            return py_make_none();
        }
        py_list_insert(list, (int)index, args[1]);
        return py_make_none();
    }

    if (py_streq(name, "pop"))
    {
        long long index = list->len - 1;
        PyValue result;
        if (nargs > 0 && !py_value_to_int(args[0], &index))
        {
            py_raise(line, "TypeError", "pop() index must be an integer");
            return py_make_none();
        }
        if (index < 0) index += list->len;
        if (index < 0 || index >= list->len)
        {
            py_raise(line, "IndexError", "pop index out of range");
            return py_make_none();
        }
        result = list->items[index];
        for (int i = (int)index; i + 1 < list->len; i++)
            list->items[i] = list->items[i + 1];
        list->len--;
        return result;
    }

    if (py_streq(name, "remove"))
    {
        if (nargs < 1)
        {
            py_raise(line, "TypeError", "remove() takes one argument");
            return py_make_none();
        }
        for (int i = 0; i < list->len; i++)
        {
            if (py_equals(list->items[i], args[0]))
            {
                for (int k = i; k + 1 < list->len; k++)
                    list->items[k] = list->items[k + 1];
                list->len--;
                return py_make_none();
            }
        }
        py_raise(line, "ValueError", "list.remove(x): x not in list");
        return py_make_none();
    }

    if (py_streq(name, "sort"))
    {
        int reverse = 0;
        PyValue keyfn = py_make_none();

        if (nargs == 1 && (args[0].type == PV_BOOL || args[0].type == PV_INT))
            reverse = py_truthy(args[0]);
        else
        {
            if (nargs >= 1) keyfn = args[0];
            if (nargs >= 2) reverse = py_truthy(args[1]);
        }

        {
            PyValue list_value;
            list_value.type = PV_LIST;
            list_value.as.l = list;
            if (!py_sort_items(list, reverse, keyfn, line))
                return py_make_none();
            (void)list_value;
        }
        return py_make_none();
    }

    if (py_streq(name, "reverse"))
    {
        for (int i = 0; i < list->len / 2; i++)
        {
            PyValue tmp = list->items[i];
            list->items[i] = list->items[list->len - 1 - i];
            list->items[list->len - 1 - i] = tmp;
        }
        return py_make_none();
    }

    if (py_streq(name, "index") || py_streq(name, "count"))
    {
        int count = 0;
        int found = -1;
        if (nargs < 1)
            return py_make_int(0);
        for (int i = 0; i < list->len; i++)
        {
            if (py_equals(list->items[i], args[0]))
            {
                count++;
                if (found < 0) found = i;
            }
        }
        if (py_streq(name, "count"))
            return py_make_int(count);
        if (found < 0)
        {
            py_raise(line, "ValueError", "value is not in list");
            return py_make_none();
        }
        return py_make_int(found);
    }

    if (py_streq(name, "clear"))
    {
        list->len = 0;
        return py_make_none();
    }

    if (py_streq(name, "copy"))
    {
        PyValue result = py_make_list();
        for (int i = 0; i < list->len; i++)
            py_list_append(result.as.l, list->items[i]);
        return result;
    }

    py_raise(line, "AttributeError", "list object has no such method");
    return py_make_none();
}

static PyValue py_dict_method(PyDict* dict, const char* name,
                              PyValue* args, int nargs, int line)
{
    if (py_streq(name, "get"))
    {
        PyValue result;
        if (nargs < 1)
        {
            py_raise(line, "TypeError", "get() expects a key");
            return py_make_none();
        }
        for (int i = 0; i < dict->len; i++)
            if (py_equals(dict->keys[i], args[0]))
                return dict->vals[i];
        return nargs >= 2 ? args[1] : py_make_none();
    }

    if (py_streq(name, "keys") || py_streq(name, "values"))
    {
        PyValue result = py_make_list();
        for (int i = 0; i < dict->len; i++)
            py_list_append(result.as.l, py_streq(name, "keys") ?
                           dict->keys[i] : dict->vals[i]);
        return result;
    }

    if (py_streq(name, "items"))
    {
        PyValue result = py_make_list();
        for (int i = 0; i < dict->len; i++)
        {
            PyValue pair = py_make_list();
            py_list_append(pair.as.l, dict->keys[i]);
            py_list_append(pair.as.l, dict->vals[i]);
            py_list_append(result.as.l, pair);
        }
        return result;
    }

    if (py_streq(name, "pop"))
    {
        if (nargs < 1)
        {
            py_raise(line, "TypeError", "pop() expects a key");
            return py_make_none();
        }
        for (int i = 0; i < dict->len; i++)
        {
            if (py_equals(dict->keys[i], args[0]))
            {
                PyValue result = dict->vals[i];
                for (int k = i; k + 1 < dict->len; k++)
                {
                    dict->keys[k] = dict->keys[k + 1];
                    dict->vals[k] = dict->vals[k + 1];
                }
                dict->len--;
                return result;
            }
        }
        if (nargs >= 2)
            return args[1];
        py_raise(line, "KeyError", "key not found");
        return py_make_none();
    }

    if (py_streq(name, "setdefault"))
    {
        if (nargs < 1)
        {
            py_raise(line, "TypeError", "setdefault() expects a key");
            return py_make_none();
        }
        for (int i = 0; i < dict->len; i++)
            if (py_equals(dict->keys[i], args[0]))
                return dict->vals[i];
        {
            PyValue value = nargs >= 2 ? args[1] : py_make_none();
            py_dict_set(dict, args[0], value);
            return value;
        }
    }

    if (py_streq(name, "update"))
    {
        if (nargs >= 1 && args[0].type == PV_DICT)
            for (int i = 0; i < args[0].as.d->len; i++)
                py_dict_set(dict, args[0].as.d->keys[i], args[0].as.d->vals[i]);
        else if (nargs >= 1 && args[0].type == PV_LIST)
        {
            for (int i = 0; i < args[0].as.l->len; i++)
            {
                PyValue pair = args[0].as.l->items[i];
                if (pair.type == PV_LIST && pair.as.l->len >= 2)
                    py_dict_set(dict, pair.as.l->items[0], pair.as.l->items[1]);
            }
        }
        return py_make_none();
    }

    if (py_streq(name, "clear"))
    {
        dict->len = 0;
        return py_make_none();
    }

    if (py_streq(name, "copy"))
    {
        PyValue result = py_make_dict();
        for (int i = 0; i < dict->len; i++)
            py_dict_set(result.as.d, dict->keys[i], dict->vals[i]);
        return result;
    }

    py_raise(line, "AttributeError", "dict object has no such method");
    return py_make_none();
}

PyValue py_method_call(PyValue object, const char* name,
                       PyValue* args, int nargs, int line)
{
    if (object.type == PV_STR)
        return py_string_method(object.as.s, name, args, nargs, line);
    if (object.type == PV_LIST)
        return py_list_method(object.as.l, name, args, nargs, line);
    if (object.type == PV_DICT)
        return py_dict_method(object.as.d, name, args, nargs, line);
    if (object.type == PV_FILE)
        return py_file_method(object.as.file, name, args, nargs, line);
    if (object.type == PV_MODULE)
        return py_module_call(object.as.mod, name, args, nargs, line);

    py_raise(line, "AttributeError", "object has no such method");
    return py_make_none();
}
