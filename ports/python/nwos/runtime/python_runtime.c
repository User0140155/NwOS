#include "python_internal.h"

PyFrame* py_global_frame = 0;
PyFrame* py_frame = 0;
char py_error[PY_ERROR_MAX];
int py_signal = PYSIG_NONE;
int py_had_error = 0;
const char* py_active_file = "<stdin>";
int py_argc = 0;
char** py_argv = 0;

static int py_error_line = 0;
static char py_error_kind[40];
static char py_error_detail[PY_ERROR_MAX];
static int py_builtin_count = 0;

PyValue py_make_none(void)
{
    PyValue value;
    value.type = PV_NONE;
    value.as.i = 0;
    return value;
}

PyValue py_make_bool(int b)
{
    PyValue value;
    value.type = PV_BOOL;
    value.as.b = b ? 1 : 0;
    return value;
}

PyValue py_make_int(long long i)
{
    PyValue value;
    value.type = PV_INT;
    value.as.i = i;
    return value;
}

PyValue py_make_float(double f)
{
    PyValue value;
    value.type = PV_FLOAT;
    value.as.f = f;
    return value;
}

PyValue py_make_str_len(const char* text, int len)
{
    PyValue value;
    PyStr* str;

    value.type = PV_STR;
    value.as.s = 0;

    if (len < 0)
        len = 0;

    str = (PyStr*)py_alloc(sizeof(PyStr));
    if (str == 0)
        return py_make_none();

    str->data = py_strndup(text, len);
    if (str->data == 0 && len > 0)
        return py_make_none();

    str->len = len;
    value.as.s = str;
    return value;
}

PyValue py_make_str(const char* text)
{
    return py_make_str_len(text, py_strlen(text));
}

PyValue py_make_list(void)
{
    PyValue value;
    PyList* list = (PyList*)py_alloc(sizeof(PyList));

    value.type = PV_LIST;
    value.as.l = list;

    if (list != 0)
    {
        list->len = 0;
        list->cap = 0;
        list->items = 0;
    }

    return value;
}

PyValue py_make_dict(void)
{
    PyValue value;
    PyDict* dict = (PyDict*)py_alloc(sizeof(PyDict));

    value.type = PV_DICT;
    value.as.d = dict;

    if (dict != 0)
    {
        dict->len = 0;
        dict->cap = 0;
        dict->keys = 0;
        dict->vals = 0;
    }

    return value;
}

PyValue py_make_func(PyFunc* fn)
{
    PyValue value;
    value.type = PV_FUNC;
    value.as.fn = fn;
    return value;
}

PyValue py_make_builtin(int index)
{
    PyValue value;
    value.type = PV_BUILTIN;
    value.as.bi = index;
    return value;
}

PyValue py_make_method(PyValue object, const char* name)
{
    PyValue value;
    PyMethod* method = (PyMethod*)py_alloc(sizeof(PyMethod));

    value.type = PV_METHOD;
    value.as.m = method;

    if (method != 0)
    {
        method->obj = object;
        method->name = py_strndup(name, py_strlen(name));
    }

    return value;
}

PyValue py_make_module(int module)
{
    PyValue value;
    value.type = PV_MODULE;
    value.as.mod = module;
    return value;
}

PyList* py_value_list(PyValue value)
{
    return value.type == PV_LIST ? value.as.l : 0;
}

PyDict* py_value_dict(PyValue value)
{
    return value.type == PV_DICT ? value.as.d : 0;
}

int py_list_append(PyList* list, PyValue value)
{
    if (list == 0)
        return 0;

    if (list->len >= list->cap)
    {
        int new_cap = list->cap == 0 ? 8 : list->cap * 2;
        PyValue* items = (PyValue*)py_alloc((unsigned long)new_cap * sizeof(PyValue));

        if (items == 0)
            return 0;

        for (int i = 0; i < list->len; i++)
            items[i] = list->items[i];

        list->items = items;
        list->cap = new_cap;
    }

    list->items[list->len++] = value;
    return 1;
}

int py_list_insert(PyList* list, int position, PyValue value)
{
    if (list == 0)
        return 0;

    if (position < 0)
        position = 0;
    if (position > list->len)
        position = list->len;

    if (!py_list_append(list, value))
        return 0;

    for (int i = list->len - 1; i > position; i--)
        list->items[i] = list->items[i - 1];

    list->items[position] = value;
    return 1;
}

