#ifndef NWOS_PYTHON_INTERNAL_H
#define NWOS_PYTHON_INTERNAL_H

#include "nwos_internal.h"

#define PY_ARENA_DEFAULT  (8u * 1024u * 1024u)
#define PY_ARENA_MIN      (512u * 1024u)
#define PY_LINE_MAX       2048
#define PY_TOKEN_STR_MAX  1024
#define PY_ERROR_MAX      256
#define PY_MAX_PARAMS     16
#define PY_MAX_NAMES      16
#define PY_MAX_CALL_ARGS  32
#define PY_MAX_DEPTH      64
#define PY_MAX_LOOP       20000000u

typedef enum {
    PV_NONE = 0,
    PV_BOOL,
    PV_INT,
    PV_FLOAT,
    PV_STR,
    PV_LIST,
    PV_DICT,
    PV_FUNC,
    PV_BUILTIN,
    PV_METHOD,
    PV_MODULE,
    PV_FILE
} PyValueType;

typedef struct PyValue PyValue;
typedef struct PyStr { int len; char* data; } PyStr;
typedef struct PyList { int len; int cap; PyValue* items; } PyList;
typedef struct PyDict { int len; int cap; PyValue* keys; PyValue* vals; } PyDict;
typedef struct PyFile {
    char* path;
    int mode;
    char* buf;
    int len;
    int cap;
    int pos;
    int closed;
} PyFile;
typedef struct PyFrame PyFrame;
typedef struct PyNode PyNode;
typedef struct PyMethod PyMethod;

int snprintf(char* buffer, unsigned long capacity, const char* format, ...);

typedef struct PyFunc {
    char* name;
    PyNode* params;
    int nparams;
    PyNode* body;
    PyFrame* closure;
} PyFunc;

struct PyValue {
    PyValueType type;
    union {
        int b;
        long long i;
        double f;
        PyStr* s;
        PyList* l;
        PyDict* d;
        PyFunc* fn;
        PyMethod* m;
        PyFile* file;
        int bi;
        int mod;
    } as;
};

struct PyMethod {
    PyValue obj;
    char* name;
};

typedef struct PyVar {
    char* name;
    PyValue value;
    struct PyVar* next;
} PyVar;

struct PyFrame {
    PyVar* vars;
    PyFrame* parent;
    char* globals[PY_MAX_NAMES];
    int nglobals;
};

typedef enum {
    N_NUM_INT = 1,
    N_NUM_FLOAT,
    N_STR,
    N_NAME,
    N_BOOL,
    N_NONE,
    N_LIST,
    N_DICT,
    N_UNARY,
    N_BINARY,
    N_CALL,
    N_ATTR,
    N_INDEX,
    N_SLICE,
    N_ASSIGN,
    N_AUGASSIGN,
    N_EXPR,
    N_IF,
    N_WHILE,
    N_FOR,
    N_DEF,
    N_RETURN,
    N_BREAK,
    N_CONTINUE,
    N_PASS,
    N_GLOBAL,
    N_IMPORT,
    N_FROM_IMPORT,
    N_IFEXP
} PyNodeType;

enum {
    POP_NONE = 0,
    POP_ADD,
    POP_SUB,
    POP_MUL,
    POP_DIV,
    POP_FLOORDIV,
    POP_MOD,
    POP_POW,
    POP_EQ,
    POP_NE,
    POP_LT,
    POP_LE,
    POP_GT,
    POP_GE,
    POP_IN,
    POP_NOTIN,
    POP_IS,
    POP_ISNOT,
    POP_AND,
    POP_OR,
    POP_NOT,
    POP_NEG,
    POP_POS,
    POP_AADD,
    POP_ASUB,
    POP_AMUL,
    POP_ADIV,
    POP_AFLOORDIV,
    POP_AMOD,
    POP_APOW
};

struct PyNode {
    PyNodeType type;
    int line;
    int op;
    long long ival;
    double fval;
    char* sval;
    int slen;
    PyNode* a;
    PyNode* b;
    PyNode* c;
    PyNode* d;
    PyNode* next;
    PyNode* body;
    PyNode* orelse;
    PyNode* params;
    PyNode* target;
    int nparams;
    char* names[PY_MAX_NAMES];
    int nnames;
};

