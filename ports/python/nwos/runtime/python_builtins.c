#include "python_internal.h"

/* ---------------------------------------------------------------------- */
/* Builtin registry                                                        */
/* ---------------------------------------------------------------------- */

enum {
    BI_PRINT = 0,
    BI_INPUT,
    BI_LEN,
    BI_RANGE,
    BI_INT,
    BI_FLOAT,
    BI_STR,
    BI_BOOL,
    BI_ABS,
    BI_MIN,
    BI_MAX,
    BI_SUM,
    BI_LIST,
    BI_DICT,
    BI_TUPLE,
    BI_SORTED,
    BI_REVERSED,
    BI_ENUMERATE,
    BI_ZIP,
    BI_TYPE,
    BI_ISINSTANCE,
    BI_ROUND,
    BI_REPR,
    BI_ORD,
    BI_CHR,
    BI_OPEN,
    BI_EXIT,
    BI_QUIT,
    BI_HEX,
    BI_OCT,
    BI_BIN,
    BI_ALL,
    BI_ANY,
    BI_MAP,
    BI_FILTER,
    BI_ID,
    BI_HASH,
    BI_SLEEP,
    BI_GETATTR,
    BI_HASATTR,
    BI_SETATTR,
    BI_SUM_END
};

static const char* py_builtin_names[] = {
    "print", "input", "len", "range", "int", "float", "str", "bool",
    "abs", "min", "max", "sum", "list", "dict", "tuple", "sorted",
    "reversed", "enumerate", "zip", "type", "isinstance", "round",
    "repr", "ord", "chr", "open", "exit", "quit", "hex", "oct", "bin",
    "all", "any", "map", "filter", "id", "hash", "sleep", "getattr",
    "hasattr", "setattr", 0
};

const char* py_builtin_name(int index)
{
    if (index < 0 || index >= BI_SUM_END)
        return 0;
    return py_builtin_names[index];
}

int py_builtin_index(const char* name)
{
    for (int i = 0; i < BI_SUM_END; i++)
        if (py_streq(py_builtin_names[i], name))
            return i;
    return -1;
}

/* ---------------------------------------------------------------------- */
/* Small argument helpers                                                  */
/* ---------------------------------------------------------------------- */

static int py_arg_int(PyValue* args, int nargs, int index, long long fallback,
                      long long* out, int line)
{
    if (index >= nargs)
    {
        *out = fallback;
        return 1;
    }

    if (!py_value_to_int(args[index], out))
    {
        py_raise(line, "TypeError", "expected an integer");
        return 0;
    }

    return 1;
}

int py_compare_values(PyValue a, PyValue b, int line, int* out)
{
    PyValue less;
    PyValue greater;

    if (py_equals(a, b))
    {
        *out = 0;
        return 1;
    }

    less = py_binary_op(POP_LT, a, b, line);
    if (py_signal != PYSIG_NONE)
        return 0;

    if (py_truthy(less))
    {
        *out = -1;
        return 1;
    }

    greater = py_binary_op(POP_GT, a, b, line);
    if (py_signal != PYSIG_NONE)
        return 0;

    *out = py_truthy(greater) ? 1 : 0;
    return 1;
}

int py_sort_items(PyList* list, int reverse, PyValue keyfn, int line)
{
    PyValue* keys = 0;
    int n = list == 0 ? 0 : list->len;

    if (n < 2)
        return 1;

    if (keyfn.type != PV_NONE)
    {
        keys = (PyValue*)py_alloc((unsigned long)n * sizeof(PyValue));
        if (keys == 0)
        {
            py_raise(line, "MemoryError", "sort keys exhausted");
            return 0;
        }

        for (int i = 0; i < n; i++)
        {
            PyValue arg = list->items[i];
            keys[i] = py_call_value(keyfn, &arg, 1, line);
            if (py_signal != PYSIG_NONE)
                return 0;
        }
    }

    for (int i = 1; i < n; i++)
    {
        PyValue item = list->items[i];
        PyValue key = keys ? keys[i] : item;
        int j = i - 1;

        while (j >= 0)
        {
            PyValue other = keys ? keys[j] : list->items[j];
            int cmp;
            int swap;

            if (!py_compare_values(key, other, line, &cmp))
                return 0;

            swap = reverse ? cmp > 0 : cmp < 0;
            if (!swap)
                break;

            list->items[j + 1] = list->items[j];
            if (keys)
                keys[j + 1] = keys[j];
            j--;
        }

        list->items[j + 1] = item;
        if (keys)
            keys[j + 1] = key;
    }

    return 1;
}

static PyValue py_hex_value(long long value, int base, int upper)
{
    char buffer[80];
    int pos = 0;
    int negative = value < 0;
    unsigned long long v = negative
        ? (unsigned long long)(-(value + 1)) + 1ull
        : (unsigned long long)value;
    const char* digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";

    if (base == 16) { buffer[pos++] = '0'; buffer[pos++] = upper ? 'X' : 'x'; }
    else if (base == 8) { buffer[pos++] = '0'; buffer[pos++] = 'o'; }
    else if (base == 2) { buffer[pos++] = '0'; buffer[pos++] = 'b'; }

    if (negative) buffer[pos++] = '-';

    {
        char reverse[64];
        int count = 0;
        do
        {
            reverse[count++] = digits[v % (unsigned long long)base];
            v /= (unsigned long long)base;
        } while (v != 0ull && count < (int)sizeof(reverse));

        while (count > 0)
            buffer[pos++] = reverse[--count];
    }

    return py_make_str_len(buffer, pos);
}

