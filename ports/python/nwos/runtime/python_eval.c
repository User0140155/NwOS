#include "python_internal.h"

static PyValue py_return_value;
static int py_call_depth = 0;
static unsigned long py_loop_ticks = 0;
static int py_repl_mode = 0;

static int py_number(PyValue value)
{
    return value.type == PV_INT || value.type == PV_BOOL ||
           value.type == PV_FLOAT;
}

static int py_check_runtime(int line)
{
    py_loop_ticks++;

    if ((py_loop_ticks & 4095ul) == 0ul && keyboard_take_ctrl_c())
    {
        py_raise(line, "KeyboardInterrupt", "execution interrupted");
        return 0;
    }

    return 1;
}

static int py_text_compare(PyStr* a, PyStr* b)
{
    int n = a->len < b->len ? a->len : b->len;

    for (int i = 0; i < n; i++)
    {
        unsigned char ca = (unsigned char)a->data[i];
        unsigned char cb = (unsigned char)b->data[i];
        if (ca < cb) return -1;
        if (ca > cb) return 1;
    }

    if (a->len < b->len) return -1;
    if (a->len > b->len) return 1;
    return 0;
}

static PyValue py_concat_str(PyValue a, PyValue b)
{
    int len = a.as.s->len + b.as.s->len;
    PyValue result = py_make_str_len("", len);

    if (result.type != PV_STR || result.as.s == 0)
        return py_make_none();

    for (int i = 0; i < a.as.s->len; i++)
        result.as.s->data[i] = a.as.s->data[i];
    for (int i = 0; i < b.as.s->len; i++)
        result.as.s->data[a.as.s->len + i] = b.as.s->data[i];

    return result;
}

static PyValue py_repeat_str(PyValue a, long long count)
{
    int len;
    PyValue result;

    if (count < 0)
        count = 0;
    if (count > 1000000)
        count = 1000000;

    len = a.as.s->len * (int)count;
    result = py_make_str_len("", len);
    if (result.type != PV_STR || result.as.s == 0)
        return py_make_none();

    for (int n = 0; n < (int)count; n++)
        for (int i = 0; i < a.as.s->len; i++)
            result.as.s->data[n * a.as.s->len + i] = a.as.s->data[i];

    return result;
}

static PyValue py_concat_list(PyValue a, PyValue b)
{
    PyValue result = py_make_list();

    if (result.as.l == 0)
        return result;

    for (int i = 0; i < a.as.l->len; i++)
        py_list_append(result.as.l, a.as.l->items[i]);
    for (int i = 0; i < b.as.l->len; i++)
        py_list_append(result.as.l, b.as.l->items[i]);

    return result;
}

static PyValue py_repeat_list(PyValue a, long long count)
{
    PyValue result = py_make_list();

    if (count < 0)
        count = 0;
    if (count > 100000)
        count = 100000;

    for (long long n = 0; n < count; n++)
        for (int i = 0; i < a.as.l->len; i++)
            py_list_append(result.as.l, a.as.l->items[i]);

    return result;
}

double py_pow_double(double base, double exponent)
{
    double result = 1.0;
    int negative = exponent < 0.0;

    if (negative)
        exponent = -exponent;

    while (exponent > 0.0)
    {
        if (exponent >= 1.0)
        {
            result *= base;
            exponent -= 1.0;
        }
        else
        {
            base = (base < 0.0) ? 0.0 : base;
            result *= 1.0 + (base - 1.0) * exponent;
            break;
        }
    }

    return negative ? 1.0 / result : result;
}

static int py_identity(PyValue a, PyValue b)
{
    if (a.type != b.type)
        return 0;

    switch (a.type)
    {
        case PV_NONE:  return 1;
        case PV_BOOL:  return a.as.b == b.as.b;
        case PV_INT:   return a.as.i == b.as.i;
        case PV_FLOAT: return a.as.f == b.as.f;
        case PV_STR:   return a.as.s == b.as.s ||
                              (a.as.s != 0 && b.as.s != 0 &&
                               py_text_compare(a.as.s, b.as.s) == 0);
        case PV_LIST:  return a.as.l == b.as.l;
        case PV_DICT:  return a.as.d == b.as.d;
        case PV_FUNC:  return a.as.fn == b.as.fn;
        case PV_BUILTIN: return a.as.bi == b.as.bi;
        case PV_METHOD:  return a.as.m == b.as.m;
        case PV_MODULE:  return a.as.mod == b.as.mod;
        case PV_FILE:    return a.as.file == b.as.file;
        default: return 0;
    }
}

static int py_contains(PyValue container, PyValue item)
{
    if (container.type == PV_STR && item.type == PV_STR)
    {
        PyStr* hay = container.as.s;
        PyStr* needle = item.as.s;

        if (needle->len == 0)
            return 1;
        if (needle->len > hay->len)
            return 0;

        for (int i = 0; i + needle->len <= hay->len; i++)
        {
            int same = 1;
            for (int j = 0; j < needle->len; j++)
            {
                if (hay->data[i + j] != needle->data[j])
                {
                    same = 0;
                    break;
                }
            }
            if (same)
                return 1;
        }
        return 0;
    }

    if (container.type == PV_LIST)
    {
        for (int i = 0; i < container.as.l->len; i++)
            if (py_equals(container.as.l->items[i], item))
                return 1;
        return 0;
    }

    if (container.type == PV_DICT)
    {
        for (int i = 0; i < container.as.d->len; i++)
            if (py_equals(container.as.d->keys[i], item))
                return 1;
        return 0;
    }

    return 0;
}