PyValue py_list_get(PyList* list, int index)
{
    if (list == 0)
        return py_make_none();

    if (index < 0)
        index += list->len;

    if (index < 0 || index >= list->len)
        return py_make_none();

    return list->items[index];
}

int py_list_set(PyList* list, int index, PyValue value)
{
    if (list == 0)
        return 0;

    if (index < 0)
        index += list->len;

    if (index < 0 || index >= list->len)
        return 0;

    list->items[index] = value;
    return 1;
}

PyValue py_dict_get(PyDict* dict, PyValue key)
{
    if (dict == 0)
        return py_make_none();

    for (int i = 0; i < dict->len; i++)
    {
        if (py_equals(dict->keys[i], key))
            return dict->vals[i];
    }

    return py_make_none();
}

int py_dict_set(PyDict* dict, PyValue key, PyValue value)
{
    if (dict == 0)
        return 0;

    for (int i = 0; i < dict->len; i++)
    {
        if (py_equals(dict->keys[i], key))
        {
            dict->vals[i] = value;
            return 1;
        }
    }

    if (dict->len >= dict->cap)
    {
        int new_cap = dict->cap == 0 ? 8 : dict->cap * 2;
        PyValue* keys = (PyValue*)py_alloc((unsigned long)new_cap * sizeof(PyValue));
        PyValue* vals = (PyValue*)py_alloc((unsigned long)new_cap * sizeof(PyValue));

        if (keys == 0 || vals == 0)
            return 0;

        for (int i = 0; i < dict->len; i++)
        {
            keys[i] = dict->keys[i];
            vals[i] = dict->vals[i];
        }

        dict->keys = keys;
        dict->vals = vals;
        dict->cap = new_cap;
    }

    dict->keys[dict->len] = key;
    dict->vals[dict->len] = value;
    dict->len++;
    return 1;
}

int py_value_to_int(PyValue value, long long* out)
{
    if (value.type == PV_BOOL)
    {
        *out = value.as.b;
        return 1;
    }
    if (value.type == PV_INT)
    {
        *out = value.as.i;
        return 1;
    }
    if (value.type == PV_FLOAT)
    {
        *out = (long long)value.as.f;
        return 1;
    }
    if (value.type == PV_STR)
    {
        long long v = 0;
        int sign = 1;
        int i = 0;
        int any = 0;

        while (i < value.as.s->len &&
               (value.as.s->data[i] == ' ' || value.as.s->data[i] == '\t'))
            i++;

        if (i < value.as.s->len &&
            (value.as.s->data[i] == '+' || value.as.s->data[i] == '-'))
        {
            if (value.as.s->data[i] == '-')
                sign = -1;
            i++;
        }

        while (i < value.as.s->len &&
               value.as.s->data[i] >= '0' && value.as.s->data[i] <= '9')
        {
            v = v * 10 + (value.as.s->data[i] - '0');
            i++;
            any = 1;
        }

        while (i < value.as.s->len &&
               (value.as.s->data[i] == ' ' || value.as.s->data[i] == '\t'))
            i++;

        if (any && i == value.as.s->len)
        {
            *out = sign * v;
            return 1;
        }
        return 0;
    }
    return 0;
}