static PyValue py_value_to_list(PyValue value, int line)
{
    PyValue result = py_make_list();

    if (value.type == PV_LIST)
    {
        for (int i = 0; i < value.as.l->len; i++)
            py_list_append(result.as.l, value.as.l->items[i]);
        return result;
    }

    if (value.type == PV_STR)
    {
        for (int i = 0; i < value.as.s->len; i++)
            py_list_append(result.as.l, py_make_str_len(value.as.s->data + i, 1));
        return result;
    }

    if (value.type == PV_DICT)
    {
        for (int i = 0; i < value.as.d->len; i++)
            py_list_append(result.as.l, value.as.d->keys[i]);
        return result;
    }

    py_raise(line, "TypeError", "object is not iterable");
    return py_make_none();
}

/* ---------------------------------------------------------------------- */
/* Builtin functions                                                       */
/* ---------------------------------------------------------------------- */

static PyValue py_builtin_print(PyValue* args, int nargs, int line)
{
    (void)line;
    for (int i = 0; i < nargs; i++)
    {
        if (i != 0) putchar_os(' ');
        py_print_value(args[i], 0);
    }
    putchar_os('\n');
    return py_make_none();
}

static PyValue py_builtin_input(PyValue* args, int nargs, int line)
{
    static char buffer[512];

    if (nargs > 0)
        py_print_value(args[0], 0);

    read_line(buffer, sizeof(buffer));

    if (buffer[0] == '\0')
    {
        /* Ctrl+C in the terminal returns an empty line. */
        if (keyboard_take_ctrl_c())
        {
            py_raise(line, "KeyboardInterrupt", "input cancelled");
            return py_make_none();
        }
    }

    return py_make_str(buffer);
}

static PyValue py_builtin_range(PyValue* args, int nargs, int line)
{
    long long start = 0;
    long long stop = 0;
    long long step = 1;
    PyValue list;

    if (nargs < 1 || nargs > 3)
    {
        py_raise(line, "TypeError", "range expected 1 to 3 arguments");
        return py_make_none();
    }

    if (!py_value_to_int(args[0], &stop))
    {
        py_raise(line, "TypeError", "range arguments must be integers");
        return py_make_none();
    }

    if (nargs >= 2)
    {
        start = stop;
        if (!py_value_to_int(args[1], &stop))
        {
            py_raise(line, "TypeError", "range arguments must be integers");
            return py_make_none();
        }
    }

    if (nargs >= 3 && !py_value_to_int(args[2], &step))
    {
        py_raise(line, "TypeError", "range arguments must be integers");
        return py_make_none();
    }

    if (step == 0)
    {
        py_raise(line, "ValueError", "range step cannot be zero");
        return py_make_none();
    }

    {
        long long count;
        if (step > 0)
            count = stop > start ? (stop - start + step - 1) / step : 0;
        else
            count = stop < start ? (start - stop + (-step) - 1) / (-step) : 0;

        if (count > 1000000)
        {
            py_raise(line, "MemoryError", "range too large for NwOS Python");
            return py_make_none();
        }
    }

    list = py_make_list();
    if (step > 0)
    {
        for (long long i = start; i < stop; i += step)
            py_list_append(list.as.l, py_make_int(i));
    }
    else
    {
        for (long long i = start; i > stop; i += step)
            py_list_append(list.as.l, py_make_int(i));
    }

    return list;
}

static int py_parse_int_text(PyValue value, int base, long long* out)
{
    int i = 0;
    int sign = 1;
    unsigned long long result = 0;
    int any = 0;
    PyStr* str;

    if (value.type != PV_STR)
        return 0;

    str = value.as.s;
    while (i < str->len && (str->data[i] == ' ' || str->data[i] == '\t'))
        i++;

    if (i < str->len && (str->data[i] == '+' || str->data[i] == '-'))
    {
        if (str->data[i] == '-')
            sign = -1;
        i++;
    }

    if (base == 0)
    {
        base = 10;
        if (i + 1 < str->len && str->data[i] == '0')
        {
            char c = str->data[i + 1];
            if (c == 'x' || c == 'X') { base = 16; i += 2; }
            else if (c == 'b' || c == 'B') { base = 2; i += 2; }
            else if (c == 'o' || c == 'O') { base = 8; i += 2; }
        }
    }

    if (base < 2 || base > 36)
        return 0;

    while (i < str->len)
    {
        int c = (unsigned char)str->data[i];
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
        else break;

        if (d >= base)
            break;

        result = result * (unsigned long long)base + (unsigned long long)d;
        any = 1;
        i++;
    }

    if (!any)
        return 0;

    *out = sign < 0 ? -(long long)result : (long long)result;
    return 1;
}