static int py_get_format_arg(PyValue* arg, PyValue* tuple, int* index)
{
    if (tuple != 0 && tuple->type == PV_LIST)
    {
        if (*index >= tuple->as.l->len)
            return 0;
        *arg = tuple->as.l->items[(*index)++];
        return 1;
    }

    if (*index > 0)
        return 0;

    (*index)++;
    return 1;
}

static PyValue py_percent_format(PyValue fmt, PyValue argument, int line)
{
    PyStr* f;
    char* out;
    int cap;
    int pos = 0;
    int source = 0;
    int arg_index = 0;
    int tuple_mode = argument.type == PV_LIST;

    if (fmt.type != PV_STR)
    {
        py_raise(line, "TypeError", "left operand of % must be a string");
        return py_make_none();
    }

    f = fmt.as.s;
    cap = f->len * 4 + 512;
    out = (char*)py_alloc((unsigned long)cap);
    if (out == 0)
    {
        py_raise(line, "MemoryError", "formatting buffer exhausted");
        return py_make_none();
    }

    while (source < f->len)
    {
        char c = f->data[source++];

        if (c != '%')
        {
            if (pos < cap - 1) out[pos++] = c;
            continue;
        }

        if (source >= f->len)
            break;

        if (f->data[source] == '%')
        {
            source++;
            if (pos < cap - 1) out[pos++] = '%';
            continue;
        }

        {
            int width = 0;
            int precision = -1;
            int zero_pad = 0;
            int left = 0;
            char spec;
            PyValue arg;
            char buffer[1024];
            int len;

            while (source < f->len &&
                   (f->data[source] == '-' || f->data[source] == '0' ||
                    f->data[source] == '+' || f->data[source] == ' '))
            {
                if (f->data[source] == '0') zero_pad = 1;
                if (f->data[source] == '-') left = 1;
                source++;
            }

            while (source < f->len &&
                   f->data[source] >= '0' && f->data[source] <= '9')
            {
                width = width * 10 + (f->data[source] - '0');
                source++;
            }

            if (source < f->len && f->data[source] == '.')
            {
                source++;
                precision = 0;
                while (source < f->len &&
                       f->data[source] >= '0' && f->data[source] <= '9')
                {
                    precision = precision * 10 + (f->data[source] - '0');
                    source++;
                }
            }

            if (source >= f->len)
                break;

            spec = f->data[source++];
            arg = argument;

            if (!py_get_format_arg(&arg, tuple_mode ? &argument : 0,
                                   &arg_index))
            {
                py_raise(line, "TypeError", "not enough arguments for format string");
                return py_make_none();
            }

            if (spec == 's' || spec == 'r')
            {
                py_to_string(arg, spec == 'r', buffer, sizeof(buffer));
                len = py_strlen(buffer);
            }
            else if (spec == 'd' || spec == 'i' || spec == 'x' || spec == 'X')
            {
                long long number = 0;
                if (!py_value_to_int(arg, &number))
                {
                    py_raise(line, "TypeError", "%d format: a number is required");
                    return py_make_none();
                }

                if (spec == 'x' || spec == 'X')
                {
                    char digits[32];
                    int n = 0;
                    int negative = number < 0;
                    unsigned long long value = negative
                        ? (unsigned long long)(-(number + 1)) + 1ull
                        : (unsigned long long)number;

                    if (negative)
                        buffer[len = 0] = '-';

                    do
                    {
                        int d = (int)(value & 15ull);
                        digits[n++] = (char)(d < 10 ? '0' + d :
                                            (spec == 'X' ? 'A' + d - 10 : 'a' + d - 10));
                        value >>= 4;
                    } while (value != 0 && n < (int)sizeof(digits));

                    len = negative ? 1 : 0;
                    while (n > 0)
                        buffer[len++] = digits[--n];
                }
                else
                {
                    py_to_string(py_make_int(number), 0, buffer, sizeof(buffer));
                    len = py_strlen(buffer);
                }
            }
            else if (spec == 'f' || spec == 'g')
            {
                double number = 0.0;
                if (!py_value_to_double(arg, &number))
                {
                    py_raise(line, "TypeError", "%f format: a number is required");
                    return py_make_none();
                }

                py_format_double(number, buffer, sizeof(buffer));
                len = py_strlen(buffer);

                if (precision >= 0)
                {
                    int dot = -1;
                    for (int i = 0; i < len; i++)
                        if (buffer[i] == '.') { dot = i; break; }

                    if (precision == 0)
                    {
                        if (dot >= 0) len = dot;
                    }
                    else if (dot >= 0)
                    {
                        int wanted = dot + 1 + precision;
                        while (len < wanted) buffer[len++] = '0';
                        if (len > wanted) len = wanted;
                    }
                    else
                    {
                        buffer[len++] = '.';
                        for (int i = 0; i < precision; i++)
                            buffer[len++] = '0';
                    }
                    buffer[len] = '\0';
                }
            }
            else if (spec == 'c')
            {
                long long number;
                if (!py_value_to_int(arg, &number))
                {
                    py_raise(line, "TypeError", "%c requires int");
                    return py_make_none();
                }
                buffer[0] = (char)number;
                len = 1;
            }
            else
            {
                buffer[0] = '%';
                buffer[1] = spec;
                len = 2;
            }

            if (width > len && width < (int)sizeof(buffer))
            {
                int pad = width - len;
                if (!left)
                {
                    for (int i = 0; i < pad; i++)
                        if (pos < cap - 1) out[pos++] = zero_pad ? '0' : ' ';
                    for (int i = 0; i < len; i++)
                        if (pos < cap - 1) out[pos++] = buffer[i];
                }
                else
                {
                    for (int i = 0; i < len; i++)
                        if (pos < cap - 1) out[pos++] = buffer[i];
                    for (int i = 0; i < pad; i++)
                        if (pos < cap - 1) out[pos++] = ' ';
                }
            }
            else
            {
                for (int i = 0; i < len; i++)
                    if (pos < cap - 1) out[pos++] = buffer[i];
            }
        }
    }

    out[pos] = '\0';
    return py_make_str_len(out, pos);
}