int py_value_to_double(PyValue value, double* out)
{
    long long integer;

    if (value.type == PV_FLOAT)
    {
        *out = value.as.f;
        return 1;
    }
    if (value.type != PV_STR && py_value_to_int(value, &integer))
    {
        *out = (double)integer;
        return 1;
    }
    if (value.type == PV_STR)
    {
        int i = 0;
        int sign = 1;
        double result = 0.0;
        double scale = 0.1;
        int any = 0;

        while (i < value.as.s->len &&
               (value.as.s->data[i] == ' ' || value.as.s->data[i] == '\t'))
            i++;

        if (i < value.as.s->len &&
            (value.as.s->data[i] == '+' || value.as.s->data[i] == '-'))
        {
            if (value.as.s->data[i] == '-')
                sign = -1;
            i++;
        }

        while (i < value.as.s->len &&
               value.as.s->data[i] >= '0' && value.as.s->data[i] <= '9')
        {
            result = result * 10.0 + (value.as.s->data[i] - '0');
            i++;
            any = 1;
        }

        if (i < value.as.s->len && value.as.s->data[i] == '.')
        {
            i++;
            while (i < value.as.s->len &&
                   value.as.s->data[i] >= '0' && value.as.s->data[i] <= '9')
            {
                result += (value.as.s->data[i] - '0') * scale;
                scale *= 0.1;
                i++;
                any = 1;
            }
        }

        while (i < value.as.s->len &&
               (value.as.s->data[i] == ' ' || value.as.s->data[i] == '\t'))
            i++;

        if (any && i == value.as.s->len)
        {
            *out = sign * result;
            return 1;
        }
        return 0;
    }

    return 0;
}

int py_string_equal(PyValue value, const char* text)
{
    int len;

    if (value.type != PV_STR || value.as.s == 0)
        return 0;

    len = py_strlen(text);
    if (value.as.s->len != len)
        return 0;

    for (int i = 0; i < len; i++)
        if (value.as.s->data[i] != text[i])
            return 0;

    return 1;
}

const char* py_type_name(PyValue value)
{
    switch (value.type)
    {
        case PV_NONE: return "NoneType";
        case PV_BOOL: return "bool";
        case PV_INT: return "int";
        case PV_FLOAT: return "float";
        case PV_STR: return "str";
        case PV_LIST: return "list";
        case PV_DICT: return "dict";
        case PV_FUNC: return "function";
        case PV_BUILTIN: return "builtin_function_or_method";
        case PV_METHOD: return "builtin_function_or_method";
        case PV_MODULE: return "module";
        case PV_FILE: return "TextIOWrapper";
        default: return "object";
    }
}

static void py_out_char(char* out, int cap, int* pos, char c)
{
    if (cap > 0 && *pos < cap - 1)
        out[*pos] = c;
    (*pos)++;
}

static void py_out_text(char* out, int cap, int* pos, const char* text)
{
    while (text != 0 && *text)
        py_out_char(out, cap, pos, *text++);
}

static void py_out_int(char* out, int cap, int* pos, long long value)
{
    char digits[32];
    int n = 0;
    unsigned long long v;
    int negative = value < 0;

    if (negative)
        v = (unsigned long long)(-(value + 1)) + 1ull;
    else
        v = (unsigned long long)value;

    do
    {
        digits[n++] = (char)('0' + (int)(v % 10ull));
        v /= 10ull;
    } while (v != 0ull && n < (int)sizeof(digits));

    if (negative)
        py_out_char(out, cap, pos, '-');

    while (n > 0)
        py_out_char(out, cap, pos, digits[--n]);
}

int py_format_double(double value, char* out, int cap)
{
    int pos = 0;
    int negative = value < 0.0;
    long long whole;
    long long fraction;
    char digits[32];
    int n = 0;

    if (value != value)
    {
        py_out_text(out, cap, &pos, "nan");
        if (cap > 0) out[pos < cap ? pos : cap - 1] = '\0';
        return pos;
    }

    if (negative)
        value = -value;

    if (value > 9.0e17)
    {
        /* Very large values use a compact exponent representation. */
        int exponent = 0;
        while (value >= 10.0)
        {
            value /= 10.0;
            exponent++;
        }
        py_out_char(out, cap, &pos, '-');
        py_out_int(out, cap, &pos, (long long)value);
        py_out_char(out, cap, &pos, '.');
        py_out_int(out, cap, &pos, (long long)((value - (long long)value) * 1000.0));
        py_out_char(out, cap, &pos, 'e');
        py_out_int(out, cap, &pos, exponent);
        if (cap > 0) out[pos < cap ? pos : cap - 1] = '\0';
        return pos;
    }

    whole = (long long)value;
    fraction = (long long)((value - (double)whole) * 1000000.0 + 0.5);

    if (fraction >= 1000000)
    {
        whole++;
        fraction -= 1000000;
    }

    if (fraction == 0)
    {
        if (negative) py_out_char(out, cap, &pos, '-');
        py_out_int(out, cap, &pos, whole);
        if (cap > 0) out[pos < cap ? pos : cap - 1] = '\0';
        return pos;
    }

    while (fraction > 0)
    {
        digits[n++] = (char)('0' + (int)(fraction % 10));
        fraction /= 10;
    }

    if (negative) py_out_char(out, cap, &pos, '-');
    py_out_int(out, cap, &pos, whole);
    py_out_char(out, cap, &pos, '.');

    for (int i = 5; i >= 0; i--)
        py_out_char(out, cap, &pos, i < n ? digits[i] : '0');

    while (pos > 0 && out[pos - 1] == '0')
        pos--;

    if (cap > 0) out[pos < cap ? pos : cap - 1] = '\0';
    return pos;
}