static PyValue py_builtin_int(PyValue* args, int nargs, int line)
{
    long long base = 10;
    PyValue value;
    long long result = 0;

    if (nargs < 1)
        return py_make_int(0);

    value = args[0];

    if (nargs >= 2 && !py_value_to_int(args[1], &base))
    {
        py_raise(line, "TypeError", "int() base must be an integer");
        return py_make_none();
    }

    if (value.type == PV_STR)
    {
        if (!py_parse_int_text(value, (int)base, &result))
        {
            py_raise(line, "ValueError", "invalid literal for int()");
            return py_make_none();
        }
        return py_make_int(result);
    }

    if (py_value_to_int(value, &result))
        return py_make_int(result);

    py_raise(line, "TypeError", "int() argument must be a number or string");
    return py_make_none();
}

static PyValue py_builtin_float(PyValue* args, int nargs, int line)
{
    double result = 0.0;

    if (nargs < 1)
        return py_make_float(0.0);

    if (!py_value_to_double(args[0], &result))
    {
        py_raise(line, "ValueError", "could not convert value to float");
        return py_make_none();
    }

    return py_make_float(result);
}

static PyValue py_builtin_str(PyValue* args, int nargs, int line)
{
    char buffer[1024];
    (void)line;

    if (nargs < 1)
        return py_make_str("");

    py_to_string(args[0], 0, buffer, sizeof(buffer));
    return py_make_str(buffer);
}

static PyValue py_builtin_repr(PyValue* args, int nargs, int line)
{
    char buffer[1024];
    (void)line;

    if (nargs < 1)
        return py_make_str("");

    py_to_string(args[0], 1, buffer, sizeof(buffer));
    return py_make_str(buffer);
}

static PyValue py_builtin_minmax(PyValue* args, int nargs, int line, int want_max)
{
    PyValue result;
    PyValue* items = args;
    int count = nargs;

    if (nargs == 1)
    {
        if (args[0].type == PV_LIST)
        {
            items = args[0].as.l->items;
            count = args[0].as.l->len;
        }
        else if (args[0].type == PV_STR)
        {
            PyValue list = py_value_to_list(args[0], line);
            if (py_signal != PYSIG_NONE) return py_make_none();
            items = list.as.l->items;
            count = list.as.l->len;
        }
        else if (args[0].type == PV_DICT)
        {
            items = args[0].as.d->keys;
            count = args[0].as.d->len;
        }
        else
        {
            py_raise(line, "TypeError", "object is not iterable");
            return py_make_none();
        }
    }

    if (count == 0)
    {
        py_raise(line, "ValueError", "min()/max() arg is an empty sequence");
        return py_make_none();
    }

    result = items[0];
    for (int i = 1; i < count; i++)
    {
        int cmp;
        if (!py_compare_values(items[i], result, line, &cmp))
            return py_make_none();
        if ((want_max && cmp > 0) || (!want_max && cmp < 0))
            result = items[i];
    }

    return result;
}

static PyValue py_builtin_sum(PyValue* args, int nargs, int line)
{
    PyValue result = py_make_int(0);
    PyValue iterable;
    int count;
    PyValue start;

    if (nargs < 1)
        return py_make_int(0);

    iterable = args[0];
    start = nargs >= 2 ? args[1] : py_make_int(0);

    if (iterable.type != PV_LIST)
    {
        iterable = py_value_to_list(iterable, line);
        if (py_signal != PYSIG_NONE) return py_make_none();
    }

    result = start;
    count = iterable.as.l->len;

    for (int i = 0; i < count; i++)
    {
        result = py_binary_op(POP_ADD, result, iterable.as.l->items[i], line);
        if (py_signal != PYSIG_NONE)
            return py_make_none();
    }

    return result;
}

static PyValue py_builtin_sorted(PyValue* args, int nargs, int line)
{
    PyValue list;
    int reverse = 0;
    PyValue keyfn = py_make_none();

    if (nargs < 1)
    {
        py_raise(line, "TypeError", "sorted() expected an iterable");
        return py_make_none();
    }

    list = py_value_to_list(args[0], line);
    if (py_signal != PYSIG_NONE)
        return py_make_none();

    if (nargs >= 2)
    {
        if (args[1].type == PV_BOOL || args[1].type == PV_INT)
            reverse = py_truthy(args[1]);
        else
            keyfn = args[1];
    }

    if (!py_sort_items(list.as.l, reverse, keyfn, line))
        return py_make_none();

    return list;
}

