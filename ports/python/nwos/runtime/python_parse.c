#include "python_internal.h"

/* ---------------------------------------------------------------------- */
/* Arena                                                                   */
/* ---------------------------------------------------------------------- */

unsigned char* py_arena = 0;
unsigned long py_arena_size = 0;
unsigned long py_arena_used = 0;
int py_arena_heap = 0;

static unsigned char py_fallback_arena[PY_ARENA_MIN];

static void py_zero(void* ptr, unsigned long size)
{
    unsigned char* p = (unsigned char*)ptr;
    for (unsigned long i = 0; i < size; i++)
        p[i] = 0;
}

int py_strlen(const char* text)
{
    int n = 0;
    if (text == 0) return 0;
    while (text[n] != '\0') n++;
    return n;
}

int py_streq(const char* a, const char* b)
{
    while (*a && *a == *b)
    {
        a++;
        b++;
    }
    return *a == *b;
}

void py_arena_init(void)
{
    unsigned long want = PY_ARENA_DEFAULT;

    py_arena_used = 0;
    py_arena_size = 0;
    py_arena_heap = 0;
    py_arena = 0;

    while (want >= PY_ARENA_MIN)
    {
        void* mem = fs_mem_alloc(want);
        if (mem != 0)
        {
            py_arena = (unsigned char*)mem;
            py_arena_size = want;
            py_arena_heap = 1;
            return;
        }
        want /= 2;
    }

    py_arena = py_fallback_arena;
    py_arena_size = sizeof(py_fallback_arena);
    py_arena_heap = 0;
}

void py_arena_release(void)
{
    if (py_arena_heap && py_arena != 0)
        fs_mem_free(py_arena, py_arena_size);
    py_arena = 0;
    py_arena_size = 0;
    py_arena_used = 0;
    py_arena_heap = 0;
}

void* py_alloc(unsigned long size)
{
    unsigned long aligned;
    void* result;

    if (py_arena == 0 || size == 0)
        return 0;

    aligned = (py_arena_used + 15ul) & ~15ul;

    if (aligned > py_arena_size || size > py_arena_size - aligned)
        return 0;

    result = py_arena + aligned;
    py_arena_used = aligned + size;
    py_zero(result, size);
    return result;
}

char* py_strndup(const char* text, int len)
{
    char* copy;

    if (text == 0 || len < 0)
        return 0;

    copy = (char*)py_alloc((unsigned long)len + 1ul);
    if (copy == 0)
        return 0;

    for (int i = 0; i < len; i++)
        copy[i] = text[i];
    copy[len] = '\0';
    return copy;
}

PyNode* py_node(PyNodeType type, int line)
{
    PyNode* node = (PyNode*)py_alloc(sizeof(PyNode));
    if (node == 0)
        return 0;
    node->type = type;
    node->line = line;
    return node;
}

/* ---------------------------------------------------------------------- */
/* Tokenizer                                                               */
/* ---------------------------------------------------------------------- */

enum {
    TK_EOF = 0,
    TK_NAME,
    TK_INT,
    TK_FLOAT,
    TK_STR,
    TK_OP
};

typedef struct {
    int type;
    int line;
    char op[5];
    char name[64];
    long long ival;
    double fval;
    char str[PY_TOKEN_STR_MAX];
    int slen;
} Tok;

typedef struct {
    const char* src;
    int len;
    int pos;
    int lineno;
    int has_line;
    int indent;
    int stmt_line;
    char line[PY_LINE_MAX];
    int line_len;
    int tok_pos;
    Tok cur;
    int has_cur;
    int failed;
    char error[PY_ERROR_MAX];
} Parser;

int snprintf(char* buffer, unsigned long capacity, const char* format, ...);