PyValue py_binary_op(int op, PyValue left, PyValue right, int line)
{
    long long li;
    long long ri;

    if (op == POP_AND)
        return py_make_bool(py_truthy(left) && py_truthy(right));
    if (op == POP_OR)
        return py_make_bool(py_truthy(left) || py_truthy(right));

    if (op == POP_EQ) return py_make_bool(py_equals(left, right));
    if (op == POP_NE) return py_make_bool(!py_equals(left, right));
    if (op == POP_IN) return py_make_bool(py_contains(right, left));
    if (op == POP_NOTIN) return py_make_bool(!py_contains(right, left));
    if (op == POP_IS) return py_make_bool(py_identity(left, right));
    if (op == POP_ISNOT) return py_make_bool(!py_identity(left, right));

    if (op == POP_LT || op == POP_LE || op == POP_GT || op == POP_GE)
    {
        int cmp = 0;

        if (py_number(left) && py_number(right))
        {
            if (left.type == PV_FLOAT || right.type == PV_FLOAT)
            {
                double a = 0.0;
                double b = 0.0;
                py_value_to_double(left, &a);
                py_value_to_double(right, &b);
                cmp = a < b ? -1 : (a > b ? 1 : 0);
            }
            else
            {
                long long a = 0;
                long long b = 0;
                py_value_to_int(left, &a);
                py_value_to_int(right, &b);
                cmp = a < b ? -1 : (a > b ? 1 : 0);
            }
        }
        else if (left.type == PV_STR && right.type == PV_STR)
        {
            cmp = py_text_compare(left.as.s, right.as.s);
        }
        else if (left.type == PV_LIST && right.type == PV_LIST)
        {
            int n = left.as.l->len < right.as.l->len ? left.as.l->len : right.as.l->len;
            cmp = 0;
            for (int i = 0; i < n; i++)
            {
                if (py_equals(left.as.l->items[i], right.as.l->items[i]))
                    continue;
                cmp = py_truthy(left.as.l->items[i]) ? 1 : -1;
                break;
            }
            if (cmp == 0)
                cmp = left.as.l->len < right.as.l->len ? -1 :
                      (left.as.l->len > right.as.l->len ? 1 : 0);
        }
        else
        {
            py_raise(line, "TypeError", "objects are not orderable");
            return py_make_none();
        }

        if (op == POP_LT) return py_make_bool(cmp < 0);
        if (op == POP_LE) return py_make_bool(cmp <= 0);
        if (op == POP_GT) return py_make_bool(cmp > 0);
        return py_make_bool(cmp >= 0);
    }

    if (op == POP_ADD)
    {
        if (py_number(left) && py_number(right))
        {
            if (left.type == PV_FLOAT || right.type == PV_FLOAT)
            {
                double a = 0.0;
                double b = 0.0;
                py_value_to_double(left, &a);
                py_value_to_double(right, &b);
                return py_make_float(a + b);
            }
            py_value_to_int(left, &li);
            py_value_to_int(right, &ri);
            return py_make_int(li + ri);
        }
        if (left.type == PV_STR && right.type == PV_STR)
            return py_concat_str(left, right);
        if (left.type == PV_LIST && right.type == PV_LIST)
            return py_concat_list(left, right);
    }

    if (op == POP_SUB || op == POP_MUL || op == POP_DIV ||
        op == POP_FLOORDIV || op == POP_MOD || op == POP_POW)
    {
        if (op == POP_MUL)
        {
            if (left.type == PV_STR && py_number(right))
            {
                py_value_to_int(right, &ri);
                return py_repeat_str(left, ri);
            }
            if (right.type == PV_STR && py_number(left))
            {
                py_value_to_int(left, &li);
                return py_repeat_str(right, li);
            }
            if (left.type == PV_LIST && py_number(right))
            {
                py_value_to_int(right, &ri);
                return py_repeat_list(left, ri);
            }
            if (right.type == PV_LIST && py_number(left))
            {
                py_value_to_int(left, &li);
                return py_repeat_list(right, li);
            }
        }

        if (op == POP_MOD && left.type == PV_STR)
            return py_percent_format(left, right, line);

        if (py_number(left) && py_number(right))
        {
            int float_mode = left.type == PV_FLOAT || right.type == PV_FLOAT ||
                             op == POP_DIV;

            if (float_mode)
            {
                double a = 0.0;
                double b = 0.0;
                py_value_to_double(left, &a);
                py_value_to_double(right, &b);

                if ((op == POP_DIV || op == POP_FLOORDIV || op == POP_MOD) &&
                    b == 0.0)
                {
                    py_raise(line, "ZeroDivisionError", "division by zero");
                    return py_make_none();
                }

                if (op == POP_ADD) return py_make_float(a + b);
                if (op == POP_SUB) return py_make_float(a - b);
                if (op == POP_MUL) return py_make_float(a * b);
                if (op == POP_DIV) return py_make_float(a / b);
                if (op == POP_POW) return py_make_float(py_pow_double(a, b));
                if (op == POP_FLOORDIV)
                {
                    long long q = (long long)(a / b);
                    if ((double)q * b > a) q--;
                    return py_make_int(q);
                }
                if (op == POP_MOD)
                {
                    double r = a - (double)(long long)(a / b) * b;
                    if (r != 0.0 && ((r < 0.0) != (b < 0.0)))
                        r += b;
                    return py_make_float(r);
                }
            }
            else
            {
                py_value_to_int(left, &li);
                py_value_to_int(right, &ri);

                if ((op == POP_FLOORDIV || op == POP_MOD) && ri == 0)
                {
                    py_raise(line, "ZeroDivisionError", "division by zero");
                    return py_make_none();
                }

                if (op == POP_SUB) return py_make_int(li - ri);
                if (op == POP_MUL) return py_make_int(li * ri);
                if (op == POP_POW)
                {
                    if (ri < 0)
                        return py_make_float(py_pow_double((double)li, (double)ri));
                    {
                        long long result = 1;
                        long long base = li;
                        long long exponent = ri;
                        while (exponent > 0)
                        {
                            if (exponent & 1)
                                result *= base;
                            base *= base;
                            exponent >>= 1;
                        }
                        return py_make_int(result);
                    }
                }
                if (op == POP_FLOORDIV)
                {
                    long long q = li / ri;
                    long long r = li % ri;
                    if (r != 0 && ((r < 0) != (ri < 0)))
                        q--;
                    return py_make_int(q);
                }
                if (op == POP_MOD)
                {
                    long long r = li % ri;
                    if (r != 0 && ((r < 0) != (ri < 0)))
                        r += ri;
                    return py_make_int(r);
                }
            }
        }
    }

    py_raise(line, "TypeError", "unsupported operand types");
    return py_make_none();
}