static PyValue py_builtin_enumerate(PyValue* args, int nargs, int line)
{
    PyValue iterable;
    PyValue result;
    PyValue start = py_make_int(0);
    long long index = 0;

    if (nargs < 1)
    {
        py_raise(line, "TypeError", "enumerate() expected an iterable");
        return py_make_none();
    }

    iterable = args[0].type == PV_LIST ? args[0] : py_value_to_list(args[0], line);
    if (py_signal != PYSIG_NONE) return py_make_none();

    if (nargs >= 2 && !py_value_to_int(args[1], &index))
    {
        py_raise(line, "TypeError", "enumerate start must be an integer");
        return py_make_none();
    }

    result = py_make_list();
    for (int i = 0; i < iterable.as.l->len; i++)
    {
        PyValue pair = py_make_list();
        py_list_append(pair.as.l, py_make_int(index++));
        py_list_append(pair.as.l, iterable.as.l->items[i]);
        py_list_append(result.as.l, pair);
    }

    (void)start;
    return result;
}

static PyValue py_builtin_zip(PyValue* args, int nargs, int line)
{
    PyValue result = py_make_list();
    int count = -1;
    PyValue* lists = 0;

    if (nargs < 1)
        return result;

    lists = (PyValue*)py_alloc((unsigned long)nargs * sizeof(PyValue));
    if (lists == 0)
        return result;

    for (int i = 0; i < nargs; i++)
    {
        lists[i] = args[i].type == PV_LIST ? args[i] : py_value_to_list(args[i], line);
        if (py_signal != PYSIG_NONE) return py_make_none();
        if (count < 0 || lists[i].as.l->len < count)
            count = lists[i].as.l->len;
    }

    for (int i = 0; i < count; i++)
    {
        PyValue tuple = py_make_list();
        for (int k = 0; k < nargs; k++)
            py_list_append(tuple.as.l, lists[k].as.l->items[i]);
        py_list_append(result.as.l, tuple);
    }

    return result;
}

static PyValue py_builtin_type(PyValue* args, int nargs, int line)
{
    (void)line;
    if (nargs < 1)
        return py_make_str("<class 'NoneType'>");

    {
        char buffer[96];
        snprintf(buffer, sizeof(buffer), "<class '%s'>", py_type_name(args[0]));
        return py_make_str(buffer);
    }
}

static PyValue py_builtin_isinstance(PyValue* args, int nargs, int line)
{
    (void)line;
    if (nargs < 2)
        return py_make_bool(0);

    if (args[1].type == PV_STR)
    {
        return py_make_bool(py_string_equal(args[1], py_type_name(args[0])));
    }

    if (args[1].type == PV_LIST)
    {
        for (int i = 0; i < args[1].as.l->len; i++)
            if (args[1].as.l->items[i].type == PV_STR &&
                py_string_equal(args[1].as.l->items[i], py_type_name(args[0])))
                return py_make_bool(1);
        return py_make_bool(0);
    }

    return py_make_bool(0);
}

static PyValue py_builtin_round(PyValue* args, int nargs, int line)
{
    double value = 0.0;
    long long digits = 0;

    if (nargs < 1 || !py_value_to_double(args[0], &value))
    {
        py_raise(line, "TypeError", "round() expected a number");
        return py_make_none();
    }

    if (nargs >= 2 && !py_value_to_int(args[1], &digits))
    {
        py_raise(line, "TypeError", "round() digits must be an integer");
        return py_make_none();
    }

    if (digits <= 0)
    {
        long long factor = 1;
        for (long long i = 0; i < -digits; i++)
            factor *= 10;
        value = value / (double)factor;
        if (value < 0.0)
            return py_make_int((long long)(value - 0.5));
        return py_make_int((long long)(value + 0.5));
    }

    {
        long long factor = 1;
        for (long long i = 0; i < digits; i++)
            factor *= 10;
        if (value < 0.0)
            return py_make_float((double)(long long)(value * factor - 0.5) / factor);
        return py_make_float((double)(long long)(value * factor + 0.5) / factor);
    }
}

static PyValue py_builtin_open(PyValue* args, int nargs, int line)
{
    return py_open_file(args, nargs, line);
}

static PyValue py_builtin_map(PyValue* args, int nargs, int line)
{
    PyValue result = py_make_list();
    PyValue function;
    PyValue iterable;

    if (nargs < 2)
    {
        py_raise(line, "TypeError", "map() needs a function and an iterable");
        return py_make_none();
    }

    function = args[0];
    iterable = args[1].type == PV_LIST ? args[1] : py_value_to_list(args[1], line);
    if (py_signal != PYSIG_NONE) return py_make_none();

    for (int i = 0; i < iterable.as.l->len; i++)
    {
        PyValue item = iterable.as.l->items[i];
        PyValue value = py_call_value(function, &item, 1, line);
        if (py_signal != PYSIG_NONE) return py_make_none();
        py_list_append(result.as.l, value);
    }

    return result;
}

static PyValue py_builtin_filter(PyValue* args, int nargs, int line)
{
    PyValue result = py_make_list();
    PyValue function;
    PyValue iterable;

    if (nargs < 2)
    {
        py_raise(line, "TypeError", "filter() needs a function and an iterable");
        return py_make_none();
    }

    function = args[0];
    iterable = args[1].type == PV_LIST ? args[1] : py_value_to_list(args[1], line);
    if (py_signal != PYSIG_NONE) return py_make_none();

    for (int i = 0; i < iterable.as.l->len; i++)
    {
        PyValue item = iterable.as.l->items[i];
        PyValue keep;

        if (function.type == PV_NONE)
            keep = item;
        else
        {
            keep = py_call_value(function, &item, 1, line);
            if (py_signal != PYSIG_NONE) return py_make_none();
        }

        if (py_truthy(keep))
            py_list_append(result.as.l, item);
    }

    return result;
}