extern unsigned char* py_arena;
extern unsigned long py_arena_size;
extern unsigned long py_arena_used;
extern int py_arena_heap;

void py_arena_init(void);
void py_arena_release(void);
void* py_alloc(unsigned long size);
char* py_strndup(const char* text, int len);
int py_strlen(const char* text);
int py_streq(const char* a, const char* b);

PyNode* py_node(PyNodeType type, int line);
PyNode* py_parse(const char* source, int len, char* error, int error_cap);

extern PyFrame* py_global_frame;
extern PyFrame* py_frame;
extern char py_error[PY_ERROR_MAX];
extern int py_signal;
extern int py_had_error;

enum {
    PYSIG_NONE = 0,
    PYSIG_BREAK = 1,
    PYSIG_CONTINUE = 2,
    PYSIG_RETURN = 3,
    PYSIG_ERROR = 4,
    PYSIG_EXIT = 5
};

void py_state_init(void);
void py_state_release(void);
int py_execute(PyNode* program, int repl_mode);
PyValue py_value_none(void);
int py_truthy(PyValue value);
int py_equals(PyValue a, PyValue b);
int py_to_string(PyValue value, int repr, char* out, int cap);
void py_print_value(PyValue value, int repr);
int py_run_source(const char* source, int len, const char* filename,
                  int argc, char** argv);

void py_runtime_begin(void);
void py_runtime_end(void);
extern const char* py_active_file;
extern int py_argc;
extern char** py_argv;

PyValue py_make_none(void);
PyValue py_make_bool(int b);
PyValue py_make_int(long long i);
PyValue py_make_float(double f);
PyValue py_make_str_len(const char* text, int len);
PyValue py_make_str(const char* text);
PyValue py_make_list(void);
PyValue py_make_dict(void);
PyValue py_make_func(PyFunc* fn);
PyValue py_make_builtin(int index);
PyValue py_make_method(PyValue object, const char* name);
PyValue py_make_module(int module);
PyList* py_value_list(PyValue value);
PyDict* py_value_dict(PyValue value);
int py_list_append(PyList* list, PyValue value);
int py_list_insert(PyList* list, int position, PyValue value);
PyValue py_list_get(PyList* list, int index);
int py_list_set(PyList* list, int index, PyValue value);
PyValue py_dict_get(PyDict* dict, PyValue key);
int py_dict_set(PyDict* dict, PyValue key, PyValue value);
int py_value_to_int(PyValue value, long long* out);
int py_value_to_double(PyValue value, double* out);
const char* py_type_name(PyValue value);
int py_format_double(double value, char* out, int cap);
int py_string_equal(PyValue value, const char* text);

PyFrame* py_frame_new(PyFrame* parent);
int py_frame_lookup(const char* name, PyValue* out);
PyValue py_frame_get(const char* name);
int py_frame_set(const char* name, PyValue value);
void py_raise(int line, const char* kind, const char* detail);
PyValue py_call_value(PyValue callee, PyValue* args, int nargs, int line);
PyValue py_eval_expr(PyNode* node);
int py_exec_block(PyNode* node);
PyValue py_binary_op(int op, PyValue left, PyValue right, int line);

PyValue py_builtin_call(int index, PyValue* args, int nargs, int line);
PyValue py_method_call(PyValue object, const char* name,
                       PyValue* args, int nargs, int line);
PyValue py_module_attr(int module, const char* name, int line);
PyValue py_module_call(int module, const char* name,
                       PyValue* args, int nargs, int line);
int py_import_module(const char* name, PyValue* out);
double py_pow_double(double base, double exponent);
int py_builtin_index(const char* name);
const char* py_builtin_name(int index);
int py_execute_repl_line(const char* source, int len);
PyValue py_open_file(PyValue* args, int nargs, int line);
int py_compare_values(PyValue a, PyValue b, int line, int* out);
int py_sort_items(PyList* list, int reverse, PyValue keyfn, int line);

#endif