static void py_out_repr_string(char* out, int cap, int* pos, PyStr* str)
{
    py_out_char(out, cap, pos, '\'');
    for (int i = 0; i < str->len; i++)
    {
        char c = str->data[i];
        if (c == '\\' || c == '\'')
        {
            py_out_char(out, cap, pos, '\\');
            py_out_char(out, cap, pos, c);
        }
        else if (c == '\n') py_out_text(out, cap, pos, "\\n");
        else if (c == '\t') py_out_text(out, cap, pos, "\\t");
        else if (c == '\r') py_out_text(out, cap, pos, "\\r");
        else py_out_char(out, cap, pos, c);
    }
    py_out_char(out, cap, pos, '\'');
}

static void py_value_text(PyValue value, int repr, char* out, int cap,
                          int* pos, int depth)
{
    if (depth > 8)
    {
        py_out_text(out, cap, pos, "...");
        return;
    }

    switch (value.type)
    {
        case PV_NONE:
            py_out_text(out, cap, pos, "None");
            break;
        case PV_BOOL:
            py_out_text(out, cap, pos, value.as.b ? "True" : "False");
            break;
        case PV_INT:
            py_out_int(out, cap, pos, value.as.i);
            break;
        case PV_FLOAT:
        {
            char buffer[64];
            py_format_double(value.as.f, buffer, sizeof(buffer));
            py_out_text(out, cap, pos, buffer);
            break;
        }
        case PV_STR:
            if (repr)
                py_out_repr_string(out, cap, pos, value.as.s);
            else
                for (int i = 0; i < value.as.s->len; i++)
                    py_out_char(out, cap, pos, value.as.s->data[i]);
            break;
        case PV_LIST:
            py_out_char(out, cap, pos, '[');
            for (int i = 0; i < value.as.l->len; i++)
            {
                if (i != 0) py_out_text(out, cap, pos, ", ");
                py_value_text(value.as.l->items[i], 1, out, cap, pos, depth + 1);
            }
            py_out_char(out, cap, pos, ']');
            break;
        case PV_DICT:
            py_out_char(out, cap, pos, '{');
            for (int i = 0; i < value.as.d->len; i++)
            {
                if (i != 0) py_out_text(out, cap, pos, ", ");
                py_value_text(value.as.d->keys[i], 1, out, cap, pos, depth + 1);
                py_out_text(out, cap, pos, ": ");
                py_value_text(value.as.d->vals[i], 1, out, cap, pos, depth + 1);
            }
            py_out_char(out, cap, pos, '}');
            break;
        case PV_FUNC:
            py_out_text(out, cap, pos, "<function ");
            py_out_text(out, cap, pos, value.as.fn->name);
            py_out_char(out, cap, pos, '>');
            break;
        case PV_BUILTIN:
            py_out_text(out, cap, pos, "<built-in function ");
            py_out_text(out, cap, pos, py_builtin_name(value.as.bi));
            py_out_char(out, cap, pos, '>');
            break;
        case PV_METHOD:
            py_out_text(out, cap, pos, "<built-in method ");
            py_out_text(out, cap, pos, value.as.m->name);
            py_out_char(out, cap, pos, '>');
            break;
        case PV_MODULE:
            py_out_text(out, cap, pos, "<module 'nwos'>");
            break;
        case PV_FILE:
            py_out_text(out, cap, pos, "<file ");
            py_out_text(out, cap, pos, value.as.file->path);
            py_out_char(out, cap, pos, '>');
            break;
        default:
            py_out_text(out, cap, pos, "<object>");
            break;
    }
}