PyValue py_builtin_call(int index, PyValue* args, int nargs, int line)
{
    switch (index)
    {
        case BI_PRINT: return py_builtin_print(args, nargs, line);
        case BI_INPUT: return py_builtin_input(args, nargs, line);
        case BI_LEN:
        {
            long long len = 0;
            if (nargs < 1)
            {
                py_raise(line, "TypeError", "len() takes exactly one argument");
                return py_make_none();
            }
            if (args[0].type == PV_STR) len = args[0].as.s->len;
            else if (args[0].type == PV_LIST) len = args[0].as.l->len;
            else if (args[0].type == PV_DICT) len = args[0].as.d->len;
            else
            {
                py_raise(line, "TypeError", "object has no len()");
                return py_make_none();
            }
            return py_make_int(len);
        }
        case BI_RANGE: return py_builtin_range(args, nargs, line);
        case BI_INT: return py_builtin_int(args, nargs, line);
        case BI_FLOAT: return py_builtin_float(args, nargs, line);
        case BI_STR: return py_builtin_str(args, nargs, line);
        case BI_REPR: return py_builtin_repr(args, nargs, line);
        case BI_BOOL:
            return py_make_bool(nargs > 0 && py_truthy(args[0]));
        case BI_ABS:
        {
            long long i;
            double d;
            if (nargs < 1)
            {
                py_raise(line, "TypeError", "abs() takes one argument");
                return py_make_none();
            }
            if (args[0].type == PV_FLOAT && py_value_to_double(args[0], &d))
                return py_make_float(d < 0.0 ? -d : d);
            if (py_value_to_int(args[0], &i))
                return py_make_int(i < 0 ? -i : i);
            py_raise(line, "TypeError", "bad operand type for abs()");
            return py_make_none();
        }
        case BI_MIN: return py_builtin_minmax(args, nargs, line, 0);
        case BI_MAX: return py_builtin_minmax(args, nargs, line, 1);
        case BI_SUM: return py_builtin_sum(args, nargs, line);
        case BI_LIST:
        case BI_TUPLE:
            return nargs > 0 ? py_value_to_list(args[0], line) : py_make_list();
        case BI_DICT:
        {
            PyValue result = py_make_dict();
            if (nargs > 0 && args[0].type == PV_LIST)
            {
                for (int i = 0; i < args[0].as.l->len; i++)
                {
                    PyValue pair = args[0].as.l->items[i];
                    if (pair.type == PV_LIST && pair.as.l->len >= 2)
                        py_dict_set(result.as.d, pair.as.l->items[0], pair.as.l->items[1]);
                }
            }
            return result;
        }
        case BI_SORTED: return py_builtin_sorted(args, nargs, line);
        case BI_REVERSED:
        {
            PyValue source = nargs > 0 ? args[0] : py_make_list();
            PyValue list = py_value_to_list(source, line);
            PyValue result = py_make_list();
            if (py_signal != PYSIG_NONE) return py_make_none();
            for (int i = list.as.l->len - 1; i >= 0; i--)
                py_list_append(result.as.l, list.as.l->items[i]);
            return result;
        }
        case BI_ENUMERATE: return py_builtin_enumerate(args, nargs, line);
        case BI_ZIP: return py_builtin_zip(args, nargs, line);
        case BI_TYPE: return py_builtin_type(args, nargs, line);
        case BI_ISINSTANCE: return py_builtin_isinstance(args, nargs, line);
        case BI_ROUND: return py_builtin_round(args, nargs, line);
        case BI_ORD:
        {
            if (nargs < 1 || args[0].type != PV_STR || args[0].as.s->len < 1)
            {
                py_raise(line, "TypeError", "ord() expected a character");
                return py_make_none();
            }
            return py_make_int((unsigned char)args[0].as.s->data[0]);
        }
        case BI_CHR:
        {
            long long code;
            char c;
            if (nargs < 1 || !py_value_to_int(args[0], &code))
            {
                py_raise(line, "TypeError", "chr() expected an integer");
                return py_make_none();
            }
            c = (char)code;
            return py_make_str_len(&c, 1);
        }
        case BI_OPEN: return py_builtin_open(args, nargs, line);
        case BI_EXIT:
        case BI_QUIT:
            py_signal = PYSIG_EXIT;
            return py_make_none();
        case BI_HEX:
        case BI_OCT:
        case BI_BIN:
        {
            long long value;
            if (nargs < 1 || !py_value_to_int(args[0], &value))
            {
                py_raise(line, "TypeError", "expected an integer");
                return py_make_none();
            }
            return py_hex_value(value, index == BI_HEX ? 16 : index == BI_OCT ? 8 : 2,
                                0);
        }
        case BI_ALL:
        case BI_ANY:
        {
            PyValue list;
            int all = index == BI_ALL;
            int result = all;
            if (nargs < 1)
                return py_make_bool(all);
            list = args[0].type == PV_LIST ? args[0] : py_value_to_list(args[0], line);
            if (py_signal != PYSIG_NONE) return py_make_none();
            for (int i = 0; i < list.as.l->len; i++)
            {
                int truth = py_truthy(list.as.l->items[i]);
                if (all && !truth) { result = 0; break; }
                if (!all && truth) { result = 1; break; }
            }
            return py_make_bool(result);
        }
        case BI_MAP: return py_builtin_map(args, nargs, line);
        case BI_FILTER: return py_builtin_filter(args, nargs, line);
        case BI_ID:
            return py_make_int(nargs > 0 ? (long long)(unsigned long long)&args[0] : 0);
        case BI_HASH:
        {
            long long hash = 0;
            if (nargs > 0)
            {
                if (args[0].type == PV_STR)
                    for (int i = 0; i < args[0].as.s->len; i++)
                        hash = hash * 31 + (unsigned char)args[0].as.s->data[i];
                else if (!py_value_to_int(args[0], &hash))
                    hash = 0;
            }
            return py_make_int(hash);
        }
        case BI_SLEEP:
        {
            long long ms = 0;
            if (nargs > 0)
                py_value_to_int(args[0], &ms);
            if (ms > 0) sleep((unsigned int)ms);
            return py_make_none();
        }
        case BI_GETATTR:
        {
            if (nargs < 2 || args[1].type != PV_STR)
            {
                py_raise(line, "TypeError", "getattr() expects object and name");
                return py_make_none();
            }
            if (args[0].type == PV_MODULE)
                return py_module_attr(args[0].as.mod, args[1].as.s->data, line);
            return py_make_method(args[0], args[1].as.s->data);
        }
        case BI_HASATTR:
            return py_make_bool(nargs >= 2);
        case BI_SETATTR:
            py_raise(line, "AttributeError", "setattr() is not supported");
            return py_make_none();
        default:
            break;
    }

    py_raise(line, "NameError", "unknown builtin");
    return py_make_none();
}

