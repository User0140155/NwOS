#ifndef HOLYC_H
#define HOLYC_H

#include <stddef.h>

#define HC_MAX_NAME 64
#define HC_MAX_BUTTONS 32
#define HC_MAX_PARAMS 16
#define HC_MAX_FUNCS 128
#define HC_MAX_VARS 768
#define HC_MAX_FIXUPS 2048
#define HC_MAX_STR 1024
#define HC_MAX_CALLFIX 2048

typedef enum {
    HC_TOK_EOF = 0,
    HC_TOK_IDENT,
    HC_TOK_NUMBER,
    HC_TOK_STRING,
    HC_TOK_CHAR,
    HC_TOK_LPAREN,
    HC_TOK_RPAREN,
    HC_TOK_LBRACE,
    HC_TOK_RBRACE,
    HC_TOK_LBRACKET,
    HC_TOK_RBRACKET,
    HC_TOK_SEMI,
    HC_TOK_COMMA,
    HC_TOK_DOT,
    HC_TOK_ASSIGN,
    HC_TOK_PLUS,
    HC_TOK_MINUS,
    HC_TOK_STAR,
    HC_TOK_SLASH,
    HC_TOK_PERCENT,
    HC_TOK_EQ,
    HC_TOK_NEQ,
    HC_TOK_LT,
    HC_TOK_GT,
    HC_TOK_LE,
    HC_TOK_GE,
    HC_TOK_AND,
    HC_TOK_OR,
    HC_TOK_NOT,
    HC_TOK_AMP,
    HC_TOK_PIPE,
    HC_TOK_CARET,
    HC_TOK_TILDE,
    HC_TOK_SHL,
    HC_TOK_SHR,
    HC_TOK_PLUSPLUS,
    HC_TOK_MINUSMINUS,
    HC_TOK_PLUSEQ,
    HC_TOK_MINUSEQ,
    HC_TOK_STAREQ,
    HC_TOK_SLASHEQ,
    HC_TOK_ARROW,
    HC_TOK_COLON,
    HC_TOK_ELLIPSIS,

    HC_TOK_KW_U0,
    HC_TOK_KW_I64,
    HC_TOK_KW_I32,
    HC_TOK_KW_I16,
    HC_TOK_KW_I8,
    HC_TOK_KW_U64,
    HC_TOK_KW_U32,
    HC_TOK_KW_U16,
    HC_TOK_KW_U8,
    HC_TOK_KW_BOOL,
    HC_TOK_KW_F64,
    HC_TOK_KW_RETURN,
    HC_TOK_KW_IF,
    HC_TOK_KW_ELSE,
    HC_TOK_KW_WHILE,
    HC_TOK_KW_FOR,
    HC_TOK_KW_DO,
    HC_TOK_KW_BREAK,
    HC_TOK_KW_CONTINUE,
    HC_TOK_KW_CLASS,
    HC_TOK_KW_PUBLIC,
    HC_TOK_KW_EXTERN,
    HC_TOK_KW__EXTERN,
    HC_TOK_KW_IMPORT,
    HC_TOK_KW__IMPORT,
    HC_TOK_KW_INCLUDE,
    HC_TOK_KW_DEFINE,
    HC_TOK_KW_TRUE,
    HC_TOK_KW_FALSE,
    HC_TOK_ERROR
} HCTokenType;

typedef struct {
    HCTokenType type;
    char text[HC_MAX_STR];
    long long num;
    double fnum;
    int line;
    int col;
} HCToken;

typedef struct {
    const char* src;
    size_t pos;
    int line;
    int col;
} HCLexer;

typedef struct {
    char name[HC_MAX_NAME];
    int owner;
    unsigned char type;
    int is_array;
    unsigned int array_size;
} HCSymbol;

typedef struct {
    long pos;
    char name[HC_MAX_NAME];
    int owner;
    int is_store;
} HCFixup;

typedef struct {
    char name[HC_MAX_NAME];
    unsigned char ret_type;
    int param_count;
    char params[HC_MAX_PARAMS][HC_MAX_NAME];
    unsigned char param_types[HC_MAX_PARAMS];
    int emit_idx;   /* index written into OP_FUNC_BEGIN (definition order); -1 = not defined yet */
} HCFunc;

typedef struct {

    unsigned char* out;
    unsigned int out_cap;
    unsigned int out_size;
    unsigned char* code;
    unsigned int code_cap;
    unsigned int code_size;

    HCLexer lex;
    HCToken cur;
    HCToken prev;

    HCSymbol syms[HC_MAX_VARS];
    int sym_count;
    HCFixup fixups[HC_MAX_FIXUPS];
    int fixup_count;
    HCFunc funcs[HC_MAX_FUNCS];
    int func_count;
    int emit_count;                       /* number of FUNC_BEGIN emitted so far */
    unsigned int callfix[HC_MAX_CALLFIX]; /* code offsets of OP_CALL function operands */
    int callfix_count;
    int gslot[256];       /* global variable slots (declared in the main wrapper) */
    int gslot_count;
    int ginit[256];       /* emit index of synthetic global-initializer functions */
    int ginit_count;
    int main_func;
    int current_owner;

    long loop_start[16];
    int loop_depth;
    long break_patch[64];
    int break_count;
    long continue_patch[64];
    int continue_count;

    int error;
    const char* filename;
    char err_msg[256];

    int button_count;                 /* GrButton call sites */
    int button_func[HC_MAX_BUTTONS];  /* function each one calls */
} HCCompiler;

int holyc_compile_source(const char* source, unsigned int source_size,
                         unsigned char* out_buf, unsigned int out_cap,
                         unsigned int* out_size);
int holyc_compile_native_source(const char* source, unsigned int source_size,
                         unsigned char* out_buf, unsigned int out_cap,
                         unsigned int* out_size);
const char* holyc_last_error(void);
void holyc_set_filename(const char* name);

#endif