int py_to_string(PyValue value, int repr, char* out, int cap)
{
    int pos = 0;

    if (cap <= 0)
        return 0;

    out[0] = '\0';
    py_value_text(value, repr, out, cap, &pos, 0);
    out[pos < cap ? pos : cap - 1] = '\0';
    return pos;
}

void py_print_value(PyValue value, int repr)
{
    char buffer[512];
    py_to_string(value, repr, buffer, sizeof(buffer));
    for (int i = 0; buffer[i] != '\0'; i++)
        putchar_os(buffer[i]);
}

int py_truthy(PyValue value)
{
    switch (value.type)
    {
        case PV_NONE: return 0;
        case PV_BOOL: return value.as.b != 0;
        case PV_INT: return value.as.i != 0;
        case PV_FLOAT: return value.as.f != 0.0;
        case PV_STR: return value.as.s->len > 0;
        case PV_LIST: return value.as.l->len > 0;
        case PV_DICT: return value.as.d->len > 0;
        default: return 1;
    }
}

int py_equals(PyValue a, PyValue b)
{
    long long ia;
    long long ib;
    double da;
    double db;

    if ((a.type == PV_INT || a.type == PV_BOOL || a.type == PV_FLOAT) &&
        (b.type == PV_INT || b.type == PV_BOOL || b.type == PV_FLOAT))
    {
        if (a.type == PV_FLOAT || b.type == PV_FLOAT)
        {
            py_value_to_double(a, &da);
            py_value_to_double(b, &db);
            return da == db;
        }
        py_value_to_int(a, &ia);
        py_value_to_int(b, &ib);
        return ia == ib;
    }

    if (a.type != b.type)
        return 0;

    if (a.type == PV_NONE)
        return 1;

    if (a.type == PV_STR)
    {
        if (a.as.s->len != b.as.s->len)
            return 0;
        for (int i = 0; i < a.as.s->len; i++)
            if (a.as.s->data[i] != b.as.s->data[i])
                return 0;
        return 1;
    }

    if (a.type == PV_LIST)
    {
        if (a.as.l->len != b.as.l->len)
            return 0;
        for (int i = 0; i < a.as.l->len; i++)
            if (!py_equals(a.as.l->items[i], b.as.l->items[i]))
                return 0;
        return 1;
    }

    if (a.type == PV_DICT)
    {
        if (a.as.d->len != b.as.d->len)
            return 0;
        for (int i = 0; i < a.as.d->len; i++)
        {
            PyValue other = py_dict_get(b.as.d, a.as.d->keys[i]);
            if (other.type == PV_NONE && a.as.d->vals[i].type != PV_NONE)
                return 0;
            if (!py_equals(a.as.d->vals[i], other))
                return 0;
        }
        return 1;
    }

    return a.as.i == b.as.i;
}

/* ---------------------------------------------------------------------- */
/* Frames and errors                                                       */
/* ---------------------------------------------------------------------- */

PyFrame* py_frame_new(PyFrame* parent)
{
    PyFrame* frame = (PyFrame*)py_alloc(sizeof(PyFrame));
    if (frame == 0)
        return 0;
    frame->vars = 0;
    frame->parent = parent;
    frame->nglobals = 0;
    return frame;
}

static PyVar* py_frame_local(PyFrame* frame, const char* name)
{
    PyVar* var;

    if (frame == 0)
        return 0;

    for (var = frame->vars; var != 0; var = var->next)
    {
        if (py_streq(var->name, name))
            return var;
    }

    return 0;
}

static int py_frame_is_global(PyFrame* frame, const char* name)
{
    for (int i = 0; i < frame->nglobals; i++)
        if (py_streq(frame->globals[i], name))
            return 1;
    return 0;
}

int py_frame_lookup(const char* name, PyValue* out)
{
    PyFrame* frame;

    for (frame = py_frame; frame != 0; frame = frame->parent)
    {
        PyVar* var = py_frame_local(frame, name);
        if (var != 0)
        {
            *out = var->value;
            return 1;
        }
    }

    return 0;
}

PyValue py_frame_get(const char* name)
{
    PyValue value;

    if (py_frame_lookup(name, &value))
        return value;

    return py_make_none();
}