static int py_index_value(PyValue object, PyValue index, int type,
                          int line, int* out, int len)
{
    long long value;

    if (index.type == PV_INT || index.type == PV_BOOL)
    {
        py_value_to_int(index, &value);
    }
    else
    {
        py_raise(line, "TypeError", "index must be an integer");
        return 0;
    }

    if (value < 0)
        value += len;

    if (value < 0 || value >= len)
    {
        py_raise(line, "IndexError", type == 0 ? "list index out of range" :
                                               "string index out of range");
        return 0;
    }

    *out = (int)value;
    return 1;
}

static PyValue py_slice_value(PyValue object, PyNode* start_node,
                              PyNode* stop_node, PyNode* step_node, int line)
{
    int length;
    int step = 1;
    int start;
    int stop;

    if (object.type == PV_STR)
        length = object.as.s->len;
    else if (object.type == PV_LIST)
        length = object.as.l->len;
    else
    {
        py_raise(line, "TypeError", "object is not sliceable");
        return py_make_none();
    }

    if (step_node != 0)
    {
        PyValue v = py_eval_expr(step_node);
        long long iv;
        if (py_signal != PYSIG_NONE) return py_make_none();
        if (!py_value_to_int(v, &iv) || iv == 0)
        {
            py_raise(line, "ValueError", "slice step cannot be zero");
            return py_make_none();
        }
        step = (int)iv;
    }

    /* Python defaults depend on the direction of the slice. */
    start = step > 0 ? 0 : length - 1;
    stop = step > 0 ? length : -1;

    if (start_node != 0)
    {
        PyValue v = py_eval_expr(start_node);
        long long iv;
        if (py_signal != PYSIG_NONE) return py_make_none();
        if (!py_value_to_int(v, &iv))
        {
            py_raise(line, "TypeError", "slice indices must be integers");
            return py_make_none();
        }
        if (iv < 0) iv += length;
        start = (int)iv;
    }

    if (stop_node != 0)
    {
        PyValue v = py_eval_expr(stop_node);
        long long iv;
        if (py_signal != PYSIG_NONE) return py_make_none();
        if (!py_value_to_int(v, &iv))
        {
            py_raise(line, "TypeError", "slice indices must be integers");
            return py_make_none();
        }
        if (iv < 0) iv += length;
        stop = (int)iv;
    }

    if (step > 0)
    {
        if (start < 0) start = 0;
        if (start > length) start = length;
        if (stop < 0) stop = 0;
        if (stop > length) stop = length;
    }
    else
    {
        if (start < 0) start = length - 1;
        if (start >= length) start = length - 1;
        if (stop < -1) stop = -1;
        if (stop >= length) stop = length - 1;
    }

    if (object.type == PV_STR)
    {
        char* buffer;
        int out = 0;
        int capacity = 0;
        int i;

        if (step > 0 && stop > start)
            capacity = (stop - start + step - 1) / step;
        else if (step < 0 && stop < start)
            capacity = (start - stop + (-step) - 1) / (-step);
        capacity += 1;

        buffer = (char*)py_alloc((unsigned long)capacity);
        if (buffer == 0)
            return py_make_none();

        for (i = start; step > 0 ? i < stop : i > stop; i += step)
        {
            if (i < 0 || i >= length)
                continue;
            buffer[out++] = object.as.s->data[i];
        }

        return py_make_str_len(buffer, out);
    }

    {
        PyValue result = py_make_list();
        int i;

        for (i = start; step > 0 ? i < stop : i > stop; i += step)
        {
            if (i < 0 || i >= length)
                continue;
            py_list_append(result.as.l, object.as.l->items[i]);
        }

        return result;
    }
}