/* ---------------------------------------------------------------------- */
/* Modules                                                                 */
/* ---------------------------------------------------------------------- */

enum {
    PY_MOD_MATH = 1,
    PY_MOD_RANDOM,
    PY_MOD_TIME,
    PY_MOD_SYS,
    PY_MOD_OS
};

int py_import_module(const char* name, PyValue* out)
{
    if (py_streq(name, "math")) { *out = py_make_module(PY_MOD_MATH); return 1; }
    if (py_streq(name, "random")) { *out = py_make_module(PY_MOD_RANDOM); return 1; }
    if (py_streq(name, "time")) { *out = py_make_module(PY_MOD_TIME); return 1; }
    if (py_streq(name, "sys")) { *out = py_make_module(PY_MOD_SYS); return 1; }
    if (py_streq(name, "os")) { *out = py_make_module(PY_MOD_OS); return 1; }
    return 0;
}

static int py_math_known(const char* name)
{
    const char* names[] = {
        "pi", "e", "tau", "inf", "sqrt", "floor", "ceil", "fabs", "pow",
        "sin", "cos", "tan", "hypot", "radians", "degrees", "fmod", 0
    };
    for (int i = 0; names[i] != 0; i++)
        if (py_streq(names[i], name))
            return 1;
    return 0;
}

static int py_random_known(const char* name)
{
    const char* names[] = {
        "random", "randint", "randrange", "choice", "seed", "shuffle", 0
    };
    for (int i = 0; names[i] != 0; i++)
        if (py_streq(names[i], name))
            return 1;
    return 0;
}

static int py_time_known(const char* name)
{
    return py_streq(name, "time") || py_streq(name, "sleep") ||
           py_streq(name, "monotonic");
}

static int py_sys_known(const char* name)
{
    return py_streq(name, "version") || py_streq(name, "platform") ||
           py_streq(name, "argv") || py_streq(name, "exit") ||
           py_streq(name, "getrecursionlimit");
}

static int py_os_known(const char* name)
{
    return py_streq(name, "getcwd") || py_streq(name, "listdir") ||
           py_streq(name, "remove") || py_streq(name, "rename") ||
           py_streq(name, "mkdir") || py_streq(name, "system");
}