static int py_is_alpha(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int py_is_digit(int c)
{
    return c >= '0' && c <= '9';
}

static int py_is_alnum(int c)
{
    return py_is_alpha(c) || py_is_digit(c);
}

static int py_hex_value(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void py_parser_error(Parser* p, const char* message)
{
    if (p->failed)
        return;
    p->failed = 1;
    snprintf(p->error, (unsigned long)sizeof(p->error),
             "line %d: %s", p->stmt_line, message);
}

static int py_depth_scan(const char* text, int len)
{
    int depth = 0;
    int quote = 0;
    int escape = 0;

    for (int i = 0; i < len; i++)
    {
        char c = text[i];
        if (quote != 0)
        {
            if (escape) { escape = 0; continue; }
            if (c == '\\') { escape = 1; continue; }
            if (c == quote) quote = 0;
            continue;
        }
        if (c == '#') break;
        if (c == '"' || c == '\'') { quote = c; continue; }
        if (c == '(' || c == '[' || c == '{') depth++;
        else if (c == ')' || c == ']' || c == '}') depth--;
    }
    return depth;
}

static void py_read_physical_line(Parser* p, int* start, int* end)
{
    *start = p->pos;
    while (p->pos < p->len && p->src[p->pos] != '\n')
        p->pos++;
    *end = p->pos;
    if (p->pos < p->len && p->src[p->pos] == '\n')
        p->pos++;
    while (*end > *start && p->src[*end - 1] == '\r')
        (*end)--;
    p->lineno++;
}

static void py_next_line(Parser* p)
{
    p->has_line = 0;

    while (p->pos < p->len)
    {
        int start;
        int end;
        int first_lineno;
        int content;
        int indent = 0;
        int out = 0;
        int depth = 0;
        int first = 1;

        py_read_physical_line(p, &start, &end);
        first_lineno = p->lineno;

        content = start;
        while (content < end && (p->src[content] == ' ' || p->src[content] == '\t'))
        {
            indent += (p->src[content] == '\t') ? 4 : 1;
            content++;
        }

        for (;;)
        {
            int j = first ? content : start;

            if (!first)
            {
                while (j < end && (p->src[j] == ' ' || p->src[j] == '\t'))
                    j++;
                if (out > 0 && j < end && out < PY_LINE_MAX - 1)
                    p->line[out++] = ' ';
            }

            while (j < end && out < PY_LINE_MAX - 1)
                p->line[out++] = p->src[j++];

            depth = py_depth_scan(p->line, out);

            {
                int k = out - 1;
                int backslash = 0;
                while (k >= 0 && (p->line[k] == ' ' || p->line[k] == '\t')) k--;
                if (k >= 0 && p->line[k] == '\\' && k == out - 1)
                    backslash = 1;
                if (k >= 0 && p->line[k] == '\\')
                {
                    int only = 1;
                    for (int m = k + 1; m < out; m++)
                        if (p->line[m] != ' ' && p->line[m] != '\t') only = 0;
                    if (only) backslash = 1;
                }
                if (backslash)
                    out = k;
            }

            if ((depth > 0 || (out > 0 && p->line[out - 1] == '\\')) && p->pos < p->len)
            {
                py_read_physical_line(p, &start, &end);
                first = 0;
                continue;
            }
            break;
        }

        p->line[out] = '\0';
        p->line_len = out;
        p->stmt_line = first_lineno;

        {
            int t = 0;
            while (t < out && (p->line[t] == ' ' || p->line[t] == '\t')) t++;
            if (t >= out || p->line[t] == '#')
                continue;
        }

        p->indent = indent;
        p->tok_pos = 0;
        p->has_cur = 0;
        p->has_line = 1;
        return;
    }
}

static int py_match(Parser* p, const char* text)
{
    int n = py_strlen(text);
    if (p->tok_pos + n > p->line_len)
        return 0;
    for (int i = 0; i < n; i++)
        if (p->line[p->tok_pos + i] != text[i])
            return 0;
    p->tok_pos += n;
    return 1;
}

static void py_token_string(Parser* p, Tok* t)
{
    char quote = p->line[p->tok_pos++];
    int out = 0;

    t->type = TK_STR;

    while (p->tok_pos < p->line_len)
    {
        char c = p->line[p->tok_pos++];
        if (c == quote)
        {
            t->str[out] = '\0';
            t->slen = out;
            return;
        }
        if (c == '\\' && p->tok_pos < p->line_len)
        {
            char e = p->line[p->tok_pos++];
            if (e == 'n') c = '\n';
            else if (e == 't') c = '\t';
            else if (e == 'r') c = '\r';
            else if (e == '0') c = '\0';
            else if (e == 'a') c = '\a';
            else if (e == 'b') c = '\b';
            else if (e == 'f') c = '\f';
            else if (e == 'v') c = '\v';
            else if (e == '\\') c = '\\';
            else if (e == '\'') c = '\'';
            else if (e == '"') c = '"';
            else if (e == 'x')
            {
                int h1 = py_hex_value(p->line[p->tok_pos]);
                int h2 = py_hex_value(p->line[p->tok_pos + 1]);
                if (h1 >= 0 && h2 >= 0)
                {
                    c = (char)((h1 << 4) | h2);
                    p->tok_pos += 2;
                }
                else c = 'x';
            }
            else c = e;
        }
        if (out < PY_TOKEN_STR_MAX - 1)
            t->str[out++] = c;
    }

    py_parser_error(p, "unterminated string literal");
    t->str[0] = '\0';
    t->slen = 0;
}

static double py_atof_range(const char* text, int len)
{
    int i = 0;
    int sign = 1;
    double value = 0.0;
    double scale = 0.1;
    int exponent = 0;
    int exp_sign = 1;

    while (i < len && (text[i] == ' ' || text[i] == '\t')) i++;
    if (i < len && (text[i] == '+' || text[i] == '-'))
    {
        if (text[i] == '-') sign = -1;
        i++;
    }
    while (i < len && py_is_digit(text[i]))
    {
        value = value * 10.0 + (text[i] - '0');
        i++;
    }
    if (i < len && text[i] == '.')
    {
        i++;
        while (i < len && py_is_digit(text[i]))
        {
            value += (text[i] - '0') * scale;
            scale *= 0.1;
            i++;
        }
    }
    if (i < len && (text[i] == 'e' || text[i] == 'E'))
    {
        i++;
        if (i < len && (text[i] == '+' || text[i] == '-'))
        {
            if (text[i] == '-') exp_sign = -1;
            i++;
        }
        while (i < len && py_is_digit(text[i]))
        {
            exponent = exponent * 10 + (text[i] - '0');
            i++;
        }
    }
    while (exponent-- > 0)
    {
        if (exp_sign > 0) value *= 10.0;
        else value /= 10.0;
    }
    return sign * value;
}

static long long py_atoi_range(const char* text, int len, int base)
{
    long long value = 0;
    int i = 0;
    int sign = 1;

    if (i < len && (text[i] == '+' || text[i] == '-'))
    {
        if (text[i] == '-') sign = -1;
        i++;
    }
    for (; i < len; i++)
    {
        int d = py_hex_value(text[i]);
        if (d < 0 || d >= base) break;
        value = value * base + d;
    }
    return sign * value;
}

static void py_token_number(Parser* p, Tok* t)
{
    int start = p->tok_pos;
    int is_float = 0;

    if (p->line[p->tok_pos] == '0' &&
        (p->line[p->tok_pos + 1] == 'x' || p->line[p->tok_pos + 1] == 'X'))
    {
        p->tok_pos += 2;
        while (p->tok_pos < p->line_len && py_hex_value(p->line[p->tok_pos]) >= 0)
            p->tok_pos++;
        t->type = TK_INT;
        t->ival = py_atoi_range(p->line + start + 2,
                                p->tok_pos - start - 2, 16);
        return;
    }
    if (p->line[p->tok_pos] == '0' &&
        (p->line[p->tok_pos + 1] == 'b' || p->line[p->tok_pos + 1] == 'B'))
    {
        p->tok_pos += 2;
        while (p->tok_pos < p->line_len && (p->line[p->tok_pos] == '0' || p->line[p->tok_pos] == '1'))
            p->tok_pos++;
        t->type = TK_INT;
        t->ival = py_atoi_range(p->line + start + 2,
                                p->tok_pos - start - 2, 2);
        return;
    }

    while (p->tok_pos < p->line_len && py_is_digit(p->line[p->tok_pos]))
        p->tok_pos++;

    if (p->tok_pos < p->line_len && p->line[p->tok_pos] == '.' &&
        p->tok_pos + 1 < p->line_len && py_is_digit(p->line[p->tok_pos + 1]))
    {
        is_float = 1;
        p->tok_pos++;
        while (p->tok_pos < p->line_len && py_is_digit(p->line[p->tok_pos]))
            p->tok_pos++;
    }

    if (p->tok_pos < p->line_len &&
        (p->line[p->tok_pos] == 'e' || p->line[p->tok_pos] == 'E'))
    {
        int save = p->tok_pos;
        p->tok_pos++;
        if (p->tok_pos < p->line_len &&
            (p->line[p->tok_pos] == '+' || p->line[p->tok_pos] == '-'))
            p->tok_pos++;
        if (p->tok_pos < p->line_len && py_is_digit(p->line[p->tok_pos]))
        {
            is_float = 1;
            while (p->tok_pos < p->line_len && py_is_digit(p->line[p->tok_pos]))
                p->tok_pos++;
        }
        else p->tok_pos = save;
    }

    if (is_float)
    {
        t->type = TK_FLOAT;
        t->fval = py_atof_range(p->line + start, p->tok_pos - start);
    }
    else
    {
        t->type = TK_INT;
        t->ival = py_atoi_range(p->line + start, p->tok_pos - start, 10);
    }
}

static void py_tok_next(Parser* p, Tok* t)
{
    char c;

    py_zero(t, sizeof(Tok));
    t->line = p->stmt_line;

    while (p->tok_pos < p->line_len &&
           (p->line[p->tok_pos] == ' ' || p->line[p->tok_pos] == '\t'))
        p->tok_pos++;

    if (p->tok_pos >= p->line_len || p->line[p->tok_pos] == '#')
    {
        t->type = TK_EOF;
        return;
    }

    c = p->line[p->tok_pos];

    if (py_is_alpha(c))
    {
        int out = 0;
        t->type = TK_NAME;
        while (p->tok_pos < p->line_len && py_is_alnum(p->line[p->tok_pos]))
        {
            if (out < (int)sizeof(t->name) - 1)
                t->name[out++] = p->line[p->tok_pos];
            p->tok_pos++;
        }
        t->name[out] = '\0';
        return;
    }

    if (py_is_digit(c))
    {
        py_token_number(p, t);
        return;
    }

    if (c == '"' || c == '\'')
    {
        py_token_string(p, t);
        return;
    }

    {
        static const char* two_plus[] = {
            "**=", "//=", "**", "//", "==", "!=", "<=", ">=",
            "+=", "-=", "*=", "/=", "%=", 0
        };
        for (int i = 0; two_plus[i] != 0; i++)
        {
            if (py_match(p, two_plus[i]))
            {
                t->type = TK_OP;
                for (int k = 0; two_plus[i][k] != '\0' && k < 4; k++)
                    t->op[k] = two_plus[i][k];
                t->op[4] = '\0';
                return;
            }
        }
    }

    {
        static const char singles[] = "+-*/%<>=()[]{},:.!&|^~";
        for (int i = 0; singles[i] != '\0'; i++)
        {
            if (c == singles[i])
            {
                p->tok_pos++;
                t->type = TK_OP;
                t->op[0] = c;
                t->op[1] = '\0';
                return;
            }
        }
    }

    py_parser_error(p, "unexpected character");
    p->tok_pos++;
    t->type = TK_EOF;
}

static Tok* py_peek(Parser* p)
{
    if (!p->has_cur)
    {
        py_tok_next(p, &p->cur);
        p->has_cur = 1;
    }
    return &p->cur;
}

static void py_take(Parser* p, Tok* out)
{
    *out = *py_peek(p);
    p->has_cur = 0;
}

static int py_is_op(Parser* p, const char* op)
{
    Tok* t = py_peek(p);
    return t->type == TK_OP && py_streq(t->op, op);
}

static int py_is_name(Parser* p, const char* name)
{
    Tok* t = py_peek(p);
    return t->type == TK_NAME && py_streq(t->name, name);
}

static int py_expect_op(Parser* p, const char* op)
{
    Tok t;
    if (!py_is_op(p, op))
    {
        py_parser_error(p, "expected operator");
        return 0;
    }
    py_take(p, &t);
    return 1;
}

static int py_expect_name(Parser* p, char* out, int cap)
{
    Tok t;
    if (py_peek(p)->type != TK_NAME)
    {
        py_parser_error(p, "expected name");
        return 0;
    }
    py_take(p, &t);
    if (cap > 0)
    {
        int i = 0;
        while (t.name[i] != '\0' && i < cap - 1)
        {
            out[i] = t.name[i];
            i++;
        }
        out[i] = '\0';
    }
    return 1;
}

static int py_end_line(Parser* p)
{
    if (py_peek(p)->type != TK_EOF)
    {
        py_parser_error(p, "unexpected token at end of line");
        return 0;
    }
    return 1;
}

static int py_line_keyword(Parser* p, const char* keyword)
{
    if (!p->has_line)
        return 0;
    return py_is_name(p, keyword);
}

/* ---------------------------------------------------------------------- */
/* Expressions                                                             */
/* ---------------------------------------------------------------------- */

static PyNode* py_parse_expr(Parser* p);
static PyNode* py_parse_expr_list(Parser* p);
static PyNode* py_parse_or(Parser* p);

static PyNode* py_parse_atom(Parser* p)
{
    Tok t;
    Tok* peek = py_peek(p);
    PyNode* node;

    if (peek->type == TK_INT)
    {
        py_take(p, &t);
        node = py_node(N_NUM_INT, t.line);
        if (node == 0) return 0;
        node->ival = t.ival;
        return node;
    }

    if (peek->type == TK_FLOAT)
    {
        py_take(p, &t);
        node = py_node(N_NUM_FLOAT, t.line);
        if (node == 0) return 0;
        node->fval = t.fval;
        return node;
    }

    if (peek->type == TK_STR)
    {
        py_take(p, &t);
        node = py_node(N_STR, t.line);
        if (node == 0) return 0;
        node->sval = py_strndup(t.str, t.slen);
        node->slen = t.slen;
        if (node->sval == 0 && t.slen > 0) return 0;
        return node;
    }

    if (peek->type == TK_NAME)
    {
        if (py_streq(peek->name, "True") || py_streq(peek->name, "False"))
        {
            int value = py_streq(peek->name, "True");
            py_take(p, &t);
            node = py_node(N_BOOL, t.line);
            if (node == 0) return 0;
            node->ival = value;
            return node;
        }
        if (py_streq(peek->name, "None"))
        {
            py_take(p, &t);
            return py_node(N_NONE, t.line);
        }
        py_take(p, &t);
        node = py_node(N_NAME, t.line);
        if (node == 0) return 0;
        node->sval = py_strndup(t.name, py_strlen(t.name));
        return node;
    }

    if (py_is_op(p, "("))
    {
        PyNode* first;
        int count = 0;
        Tok n;

        py_take(p, &n);
        if (py_is_op(p, ")"))
        {
            py_take(p, &n);
            return py_node(N_LIST, n.line);
        }

        first = py_parse_expr(p);
        if (first == 0) return 0;
        count = 1;

        while (py_is_op(p, ","))
        {
            PyNode* item;
            py_take(p, &n);
            if (py_is_op(p, ")"))
                break;
            item = py_parse_expr(p);
            if (item == 0) return 0;
            item->next = 0;
            {
                PyNode* tail = first;
                while (tail->next) tail = tail->next;
                tail->next = item;
            }
            count++;
        }

        if (!py_expect_op(p, ")")) return 0;

        if (count == 1)
            return first;

        {
            PyNode* list = py_node(N_LIST, first->line);
            if (list == 0) return 0;
            list->body = first;
            return list;
        }
    }

    if (py_is_op(p, "["))
    {
        PyNode* head = 0;
        PyNode* tail = 0;
        Tok n;
        int line = py_peek(p)->line;

        py_take(p, &n);
        while (!py_is_op(p, "]"))
        {
            PyNode* item = py_parse_expr(p);
            if (item == 0) return 0;
            item->next = 0;
            if (head == 0) head = item;
            else tail->next = item;
            tail = item;

            if (py_is_op(p, ","))
            {
                py_take(p, &n);
                if (py_is_op(p, "]"))
                    break;
            }
            else break;
        }
        if (!py_expect_op(p, "]")) return 0;
        node = py_node(N_LIST, line);
        if (node == 0) return 0;
        node->body = head;
        return node;
    }

    if (py_is_op(p, "{"))
    {
        PyNode* keys = 0;
        PyNode* vals = 0;
        PyNode* key_tail = 0;
        PyNode* val_tail = 0;
        Tok n;
        int line = py_peek(p)->line;

        py_take(p, &n);
        while (!py_is_op(p, "}"))
        {
            PyNode* key = py_parse_expr(p);
            PyNode* val;
            if (key == 0) return 0;
            if (!py_expect_op(p, ":")) return 0;
            val = py_parse_expr(p);
            if (val == 0) return 0;
            key->next = 0;
            val->next = 0;
            if (keys == 0) { keys = key; key_tail = key; }
            else { key_tail->next = key; key_tail = key; }
            if (vals == 0) { vals = val; val_tail = val; }
            else { val_tail->next = val; val_tail = val; }

            if (py_is_op(p, ","))
            {
                py_take(p, &n);
                if (py_is_op(p, "}"))
                    break;
            }
            else break;
        }
        if (!py_expect_op(p, "}")) return 0;
        node = py_node(N_DICT, line);
        if (node == 0) return 0;
        node->body = keys;
        node->orelse = vals;
        return node;
    }

    py_parser_error(p, "expected expression");
    return 0;
}

static PyNode* py_parse_postfix(Parser* p)
{
    PyNode* base = py_parse_atom(p);
    Tok t;

    if (base == 0)
        return 0;

    for (;;)
    {
        if (py_is_op(p, "("))
        {
            PyNode* args = 0;
            PyNode* tail = 0;
            int count = 0;
            PyNode* call;

            py_take(p, &t);
            while (!py_is_op(p, ")"))
            {
                PyNode* arg;

                if (py_peek(p)->type == TK_NAME)
                {
                    Tok* a = py_peek(p);
                    int save_pos = p->tok_pos;
                    Tok saved_cur = p->cur;
                    int saved_has = p->has_cur;
                    Tok name_tok = *a;
                    py_take(p, &t);
                    if (py_is_op(p, "="))
                    {
                        py_take(p, &t);
                        arg = py_parse_expr(p);
                    }
                    else
                    {
                        p->tok_pos = save_pos;
                        p->cur = saved_cur;
                        p->has_cur = saved_has;
                        (void)name_tok;
                        arg = py_parse_expr(p);
                    }
                }
                else arg = py_parse_expr(p);

                if (arg == 0) return 0;
                arg->next = 0;
                if (args == 0) args = arg;
                else tail->next = arg;
                tail = arg;
                count++;

                if (py_is_op(p, ","))
                {
                    py_take(p, &t);
                    if (py_is_op(p, ")"))
                        break;
                }
                else break;
            }
            if (!py_expect_op(p, ")")) return 0;

            call = py_node(N_CALL, base->line);
            if (call == 0) return 0;
            call->a = base;
            call->body = args;
            call->nparams = count;
            base = call;
            continue;
        }

        if (py_is_op(p, "["))
        {
            PyNode* start_expr = 0;
            PyNode* stop_expr = 0;
            PyNode* step_expr = 0;
            PyNode* index;
            int line = base->line;

            py_take(p, &t);

            if (!py_is_op(p, ":"))
            {
                start_expr = py_parse_expr(p);
                if (start_expr == 0) return 0;
            }

            if (py_is_op(p, ":"))
            {
                py_take(p, &t);
                if (!py_is_op(p, "]") && !py_is_op(p, ":"))
                {
                    stop_expr = py_parse_expr(p);
                    if (stop_expr == 0) return 0;
                }
                if (py_is_op(p, ":"))
                {
                    py_take(p, &t);
                    if (!py_is_op(p, "]"))
                    {
                        step_expr = py_parse_expr(p);
                        if (step_expr == 0) return 0;
                    }
                }
                if (!py_expect_op(p, "]")) return 0;
                index = py_node(N_SLICE, line);
                if (index == 0) return 0;
                index->a = base;
                index->b = start_expr;
                index->c = stop_expr;
                index->d = step_expr;
                base = index;
                continue;
            }

            if (!py_expect_op(p, "]")) return 0;
            index = py_node(N_INDEX, line);
            if (index == 0) return 0;
            index->a = base;
            index->b = start_expr;
            base = index;
            continue;
        }

        if (py_is_op(p, "."))
        {
            PyNode* attr;
            py_take(p, &t);
            attr = py_node(N_ATTR, base->line);
            if (attr == 0) return 0;
            attr->a = base;
            {
                char name[64];
                if (!py_expect_name(p, name, sizeof(name))) return 0;
                attr->sval = py_strndup(name, py_strlen(name));
            }
            base = attr;
            continue;
        }

        break;
    }

    return base;
}

static PyNode* py_parse_unary(Parser* p)
{
    Tok t;
    PyNode* node;
    int op = POP_NONE;

    if (py_is_name(p, "not")) op = POP_NOT;
    else if (py_is_op(p, "-")) op = POP_NEG;
    else if (py_is_op(p, "+")) op = POP_POS;

    if (op != POP_NONE)
    {
        py_take(p, &t);
        node = py_node(N_UNARY, t.line);
        if (node == 0) return 0;
        node->op = op;
        node->a = py_parse_unary(p);
        return node;
    }

    return py_parse_postfix(p);
}

static PyNode* py_parse_power(Parser* p)
{
    PyNode* left = py_parse_unary(p);
    Tok t;

    if (left == 0) return 0;

    if (py_is_op(p, "**"))
    {
        PyNode* node;
        py_take(p, &t);
        node = py_node(N_BINARY, left->line);
        if (node == 0) return 0;
        node->op = POP_POW;
        node->a = left;
        node->b = py_parse_unary(p);
        return node;
    }

    return left;
}

static PyNode* py_parse_term(Parser* p)
{
    PyNode* left = py_parse_power(p);
    Tok t;

    if (left == 0) return 0;

    while (py_is_op(p, "*") || py_is_op(p, "/") ||
           py_is_op(p, "//") || py_is_op(p, "%"))
    {
        PyNode* node;
        int op = POP_MUL;
        py_take(p, &t);
        if (py_streq(t.op, "/")) op = POP_DIV;
        else if (py_streq(t.op, "//")) op = POP_FLOORDIV;
        else if (py_streq(t.op, "%")) op = POP_MOD;

        node = py_node(N_BINARY, left->line);
        if (node == 0) return 0;
        node->op = op;
        node->a = left;
        node->b = py_parse_power(p);
        left = node;
    }

    return left;
}

static PyNode* py_parse_arith(Parser* p)
{
    PyNode* left = py_parse_term(p);
    Tok t;

    if (left == 0) return 0;

    while (py_is_op(p, "+") || py_is_op(p, "-"))
    {
        PyNode* node;
        py_take(p, &t);
        node = py_node(N_BINARY, left->line);
        if (node == 0) return 0;
        node->op = py_streq(t.op, "+") ? POP_ADD : POP_SUB;
        node->a = left;
        node->b = py_parse_term(p);
        left = node;
    }

    return left;
}

static PyNode* py_parse_compare(Parser* p)
{
    PyNode* left = py_parse_arith(p);
    Tok t;

    if (left == 0) return 0;

    for (;;)
    {
        int op = POP_NONE;

        if (py_is_op(p, "<")) op = POP_LT;
        else if (py_is_op(p, "<=")) op = POP_LE;
        else if (py_is_op(p, ">")) op = POP_GT;
        else if (py_is_op(p, ">=")) op = POP_GE;
        else if (py_is_op(p, "==")) op = POP_EQ;
        else if (py_is_op(p, "!=")) op = POP_NE;
        else if (py_is_name(p, "in")) op = POP_IN;
        else if (py_is_name(p, "is"))
        {
            py_take(p, &t);
            op = POP_IS;
            if (py_is_name(p, "not"))
            {
                py_take(p, &t);
                op = POP_ISNOT;
            }
        }
        else if (py_is_name(p, "not"))
        {
            int save_pos = p->tok_pos;
            Tok saved_cur = p->cur;
            int saved_has = p->has_cur;
            py_take(p, &t);
            if (py_is_name(p, "in"))
            {
                py_take(p, &t);
                op = POP_NOTIN;
            }
            else
            {
                p->tok_pos = save_pos;
                p->cur = saved_cur;
                p->has_cur = saved_has;
            }
        }

        if (op == POP_NONE)
            break;

        if (op != POP_NOTIN && op != POP_IS && op != POP_ISNOT)
            py_take(p, &t);

        {
            PyNode* node = py_node(N_BINARY, left->line);
            if (node == 0) return 0;
            node->op = op;
            node->a = left;
            node->b = py_parse_arith(p);
            left = node;
        }
    }

    return left;
}

static PyNode* py_parse_and(Parser* p)
{
    PyNode* left = py_parse_compare(p);
    Tok t;

    if (left == 0) return 0;

    while (py_is_name(p, "and"))
    {
        PyNode* node;
        py_take(p, &t);
        node = py_node(N_BINARY, left->line);
        if (node == 0) return 0;
        node->op = POP_AND;
        node->a = left;
        node->b = py_parse_compare(p);
        left = node;
    }

    return left;
}

static PyNode* py_parse_or(Parser* p)
{
    PyNode* left = py_parse_and(p);
    Tok t;

    if (left == 0) return 0;

    while (py_is_name(p, "or"))
    {
        PyNode* node;
        py_take(p, &t);
        node = py_node(N_BINARY, left->line);
        if (node == 0) return 0;
        node->op = POP_OR;
        node->a = left;
        node->b = py_parse_and(p);
        left = node;
    }

    return left;
}

static PyNode* py_parse_expr(Parser* p)
{
    PyNode* value = py_parse_or(p);
    Tok t;

    if (value == 0)
        return 0;

    /* Conditional expression: value if condition else fallback. */
    if (py_is_name(p, "if"))
    {
        PyNode* node;
        py_take(p, &t);
        node = py_node(N_IFEXP, value->line);
        if (node == 0) return 0;
        node->a = value;
        node->b = py_parse_or(p);
        if (node->b == 0) return 0;
        if (!py_is_name(p, "else"))
        {
            py_parser_error(p, "expected 'else' in conditional expression");
            return 0;
        }
        py_take(p, &t);
        node->c = py_parse_expr(p);
        if (node->c == 0) return 0;
        return node;
    }

    return value;
}

/* Comma-separated expression list used for tuple assignment and return. */
static PyNode* py_parse_expr_list(Parser* p)
{
    PyNode* first = py_parse_expr(p);
    PyNode* head;
    PyNode* tail;
    Tok t;

    if (first == 0)
        return 0;

    if (!py_is_op(p, ","))
        return first;

    head = py_node(N_LIST, first->line);
    if (head == 0) return 0;
    head->body = first;
    tail = first;

    while (py_is_op(p, ","))
    {
        PyNode* item;
        py_take(p, &t);
        item = py_parse_expr(p);
        if (item == 0) return 0;
        item->next = 0;
        tail->next = item;
        tail = item;
    }

    return head;
}

/* ---------------------------------------------------------------------- */
/* Statements                                                              */
/* ---------------------------------------------------------------------- */

static PyNode* py_parse_stmt(Parser* p);
static PyNode* py_parse_block(Parser* p, int indent);

static int py_target_valid(PyNode* node)
{
    if (node == 0)
        return 0;

    if (node->type == N_NAME || node->type == N_ATTR || node->type == N_INDEX)
        return 1;

    if (node->type == N_LIST)
    {
        PyNode* item = node->body;
        while (item != 0)
        {
            if (!py_target_valid(item))
                return 0;
            item = item->next;
        }
        return 1;
    }

    return 0;
}

static PyNode* py_parse_simple(Parser* p)
{
    PyNode* left = py_parse_expr_list(p);
    Tok t;
    int op = POP_NONE;

    if (left == 0)
        return 0;

    if (py_is_op(p, "="))
        py_take(p, &t);
    else if (py_is_op(p, "+=")) { op = POP_AADD; py_take(p, &t); }
    else if (py_is_op(p, "-=")) { op = POP_ASUB; py_take(p, &t); }
    else if (py_is_op(p, "*=")) { op = POP_AMUL; py_take(p, &t); }
    else if (py_is_op(p, "/=")) { op = POP_ADIV; py_take(p, &t); }
    else if (py_is_op(p, "//=")) { op = POP_AFLOORDIV; py_take(p, &t); }
    else if (py_is_op(p, "%=")) { op = POP_AMOD; py_take(p, &t); }
    else if (py_is_op(p, "**=")) { op = POP_APOW; py_take(p, &t); }
    else
    {
        PyNode* node = py_node(N_EXPR, left->line);
        if (node == 0) return 0;
        node->a = left;
        return node;
    }

    if (!py_target_valid(left))
    {
        py_parser_error(p, "invalid assignment target");
        return 0;
    }

    {
        PyNode* node = py_node(op == POP_NONE ? N_ASSIGN : N_AUGASSIGN, left->line);
        if (node == 0) return 0;
        node->a = left;
        node->b = py_parse_expr_list(p);
        node->op = op;
        return node;
    }
}

static PyNode* py_parse_if(Parser* p)
{
    int indent = p->indent;
    Tok t;
    PyNode* head;

    py_take(p, &t);
    head = py_node(N_IF, t.line);
    if (head == 0) return 0;
    head->a = py_parse_expr(p);
    if (head->a == 0) return 0;
    if (!py_expect_op(p, ":")) return 0;
    if (!py_end_line(p)) return 0;

    py_next_line(p);
    if (!p->has_line || p->indent <= indent)
    {
        py_parser_error(p, "expected an indented block");
        return 0;
    }
    head->body = py_parse_block(p, p->indent);
    if (head->body == 0) return 0;

    {
        PyNode* last = head;
        while (p->has_line && p->indent == indent && py_line_keyword(p, "elif"))
        {
            PyNode* alt;
            py_take(p, &t);
            alt = py_node(N_IF, t.line);
            if (alt == 0) return 0;
            alt->a = py_parse_expr(p);
            if (alt->a == 0) return 0;
            if (!py_expect_op(p, ":")) return 0;
            if (!py_end_line(p)) return 0;
            py_next_line(p);
            if (!p->has_line || p->indent <= indent)
            {
                py_parser_error(p, "expected an indented block");
                return 0;
            }
            alt->body = py_parse_block(p, p->indent);
            if (alt->body == 0) return 0;
            last->orelse = alt;
            last = alt;
        }

        if (p->has_line && p->indent == indent && py_line_keyword(p, "else"))
        {
            py_take(p, &t);
            if (!py_expect_op(p, ":")) return 0;
            if (!py_end_line(p)) return 0;
            py_next_line(p);
            if (!p->has_line || p->indent <= indent)
            {
                py_parser_error(p, "expected an indented block");
                return 0;
            }
            last->orelse = py_parse_block(p, p->indent);
            if (last->orelse == 0) return 0;
        }
    }

    return head;
}

static PyNode* py_parse_while(Parser* p)
{
    int indent = p->indent;
    Tok t;
    PyNode* node;

    py_take(p, &t);
    node = py_node(N_WHILE, t.line);
    if (node == 0) return 0;
    node->a = py_parse_expr(p);
    if (node->a == 0) return 0;
    if (!py_expect_op(p, ":")) return 0;
    if (!py_end_line(p)) return 0;

    py_next_line(p);
    if (!p->has_line || p->indent <= indent)
    {
        py_parser_error(p, "expected an indented block");
        return 0;
    }
    node->body = py_parse_block(p, p->indent);
    if (node->body == 0) return 0;

    if (p->has_line && p->indent == indent && py_line_keyword(p, "else"))
    {
        py_take(p, &t);
        if (!py_expect_op(p, ":")) return 0;
        if (!py_end_line(p)) return 0;
        py_next_line(p);
        if (!p->has_line || p->indent <= indent)
        {
            py_parser_error(p, "expected an indented block");
            return 0;
        }
        node->orelse = py_parse_block(p, p->indent);
        if (node->orelse == 0) return 0;
    }

    return node;
}

static PyNode* py_parse_for(Parser* p)
{
    int indent = p->indent;
    Tok t;
    PyNode* node;
    char name[64];

    py_take(p, &t);
    node = py_node(N_FOR, t.line);
    if (node == 0) return 0;

    {
        PyNode* target_head = 0;
        PyNode* target_tail = 0;
        int target_count = 0;

        for (;;)
        {
            PyNode* target;

            if (!py_expect_name(p, name, sizeof(name))) return 0;

            target = py_node(N_NAME, t.line);
            if (target == 0) return 0;
            target->sval = py_strndup(name, py_strlen(name));
            if (target->sval == 0) return 0;

            if (target_head == 0) target_head = target;
            else target_tail->next = target;
            target_tail = target;
            target_count++;

            if (py_is_op(p, ","))
            {
                py_take(p, &t);
                continue;
            }
            break;
        }

        if (target_count == 1)
        {
            node->target = target_head;
        }
        else
        {
            PyNode* tuple = py_node(N_LIST, t.line);
            if (tuple == 0) return 0;
            tuple->body = target_head;
            node->target = tuple;
        }
    }

    if (!py_is_name(p, "in"))
    {
        py_parser_error(p, "expected 'in'");
        return 0;
    }
    py_take(p, &t);

    node->a = py_parse_expr(p);
    if (node->a == 0) return 0;
    if (!py_expect_op(p, ":")) return 0;
    if (!py_end_line(p)) return 0;

    py_next_line(p);
    if (!p->has_line || p->indent <= indent)
    {
        py_parser_error(p, "expected an indented block");
        return 0;
    }
    node->body = py_parse_block(p, p->indent);
    if (node->body == 0) return 0;

    if (p->has_line && p->indent == indent && py_line_keyword(p, "else"))
    {
        py_take(p, &t);
        if (!py_expect_op(p, ":")) return 0;
        if (!py_end_line(p)) return 0;
        py_next_line(p);
        if (!p->has_line || p->indent <= indent)
        {
            py_parser_error(p, "expected an indented block");
            return 0;
        }
        node->orelse = py_parse_block(p, p->indent);
        if (node->orelse == 0) return 0;
    }

    return node;
}

static PyNode* py_parse_def(Parser* p)
{
    int indent = p->indent;
    Tok t;
    PyNode* node;
    char name[64];
    PyNode* params = 0;
    PyNode* tail = 0;
    int count = 0;

    py_take(p, &t);
    node = py_node(N_DEF, t.line);
    if (node == 0) return 0;

    if (!py_expect_name(p, name, sizeof(name))) return 0;
    node->sval = py_strndup(name, py_strlen(name));
    if (node->sval == 0) return 0;

    if (!py_expect_op(p, "(")) return 0;

    while (!py_is_op(p, ")"))
    {
        PyNode* param;
        char param_name[64];

        if (py_is_op(p, "*"))
        {
            py_parser_error(p, "*args is not supported");
            return 0;
        }

        if (!py_expect_name(p, param_name, sizeof(param_name))) return 0;

        param = py_node(N_NAME, t.line);
        if (param == 0) return 0;
        param->sval = py_strndup(param_name, py_strlen(param_name));

        if (params == 0) params = param;
        else tail->next = param;
        tail = param;
        count++;

        if (py_is_op(p, ","))
        {
            py_take(p, &t);
            if (py_is_op(p, ")")) break;
        }
        else break;
    }

    if (!py_expect_op(p, ")")) return 0;
    if (!py_expect_op(p, ":")) return 0;
    if (!py_end_line(p)) return 0;

    node->params = params;
    node->nparams = count;

    py_next_line(p);
    if (!p->has_line || p->indent <= indent)
    {
        py_parser_error(p, "expected an indented block");
        return 0;
    }
    node->body = py_parse_block(p, p->indent);
    if (node->body == 0) return 0;

    return node;
}

static PyNode* py_parse_stmt(Parser* p)
{
    Tok t;
    int line = p->stmt_line;

    if (py_is_name(p, "if")) return py_parse_if(p);
    if (py_is_name(p, "while")) return py_parse_while(p);
    if (py_is_name(p, "for")) return py_parse_for(p);
    if (py_is_name(p, "def")) return py_parse_def(p);

    if (py_is_name(p, "elif") || py_is_name(p, "else"))
    {
        py_parser_error(p, "unexpected elif/else");
        return 0;
    }

    if (py_is_name(p, "return"))
    {
        PyNode* node;
        py_take(p, &t);
        node = py_node(N_RETURN, line);
        if (node == 0) return 0;
        if (py_peek(p)->type != TK_EOF)
        {
            node->a = py_parse_expr_list(p);
            if (node->a == 0) return 0;
        }
        if (!py_end_line(p)) return 0;
        py_next_line(p);
        return node;
    }

    if (py_is_name(p, "break") || py_is_name(p, "continue") ||
        py_is_name(p, "pass"))
    {
        PyNode* node;
        PyNodeType type = N_PASS;
        if (py_is_name(p, "break")) type = N_BREAK;
        else if (py_is_name(p, "continue")) type = N_CONTINUE;
        py_take(p, &t);
        if (!py_end_line(p)) return 0;
        node = py_node(type, line);
        py_next_line(p);
        return node;
    }

    if (py_is_name(p, "global"))
    {
        PyNode* node;
        py_take(p, &t);
        node = py_node(N_GLOBAL, line);
        if (node == 0) return 0;
        for (;;)
        {
            char name[64];
            if (!py_expect_name(p, name, sizeof(name))) return 0;
            if (node->nnames < PY_MAX_NAMES)
                node->names[node->nnames++] = py_strndup(name, py_strlen(name));
            if (py_is_op(p, ","))
            {
                py_take(p, &t);
                continue;
            }
            break;
        }
        if (!py_end_line(p)) return 0;
        py_next_line(p);
        return node;
    }

    if (py_is_name(p, "import"))
    {
        PyNode* node;
        py_take(p, &t);
        node = py_node(N_IMPORT, line);
        if (node == 0) return 0;
        {
            char name[64];
            if (!py_expect_name(p, name, sizeof(name))) return 0;
            node->sval = py_strndup(name, py_strlen(name));
        }
        if (!py_end_line(p)) return 0;
        py_next_line(p);
        return node;
    }

    if (py_is_name(p, "from"))
    {
        PyNode* node;
        py_take(p, &t);
        node = py_node(N_FROM_IMPORT, line);
        if (node == 0) return 0;
        {
            char name[64];
            if (!py_expect_name(p, name, sizeof(name))) return 0;
            node->sval = py_strndup(name, py_strlen(name));
        }
        if (!py_is_name(p, "import"))
        {
            py_parser_error(p, "expected 'import'");
            return 0;
        }
        py_take(p, &t);

        for (;;)
        {
            if (py_is_op(p, "*"))
            {
                py_take(p, &t);
                node->names[node->nnames++] = py_strndup("*", 1);
                break;
            }
            {
                char name[64];
                if (!py_expect_name(p, name, sizeof(name))) return 0;
                if (node->nnames < PY_MAX_NAMES)
                    node->names[node->nnames++] = py_strndup(name, py_strlen(name));
            }
            if (py_is_op(p, ","))
            {
                py_take(p, &t);
                continue;
            }
            break;
        }
        if (!py_end_line(p)) return 0;
        py_next_line(p);
        return node;
    }

    {
        PyNode* node = py_parse_simple(p);
        if (node == 0) return 0;
        if (!py_end_line(p)) return 0;
        py_next_line(p);
        return node;
    }
}

static PyNode* py_parse_block(Parser* p, int indent)
{
    PyNode* head = 0;
    PyNode* tail = 0;

    while (p->has_line && p->indent == indent)
    {
        PyNode* stmt;

        if (py_line_keyword(p, "elif") || py_line_keyword(p, "else"))
            break;

        stmt = py_parse_stmt(p);
        if (stmt == 0)
            return 0;

        if (head == 0) head = stmt;
        else tail->next = stmt;
        tail = stmt;
    }

    if (p->has_line && p->indent > indent)
    {
        py_parser_error(p, "unexpected indentation");
        return 0;
    }

    return head;
}

/* ---------------------------------------------------------------------- */
/* Source preparation                                                      */
/* ---------------------------------------------------------------------- */

static char* py_strip_triple_strings(const char* source, int len)
{
    char* out = (char*)py_alloc((unsigned long)len + 1ul);

    if (out == 0)
        return 0;

    for (int i = 0; i < len; i++)
        out[i] = source[i];
    out[len] = '\0';

    for (int i = 0; i < len; )
    {
        char c = source[i];
        if ((c == '"' || c == '\'') && i + 2 < len &&
            source[i + 1] == c && source[i + 2] == c)
        {
            char quote = c;
            out[i] = ' ';
            out[i + 1] = ' ';
            out[i + 2] = ' ';
            i += 3;
            while (i < len)
            {
                if (source[i] == quote && i + 2 < len &&
                    source[i + 1] == quote && source[i + 2] == quote)
                {
                    out[i] = ' ';
                    out[i + 1] = ' ';
                    out[i + 2] = ' ';
                    i += 3;
                    break;
                }
                if (source[i] != '\n' && source[i] != '\r')
                    out[i] = ' ';
                i++;
            }
        }
        else i++;
    }

    return out;
}

PyNode* py_parse(const char* source, int len, char* error, int error_cap)
{
    Parser p;
    char* clean;
    PyNode* program;

    if (error != 0 && error_cap > 0)
        error[0] = '\0';

    if (source == 0 || len <= 0)
        return py_node(N_PASS, 0);

    clean = py_strip_triple_strings(source, len);
    if (clean == 0)
    {
        if (error != 0) snprintf(error, (unsigned long)error_cap,
                                 "out of memory");
        return 0;
    }

    py_zero(&p, sizeof(Parser));
    p.src = clean;
    p.len = len;

    py_next_line(&p);

    if (!p.has_line)
        return py_node(N_PASS, 0);

    if (p.indent != 0)
    {
        py_parser_error(&p, "unexpected indentation at top level");
        if (error != 0) snprintf(error, (unsigned long)error_cap, "%s", p.error);
        return 0;
    }

    program = py_parse_block(&p, 0);
    if (program == 0)
    {
        if (error != 0) snprintf(error, (unsigned long)error_cap, "%s", p.error);
        return 0;
    }

    if (p.has_line)
    {
        py_parser_error(&p, "unexpected line");
        if (error != 0) snprintf(error, (unsigned long)error_cap, "%s", p.error);
        return 0;
    }

    return program;
}