static PyValue py_get_index(PyValue object, PyValue index, int line)
{
    if (object.type == PV_LIST)
    {
        int i;
        if (!py_index_value(object, index, 0, line, &i, object.as.l->len))
            return py_make_none();
        return object.as.l->items[i];
    }

    if (object.type == PV_STR)
    {
        int i;
        if (!py_index_value(object, index, 1, line, &i, object.as.s->len))
            return py_make_none();
        return py_make_str_len(object.as.s->data + i, 1);
    }

    if (object.type == PV_DICT)
    {
        PyValue result = py_dict_get(object.as.d, index);
        if (result.type == PV_NONE)
        {
            char message[192];
            char key[96];
            py_to_string(index, 1, key, sizeof(key));
            snprintf(message, sizeof(message), "key %s not found", key);
            {
                int found = 0;
                for (int i = 0; i < object.as.d->len; i++)
                    if (py_equals(object.as.d->keys[i], index)) { found = 1; break; }
                if (!found)
                {
                    py_raise(line, "KeyError", message);
                    return py_make_none();
                }
            }
        }
        return result;
    }

    py_raise(line, "TypeError", "object is not subscriptable");
    return py_make_none();
}

static int py_set_index(PyValue object, PyValue index, PyValue value, int line)
{
    if (object.type == PV_LIST)
    {
        int i;
        if (!py_index_value(object, index, 0, line, &i, object.as.l->len))
            return 0;
        object.as.l->items[i] = value;
        return 1;
    }

    if (object.type == PV_DICT)
    {
        if (!py_dict_set(object.as.d, index, value))
        {
            py_raise(line, "MemoryError", "could not add dictionary item");
            return 0;
        }
        return 1;
    }

    py_raise(line, "TypeError", "object does not support item assignment");
    return 0;
}

/* ---------------------------------------------------------------------- */
/* Calls                                                                   */
/* ---------------------------------------------------------------------- */

static int py_eval_args(PyNode* node, PyValue* args, int* count, int line)
{
    int n = 0;

    while (node != 0)
    {
        PyValue value;

        if (n >= PY_MAX_CALL_ARGS)
        {
            py_raise(line, "TypeError", "too many arguments");
            return 0;
        }

        value = py_eval_expr(node);
        if (py_signal != PYSIG_NONE)
            return 0;

        args[n++] = value;
        node = node->next;
    }

    *count = n;
    return 1;
}

PyValue py_call_value(PyValue callee, PyValue* args, int nargs, int line)
{
    if (callee.type == PV_BUILTIN)
        return py_builtin_call(callee.as.bi, args, nargs, line);

    if (callee.type == PV_METHOD)
        return py_method_call(callee.as.m->obj, callee.as.m->name,
                              args, nargs, line);

    if (callee.type == PV_FUNC)
    {
        PyFunc* function = callee.as.fn;
        PyFrame* caller = py_frame;
        PyFrame* frame;
        PyNode* param;
        int index;
        PyValue result = py_make_none();

        if (py_call_depth >= PY_MAX_DEPTH)
        {
            py_raise(line, "RecursionError", "maximum recursion depth exceeded");
            return py_make_none();
        }

        if (nargs < function->nparams)
        {
            py_raise(line, "TypeError", "missing required positional argument");
            return py_make_none();
        }

        if (nargs > function->nparams)
        {
            py_raise(line, "TypeError", "too many positional arguments");
            return py_make_none();
        }

        frame = py_frame_new(function->closure);
        if (frame == 0)
        {
            py_raise(line, "MemoryError", "could not create call frame");
            return py_make_none();
        }

        index = 0;
        for (param = function->params; param != 0; param = param->next)
        {
            PyVar* var = (PyVar*)py_alloc(sizeof(PyVar));
            if (var == 0)
            {
                py_raise(line, "MemoryError", "could not bind argument");
                return py_make_none();
            }
            var->name = param->sval;
            var->value = args[index++];
            var->next = frame->vars;
            frame->vars = var;
        }

        py_call_depth++;
        py_frame = frame;
        py_exec_block(function->body);

        if (py_signal == PYSIG_RETURN)
        {
            result = py_return_value;
            py_signal = PYSIG_NONE;
        }

        py_frame = caller;
        py_call_depth--;

        return result;
    }

    if (callee.type == PV_MODULE)
    {
        py_raise(line, "TypeError", "module object is not callable");
        return py_make_none();
    }

    py_raise(line, "TypeError", "object is not callable");
    return py_make_none();
}

/* ---------------------------------------------------------------------- */
/* Expressions                                                             */
/* ---------------------------------------------------------------------- */

static PyValue py_eval_call(PyNode* node)
{
    PyValue callee;
    PyValue args[PY_MAX_CALL_ARGS];
    int nargs = 0;

    callee = py_eval_expr(node->a);
    if (py_signal != PYSIG_NONE)
        return py_make_none();

    if (!py_eval_args(node->body, args, &nargs, node->line))
        return py_make_none();

    return py_call_value(callee, args, nargs, node->line);
}