PyValue py_module_attr(int module, const char* name, int line)
{
    int known = 0;

    if (module == PY_MOD_MATH) known = py_math_known(name);
    else if (module == PY_MOD_RANDOM) known = py_random_known(name);
    else if (module == PY_MOD_TIME) known = py_time_known(name);
    else if (module == PY_MOD_SYS) known = py_sys_known(name);
    else if (module == PY_MOD_OS) known = py_os_known(name);

    if (!known)
    {
        char message[160];
        snprintf(message, sizeof(message), "module has no attribute '%s'", name);
        py_raise(line, "AttributeError", message);
        return py_make_none();
    }

    if (module == PY_MOD_MATH)
    {
        if (py_streq(name, "pi")) return py_make_float(3.141592653589793);
        if (py_streq(name, "e")) return py_make_float(2.718281828459045);
        if (py_streq(name, "tau")) return py_make_float(6.283185307179586);
        if (py_streq(name, "inf")) return py_make_float(1.0e308 * 10.0);
    }

    if (module == PY_MOD_SYS)
    {
        if (py_streq(name, "version")) return py_make_str("3.12.0 (NwOS port)");
        if (py_streq(name, "platform")) return py_make_str("nwos");
        if (py_streq(name, "argv"))
        {
            PyValue list = py_make_list();

            if (py_argc > 0 && py_argv != 0)
            {
                for (int i = 0; i < py_argc; i++)
                    py_list_append(list.as.l,
                                   py_make_str(py_argv[i] != 0
                                                   ? py_argv[i]
                                                   : ""));
            }
            else
            {
                py_list_append(list.as.l, py_make_str("python"));
            }

            return list;
        }
        if (py_streq(name, "getrecursionlimit")) return py_make_int(PY_MAX_DEPTH);
    }

    return py_make_method(py_make_module(module), name);
}

static double py_sqrt(double value)
{
    double guess;
    if (value <= 0.0)
        return 0.0;
    guess = value > 1.0 ? value / 2.0 : 1.0;
    for (int i = 0; i < 32; i++)
        guess = (guess + value / guess) / 2.0;
    return guess;
}

static double py_sin(double x)
{
    double term = x;
    double sum = x;
    for (int n = 1; n < 12; n++)
    {
        term *= -x * x / (double)((2 * n) * (2 * n + 1));
        sum += term;
    }
    return sum;
}

static double py_cos(double x)
{
    double term = 1.0;
    double sum = 1.0;
    for (int n = 1; n < 12; n++)
    {
        term *= -x * x / (double)((2 * n - 1) * (2 * n));
        sum += term;
    }
    return sum;
}

static PyValue py_math_call(const char* name, PyValue* args, int nargs, int line)
{
    double a = 0.0;
    double b = 0.0;
    long long ia;

    if (nargs > 0 && !py_value_to_double(args[0], &a))
    {
        py_raise(line, "TypeError", "math argument must be a number");
        return py_make_none();
    }

    if (py_streq(name, "sqrt")) return py_make_float(py_sqrt(a));
    if (py_streq(name, "fabs")) return py_make_float(a < 0.0 ? -a : a);
    if (py_streq(name, "floor")) { ia = (long long)a; if ((double)ia > a) ia--; return py_make_int(ia); }
    if (py_streq(name, "ceil")) { ia = (long long)a; if ((double)ia < a) ia++; return py_make_int(ia); }
    if (py_streq(name, "sin")) return py_make_float(py_sin(a));
    if (py_streq(name, "cos")) return py_make_float(py_cos(a));
    if (py_streq(name, "tan")) return py_make_float(py_sin(a) / py_cos(a));
    if (py_streq(name, "radians")) return py_make_float(a * 3.141592653589793 / 180.0);
    if (py_streq(name, "degrees")) return py_make_float(a * 180.0 / 3.141592653589793);
    if (py_streq(name, "pow") || py_streq(name, "hypot") || py_streq(name, "fmod"))
    {
        if (nargs < 2 || !py_value_to_double(args[1], &b))
        {
            py_raise(line, "TypeError", "math function needs two numbers");
            return py_make_none();
        }
        if (py_streq(name, "hypot")) return py_make_float(py_sqrt(a * a + b * b));
        if (py_streq(name, "fmod"))
        {
            if (b == 0.0)
            {
                py_raise(line, "ValueError", "math domain error");
                return py_make_none();
            }
            return py_make_float(a - (double)(long long)(a / b) * b);
        }
        return py_make_float(py_pow_double(a, b));
    }

    py_raise(line, "AttributeError", "unknown math function");
    return py_make_none();
}

static unsigned int py_rand_state = 0x12345678u;
static unsigned int py_rand_next(void)
{
    py_rand_state = py_rand_state * 1103515245u + 12345u;
    return py_rand_state;
}