int py_frame_set(const char* name, PyValue value)
{
    PyFrame* target = py_frame;
    PyVar* var;

    if (target == 0)
        return 0;

    if (target != py_global_frame && py_frame_is_global(target, name))
        target = py_global_frame;

    var = py_frame_local(target, name);

    if (var == 0)
    {
        var = (PyVar*)py_alloc(sizeof(PyVar));
        if (var == 0)
            return 0;
        var->name = py_strndup(name, py_strlen(name));
        if (var->name == 0)
            return 0;
        var->next = target->vars;
        target->vars = var;
    }

    var->value = value;
    return 1;
}

void py_raise(int line, const char* kind, const char* detail)
{
    py_error_line = line;
    snprintf(py_error_kind, sizeof(py_error_kind), "%s", kind);
    snprintf(py_error_detail, sizeof(py_error_detail), "%s", detail);
    snprintf(py_error, sizeof(py_error), "%s: %s", kind, detail);
    py_signal = PYSIG_ERROR;
    py_had_error = 1;
}

void py_state_init(void)
{
    py_global_frame = py_frame_new(0);
    py_frame = py_global_frame;
    py_signal = PYSIG_NONE;
    py_had_error = 0;
    py_error[0] = '\0';
    py_error_kind[0] = '\0';
    py_error_detail[0] = '\0';

    py_builtin_count = 0;
    while (py_builtin_name(py_builtin_count) != 0)
    {
        PyFrame* global = py_global_frame;
        PyVar* var = (PyVar*)py_alloc(sizeof(PyVar));

        if (var == 0)
            break;

        var->name = py_strndup(py_builtin_name(py_builtin_count),
                               py_strlen(py_builtin_name(py_builtin_count)));
        var->value = py_make_builtin(py_builtin_count);
        var->next = global->vars;
        global->vars = var;
        py_builtin_count++;
    }

    {
        const char* modules[] = { "math", "random", "time", "sys", "os", 0 };
        for (int i = 0; modules[i] != 0; i++)
        {
            PyValue module;
            if (py_import_module(modules[i], &module))
                py_frame_set(modules[i], module);
        }
    }
}

void py_state_release(void)
{
    py_global_frame = 0;
    py_frame = 0;
    py_signal = PYSIG_NONE;
    py_had_error = 0;
}

void py_runtime_begin(void)
{
    py_arena_init();
    py_state_init();
}

void py_runtime_end(void)
{
    py_state_release();
    py_arena_release();
}

int py_execute(PyNode* program, int repl_mode)
{
    (void)repl_mode;
    py_signal = PYSIG_NONE;
    py_had_error = 0;
    py_frame = py_global_frame;

    if (program != 0)
        py_exec_block(program);

    if (py_signal == PYSIG_EXIT)
        py_signal = PYSIG_NONE;

    if (py_had_error)
    {
        set_color(TERM_COLOR_LIGHT_RED);
        print("Traceback (most recent call last):\n");
        print("  File \"");
        print(py_active_file);
        print("\", line ");
        print_int(py_error_line);
        putchar_os('\n');
        print(py_error_kind);
        print(": ");
        print(py_error_detail);
        putchar_os('\n');
        set_color(TERM_COLOR_LIGHT_GRAY);
        return 0;
    }

    return 1;
}

int py_run_source(const char* source, int len, const char* filename,
                  int argc, char** argv)
{
    PyNode* program;
    char parse_error[PY_ERROR_MAX];
    int ok;

    py_argc = argc;
    py_argv = argv;

    py_runtime_begin();
    py_active_file = filename != 0 ? filename : "<stdin>";

    program = py_parse(source, len, parse_error, sizeof(parse_error));
    if (program == 0)
    {
        set_color(TERM_COLOR_LIGHT_RED);
        print("  File \"");
        print(py_active_file);
        print("\", line 1\nSyntaxError: ");
        print(parse_error);
        putchar_os('\n');
        set_color(TERM_COLOR_LIGHT_GRAY);
        py_runtime_end();
        return 0;
    }

    py_frame_set("__name__", py_make_str("__main__"));
    ok = py_execute(program, 0);
    py_runtime_end();
    return ok;
}