PyValue py_eval_expr(PyNode* node)
{
    if (node == 0)
        return py_make_none();

    switch (node->type)
    {
        case N_NUM_INT:
            return py_make_int(node->ival);
        case N_NUM_FLOAT:
            return py_make_float(node->fval);
        case N_STR:
            return py_make_str_len(node->sval, node->slen);
        case N_BOOL:
            return py_make_bool((int)node->ival);
        case N_NONE:
            return py_make_none();
        case N_NAME:
        {
            PyValue value;
            if (py_frame_lookup(node->sval, &value))
                return value;
            {
                char message[160];
                snprintf(message, sizeof(message), "name '%s' is not defined",
                         node->sval);
                py_raise(node->line, "NameError", message);
            }
            return py_make_none();
        }
        case N_LIST:
        {
            PyValue list = py_make_list();
            PyNode* item = node->body;
            while (item != 0)
            {
                PyValue value = py_eval_expr(item);
                if (py_signal != PYSIG_NONE)
                    return py_make_none();
                py_list_append(list.as.l, value);
                item = item->next;
            }
            return list;
        }
        case N_DICT:
        {
            PyValue dict = py_make_dict();
            PyNode* key = node->body;
            PyNode* val = node->orelse;
            while (key != 0 && val != 0)
            {
                PyValue k = py_eval_expr(key);
                PyValue v;
                if (py_signal != PYSIG_NONE)
                    return py_make_none();
                v = py_eval_expr(val);
                if (py_signal != PYSIG_NONE)
                    return py_make_none();
                py_dict_set(dict.as.d, k, v);
                key = key->next;
                val = val->next;
            }
            return dict;
        }
        case N_UNARY:
        {
            PyValue value = py_eval_expr(node->a);
            if (py_signal != PYSIG_NONE)
                return py_make_none();

            if (node->op == POP_NOT)
                return py_make_bool(!py_truthy(value));

            if (py_number(value))
            {
                if (node->op == POP_NEG)
                {
                    if (value.type == PV_FLOAT)
                        return py_make_float(-value.as.f);
                    {
                        long long i;
                        py_value_to_int(value, &i);
                        return py_make_int(-i);
                    }
                }
                if (node->op == POP_POS)
                    return value;
            }

            py_raise(node->line, "TypeError", "bad operand type for unary operator");
            return py_make_none();
        }
        case N_BINARY:
        {
            PyValue left;
            PyValue right;

            if (node->op == POP_AND)
            {
                left = py_eval_expr(node->a);
                if (py_signal != PYSIG_NONE)
                    return py_make_none();
                if (!py_truthy(left))
                    return left;
                right = py_eval_expr(node->b);
                return right;
            }

            if (node->op == POP_OR)
            {
                left = py_eval_expr(node->a);
                if (py_signal != PYSIG_NONE)
                    return py_make_none();
                if (py_truthy(left))
                    return left;
                right = py_eval_expr(node->b);
                return right;
            }

            left = py_eval_expr(node->a);
            if (py_signal != PYSIG_NONE)
                return py_make_none();
            right = py_eval_expr(node->b);
            if (py_signal != PYSIG_NONE)
                return py_make_none();

            return py_binary_op(node->op, left, right, node->line);
        }
        case N_IFEXP:
        {
            PyValue condition = py_eval_expr(node->b);
            if (py_signal != PYSIG_NONE)
                return py_make_none();
            return py_eval_expr(py_truthy(condition) ? node->a : node->c);
        }
        case N_CALL:
            return py_eval_call(node);
        case N_ATTR:
        {
            PyValue object = py_eval_expr(node->a);
            if (py_signal != PYSIG_NONE)
                return py_make_none();
            if (object.type == PV_MODULE)
                return py_module_attr(object.as.mod, node->sval, node->line);
            return py_make_method(object, node->sval);
        }
        case N_INDEX:
        {
            PyValue object = py_eval_expr(node->a);
            PyValue index;
            if (py_signal != PYSIG_NONE)
                return py_make_none();
            index = py_eval_expr(node->b);
            if (py_signal != PYSIG_NONE)
                return py_make_none();
            return py_get_index(object, index, node->line);
        }
        case N_SLICE:
        {
            PyValue object = py_eval_expr(node->a);
            if (py_signal != PYSIG_NONE)
                return py_make_none();
            return py_slice_value(object, node->b, node->c, node->d, node->line);
        }
        default:
            py_raise(node->line, "SystemError", "invalid expression node");
            return py_make_none();
    }
}

/* ---------------------------------------------------------------------- */
/* Assignment                                                              */
/* ---------------------------------------------------------------------- */