static PyValue py_random_call(const char* name, PyValue* args, int nargs, int line)
{
    if (py_streq(name, "seed"))
    {
        long long seed = 0;
        if (nargs > 0) py_value_to_int(args[0], &seed);
        py_rand_state = (unsigned int)seed ^ 0xA5A5A5A5u;
        return py_make_none();
    }

    if (py_streq(name, "random"))
        return py_make_float((double)(py_rand_next() & 0x7FFFFFFFu) / 2147483648.0);

    if (py_streq(name, "randint") || py_streq(name, "randrange"))
    {
        long long lo = 0;
        long long hi = 0;
        if (nargs < 2 || !py_value_to_int(args[0], &lo) || !py_value_to_int(args[1], &hi))
        {
            py_raise(line, "TypeError", "randint() needs two integers");
            return py_make_none();
        }
        if (py_streq(name, "randint")) hi += 1;
        if (hi <= lo)
            return py_make_int(lo);
        return py_make_int(lo + (long long)(py_rand_next() % (unsigned int)(hi - lo)));
    }

    if (py_streq(name, "choice"))
    {
        PyValue list = nargs > 0 ? (args[0].type == PV_LIST ? args[0] :
                                    py_value_to_list(args[0], line)) : py_make_list();
        if (py_signal != PYSIG_NONE) return py_make_none();
        if (list.as.l->len == 0)
        {
            py_raise(line, "IndexError", "cannot choose from an empty sequence");
            return py_make_none();
        }
        return list.as.l->items[py_rand_next() % (unsigned int)list.as.l->len];
    }

    if (py_streq(name, "shuffle"))
    {
        if (nargs < 1 || args[0].type != PV_LIST)
        {
            py_raise(line, "TypeError", "shuffle() requires a list");
            return py_make_none();
        }
        for (int i = args[0].as.l->len - 1; i > 0; i--)
        {
            int j = (int)(py_rand_next() % (unsigned int)(i + 1));
            PyValue tmp = args[0].as.l->items[i];
            args[0].as.l->items[i] = args[0].as.l->items[j];
            args[0].as.l->items[j] = tmp;
        }
        return py_make_none();
    }

    py_raise(line, "AttributeError", "unknown random function");
    return py_make_none();
}

static PyValue py_time_call(const char* name, PyValue* args, int nargs, int line)
{
    (void)args;
    (void)line;
    if (py_streq(name, "sleep"))
    {
        long long ms = 0;
        if (nargs > 0) py_value_to_int(args[0], &ms);
        if (ms > 0) sleep((unsigned int)ms);
        return py_make_none();
    }
    if (py_streq(name, "time") || py_streq(name, "monotonic"))
        return py_make_float(0.0);
    return py_make_none();
}

static PyValue py_sys_call(const char* name, PyValue* args, int nargs, int line)
{
    (void)args;
    (void)nargs;
    (void)line;
    if (py_streq(name, "exit"))
    {
        py_signal = PYSIG_EXIT;
        return py_make_none();
    }
    if (py_streq(name, "getrecursionlimit"))
        return py_make_int(PY_MAX_DEPTH);
    return py_make_none();
}

static PyValue py_os_call(const char* name, PyValue* args, int nargs, int line)
{
    if (py_streq(name, "getcwd"))
        return py_make_str(fs_current_path());

    if (py_streq(name, "listdir"))
    {
        PyValue list = py_make_list();
        int count = fs_dir_count();
        for (int i = 0; i < count; i++)
        {
            const char* entry = 0;
            int type = 0;
            unsigned int size = 0;
            if (fs_dir_entry(i, &entry, &type, &size) && entry != 0)
            {
                if (entry[0] == '.' && (entry[1] == '\0' ||
                    (entry[1] == '.' && entry[2] == '\0')))
                    continue;
                py_list_append(list.as.l, py_make_str(entry));
            }
        }
        return list;
    }

    if (py_streq(name, "remove"))
    {
        char path[256];
        if (nargs < 1 || args[0].type != PV_STR)
        {
            py_raise(line, "TypeError", "os.remove() expects a path");
            return py_make_none();
        }
        py_to_string(args[0], 0, path, sizeof(path));
        if (!fs_delete_file_path(path))
        {
            py_raise(line, "OSError", "cannot remove file");
        }
        return py_make_none();
    }

    if (py_streq(name, "rename"))
    {
        char old_path[128];
        char new_path[128];
        if (nargs < 2 || args[0].type != PV_STR || args[1].type != PV_STR)
        {
            py_raise(line, "TypeError", "os.rename() expects two paths");
            return py_make_none();
        }
        py_to_string(args[0], 0, old_path, sizeof(old_path));
        py_to_string(args[1], 0, new_path, sizeof(new_path));
        if (!nwf_fs_rename(old_path, new_path))
            py_raise(line, "OSError", "cannot rename file");
        return py_make_none();
    }

    if (py_streq(name, "mkdir"))
    {
        char path[128];
        if (nargs < 1 || args[0].type != PV_STR)
        {
            py_raise(line, "TypeError", "os.mkdir() expects a path");
            return py_make_none();
        }
        py_to_string(args[0], 0, path, sizeof(path));
        if (!fs_ensure_dir_path(path))
            py_raise(line, "OSError", "cannot create directory");
        return py_make_none();
    }

    if (py_streq(name, "system"))
        return py_make_int(0);

    py_raise(line, "AttributeError", "unknown os function");
    return py_make_none();
}

PyValue py_module_call(int module, const char* name,
                       PyValue* args, int nargs, int line)
{
    if (module == PY_MOD_MATH)
        return py_math_call(name, args, nargs, line);
    if (module == PY_MOD_RANDOM)
        return py_random_call(name, args, nargs, line);
    if (module == PY_MOD_TIME)
        return py_time_call(name, args, nargs, line);
    if (module == PY_MOD_SYS)
        return py_sys_call(name, args, nargs, line);
    if (module == PY_MOD_OS)
        return py_os_call(name, args, nargs, line);

    py_raise(line, "AttributeError", "unknown module");
    return py_make_none();
}