static int py_assign_target(PyNode* target, PyValue value)
{
    if (target->type == N_LIST)
    {
        PyNode* item = target->body;
        int count = 0;
        int index = 0;

        while (item != 0)
        {
            count++;
            item = item->next;
        }

        if (value.type != PV_LIST)
        {
            py_raise(target->line, "TypeError",
                     "cannot unpack non-sequence value");
            return 0;
        }

        if (value.as.l->len != count)
        {
            py_raise(target->line, "ValueError",
                     value.as.l->len < count ? "not enough values to unpack" :
                                               "too many values to unpack");
            return 0;
        }

        for (item = target->body; item != 0; item = item->next)
        {
            if (!py_assign_target(item, value.as.l->items[index++]))
                return 0;
        }

        return 1;
    }

    if (target->type == N_NAME)
    {
        if (!py_frame_set(target->sval, value))
        {
            py_raise(target->line, "MemoryError", "could not assign variable");
            return 0;
        }
        return 1;
    }

    if (target->type == N_INDEX)
    {
        PyValue object = py_eval_expr(target->a);
        PyValue index;
        if (py_signal != PYSIG_NONE)
            return 0;
        index = py_eval_expr(target->b);
        if (py_signal != PYSIG_NONE)
            return 0;
        return py_set_index(object, index, value, target->line);
    }

    if (target->type == N_SLICE)
    {
        PyValue object = py_eval_expr(target->a);
        PyValue replacement = value;
        if (py_signal != PYSIG_NONE)
            return 0;

        if (object.type != PV_LIST)
        {
            py_raise(target->line, "TypeError", "slice assignment requires a list");
            return 0;
        }

        if (replacement.type != PV_LIST)
        {
            PyValue wrapped = py_make_list();
            py_list_append(wrapped.as.l, replacement);
            replacement = wrapped;
        }

        {
            int step = 1;
            int start = 0;
            int stop = object.as.l->len;

            if (target->d != 0)
            {
                PyValue v = py_eval_expr(target->d);
                long long iv;
                if (py_signal != PYSIG_NONE) return 0;
                py_value_to_int(v, &iv);
                step = (int)iv;
            }
            if (target->b != 0)
            {
                PyValue v = py_eval_expr(target->b);
                long long iv;
                if (py_signal != PYSIG_NONE) return 0;
                py_value_to_int(v, &iv);
                start = (int)iv;
                if (start < 0) start += object.as.l->len;
            }
            if (target->c != 0)
            {
                PyValue v = py_eval_expr(target->c);
                long long iv;
                if (py_signal != PYSIG_NONE) return 0;
                py_value_to_int(v, &iv);
                stop = (int)iv;
                if (stop < 0) stop += object.as.l->len;
            }

            if (step != 1)
            {
                py_raise(target->line, "ValueError", "extended slice assignment is not supported");
                return 0;
            }

            if (start < 0) start = 0;
            if (start > object.as.l->len) start = object.as.l->len;
            if (stop < start) stop = start;
            if (stop > object.as.l->len) stop = object.as.l->len;

            {
                PyList* list = object.as.l;
                int remove = stop - start;
                int delta = replacement.as.l->len - remove;
                int new_len = list->len + delta;
                PyValue* items = (PyValue*)py_alloc((unsigned long)new_len * sizeof(PyValue));
                int out = 0;

                if (items == 0)
                {
                    py_raise(target->line, "MemoryError", "list too large");
                    return 0;
                }

                for (int i = 0; i < start; i++)
                    items[out++] = list->items[i];
                for (int i = 0; i < replacement.as.l->len; i++)
                    items[out++] = replacement.as.l->items[i];
                for (int i = stop; i < list->len; i++)
                    items[out++] = list->items[i];

                list->items = items;
                list->len = new_len;
                list->cap = new_len;
            }
        }
        return 1;
    }

    py_raise(target->line, "SyntaxError", "cannot assign to this expression");
    return 0;
}

static PyValue py_eval_target(PyNode* target)
{
    return py_eval_expr(target);
}

static int py_augmented_op(int op)
{
    switch (op)
    {
        case POP_AADD: return POP_ADD;
        case POP_ASUB: return POP_SUB;
        case POP_AMUL: return POP_MUL;
        case POP_ADIV: return POP_DIV;
        case POP_AFLOORDIV: return POP_FLOORDIV;
        case POP_AMOD: return POP_MOD;
        case POP_APOW: return POP_POW;
        default: return POP_NONE;
    }
}

static int py_exec_stmt(PyNode* node);

static int py_exec_loop_body(PyNode* body)
{
    py_exec_block(body);

    if (py_signal == PYSIG_BREAK || py_signal == PYSIG_CONTINUE)
        return 0;

    return py_signal == PYSIG_NONE;
}

int py_exec_block(PyNode* node)
{
    while (node != 0 && py_signal == PYSIG_NONE)
    {
        if (!py_exec_stmt(node))
            return 0;
        node = node->next;
    }
    return py_signal == PYSIG_NONE;
}

static int py_exec_stmt(PyNode* node)
{
    if (node == 0)
        return 1;

    switch (node->type)
    {
        case N_EXPR:
        {
            PyValue value = py_eval_expr(node->a);
            if (py_signal != PYSIG_NONE)
                return 0;
            if (py_repl_mode && value.type != PV_NONE)
            {
                py_print_value(value, 1);
                putchar_os('\n');
            }
            return 1;
        }
        case N_ASSIGN:
        {
            PyValue value = py_eval_expr(node->b);
            if (py_signal != PYSIG_NONE)
                return 0;
            return py_assign_target(node->a, value);
        }
        case N_AUGASSIGN:
        {
            PyValue old = py_eval_target(node->a);
            PyValue right;
            PyValue value;
            if (py_signal != PYSIG_NONE)
                return 0;
            right = py_eval_expr(node->b);
            if (py_signal != PYSIG_NONE)
                return 0;
            value = py_binary_op(py_augmented_op(node->op), old, right, node->line);
            if (py_signal != PYSIG_NONE)
                return 0;
            return py_assign_target(node->a, value);
        }
        case N_IF:
        {
            PyValue condition = py_eval_expr(node->a);
            if (py_signal != PYSIG_NONE)
                return 0;
            if (py_truthy(condition))
                return py_exec_block(node->body);
            if (node->orelse != 0)
                return py_exec_stmt(node->orelse);
            return 1;
        }
        case N_WHILE:
        {
            unsigned long iterations = 0;
            int broke = 0;

            for (;;)
            {
                PyValue condition;
                if (!py_check_runtime(node->line))
                    return 0;

                condition = py_eval_expr(node->a);
                if (py_signal != PYSIG_NONE)
                    return 0;
                if (!py_truthy(condition))
                    break;

                if (++iterations > PY_MAX_LOOP)
                {
                    py_raise(node->line, "RuntimeError", "loop iteration limit exceeded");
                    return 0;
                }

                if (!py_exec_loop_body(node->body))
                {
                    if (py_signal == PYSIG_BREAK)
                    {
                        py_signal = PYSIG_NONE;
                        broke = 1;
                        break;
                    }
                    if (py_signal == PYSIG_CONTINUE)
                    {
                        py_signal = PYSIG_NONE;
                        continue;
                    }
                    return 0;
                }
            }

            if (!broke && node->orelse != 0)
                return py_exec_block(node->orelse);
            return 1;
        }
        case N_FOR:
        {
            PyValue iterable = py_eval_expr(node->a);
            PyValue* items = 0;
            int count = 0;
            int broke = 0;

            if (py_signal != PYSIG_NONE)
                return 0;

            if (iterable.type == PV_LIST)
            {
                items = iterable.as.l->items;
                count = iterable.as.l->len;
            }
            else if (iterable.type == PV_STR)
            {
                count = iterable.as.s->len;
                items = (PyValue*)py_alloc((unsigned long)count * sizeof(PyValue));
                if (items == 0 && count > 0)
                {
                    py_raise(node->line, "MemoryError", "for-loop allocation failed");
                    return 0;
                }
                for (int i = 0; i < count; i++)
                    items[i] = py_make_str_len(iterable.as.s->data + i, 1);
            }
            else if (iterable.type == PV_DICT)
            {
                items = iterable.as.d->keys;
                count = iterable.as.d->len;
            }
            else
            {
                py_raise(node->line, "TypeError", "object is not iterable");
                return 0;
            }

            for (int i = 0; i < count; i++)
            {
                if (!py_check_runtime(node->line))
                    return 0;

                if (!py_assign_target(node->target, items[i]))
                {
                    if (py_signal == PYSIG_NONE)
                        py_raise(node->line, "MemoryError",
                                 "could not bind loop variable");
                    return 0;
                }

                if (!py_exec_loop_body(node->body))
                {
                    if (py_signal == PYSIG_BREAK)
                    {
                        py_signal = PYSIG_NONE;
                        broke = 1;
                        break;
                    }
                    if (py_signal == PYSIG_CONTINUE)
                    {
                        py_signal = PYSIG_NONE;
                        continue;
                    }
                    return 0;
                }
            }

            if (!broke && node->orelse != 0)
                return py_exec_block(node->orelse);
            return 1;
        }
        case N_DEF:
        {
            PyFunc* function = (PyFunc*)py_alloc(sizeof(PyFunc));
            if (function == 0)
            {
                py_raise(node->line, "MemoryError", "could not create function");
                return 0;
            }
            function->name = node->sval;
            function->params = node->params;
            function->nparams = node->nparams;
            function->body = node->body;
            function->closure = py_frame;
            if (!py_frame_set(node->sval, py_make_func(function)))
            {
                py_raise(node->line, "MemoryError", "could not bind function");
                return 0;
            }
            return 1;
        }
        case N_RETURN:
        {
            if (node->a != 0)
            {
                py_return_value = py_eval_expr(node->a);
                if (py_signal != PYSIG_NONE)
                    return 0;
            }
            else py_return_value = py_make_none();
            py_signal = PYSIG_RETURN;
            return 1;
        }
        case N_BREAK:
            py_signal = PYSIG_BREAK;
            return 1;
        case N_CONTINUE:
            py_signal = PYSIG_CONTINUE;
            return 1;
        case N_PASS:
            return 1;
        case N_GLOBAL:
        {
            if (py_frame != 0)
            {
                for (int i = 0; i < node->nnames; i++)
                {
                    if (py_frame->nglobals < PY_MAX_NAMES)
                        py_frame->globals[py_frame->nglobals++] = node->names[i];
                }
            }
            return 1;
        }
        case N_IMPORT:
        {
            PyValue module;
            if (!py_import_module(node->sval, &module))
            {
                char message[160];
                snprintf(message, sizeof(message), "no module named '%s'",
                         node->sval);
                py_raise(node->line, "ImportError", message);
                return 0;
            }
            py_frame_set(node->sval, module);
            return 1;
        }
        case N_FROM_IMPORT:
        {
            PyValue module;
            if (!py_import_module(node->sval, &module))
            {
                char message[160];
                snprintf(message, sizeof(message), "no module named '%s'",
                         node->sval);
                py_raise(node->line, "ImportError", message);
                return 0;
            }

            for (int i = 0; i < node->nnames; i++)
            {
                if (py_streq(node->names[i], "*"))
                {
                    const char* names[] = {
                        "pi", "e", "sqrt", "floor", "ceil", "fabs", "pow",
                        "sin", "cos", "tan", "hypot", "radians", "degrees",
                        "random", "randint", "choice", "seed", "shuffle",
                        "time", "sleep", "getcwd", "listdir", "remove",
                        "rename", "mkdir", "version", "platform", "argv",
                        "exit", 0
                    };
                    for (int k = 0; names[k] != 0; k++)
                    {
                        PyValue attr = py_module_attr(module.as.mod, names[k],
                                                      node->line);
                        if (py_signal != PYSIG_NONE)
                        {
                            py_signal = PYSIG_NONE;
                            py_had_error = 0;
                            continue;
                        }
                        if (attr.type != PV_NONE)
                            py_frame_set(names[k], attr);
                    }
                }
                else
                {
                    PyValue attr = py_module_attr(module.as.mod, node->names[i],
                                                  node->line);
                    if (py_signal != PYSIG_NONE)
                        return 0;
                    py_frame_set(node->names[i], attr);
                }
            }
            return 1;
        }
        default:
            py_raise(node->line, "SystemError", "invalid statement node");
            return 0;
    }
}

int py_execute_repl_line(const char* source, int len)
{
    PyNode* program;
    char error[PY_ERROR_MAX];

    py_repl_mode = 1;
    program = py_parse(source, len, error, sizeof(error));
    if (program == 0)
    {
        set_color(TERM_COLOR_LIGHT_RED);
        print("SyntaxError: ");
        print(error);
        putchar_os('\n');
        set_color(TERM_COLOR_LIGHT_GRAY);
        return 0;
    }

    py_execute(program, 1);
    py_repl_mode = 0;
    return !py_had_error;
}
