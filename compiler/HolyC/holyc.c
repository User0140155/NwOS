#include "holyc.h"
#include "hcpp.h"
#include "g3d_ops.h"
#include <stdarg.h>

#if !defined(__STDC_HOSTED__) || __STDC_HOSTED__ == 0
#ifndef __KERNEL__
#define __KERNEL__ 1
#endif
#endif

#ifdef __KERNEL__

static void* hc_memcpy(void* d,const void* s,unsigned n){ unsigned char*dd=(unsigned char*)d; const unsigned char*ss=(const unsigned char*)s; for(unsigned i=0;i<n;i++) dd[i]=ss[i]; return d; }
static void* hc_memset(void* d,int c,unsigned n){ unsigned char*dd=(unsigned char*)d; for(unsigned i=0;i<n;i++) dd[i]=(unsigned char)c; return d; }
static unsigned hc_strlen(const char*s){ unsigned n=0; while(s&&s[n]) n++; return n; }
static int hc_strcmp(const char*a,const char*b){ if(!a||!b) return (a==b)?0:(a?1:-1); while(*a&&*b&&*a==*b){a++;b++;} return (unsigned char)*a-(unsigned char)*b; }
static int hc_strncmp(const char*a,const char*b,unsigned n){ for(unsigned i=0;i<n;i++){ unsigned char ca=(unsigned char)a[i], cb=(unsigned char)b[i]; if(ca!=cb) return ca-cb; if(ca==0) return 0; } return 0; }
static char* hc_strncpy(char*d,const char*s,unsigned n){ unsigned i=0; if(!n) return d; for(;i+1<n&&s&&s[i];i++) d[i]=s[i]; d[i]='\0'; return d; }
static const char* hc_strstr(const char* hay, const char* needle){ if(!hay||!needle) return 0; if(!*needle) return hay; for(;*hay;hay++){ const char*h=hay,*n=needle; while(*h&&*n&&*h==*n){h++;n++;} if(!*n) return hay; } return 0; }
#define memcpy hc_memcpy
#define memset hc_memset
#define strlen hc_strlen
#define strcmp hc_strcmp
#define strncmp hc_strncmp
#define strncpy hc_strncpy
#define strstr hc_strstr
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

#define NWO_MAGIC "NWOB"
#define NWO_VERSION 3

#define OP_NOP          0x00
#define OP_PUSH_INT     0x10
#define OP_PUSH_FLOAT   0x11
#define OP_PUSH_STRING  0x12
#define OP_PUSH_CHAR    0x13
#define OP_PUSH_BOOL    0x14
#define OP_POP          0x15
#define OP_PUSH_INT8    0x17
#define OP_PUSH_INT32   0x18
#define OP_LOAD         0x20
#define OP_STORE        0x21
#define OP_DECLARE      0x22
#define OP_ADD          0x30
#define OP_SUB          0x31
#define OP_MUL          0x32
#define OP_DIV          0x33
#define OP_MOD          0x34
#define OP_BIT_AND_BIN  0x35
#define OP_BIT_OR_BIN   0x36
#define OP_BIT_XOR_BIN  0x37
#define OP_SHL          0x38
#define OP_SHR          0x39
#define OP_BIT_NOT      0x3A
#define OP_EQ           0x40
#define OP_NEQ          0x41
#define OP_LT           0x42
#define OP_GT           0x43
#define OP_LTE          0x44
#define OP_GTE          0x45
#define OP_AND          0x46
#define OP_OR           0x47
#define OP_NOT          0x48
#define OP_OUT          0x50
#define OP_OUT_ENDL     0x51
#define OP_TIME_PRINT   0x60
#define OP_COLOR        0x61
#define OP_MOUSE_X      0x6E
#define OP_MOUSE_Y      0x6F
#define OP_MOUSE_BTN    0x77
#define OP_UPTIME_SEC   0xA8
#define OP_TIME_HOUR    0xAB
#define OP_TIME_MINUTE  0xAC
#define OP_TIME_SECOND  0xAD
#define OP_IN           0x52
#define OP_FUNC_BEGIN   0x70
#define OP_FUNC_END     0x71
#define OP_CALL         0x72
#define OP_RETURN       0x73
#define OP_RETURN_VOID  0x74
#define OP_JUMP         0x80
#define OP_JUMP_IF_ZERO 0x81
#define OP_JUMP_IF_NOT_ZERO 0x82
#define OP_HALT         0xFF
#define OP_DECLARE_ARR  0x23
#define OP_LOAD_ARR     0x24
#define OP_STORE_ARR    0x25

#define OP_ABS          0x01
#define OP_SQRT         0x02
#define OP_POW          0x03
#define OP_TO_INT       0x04
#define OP_TO_FLOAT     0x05
#define OP_TO_BOOL      0x06
#define OP_STRLEN       0x07
#define OP_STRCOPY      0x08
#define OP_STRCAT       0x09
#define OP_STRFIND      0x0A
#define OP_STRPRINT     0x0B
#define OP_MALLOC       0x0C
#define OP_FREE         0x0D
#define OP_MSIZE        0x0E
#define OP_MEMSET       0x0F
#define OP_MEMCPY       0x16
#define OP_SIN          0xE9
#define OP_COS          0xEA
#define OP_STRCMP       0x49
#define OP_ASM_HLT      0x69
#define OP_STRNCMP      0x4A
#define OP_GETKEY       0x62
#define OP_POLLKEY      0xBE
#define OP_CLEAR        0x63
#define OP_RECT         0x64
#define OP_DRAW_LINE    0x7B
#define OP_DRAW_TEXT    0x6D
#define OP_CURSOR       0xB2
#define OP_DRAW_TRI     0x7C
#define OP_DRAW_CUBE3D  0x7D
#define OP_DRAW_LINE3D  0x7E
#define OP_DRAW_PYRAMID 0x7F
#define OP_ELLIPSE      0xC4
#define OP_BUBBLE       0xC5
#define OP_GRADIENT     0xC0
#define OP_SLEEP        0x67
#define OP_FLUSH        0x7A
#define OP_MIN          0x1A
#define OP_MAX          0x1B
#define OP_CLAMP        0x1C
#define OP_RAND         0x1D
#define OP_STREQ        0x1E
#define OP_SGN          0x1F
#define OP_WINDOW_LOOP  0x26
#define OP_CIRCLE       0x27
#define OP_DRAW_INT     0x79

static char g_hc_err[256] = "";
static const char* g_hc_filename = "<source>";

void holyc_set_filename(const char* name)
{
    if (name && name[0]) g_hc_filename = name;
}

static void hc_str_append(char* dst, unsigned cap, unsigned* pos, const char* s)
{
    if (!dst||!pos||cap==0||!s) return;
    while (*s && *pos + 1 < cap) dst[(*pos)++] = *s++;
    dst[*pos] = '\0';
}
static void hc_append_uint(char* dst, unsigned cap, unsigned* pos, unsigned v)
{
    char tmp[16]; int n=0; if(v==0){tmp[n++]='0';}
    while(v>0 && n<16){ tmp[n++]=(char)('0'+(v%10)); v/=10; }
    while(n-- > 0 && *pos+1<cap) dst[(*pos)++] = tmp[n];
    if(cap) dst[*pos]='\0';
}

static void hc_copy_text(char* dst, unsigned cap, const char* src)
{
    unsigned i = 0;
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    while (src[i] && i + 1 < cap) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}
static void hc_copy_text2(char* dst, unsigned cap, char a, char b)
{
    if (!dst || cap == 0) return;
    unsigned i = 0;
    if (i + 1 < cap) dst[i++] = a;
    if (i + 1 < cap) dst[i++] = b;
    dst[i] = '\0';
}
static void hc_set_error(HCCompiler* c, const char* fmt, ...)
{

    char msg[200]; unsigned mp=0; msg[0]='\0';
    va_list ap; va_start(ap, fmt);
    for (const char* p=fmt; *p && mp+1<sizeof(msg); p++) {
        if (*p=='%' && p[1]=='s') { const char* sv=va_arg(ap,const char*); hc_str_append(msg,sizeof(msg),&mp,sv?sv:"(null)"); p++; }
        else if (*p=='%' && p[1]=='d') { int dv=va_arg(ap,int); if(dv<0){ if(mp+1<sizeof(msg)) msg[mp++]='-'; dv=-dv;} hc_append_uint(msg,sizeof(msg),&mp,(unsigned)dv); p++; }
        else if (*p=='%' && p[1]=='%') { msg[mp++]='%'; msg[mp]='\0'; }
        else { msg[mp++]=*p; msg[mp]='\0'; }
    }
    va_end(ap);
    unsigned p=0; c->err_msg[0]='\0';
    const char* err_file = c->filename?c->filename:"<source>";
    int err_line = c->cur.line>0?c->cur.line:1;
    { const char* mf; int ml; if (hcpp_map_line(err_line,&mf,&ml)) { err_file=mf; err_line=ml; } }
    hc_str_append(c->err_msg,sizeof(c->err_msg),&p, err_file);
    hc_str_append(c->err_msg,sizeof(c->err_msg),&p, ":");
    hc_append_uint(c->err_msg,sizeof(c->err_msg),&p, (unsigned)err_line);
    hc_str_append(c->err_msg,sizeof(c->err_msg),&p, ":");
    hc_append_uint(c->err_msg,sizeof(c->err_msg),&p, (unsigned)(c->cur.col>0?c->cur.col:1));
    hc_str_append(c->err_msg,sizeof(c->err_msg),&p, ": ");
    hc_str_append(c->err_msg,sizeof(c->err_msg),&p, msg);
    p=0; g_hc_err[0]='\0'; hc_str_append(g_hc_err,sizeof(g_hc_err),&p,c->err_msg);
    c->error = 1;
}

const char* holyc_last_error(void) { return g_hc_err; }

static void hc_emit_byte(HCCompiler* c, unsigned char b)
{
    if (c->error) return;
    if (c->code_size >= c->code_cap) { hc_set_error(c, "code too large"); return; }
    c->code[c->code_size++] = b;
}
static void hc_emit_u32(HCCompiler* c, unsigned int v)
{
    hc_emit_byte(c, (unsigned char)(v & 0xFF));
    hc_emit_byte(c, (unsigned char)((v >> 8) & 0xFF));
    hc_emit_byte(c, (unsigned char)((v >> 16) & 0xFF));
    hc_emit_byte(c, (unsigned char)((v >> 24) & 0xFF));
}
static void hc_emit_u64(HCCompiler* c, unsigned long long v)
{
    hc_emit_u32(c, (unsigned int)(v & 0xFFFFFFFFu));
    hc_emit_u32(c, (unsigned int)((v >> 32) & 0xFFFFFFFFu));
}
static void hc_emit_int(HCCompiler* c, long long value)
{
    if (value >= -128 && value <= 127) {
        hc_emit_byte(c, OP_PUSH_INT8);
        hc_emit_byte(c, (unsigned char)(signed char)value);
    } else {
        hc_emit_byte(c, OP_PUSH_INT32);
        hc_emit_u32(c, (unsigned int)(int)value);
    }
}
static void hc_emit_string(HCCompiler* c, const char* s)
{
    unsigned int len = s ? (unsigned int)strlen(s) : 0;
    if (len > 255) { hc_set_error(c, "string too long (max 255)"); len = 255; }
    hc_emit_byte(c, OP_PUSH_STRING);
    hc_emit_byte(c, (unsigned char)len);
    for (unsigned int i = 0; i < len && !c->error; i++) hc_emit_byte(c, (unsigned char)s[i]);
}
static void hc_emit_string_n(HCCompiler* c, const char* s, unsigned int len)
{
    if (len > 255) { hc_set_error(c, "string too long (max 255)"); len = 255; }
    hc_emit_byte(c, OP_PUSH_STRING);
    hc_emit_byte(c, (unsigned char)len);
    for (unsigned int i = 0; i < len && !c->error; i++) hc_emit_byte(c, (unsigned char)s[i]);
}
static void hc_patch_u32(HCCompiler* c, unsigned int pos, unsigned int v)
{
    if (c->error || pos + 4 > c->code_size) return;
    c->code[pos + 0] = (unsigned char)(v & 0xFF);
    c->code[pos + 1] = (unsigned char)((v >> 8) & 0xFF);
    c->code[pos + 2] = (unsigned char)((v >> 16) & 0xFF);
    c->code[pos + 3] = (unsigned char)((v >> 24) & 0xFF);
}
static unsigned int hc_emit_jump(HCCompiler* c, unsigned char op)
{
    hc_emit_byte(c, op);
    unsigned int pos = c->code_size;
    hc_emit_u32(c, 0);
    return pos;
}

static int hc_peek(HCLexer* l) { return (unsigned char)l->src[l->pos]; }
static int hc_peek2(HCLexer* l) {
    if (l->src[l->pos] == '\0') return '\0';
    return (unsigned char)l->src[l->pos + 1];
}
static int hc_get(HCLexer* l) {
    int ch = (unsigned char)l->src[l->pos];
    if (ch == '\0') return ch;
    l->pos++;
    if (ch == '\n') { l->line++; l->col = 1; }
    else l->col++;
    return ch;
}
static void hc_skip_ws(HCLexer* l)
{
    for (;;) {
        int ch = hc_peek(l);
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') { hc_get(l); continue; }
        if (ch == '/' && hc_peek2(l) == '/') {
            while (hc_peek(l) && hc_peek(l) != '\n') hc_get(l);
            continue;
        }
        if (ch == '/' && hc_peek2(l) == '*') {
            hc_get(l); hc_get(l);
            while (hc_peek(l)) {
                if (hc_peek(l) == '*' && hc_peek2(l) == '/') { hc_get(l); hc_get(l); break; }
                hc_get(l);
            }
            continue;
        }
        break;
    }
}
static int hc_is_ident_start(int c){ return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||c=='_'; }
static int hc_is_ident(int c){ return hc_is_ident_start(c)||(c>='0'&&c<='9'); }

static HCToken hc_make_tok(HCCompiler* c, HCTokenType t)
{
    HCToken tok; memset(&tok,0,sizeof(tok)); tok.type=t; tok.line=c->lex.line; tok.col=c->lex.col; return tok;
}

static HCTokenType hc_keyword(const char* s)
{

    if (strcmp(s,"U0")==0) return HC_TOK_KW_U0;
    if (strcmp(s,"I0")==0) return HC_TOK_KW_U0;
    if (strcmp(s,"I64")==0) return HC_TOK_KW_I64;
    if (strcmp(s,"I32")==0) return HC_TOK_KW_I32;
    if (strcmp(s,"I16")==0) return HC_TOK_KW_I16;
    if (strcmp(s,"I8")==0) return HC_TOK_KW_I8;
    if (strcmp(s,"U64")==0) return HC_TOK_KW_U64;
    if (strcmp(s,"U32")==0) return HC_TOK_KW_U32;
    if (strcmp(s,"U16")==0) return HC_TOK_KW_U16;
    if (strcmp(s,"U8")==0) return HC_TOK_KW_U8;
    if (strcmp(s,"Bool")==0) return HC_TOK_KW_BOOL;
    if (strcmp(s,"F64")==0) return HC_TOK_KW_F64;
    if (strcmp(s,"return")==0) return HC_TOK_KW_RETURN;
    if (strcmp(s,"if")==0) return HC_TOK_KW_IF;
    if (strcmp(s,"else")==0) return HC_TOK_KW_ELSE;
    if (strcmp(s,"while")==0) return HC_TOK_KW_WHILE;
    if (strcmp(s,"for")==0) return HC_TOK_KW_FOR;
    if (strcmp(s,"do")==0) return HC_TOK_KW_DO;
    if (strcmp(s,"break")==0) return HC_TOK_KW_BREAK;
    if (strcmp(s,"continue")==0) return HC_TOK_KW_CONTINUE;
    if (strcmp(s,"class")==0) return HC_TOK_KW_CLASS;
    if (strcmp(s,"public")==0) return HC_TOK_KW_PUBLIC;
    if (strcmp(s,"extern")==0) return HC_TOK_KW_EXTERN;
    if (strcmp(s,"_extern")==0) return HC_TOK_KW__EXTERN;
    if (strcmp(s,"import")==0) return HC_TOK_KW_IMPORT;
    if (strcmp(s,"_import")==0) return HC_TOK_KW__IMPORT;
    if (strcmp(s,"include")==0) return HC_TOK_KW_INCLUDE;
    if (strcmp(s,"define")==0) return HC_TOK_KW_DEFINE;
    if (strcmp(s,"TRUE")==0) return HC_TOK_KW_TRUE;
    if (strcmp(s,"FALSE")==0) return HC_TOK_KW_FALSE;
    return HC_TOK_IDENT;
}

static int hc_read_escape(HCLexer* l)
{
    int c = hc_get(l);
    switch (c) {
        case 'n': return '\n';
        case 'r': return '\r';
        case 't': return '\t';
        case '\\': return '\\';
        case '"': return '"';
        case '\'': return '\'';
        case '0': return '\0';
        case '{': return 0x01; 
        case '}': return 0x02; 
        default: return c;
    }
}

static long long hc_parse_int(const char* buf, int base)
{
    long long v=0; int i=0;
    if (base==16 && buf[0]=='0' && (buf[1]=='x'||buf[1]=='X')) i=2;
    for(; buf[i]; i++) {
        char c=buf[i]; int d=-1;
        if (c>='0'&&c<='9') d=c-'0';
        else if (c>='a'&&c<='f') d=10+c-'a';
        else if (c>='A'&&c<='F') d=10+c-'A';
        if (d<0 || d>=base) break;
        v = v*base + d;
    }
    return v;
}
static void hc_num_to_text(char* dst, unsigned cap, long long v)
{
    char tmp[24]; int n=0; int neg=0;
    if (cap==0) return;
    unsigned long long uv;
    if (v<0) { neg=1; uv=(unsigned long long)(-v); } else uv=(unsigned long long)v;
    if (uv==0) tmp[n++]='0';
    while(uv && n<20){ tmp[n++]=(char)('0'+(uv%10)); uv/=10; }
    unsigned p=0; if(neg && p+1<cap) dst[p++]='-';
    while(n-- > 0 && p+1<cap) dst[p++]=tmp[n];
    dst[p]='\0';
}

static HCToken hc_next(HCCompiler* c)
{
    HCLexer* l = &c->lex;
    hc_skip_ws(l);
    HCToken tok = hc_make_tok(c, HC_TOK_EOF);
    int ch = hc_peek(l);
    if (ch == '\0') { tok.type = HC_TOK_EOF; tok.text[0]='\0'; return tok; }

    if (hc_is_ident_start(ch)) {
        int i = 0;
        while (hc_is_ident(hc_peek(l)) && i < HC_MAX_STR-1) tok.text[i++] = (char)hc_get(l);
        tok.text[i] = '\0';
        tok.type = hc_keyword(tok.text);
        return tok;
    }
    if (ch >= '0' && ch <= '9') {
        char buf[64]; int i=0;
        int base = 10;
        if (ch == '0' && (hc_peek2(l) == 'x' || hc_peek2(l) == 'X')) {
            buf[i++] = (char)hc_get(l); buf[i++] = (char)hc_get(l); base = 16;
            while (((hc_peek(l)>='0'&&hc_peek(l)<='9')||(hc_peek(l)>='a'&&hc_peek(l)<='f')||(hc_peek(l)>='A'&&hc_peek(l)<='F')) && i<63)
                buf[i++] = (char)hc_get(l);
        } else {
            while ((hc_peek(l)>='0'&&hc_peek(l)<='9') && i<63) buf[i++] = (char)hc_get(l);
        }
        buf[i]='\0';
        tok.type = HC_TOK_NUMBER;
        if (base==10) {
            int isf=0; for(int k=0;buf[k];k++) if(buf[k]=='.') isf=1;
            if (!isf && hc_peek(l)=='.' && (hc_peek2(l)>='0'&&hc_peek2(l)<='9')) {
            }
        }
        if (base==10 && hc_peek(l)=='.' && (hc_peek2(l)>='0'&&hc_peek2(l)<='9')) {
            buf[i++]='.'; hc_get(l);
            while ((hc_peek(l)>='0'&&hc_peek(l)<='9') && i<63) buf[i++] = (char)hc_get(l);
            buf[i]='\0';
            double fv=0.0, frac=0.1; int j=0; while(buf[j] && buf[j]!='.') { fv=fv*10.0+(buf[j]-'0'); j++; }
            if(buf[j]=='.'){ j++; while(buf[j]){ fv += (buf[j]-'0')*frac; frac*=0.1; j++; } }
            tok.fnum=fv; tok.num=(long long)fv; strncpy(tok.text,buf,HC_MAX_STR-1); tok.text[HC_MAX_STR-1]=0; return tok;
        }
        tok.num = hc_parse_int(buf, base);
        tok.fnum = (double)tok.num;
        hc_num_to_text(tok.text, sizeof(tok.text), tok.num);
        return tok;
    }
    if (ch == '"') {
        hc_get(l);
        int i = 0;
        while (hc_peek(l) && hc_peek(l) != '"') {
            int c2 = hc_get(l);
            if (c2 == '\\') c2 = hc_read_escape(l);
            if (i < HC_MAX_STR-1) tok.text[i++] = (char)c2;
        }
        tok.text[i] = '\0';
        if (hc_peek(l) == '"') hc_get(l);
        tok.type = HC_TOK_STRING;
        return tok;
    }
    if (ch == '\'') {
        hc_get(l);
        int val = 0;
        if (hc_peek(l) == '\\') { hc_get(l); val = hc_read_escape(l); }
        else val = hc_get(l);
        if (hc_peek(l) == '\'') hc_get(l);
        tok.type = HC_TOK_CHAR;
        tok.num = val;
        tok.text[0] = (char)val; tok.text[1] = '\0';
        return tok;
    }

    hc_get(l);
    int ch2 = hc_peek(l);
    #define TWO(a,b,tt) if (ch==(a) && ch2==(b)) { hc_get(l); tok.type=tt; hc_copy_text2(tok.text, sizeof(tok.text), (char)(a), (char)(b)); return tok; }
    TWO('=','=',HC_TOK_EQ)
    TWO('!','=',HC_TOK_NEQ)
    TWO('<','=',HC_TOK_LE)
    TWO('>','=',HC_TOK_GE)
    TWO('&','&',HC_TOK_AND)
    TWO('|','|',HC_TOK_OR)
    TWO('<','<',HC_TOK_SHL)
    TWO('>','>',HC_TOK_SHR)
    TWO('+','+',HC_TOK_PLUSPLUS)
    TWO('-','-',HC_TOK_MINUSMINUS)
    TWO('+','=',HC_TOK_PLUSEQ)
    TWO('-','=',HC_TOK_MINUSEQ)
    TWO('*','=',HC_TOK_STAREQ)
    TWO('/','=',HC_TOK_SLASHEQ)
    TWO('-','>',HC_TOK_ARROW)
    #undef TWO
    if (ch=='.' && ch2=='.') {

        hc_get(l);
        if (hc_peek(l)=='.') { hc_get(l); tok.type=HC_TOK_ELLIPSIS; hc_copy_text(tok.text,sizeof(tok.text),"..."); return tok; }

    }
    switch(ch){
        case '(': tok.type=HC_TOK_LPAREN; hc_copy_text(tok.text,sizeof(tok.text),"("); break;
        case ')': tok.type=HC_TOK_RPAREN; hc_copy_text(tok.text,sizeof(tok.text),")"); break;
        case '{': tok.type=HC_TOK_LBRACE; hc_copy_text(tok.text,sizeof(tok.text),"{"); break;
        case '}': tok.type=HC_TOK_RBRACE; hc_copy_text(tok.text,sizeof(tok.text),"}"); break;
        case '[': tok.type=HC_TOK_LBRACKET; hc_copy_text(tok.text,sizeof(tok.text),"["); break;
        case ']': tok.type=HC_TOK_RBRACKET; hc_copy_text(tok.text,sizeof(tok.text),"]"); break;
        case ';': tok.type=HC_TOK_SEMI; hc_copy_text(tok.text,sizeof(tok.text),";"); break;
        case ',': tok.type=HC_TOK_COMMA; hc_copy_text(tok.text,sizeof(tok.text),","); break;
        case '.': tok.type=HC_TOK_DOT; hc_copy_text(tok.text,sizeof(tok.text),"."); break;
        case '=': tok.type=HC_TOK_ASSIGN; hc_copy_text(tok.text,sizeof(tok.text),"="); break;
        case '+': tok.type=HC_TOK_PLUS; hc_copy_text(tok.text,sizeof(tok.text),"+"); break;
        case '-': tok.type=HC_TOK_MINUS; hc_copy_text(tok.text,sizeof(tok.text),"-"); break;
        case '*': tok.type=HC_TOK_STAR; hc_copy_text(tok.text,sizeof(tok.text),"*"); break;
        case '/': tok.type=HC_TOK_SLASH; hc_copy_text(tok.text,sizeof(tok.text),"/"); break;
        case '%': tok.type=HC_TOK_PERCENT; hc_copy_text(tok.text,sizeof(tok.text),"%"); break;
        case '<': tok.type=HC_TOK_LT; hc_copy_text(tok.text,sizeof(tok.text),"<"); break;
        case '>': tok.type=HC_TOK_GT; hc_copy_text(tok.text,sizeof(tok.text),">"); break;
        case '!': tok.type=HC_TOK_NOT; hc_copy_text(tok.text,sizeof(tok.text),"!"); break;
        case '&': tok.type=HC_TOK_AMP; hc_copy_text(tok.text,sizeof(tok.text),"&"); break;
        case '|': tok.type=HC_TOK_PIPE; hc_copy_text(tok.text,sizeof(tok.text),"|"); break;
        case '^': tok.type=HC_TOK_CARET; hc_copy_text(tok.text,sizeof(tok.text),"^"); break;
        case '~': tok.type=HC_TOK_TILDE; hc_copy_text(tok.text,sizeof(tok.text),"~"); break;
        case ':': tok.type=HC_TOK_COLON; hc_copy_text(tok.text,sizeof(tok.text),":"); break;
        default: tok.type=HC_TOK_ERROR; tok.text[0]=(char)ch; tok.text[1]='\0'; break;
    }
    return tok;
}

static void hc_advance(HCCompiler* c) { c->prev = c->cur; c->cur = hc_next(c); }
static int hc_accept(HCCompiler* c, HCTokenType t) { if (c->cur.type==t) { hc_advance(c); return 1; } return 0; }
static int hc_check(HCCompiler* c, HCTokenType t) { return c->cur.type==t; }
static void hc_expect(HCCompiler* c, HCTokenType t, const char* what) {
    if (!hc_accept(c,t) && !c->error) hc_set_error(c, "expected %s, got '%s'", what, c->cur.text);
}

static int hc_find_sym(HCCompiler* c, const char* name, int owner)
{
    for (int i=0;i<c->sym_count;i++) {
        if (c->syms[i].owner==owner && strcmp(c->syms[i].name,name)==0) return i;
    }
    return -1;
}
static int hc_add_sym(HCCompiler* c, const char* name, int owner, unsigned char type)
{
    if (hc_find_sym(c,name,owner) >= 0) return hc_find_sym(c,name,owner);
    if (c->sym_count >= HC_MAX_VARS) { hc_set_error(c,"too many variables"); return -1; }
    HCSymbol* s=&c->syms[c->sym_count];
    memset(s,0,sizeof(*s));
    strncpy(s->name, name, HC_MAX_NAME-1);
    s->name[HC_MAX_NAME-1] = '\0';
    s->owner = owner;
    s->type = type;
    return c->sym_count++;
}
static int hc_find_func(HCCompiler* c, const char* name)
{
    for (int i=0;i<c->func_count;i++) if (strcmp(c->funcs[i].name,name)==0) return i;
    return -1;
}
static int hc_add_func(HCCompiler* c, const char* name, unsigned char ret)
{
    if (hc_find_func(c,name) >= 0) return hc_find_func(c,name);
    if (c->func_count >= HC_MAX_FUNCS) { hc_set_error(c,"too many functions"); return -1; }
    HCFunc* f=&c->funcs[c->func_count];
    memset(f,0,sizeof(*f));
    strncpy(f->name,name,HC_MAX_NAME-1);
    f->ret_type = ret;
    f->emit_idx = -1;
    return c->func_count++;
}

/* The NWO VM numbers functions in the order their OP_FUNC_BEGIN appear in the
   bytecode.  The compiler's own table is numbered in order of first *mention*
   (a call can come before the definition), so the two numberings differ as
   soon as anything is called before it is defined.  Calls therefore record
   where their operand lives and get remapped to the definition order once
   all functions are known (hc_resolve_calls). */
static void hc_emit_call(HCCompiler* c, int fi, unsigned int argc)
{
    hc_emit_byte(c, OP_CALL);
    if (c->callfix_count >= HC_MAX_CALLFIX) { hc_set_error(c, "too many function calls (max 2048)"); return; }
    c->callfix[c->callfix_count++] = c->code_size;
    hc_emit_u32(c, (unsigned int)fi);
    hc_emit_u32(c, argc);
}

static void hc_resolve_calls(HCCompiler* c)
{
    for (int i=0;i<c->callfix_count && !c->error;i++) {
        unsigned int pos = c->callfix[i];
        unsigned int fi = (unsigned int)c->code[pos] | ((unsigned int)c->code[pos+1]<<8) |
                          ((unsigned int)c->code[pos+2]<<16) | ((unsigned int)c->code[pos+3]<<24);
        if (fi >= (unsigned int)c->func_count || c->funcs[fi].emit_idx < 0) {
            char msg[256]; unsigned p=0; msg[0]=0;
            hc_str_append(msg,sizeof(msg),&p,c->filename?c->filename:"<source>");
            hc_str_append(msg,sizeof(msg),&p,": call to undefined function '");
            hc_str_append(msg,sizeof(msg),&p,fi < (unsigned int)c->func_count ? c->funcs[fi].name : "?");
            hc_str_append(msg,sizeof(msg),&p,"'");
            hc_set_error(c,msg);
            return;
        }
        hc_patch_u32(c, pos, (unsigned int)c->funcs[fi].emit_idx);
    }
}

static void hc_emit_slot_load(HCCompiler* c, const char* name)
{
    int slot = hc_find_sym(c,name,c->current_owner);
    if (slot < 0 && c->current_owner != c->main_func) slot = hc_find_sym(c,name,c->main_func);
    if (slot >= 0) { hc_emit_byte(c, OP_LOAD); hc_emit_u32(c,(unsigned int)slot); return; }

    if (c->fixup_count >= HC_MAX_FIXUPS) { hc_set_error(c,"too many fixups"); return; }
    HCFixup* fx=&c->fixups[c->fixup_count++];
    strncpy(fx->name,name,HC_MAX_NAME-1); fx->name[HC_MAX_NAME-1]='\0';
    fx->owner=c->current_owner; fx->is_store=0; fx->pos=c->code_size+1;
    hc_emit_byte(c, OP_LOAD); hc_emit_u32(c, 0xFFFFFFFFu);
}
static void hc_emit_slot_store(HCCompiler* c, const char* name)
{
    int slot = hc_find_sym(c,name,c->current_owner);
    if (slot < 0 && c->current_owner != c->main_func) slot = hc_find_sym(c,name,c->main_func);
    if (slot >= 0) { hc_emit_byte(c, OP_STORE); hc_emit_u32(c,(unsigned int)slot); return; }
    if (c->fixup_count >= HC_MAX_FIXUPS) { hc_set_error(c,"too many fixups"); return; }
    HCFixup* fx=&c->fixups[c->fixup_count++];
    strncpy(fx->name,name,HC_MAX_NAME-1); fx->name[HC_MAX_NAME-1]='\0';
    fx->owner=c->current_owner; fx->is_store=1; fx->pos=c->code_size+1;
    hc_emit_byte(c, OP_STORE); hc_emit_u32(c, 0xFFFFFFFFu);
}
static void hc_emit_decl_slot(HCCompiler* c, const char* name, unsigned char type)
{
    int slot = hc_add_sym(c,name,c->current_owner,type);
    if (slot < 0) return;
    hc_emit_byte(c, OP_DECLARE);
    hc_emit_u32(c,(unsigned int)slot);
    hc_emit_byte(c, type);
}

static void hc_process_fixups(HCCompiler* c)
{
    for (int i=0;i<c->fixup_count && !c->error;i++) {
        HCFixup* fx=&c->fixups[i];
        int slot = hc_find_sym(c, fx->name, fx->owner);
        if (slot < 0 && fx->owner != c->main_func) slot = hc_find_sym(c, fx->name, c->main_func);
        if (slot < 0) {

            { unsigned p=0; c->err_msg[0]=0; hc_str_append(c->err_msg,sizeof(c->err_msg),&p,c->filename?c->filename:"<source>"); hc_str_append(c->err_msg,sizeof(c->err_msg),&p,": undefined symbol '"); hc_str_append(c->err_msg,sizeof(c->err_msg),&p,fx->name); hc_str_append(c->err_msg,sizeof(c->err_msg),&p,"'"); }
            { unsigned p=0; g_hc_err[0]=0; hc_str_append(g_hc_err,sizeof(g_hc_err),&p,c->err_msg);}
            c->error=1; return;
        }
        hc_patch_u32(c, (unsigned int)fx->pos, (unsigned int)slot);
    }
}

static void hc_parse_expression(HCCompiler* c);
static void hc_parse_statement(HCCompiler* c);
static void hc_parse_block(HCCompiler* c);

static int hc_is_type_tok(HCTokenType t)
{
    switch(t){
        case HC_TOK_KW_U0: case HC_TOK_KW_I64: case HC_TOK_KW_I32: case HC_TOK_KW_I16:
        case HC_TOK_KW_I8: case HC_TOK_KW_U64: case HC_TOK_KW_U32: case HC_TOK_KW_U16:
        case HC_TOK_KW_U8: case HC_TOK_KW_BOOL: case HC_TOK_KW_F64:
            return 1;
        default: return 0;
    }
}
static unsigned char hc_type_byte_from_tok(HCTokenType t)
{
    switch(t){
        case HC_TOK_KW_F64: return 2;
        case HC_TOK_KW_U0: return 0;
        default: return 1;
    }
}


/* TempleOS-style alternative names -> the canonical builtin names used below */
static void hc_alias(char* name)
{
    static const char* const map[][2] = {
        {"AbsI64","Abs"}, {"MinI64","Min"}, {"MaxI64","Max"}, {"ClampI64","Clamp"},
        {"SignI64","Sgn"}, {"Sign","Sgn"}, {"GetChar","GetKey"}, {"ScanChar","PollKey"},
        {"DocClear","Cls"}, {"GetNum","GetI64"}, {"tS","Uptime"}, {"Msleep","Sleep"},
        {"MsX","MouseX"}, {"MsY","MouseY"}, {"MsButtons","MouseButtons"}, {"Color","TextColor"},
        {0,0}
    };
    for (int i=0; map[i][0]; i++)
        if (strcmp(name, map[i][0])==0) { strncpy(name, map[i][1], HC_MAX_NAME-1); name[HC_MAX_NAME-1]='\0'; return; }
}

/* Extra value-returning builtins built from existing VM opcodes.  Arguments
   are already on the stack.  Returns 1 if handled (a value was pushed). */
static void hc_emit_window_loop(HCCompiler* c);
static void hc_parse_button(HCCompiler* c);
static void hc_parse_expression(HCCompiler* c);

static int hc_emit_extra_builtin(HCCompiler* c, const char* name, int argc)
{
    if (hc_find_func(c,name) >= 0) return 0;   /* user function wins */
    {
        static const struct { const char* name; unsigned char argc, sub; } g3d[] = {
            {"MeshBegin",0,G3D_MESH_BEGIN}, {"MeshEnd",0,G3D_MESH_END},
            {"Tri3D",10,G3D_TRI},           {"Camera3D",6,G3D_CAMERA},
            {"Clear3D",1,G3D_CLEAR},        {"DrawMesh",0,G3D_DRAW_MESH},
            {"Show3D",0,G3D_SHOW},           {"CloseWindow",0,G3D_CLOSE},
            {"KeyDown",1,G3D_KEYDOWN},       {"Rotate3D",3,G3D_ROTATE},
            {"Forward3D",1,G3D_FORWARD},     {"MouseCursor",1,G3D_MOUSE},       {"GrWidth",0,G3D_WIDTH},
            {"GrHeight",0,G3D_HEIGHT},
            {"ArgCount",0,G3D_ARGC},         {"ArgStr",1,G3D_ARGSTR},
            {"FOpen",1,G3D_FOPEN},           {"FByte",1,G3D_FBYTE},
            {"Snd",1,G3D_SOUND},             {"TimeMs",0,G3D_TIME_MS},
        };
        for (unsigned i=0;i<sizeof(g3d)/sizeof(g3d[0]);i++) {
            if (strcmp(name,g3d[i].name)!=0) continue;
            if (g3d[i].sub==G3D_CAMERA && argc==3) {    /* position only */
                hc_emit_byte(c, OP_GFX3D);
                hc_emit_byte(c, G3D_CAMERA_AT);
                hc_emit_int(c, 0);
                return 1;
            }
            if (argc!=g3d[i].argc) { hc_set_error(c,"%s: expected %d arguments",name,(int)g3d[i].argc); return 1; }
            hc_emit_byte(c, OP_GFX3D);
            hc_emit_byte(c, g3d[i].sub);
            if (g3d[i].sub < G3D_KEYDOWN)
                hc_emit_int(c, 0);      /* every builtin leaves a value */
            return 1;
        }
    }
    if (argc==0) {
        if (strcmp(name,"Uptime")==0)       { hc_emit_byte(c, OP_UPTIME_SEC);  return 1; }
        if (strcmp(name,"Hour")==0)         { hc_emit_byte(c, OP_TIME_HOUR);   return 1; }
        if (strcmp(name,"Minute")==0)       { hc_emit_byte(c, OP_TIME_MINUTE); return 1; }
        if (strcmp(name,"Second")==0)       { hc_emit_byte(c, OP_TIME_SECOND); return 1; }
        if (strcmp(name,"MouseX")==0)       { hc_emit_byte(c, OP_MOUSE_X);     return 1; }
        if (strcmp(name,"MouseY")==0)       { hc_emit_byte(c, OP_MOUSE_Y);     return 1; }
        if (strcmp(name,"MouseButtons")==0) { hc_emit_byte(c, OP_MOUSE_BTN);   return 1; }
        if (strcmp(name,"PrintTime")==0)    { hc_emit_byte(c, OP_TIME_PRINT); hc_emit_int(c,0); return 1; }
        if (strcmp(name,"Yield")==0)        { hc_emit_int(c,1); hc_emit_byte(c, OP_SLEEP); hc_emit_int(c,0); return 1; }
        if (strcmp(name,"RandU16")==0)      { hc_emit_int(c,65536); hc_emit_byte(c, OP_RAND); return 1; }
        if (strcmp(name,"RandU8")==0)       { hc_emit_int(c,256);   hc_emit_byte(c, OP_RAND); return 1; }
        if (strcmp(name,"Rand100")==0)      { hc_emit_int(c,100);   hc_emit_byte(c, OP_RAND); return 1; }
    }
    if (argc==1) {
        if (strcmp(name,"TextColor")==0)    { hc_emit_byte(c, OP_COLOR); hc_emit_int(c,0); return 1; }
        if (strcmp(name,"Sqr")==0)          { /* x*x without a dup opcode: not available */ return 0; }
    }
    if (argc==5) {
        /* the opcode itself leaves the result (1 = saved) */
        if (strcmp(name,"GrSavePNG")==0)    { hc_emit_byte(c, 0xF9); return 1; }
        if (strcmp(name,"GrSaveJPG")==0)    { hc_emit_byte(c, 0xFA); return 1; }
    }
    return 0;
}

/* Print("fmt %d %s %c %%\n", args...) - TempleOS style, compile-time format.
   The current token must be the format string literal. */
static void hc_parse_print_format(HCCompiler* c)
{
    char str[HC_MAX_STR]; char buf[HC_MAX_STR]; int bi=0;
    hc_advance(c);
    strncpy(str,c->prev.text,HC_MAX_STR-1); str[HC_MAX_STR-1]='\0';
    for (char* p=str; *p && !c->error; p++) {
        if (*p==0x01) { if (bi<HC_MAX_STR-1) buf[bi++]='{'; continue; }
        if (*p==0x02) { if (bi<HC_MAX_STR-1) buf[bi++]='}'; continue; }
        if (*p=='%' && p[1]=='%') { if (bi<HC_MAX_STR-1) buf[bi++]='%'; p++; continue; }
        if (*p=='%') {
            char* q=p+1;
            while ((*q>='0'&&*q<='9')||*q=='.'||*q=='-'||*q=='l'||*q=='h') q++;
            if (*q=='d'||*q=='i'||*q=='u'||*q=='s'||*q=='c'||*q=='x'||*q=='X') {
                buf[bi]='\0';
                if (bi>0) { hc_emit_string(c,buf); hc_emit_byte(c,OP_OUT); bi=0; }
                if (!hc_accept(c, HC_TOK_COMMA)) { hc_set_error(c,"Print: missing argument for %%%s", "format"); return; }
                hc_parse_expression(c);
                if (*q=='c') { hc_emit_byte(c, OP_GFX3D); hc_emit_byte(c, G3D_CHR); }
                hc_emit_byte(c, OP_OUT);
                p=q; continue;
            }
        }
        if (*p=='\n') {
            buf[bi]='\0';
            if (bi>0) { hc_emit_string(c,buf); hc_emit_byte(c,OP_OUT); }
            hc_emit_byte(c,OP_OUT_ENDL); bi=0; continue;
        }
        if (bi<HC_MAX_STR-1) buf[bi++]=*p;
    }
    buf[bi]='\0';
    if (bi>0) { hc_emit_string(c,buf); hc_emit_byte(c,OP_OUT); }
    while (hc_accept(c, HC_TOK_COMMA)) { hc_parse_expression(c); hc_emit_byte(c, OP_POP); }
}

/* Global arrays ("I64 a[10];" outside any function) live in the VM array pool. */
static int hc_find_array(HCCompiler* c, const char* name)
{
    int slot = hc_find_sym(c, name, 0);
    if (slot < 0 || !c->syms[slot].is_array) return -1;
    return slot;
}

/* name[i] = v;  name[i] += v;  name[i] -= v;  name[i]++;  name[i]--;
   The "[" is the current token. */
static void hc_parse_array_statement(HCCompiler* c, int slot)
{
    hc_advance(c);
    HCLexer lex = c->lex; HCToken cur = c->cur; HCToken prev = c->prev;
    hc_parse_expression(c);                               /* index */
    hc_expect(c, HC_TOK_RBRACKET, "']'");

    unsigned char op = 0;
    int one = 0;
    if (hc_check(c, HC_TOK_PLUSEQ)) op = OP_ADD;
    else if (hc_check(c, HC_TOK_MINUSEQ)) op = OP_SUB;
    else if (hc_check(c, HC_TOK_PLUSPLUS)) { op = OP_ADD; one = 1; }
    else if (hc_check(c, HC_TOK_MINUSMINUS)) { op = OP_SUB; one = 1; }
    else if (!hc_check(c, HC_TOK_ASSIGN)) { hc_set_error(c, "expected assignment to array element"); return; }

    if (op) {   /* parse the index a second time to read the old value */
        c->lex = lex; c->cur = cur; c->prev = prev;
        hc_parse_expression(c);
        hc_expect(c, HC_TOK_RBRACKET, "']'");
        hc_emit_byte(c, OP_LOAD_ARR); hc_emit_u32(c, (unsigned int)slot);
    }
    hc_advance(c);                                        /* the operator */
    if (one) hc_emit_int(c, 1);
    else hc_parse_expression(c);
    if (op) hc_emit_byte(c, op);
    hc_emit_byte(c, OP_STORE_ARR); hc_emit_u32(c, (unsigned int)slot);
    hc_expect(c, HC_TOK_SEMI, "';'");
}

static void hc_parse_primary(HCCompiler* c)
{
    if (c->error) return;
    if (hc_accept(c, HC_TOK_NUMBER)) {
        int isf=0; for(int i=0;c->prev.text[i];i++) if(c->prev.text[i]=='.'){isf=1;break;}
        if (isf) {
            hc_emit_byte(c, OP_PUSH_FLOAT);
            union { double d; unsigned char b[8]; unsigned long long u; } u; u.d = c->prev.fnum;
            for(int i=0;i<8;i++) hc_emit_byte(c, u.b[i]);
        } else {
            hc_emit_int(c, c->prev.num);
        }
        return;
    }
    if (hc_accept(c, HC_TOK_CHAR)) {
        hc_emit_byte(c, OP_PUSH_CHAR);
        hc_emit_u32(c, (unsigned int)(unsigned char)c->prev.num);
        return;
    }
    if (hc_accept(c, HC_TOK_STRING)) {
        hc_emit_string(c, c->prev.text);
        return;
    }
    if (hc_accept(c, HC_TOK_KW_TRUE)) { hc_emit_byte(c, OP_PUSH_BOOL); hc_emit_byte(c,1); return; }
    if (hc_accept(c, HC_TOK_KW_FALSE)) { hc_emit_byte(c, OP_PUSH_BOOL); hc_emit_byte(c,0); return; }

    if (hc_accept(c, HC_TOK_IDENT)) {
        char name[HC_MAX_NAME]; strncpy(name, c->prev.text, HC_MAX_NAME-1); name[HC_MAX_NAME-1]='\0';
        if (hc_find_func(c,name) < 0) hc_alias(name);
        if (hc_accept(c, HC_TOK_LPAREN)) {

            if (strcmp(name,"StrPrint")==0) {
                int argc = 0;
                if (!hc_check(c, HC_TOK_RPAREN)) {
                    do { hc_parse_expression(c); hc_emit_byte(c, OP_OUT); argc++; } while (hc_accept(c, HC_TOK_COMMA));
                }
                hc_expect(c, HC_TOK_RPAREN, "')'");
                (void)argc;
                hc_emit_int(c, 0);
                return;
            }

            int argc = 0;
            if (!hc_check(c, HC_TOK_RPAREN)) {
                do {
                    hc_parse_expression(c);
                    argc++;
                } while (hc_accept(c, HC_TOK_COMMA));
            }
            hc_expect(c, HC_TOK_RPAREN, "')'");

            if (strcmp(name,"Abs")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_ABS); return; }
            if (strcmp(name,"Sqrt")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_SQRT); return; }
            if (strcmp(name,"Pow")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_POW); return; }
            if (strcmp(name,"Sin")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_SIN); return; }
            if (strcmp(name,"Cos")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_COS); return; }
            if (strcmp(name,"ToI64")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_TO_INT); return; }
            if (strcmp(name,"ToF64")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_TO_FLOAT); return; }
            if (strcmp(name,"ToBool")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_TO_BOOL); return; }
            if (strcmp(name,"StrLen")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRLEN); return; }
            if (strcmp(name,"StrCmp")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRCMP); return; }
            if (strcmp(name,"StrNCmp")==0 && argc>=3) { for(int i=3;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRNCMP); return; }
            if (strcmp(name,"StrCopy")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRCOPY); return; }
            if (strcmp(name,"StrCat")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRCAT); return; }
            if (strcmp(name,"StrFind")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRFIND); return; }
            if (strcmp(name,"MAlloc")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_MALLOC); return; }
            if (strcmp(name,"Free")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_FREE); hc_emit_int(c,0); return; }
            if (strcmp(name,"MSize")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_MSIZE); return; }
            if (strcmp(name,"MemSet")==0 && argc>=3) { for(int i=3;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_MEMSET); hc_emit_int(c,0); return; }
            if (strcmp(name,"MemCopy")==0 && argc>=3) { for(int i=3;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_MEMCPY); hc_emit_int(c,0); return; }
            if (strcmp(name,"Min")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_MIN); return; }
            if (strcmp(name,"Max")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_MAX); return; }
            if (strcmp(name,"Clamp")==0 && argc>=3) { for(int i=3;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_CLAMP); return; }
            if (strcmp(name,"Rand")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_RAND); return; }
            if (strcmp(name,"StrEq")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STREQ); return; }
            if (strcmp(name,"Sgn")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_SGN); return; }
            if (strcmp(name,"Sleep")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_SLEEP); hc_emit_int(c,0); return; }
            if (strcmp(name,"GetKey")==0 && argc==0) { hc_emit_byte(c, OP_GETKEY); return; }
            if (strcmp(name,"PollKey")==0 && argc==0) { hc_emit_byte(c, OP_POLLKEY); return; }
            if (strcmp(name,"GetI64")==0 && argc==0) { hc_emit_byte(c, OP_IN); return; }
            if (hc_emit_extra_builtin(c, name, argc)) return;
            if (strcmp(name,"Cls")==0 && argc==0) { hc_emit_byte(c, OP_CLEAR); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrLine")==0 && argc==5) { hc_emit_byte(c, OP_DRAW_LINE); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrRect")==0 && argc==5) { hc_emit_byte(c, OP_RECT); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrPrint")==0 && argc==4) { hc_emit_byte(c, OP_DRAW_TEXT); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrEllipse")==0 && argc==7) { hc_emit_byte(c, OP_ELLIPSE); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrCircle")==0 && argc==4) { hc_emit_byte(c, OP_CIRCLE); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrTri")==0 && argc==7) { hc_emit_byte(c, OP_DRAW_TRI); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrCube3D")==0 && argc==7) { hc_emit_byte(c, OP_DRAW_CUBE3D); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrLine3D")==0 && argc==10) { hc_emit_byte(c, OP_DRAW_LINE3D); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrPyramid3D")==0 && argc==7) { hc_emit_byte(c, OP_DRAW_PYRAMID); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrBubble")==0 && argc==4) { hc_emit_byte(c, OP_BUBBLE); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrGradient")==0 && argc==6) { hc_emit_byte(c, OP_GRADIENT); hc_emit_int(c,0); return; }
            if (strcmp(name,"GrInt")==0 && argc==4) { hc_emit_byte(c, OP_DRAW_INT); hc_emit_int(c,0); return; }
            if (strcmp(name,"Flush")==0 && argc==0) { hc_emit_byte(c, OP_FLUSH); hc_emit_int(c,0); return; }
            if (strcmp(name,"WindowLoop")==0 && argc==0) { hc_emit_window_loop(c); hc_emit_int(c,0); return; }
            if (strcmp(name,"PutChar")==0 && argc==1) { hc_emit_byte(c, OP_GFX3D); hc_emit_byte(c, G3D_CHR); hc_emit_byte(c, OP_OUT); hc_emit_int(c,0); return; }
            if (strcmp(name,"PutStr")==0 && argc==1) { hc_emit_byte(c, OP_OUT); hc_emit_int(c,0); return; }
            if (strcmp(name,"Print")==0) { for(int i=0;i<argc;i++) hc_emit_byte(c, OP_POP); hc_emit_int(c,0); return; }

            int fi = hc_find_func(c, name);
            if (fi < 0) {

                fi = hc_add_func(c, name, 1);
            }
            hc_emit_call(c, fi, (unsigned int)argc);
            return;
        }

        if (hc_check(c, HC_TOK_LBRACKET)) {
            int arr = hc_find_array(c, name);
            if (arr < 0) { hc_set_error(c, "'%s' is not a global array", name); return; }
            hc_advance(c);
            hc_parse_expression(c);
            hc_expect(c, HC_TOK_RBRACKET, "']'");
            hc_emit_byte(c, OP_LOAD_ARR); hc_emit_u32(c, (unsigned int)arr);
            return;
        }

        hc_emit_slot_load(c, name);
        return;
    }

    if (hc_accept(c, HC_TOK_LPAREN)) {
        hc_parse_expression(c);
        hc_expect(c, HC_TOK_RPAREN, "')'");
        return;
    }

    hc_set_error(c, "unexpected token '%s' in expression", c->cur.text);
}

static void hc_parse_unary(HCCompiler* c)
{
    if (hc_accept(c, HC_TOK_MINUS)) { hc_parse_unary(c); hc_emit_int(c, -1); hc_emit_byte(c, OP_MUL); return; }
    if (hc_accept(c, HC_TOK_NOT)) { hc_parse_unary(c); hc_emit_byte(c, OP_NOT); return; }
    if (hc_accept(c, HC_TOK_TILDE)) { hc_parse_unary(c); hc_emit_byte(c, OP_BIT_NOT); return; }
    if (hc_accept(c, HC_TOK_PLUS)) { hc_parse_unary(c); return; }

    hc_parse_primary(c);
}

static void hc_parse_mul(HCCompiler* c)
{
    hc_parse_unary(c);
    while (!c->error) {
        if (hc_accept(c, HC_TOK_STAR)) { hc_parse_unary(c); hc_emit_byte(c, OP_MUL); }
        else if (hc_accept(c, HC_TOK_SLASH)) { hc_parse_unary(c); hc_emit_byte(c, OP_DIV); }
        else if (hc_accept(c, HC_TOK_PERCENT)) { hc_parse_unary(c); hc_emit_byte(c, OP_MOD); }
        else break;
    }
}
static void hc_parse_add(HCCompiler* c)
{
    hc_parse_mul(c);
    while (!c->error) {
        if (hc_accept(c, HC_TOK_PLUS)) { hc_parse_mul(c); hc_emit_byte(c, OP_ADD); }
        else if (hc_accept(c, HC_TOK_MINUS)) { hc_parse_mul(c); hc_emit_byte(c, OP_SUB); }
        else break;
    }
}
static void hc_parse_shift(HCCompiler* c)
{
    hc_parse_add(c);
    while (!c->error) {
        if (hc_accept(c, HC_TOK_SHL)) { hc_parse_add(c); hc_emit_byte(c, OP_SHL); }
        else if (hc_accept(c, HC_TOK_SHR)) { hc_parse_add(c); hc_emit_byte(c, OP_SHR); }
        else break;
    }
}
static void hc_parse_rel(HCCompiler* c)
{
    hc_parse_shift(c);
    while (!c->error) {
        if (hc_accept(c, HC_TOK_LT)) { hc_parse_shift(c); hc_emit_byte(c, OP_LT); }
        else if (hc_accept(c, HC_TOK_GT)) { hc_parse_shift(c); hc_emit_byte(c, OP_GT); }
        else if (hc_accept(c, HC_TOK_LE)) { hc_parse_shift(c); hc_emit_byte(c, OP_LTE); }
        else if (hc_accept(c, HC_TOK_GE)) { hc_parse_shift(c); hc_emit_byte(c, OP_GTE); }
        else break;
    }
}
static void hc_parse_eq(HCCompiler* c)
{
    hc_parse_rel(c);
    while (!c->error) {
        if (hc_accept(c, HC_TOK_EQ)) { hc_parse_rel(c); hc_emit_byte(c, OP_EQ); }
        else if (hc_accept(c, HC_TOK_NEQ)) { hc_parse_rel(c); hc_emit_byte(c, OP_NEQ); }
        else break;
    }
}
static void hc_parse_bitand(HCCompiler* c){ hc_parse_eq(c); while(!c->error && hc_accept(c,HC_TOK_AMP)){ hc_parse_eq(c); hc_emit_byte(c,OP_BIT_AND_BIN);} }
static void hc_parse_bitxor(HCCompiler* c){ hc_parse_bitand(c); while(!c->error && hc_accept(c,HC_TOK_CARET)){ hc_parse_bitand(c); hc_emit_byte(c,OP_BIT_XOR_BIN);} }
static void hc_parse_bitor(HCCompiler* c){ hc_parse_bitxor(c); while(!c->error && hc_accept(c,HC_TOK_PIPE)){ hc_parse_bitxor(c); hc_emit_byte(c,OP_BIT_OR_BIN);} }
static void hc_parse_land(HCCompiler* c){ hc_parse_bitor(c); while(!c->error && hc_accept(c,HC_TOK_AND)){ hc_parse_bitor(c); hc_emit_byte(c,OP_AND);} }
static void hc_parse_lor(HCCompiler* c){ hc_parse_land(c); while(!c->error && hc_accept(c,HC_TOK_OR)){ hc_parse_land(c); hc_emit_byte(c,OP_OR);} }

static void hc_parse_expression(HCCompiler* c) { hc_parse_lor(c); }

static void hc_parse_statement(HCCompiler* c)
{
    if (c->error) return;

    if (hc_accept(c, HC_TOK_SEMI)) return;

    if (hc_check(c, HC_TOK_LBRACE)) { hc_parse_block(c); return; }

    if (hc_accept(c, HC_TOK_KW_RETURN)) {
        if (!hc_check(c, HC_TOK_SEMI)) {
            hc_parse_expression(c);
            hc_emit_byte(c, OP_RETURN);
        } else {
            hc_emit_byte(c, OP_RETURN_VOID);
        }
        hc_expect(c, HC_TOK_SEMI, "';'");
        return;
    }

    if (hc_accept(c, HC_TOK_KW_IF)) {
        hc_expect(c, HC_TOK_LPAREN, "'('");
        hc_parse_expression(c);
        hc_expect(c, HC_TOK_RPAREN, "')'");
        unsigned int jz = hc_emit_jump(c, OP_JUMP_IF_ZERO);
        hc_parse_statement(c);
        if (hc_accept(c, HC_TOK_KW_ELSE)) {
            unsigned int jmp = hc_emit_jump(c, OP_JUMP);
            hc_patch_u32(c, jz, c->code_size);
            hc_parse_statement(c);
            hc_patch_u32(c, jmp, c->code_size);
        } else {
            hc_patch_u32(c, jz, c->code_size);
        }
        return;
    }

    if (hc_accept(c, HC_TOK_KW_WHILE)) {
        unsigned int loop_start = c->code_size;
        hc_expect(c, HC_TOK_LPAREN, "'('");
        hc_parse_expression(c);
        hc_expect(c, HC_TOK_RPAREN, "')'");
        unsigned int jz = hc_emit_jump(c, OP_JUMP_IF_ZERO);
        int prev_break = c->break_count;
        int prev_cont = c->continue_count;
        c->loop_start[c->loop_depth < 16 ? c->loop_depth : 15] = (long)loop_start;
        c->loop_depth++;
        hc_parse_statement(c);
        c->loop_depth--;
        hc_emit_byte(c, OP_JUMP);
        hc_emit_u32(c, loop_start);
        hc_patch_u32(c, jz, c->code_size);

        for (int i=prev_break;i<c->break_count;i++) hc_patch_u32(c, (unsigned int)c->break_patch[i], c->code_size);
        c->break_count = prev_break;

        for (int i=prev_cont;i<c->continue_count;i++) hc_patch_u32(c, (unsigned int)c->continue_patch[i], loop_start);
        c->continue_count = prev_cont;
        return;
    }

    if (hc_accept(c, HC_TOK_KW_DO)) {
        unsigned int loop_start = c->code_size;
        int prev_break = c->break_count;
        int prev_cont = c->continue_count;
        unsigned int cont_target_pos_placeholder = 0; (void)cont_target_pos_placeholder;
        c->loop_start[c->loop_depth < 16 ? c->loop_depth : 15] = (long)loop_start;
        c->loop_depth++;
        hc_parse_statement(c);
        c->loop_depth--;
        hc_expect(c, HC_TOK_KW_WHILE, "'while'");
        unsigned int cond_pos = c->code_size;

        for (int i=prev_cont;i<c->continue_count;i++) hc_patch_u32(c, (unsigned int)c->continue_patch[i], cond_pos);
        c->continue_count = prev_cont;
        hc_expect(c, HC_TOK_LPAREN, "'('");
        hc_parse_expression(c);
        hc_expect(c, HC_TOK_RPAREN, "')'");
        hc_expect(c, HC_TOK_SEMI, "';'");
        hc_emit_byte(c, OP_JUMP_IF_NOT_ZERO);
        hc_emit_u32(c, loop_start);
        for (int i=prev_break;i<c->break_count;i++) hc_patch_u32(c, (unsigned int)c->break_patch[i], c->code_size);
        c->break_count = prev_break;
        return;
    }

    if (hc_accept(c, HC_TOK_KW_FOR)) {
        hc_expect(c, HC_TOK_LPAREN, "'('");

        if (!hc_check(c, HC_TOK_SEMI)) {

            if (hc_is_type_tok(c->cur.type)) {

                HCTokenType tt = c->cur.type; hc_advance(c);
                if (!hc_check(c, HC_TOK_IDENT)) { hc_set_error(c,"expected identifier in for-init"); return; }
                char name[HC_MAX_NAME]; strncpy(name,c->cur.text,HC_MAX_NAME-1); name[HC_MAX_NAME-1]='\0'; hc_advance(c);
                hc_emit_decl_slot(c, name, hc_type_byte_from_tok(tt));
                if (hc_accept(c, HC_TOK_ASSIGN)) { hc_parse_expression(c); hc_emit_slot_store(c,name); }
                else { hc_emit_int(c,0); hc_emit_slot_store(c,name); }
            } else {
                hc_parse_expression(c); hc_emit_byte(c, OP_POP);
            }
        }
        hc_expect(c, HC_TOK_SEMI, "';'");
        unsigned int cond_pos = c->code_size;
        unsigned int jz = 0; int has_cond = 0;
        if (!hc_check(c, HC_TOK_SEMI)) { hc_parse_expression(c); jz = hc_emit_jump(c, OP_JUMP_IF_ZERO); has_cond=1; }
        hc_expect(c, HC_TOK_SEMI, "';'");

        unsigned int jmp_to_body = hc_emit_jump(c, OP_JUMP);
        unsigned int post_pos = c->code_size;
        if (!hc_check(c, HC_TOK_RPAREN)) {

            if (hc_check(c, HC_TOK_IDENT)) {

                HCLexer saved_lex = c->lex; HCToken saved_cur = c->cur; HCToken saved_prev = c->prev;
                char name[HC_MAX_NAME]; strncpy(name,c->cur.text,HC_MAX_NAME-1); name[HC_MAX_NAME-1]='\0';
                hc_advance(c);
                if (hc_accept(c, HC_TOK_PLUSPLUS)) {
                    hc_emit_slot_load(c,name); hc_emit_int(c,1); hc_emit_byte(c,OP_ADD); hc_emit_slot_store(c,name);
                } else if (hc_accept(c, HC_TOK_MINUSMINUS)) {
                    hc_emit_slot_load(c,name); hc_emit_int(c,1); hc_emit_byte(c,OP_SUB); hc_emit_slot_store(c,name);
                } else if (hc_accept(c, HC_TOK_ASSIGN)) {
                    hc_parse_expression(c); hc_emit_slot_store(c,name);
                } else if (hc_accept(c, HC_TOK_PLUSEQ)) {
                    hc_emit_slot_load(c,name); hc_parse_expression(c); hc_emit_byte(c,OP_ADD); hc_emit_slot_store(c,name);
                } else if (hc_accept(c, HC_TOK_MINUSEQ)) {
                    hc_emit_slot_load(c,name); hc_parse_expression(c); hc_emit_byte(c,OP_SUB); hc_emit_slot_store(c,name);
                } else {

                    c->lex=saved_lex; c->cur=saved_cur; c->prev=saved_prev;
                    hc_parse_expression(c); hc_emit_byte(c, OP_POP);
                }
            } else {
                hc_parse_expression(c); hc_emit_byte(c, OP_POP);
            }
        }
        hc_emit_byte(c, OP_JUMP); hc_emit_u32(c, cond_pos);
        unsigned int body_pos = c->code_size;
        hc_patch_u32(c, jmp_to_body, body_pos);
        hc_expect(c, HC_TOK_RPAREN, "')'");
        int prev_break = c->break_count;
        int prev_cont = c->continue_count;
        c->loop_depth++;
        hc_parse_statement(c);
        c->loop_depth--;

        hc_emit_byte(c, OP_JUMP); hc_emit_u32(c, post_pos);
        unsigned int end_pos = c->code_size;
        if (has_cond) hc_patch_u32(c, jz, end_pos);
        for (int i=prev_break;i<c->break_count;i++) hc_patch_u32(c, (unsigned int)c->break_patch[i], end_pos);
        c->break_count = prev_break;
        for (int i=prev_cont;i<c->continue_count;i++) hc_patch_u32(c, (unsigned int)c->continue_patch[i], post_pos);
        c->continue_count = prev_cont;
        return;
    }

    if (hc_accept(c, HC_TOK_KW_BREAK)) {
        hc_expect(c, HC_TOK_SEMI, "';'");
        if (c->break_count < 64) c->break_patch[c->break_count++] = (long)hc_emit_jump(c, OP_JUMP);
        return;
    }
    if (hc_accept(c, HC_TOK_KW_CONTINUE)) {
        hc_expect(c, HC_TOK_SEMI, "';'");
        if (c->continue_count < 64) c->continue_patch[c->continue_count++] = (long)hc_emit_jump(c, OP_JUMP);
        return;
    }

    if (hc_is_type_tok(c->cur.type)) {
        HCTokenType tt = c->cur.type; hc_advance(c);

        do {
            if (!hc_check(c, HC_TOK_IDENT)) { hc_set_error(c,"expected identifier in declaration"); return; }
            char name[HC_MAX_NAME]; strncpy(name,c->cur.text,HC_MAX_NAME-1); name[HC_MAX_NAME-1]='\0';
            hc_advance(c);

            if (hc_accept(c, HC_TOK_LBRACKET)) {

                int depth=1;
                while (!c->error && depth>0 && !hc_check(c,HC_TOK_EOF)) {
                    if (hc_check(c,HC_TOK_LBRACKET)) depth++;
                    else if (hc_check(c,HC_TOK_RBRACKET)) { depth--; if(depth==0) break; }
                    hc_advance(c);
                }
                hc_expect(c, HC_TOK_RBRACKET, "']'");

                hc_emit_decl_slot(c, name, hc_type_byte_from_tok(tt));
                if (hc_accept(c, HC_TOK_ASSIGN)) { hc_parse_expression(c); hc_emit_slot_store(c,name); }
                else { hc_emit_int(c,0); hc_emit_slot_store(c,name); }
            } else {
                hc_emit_decl_slot(c, name, hc_type_byte_from_tok(tt));
                if (hc_accept(c, HC_TOK_ASSIGN)) {
                    hc_parse_expression(c);
                    hc_emit_slot_store(c,name);
                } else {
                    hc_emit_int(c,0); hc_emit_slot_store(c,name);
                }
            }
        } while (hc_accept(c, HC_TOK_COMMA));
        hc_expect(c, HC_TOK_SEMI, "';'");
        return;
    }

    if (hc_check(c, HC_TOK_STRING)) {
        hc_advance(c);
        char str[HC_MAX_STR]; strncpy(str,c->prev.text,HC_MAX_STR-1); str[HC_MAX_STR-1]='\0';
        int has_fmt = 0;
        for (int i=0; str[i] && !has_fmt; i++) {
            if (str[i]=='\\' && (str[i+1]=='{' || str[i+1]=='}')) { i++; continue; }
            if (str[i]=='{' && str[i+1]=='}') has_fmt = 1;
        }

        char buf[HC_MAX_STR];
        int bi = 0;
        int argi = 0;
        char* p = str;
        while (*p && !c->error) {
            if (*p == 0x01) { if (bi < HC_MAX_STR-1) buf[bi++] = '{'; p++; continue; }
            if (*p == 0x02) { if (bi < HC_MAX_STR-1) buf[bi++] = '}'; p++; continue; }
            if (*p == '{' && p[1] == '}') {
                buf[bi] = '\0';
                if (bi > 0) { hc_emit_string(c, buf); hc_emit_byte(c, OP_OUT); bi = 0; }
                if (!hc_accept(c, HC_TOK_COMMA)) { hc_set_error(c, "expected ',' and argument for {}"); return; }
                hc_parse_expression(c);
                hc_emit_byte(c, OP_OUT);
                argi++;
                p += 2;
                continue;
            }
            if (*p == '\n') {
                buf[bi] = '\0';
                if (bi > 0) { hc_emit_string(c, buf); hc_emit_byte(c, OP_OUT); }
                hc_emit_byte(c, OP_OUT_ENDL);
                bi = 0;
                p++;
                continue;
            }
            if (bi < HC_MAX_STR-1) buf[bi++] = *p;
            p++;
        }
        buf[bi] = '\0';
        if (bi > 0) { hc_emit_string(c, buf); hc_emit_byte(c, OP_OUT); }
        (void)has_fmt; (void)argi;
        while (hc_accept(c, HC_TOK_COMMA)) {
            hc_parse_expression(c);
            hc_emit_byte(c, OP_POP);
        }
        hc_expect(c, HC_TOK_SEMI, "';'");
        return;
    }

    if (hc_check(c, HC_TOK_IDENT)) {

        HCLexer saved_lex = c->lex; HCToken saved_cur = c->cur; HCToken saved_prev = c->prev;
        char name[HC_MAX_NAME]; strncpy(name,c->cur.text,HC_MAX_NAME-1); name[HC_MAX_NAME-1]='\0';
        hc_advance(c);
        if (hc_check(c, HC_TOK_LBRACKET) && hc_find_array(c, name) >= 0) {
            hc_parse_array_statement(c, hc_find_array(c, name));
            return;
        }
        if (hc_accept(c, HC_TOK_ASSIGN)) {
            hc_parse_expression(c); hc_emit_slot_store(c,name); hc_expect(c, HC_TOK_SEMI,"';'"); return;
        }
        if (hc_accept(c, HC_TOK_PLUSEQ)) { hc_emit_slot_load(c,name); hc_parse_expression(c); hc_emit_byte(c,OP_ADD); hc_emit_slot_store(c,name); hc_expect(c,HC_TOK_SEMI,"';'"); return; }
        if (hc_accept(c, HC_TOK_MINUSEQ)) { hc_emit_slot_load(c,name); hc_parse_expression(c); hc_emit_byte(c,OP_SUB); hc_emit_slot_store(c,name); hc_expect(c,HC_TOK_SEMI,"';'"); return; }
        if (hc_accept(c, HC_TOK_STAREQ)) { hc_emit_slot_load(c,name); hc_parse_expression(c); hc_emit_byte(c,OP_MUL); hc_emit_slot_store(c,name); hc_expect(c,HC_TOK_SEMI,"';'"); return; }
        if (hc_accept(c, HC_TOK_SLASHEQ)) { hc_emit_slot_load(c,name); hc_parse_expression(c); hc_emit_byte(c,OP_DIV); hc_emit_slot_store(c,name); hc_expect(c,HC_TOK_SEMI,"';'"); return; }
        if (hc_accept(c, HC_TOK_PLUSPLUS)) { hc_emit_slot_load(c,name); hc_emit_int(c,1); hc_emit_byte(c,OP_ADD); hc_emit_slot_store(c,name); hc_expect(c,HC_TOK_SEMI,"';'"); return; }
        if (hc_accept(c, HC_TOK_MINUSMINUS)) { hc_emit_slot_load(c,name); hc_emit_int(c,1); hc_emit_byte(c,OP_SUB); hc_emit_slot_store(c,name); hc_expect(c,HC_TOK_SEMI,"';'"); return; }
        if (hc_accept(c, HC_TOK_LPAREN)) {
            if (hc_find_func(c,name) < 0) hc_alias(name);
            if (strcmp(name,"GrButton")==0 && hc_find_func(c,name) < 0) {
                hc_parse_button(c);
                hc_expect(c, HC_TOK_SEMI,"';'");
                return;
            }
            if (strcmp(name,"Print")==0 && hc_check(c, HC_TOK_STRING)) {
                hc_parse_print_format(c);
                hc_expect(c, HC_TOK_RPAREN, "')'");
                hc_expect(c, HC_TOK_SEMI,"';'");
                return;
            }

            if (strcmp(name,"StrPrint")==0) {
                int argc=0;
                if (!hc_check(c, HC_TOK_RPAREN)) {
                    do { hc_parse_expression(c); hc_emit_byte(c, OP_OUT); argc++; } while (hc_accept(c, HC_TOK_COMMA));
                }
                hc_expect(c, HC_TOK_RPAREN, "')'");
                (void)argc;
                hc_expect(c, HC_TOK_SEMI,"';'");
                return;
            }

            if ((strcmp(name,"Sin")==0 || strcmp(name,"Cos")==0) && (hc_check(c, HC_TOK_IDENT) || hc_check(c, HC_TOK_AMP))) {
                HCLexer sl=c->lex; HCToken sc=c->cur; HCToken sp=c->prev;
                hc_accept(c, HC_TOK_AMP);
                if (hc_check(c, HC_TOK_IDENT)) {
                    char dst[HC_MAX_NAME]; strncpy(dst,c->cur.text,HC_MAX_NAME-1); dst[HC_MAX_NAME-1]=0;
                    hc_advance(c);
                    if (hc_accept(c, HC_TOK_COMMA)) {
                        hc_parse_expression(c);
                        hc_expect(c, HC_TOK_RPAREN, "')'");
                        hc_emit_byte(c, (strcmp(name,"Sin")==0)?OP_SIN:OP_COS);
                        hc_emit_slot_store(c, dst);
                        hc_expect(c, HC_TOK_SEMI,"';'");
                        return;
                    }
                }
                c->lex=sl; c->cur=sc; c->prev=sp;
            }

            int argc=0;
            if (!hc_check(c, HC_TOK_RPAREN)) {
                do { hc_parse_expression(c); argc++; } while (hc_accept(c, HC_TOK_COMMA));
            }
            hc_expect(c, HC_TOK_RPAREN, "')'");

            if (strcmp(name,"Free")==0 && argc==1) { hc_emit_byte(c, OP_FREE); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"MemSet")==0 && argc==3) { hc_emit_byte(c, OP_MEMSET); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"MemCopy")==0 && argc==3) { hc_emit_byte(c, OP_MEMCPY); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Sleep")==0 && argc==1) { hc_emit_byte(c, OP_SLEEP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Cls")==0 && argc==0) { hc_emit_byte(c, OP_CLEAR); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrLine")==0 && argc==5) { hc_emit_byte(c, OP_DRAW_LINE); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrRect")==0 && argc==5) { hc_emit_byte(c, OP_RECT); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrPrint")==0 && argc==4) { hc_emit_byte(c, OP_DRAW_TEXT); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrPlot")==0 && argc==2) { hc_emit_byte(c, OP_CURSOR); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrCircle")==0 && argc==4) { hc_emit_byte(c, OP_CIRCLE); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrEllipse")==0 && argc==7) { hc_emit_byte(c, OP_ELLIPSE); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrTri")==0 && argc==7) { hc_emit_byte(c, OP_DRAW_TRI); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrCube3D")==0 && argc==7) { hc_emit_byte(c, OP_DRAW_CUBE3D); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrLine3D")==0 && argc==10) { hc_emit_byte(c, OP_DRAW_LINE3D); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrPyramid3D")==0 && argc==7) { hc_emit_byte(c, OP_DRAW_PYRAMID); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrBubble")==0 && argc==4) { hc_emit_byte(c, OP_BUBBLE); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrGradient")==0 && argc==6) { hc_emit_byte(c, OP_GRADIENT); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GrInt")==0 && argc==4) { hc_emit_byte(c, OP_DRAW_INT); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Flush")==0 && argc==0) { hc_emit_byte(c, OP_FLUSH); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"WindowLoop")==0 && argc==0) { hc_emit_window_loop(c); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"PutChar")==0 && argc==1) { hc_emit_byte(c, OP_GFX3D); hc_emit_byte(c, G3D_CHR); hc_emit_byte(c, OP_OUT); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"PutStr")==0 && argc==1) { hc_emit_byte(c, OP_OUT); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Print")==0) { for(int i=0;i<argc;i++) hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if ((strcmp(name,"Hlt")==0) && argc==0) { hc_emit_byte(c, OP_ASM_HLT); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if ((strcmp(name,"Ringzero")==0 || strcmp(name,"Ring0")==0) && argc==0) { hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Abs")==0 && argc>=1) { if(argc>1){for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP);} hc_emit_byte(c, OP_ABS); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Sqrt")==0 && argc>=1) { if(argc>1){for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP);} hc_emit_byte(c, OP_SQRT); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Pow")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_POW); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Sin")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_SIN); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Cos")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_COS); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"ToI64")==0 && argc>=1) { if(argc>1){for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP);} hc_emit_byte(c, OP_TO_INT); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"ToF64")==0 && argc>=1) { if(argc>1){for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP);} hc_emit_byte(c, OP_TO_FLOAT); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"ToBool")==0 && argc>=1) { if(argc>1){for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP);} hc_emit_byte(c, OP_TO_BOOL); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"StrLen")==0 && argc>=1) { if(argc>1){for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP);} hc_emit_byte(c, OP_STRLEN); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"StrCmp")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRCMP); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"StrNCmp")==0 && argc>=3) { for(int i=3;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRNCMP); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"StrCopy")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRCOPY); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"StrCat")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRCAT); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"StrFind")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STRFIND); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"StrEq")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_STREQ); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"MAlloc")==0 && argc>=1) { if(argc>1){for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP);} hc_emit_byte(c, OP_MALLOC); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"MSize")==0 && argc>=1) { if(argc>1){for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP);} hc_emit_byte(c, OP_MSIZE); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Min")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_MIN); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Max")==0 && argc>=2) { for(int i=2;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_MAX); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Clamp")==0 && argc>=3) { for(int i=3;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_CLAMP); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Rand")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_RAND); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Sgn")==0 && argc>=1) { for(int i=1;i<argc;i++) hc_emit_byte(c,OP_POP); hc_emit_byte(c, OP_SGN); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GetKey")==0 && argc==0) { hc_emit_byte(c, OP_GETKEY); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"PollKey")==0 && argc==0) { hc_emit_byte(c, OP_POLLKEY); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"GetI64")==0 && argc==0) { hc_emit_byte(c, OP_IN); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (hc_emit_extra_builtin(c, name, argc)) { hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }

            int fi = hc_find_func(c,name);
            if (fi < 0) {
                fi = hc_add_func(c,name,1);
            }
            hc_emit_call(c, fi, (unsigned int)argc);
            hc_emit_byte(c, OP_POP);
            hc_expect(c, HC_TOK_SEMI,"';'");
            return;
        }

        if (hc_check(c, HC_TOK_SEMI)) {
            if (hc_find_func(c,name) < 0) hc_alias(name);
            if (strcmp(name,"Yield")==0 || strcmp(name,"PrintTime")==0 || strcmp(name,"CloseWindow")==0 ||
                strcmp(name,"MeshBegin")==0 || strcmp(name,"MeshEnd")==0 || strcmp(name,"DrawMesh")==0 || strcmp(name,"Show3D")==0) {
                hc_emit_extra_builtin(c, name, 0); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return;
            }
            if (strcmp(name,"Hlt")==0) { hc_emit_byte(c, OP_ASM_HLT); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"WindowLoop")==0) { hc_emit_window_loop(c); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Ringzero")==0 || strcmp(name,"Ring0")==0) { hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Cls")==0) { hc_emit_byte(c, OP_CLEAR); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"Flush")==0) { hc_emit_byte(c, OP_FLUSH); hc_expect(c, HC_TOK_SEMI,"';'"); return; }
            if (strcmp(name,"PressAKey")==0) { hc_emit_byte(c, OP_GETKEY); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return; }

            int fi = hc_find_func(c,name);
            if (fi >= 0) {
                hc_emit_call(c, fi, 0);
                hc_emit_byte(c, OP_POP);
                hc_expect(c, HC_TOK_SEMI,"';'");
                return;
            }

            c->lex=saved_lex; c->cur=saved_cur; c->prev=saved_prev;
            hc_parse_expression(c); hc_emit_byte(c, OP_POP); hc_expect(c, HC_TOK_SEMI,"';'"); return;
        }

        c->lex=saved_lex; c->cur=saved_cur; c->prev=saved_prev;
    }

    hc_parse_expression(c);

    hc_emit_byte(c, OP_POP);
    hc_expect(c, HC_TOK_SEMI, "';'");
}

static void hc_parse_block(HCCompiler* c)
{
    hc_expect(c, HC_TOK_LBRACE, "'{'");
    while (!c->error && !hc_check(c, HC_TOK_RBRACE) && !hc_check(c, HC_TOK_EOF)) {
        hc_parse_statement(c);
    }
    hc_expect(c, HC_TOK_RBRACE, "'}'");
}

static void hc_parse_function(HCCompiler* c, HCTokenType ret_tok)
{
    unsigned char ret_type = hc_type_byte_from_tok(ret_tok);
    if (!hc_check(c, HC_TOK_IDENT)) { hc_set_error(c, "expected function name"); return; }
    char name[HC_MAX_NAME]; strncpy(name, c->cur.text, HC_MAX_NAME-1); name[HC_MAX_NAME-1]='\0';
    hc_advance(c);

    int fi = hc_add_func(c, name, ret_type);
    if (fi < 0) return;
    HCFunc* fn = &c->funcs[fi];
    fn->ret_type = ret_type;

    hc_expect(c, HC_TOK_LPAREN, "'('");
    fn->param_count = 0;
    /* "(void)" and "(U0)" mean "no parameters", as in C and TempleOS */
    if (hc_check(c, HC_TOK_KW_U0) ||
        (!hc_check(c, HC_TOK_RPAREN) && strcmp(c->cur.text, "void") == 0))
        hc_advance(c);
    if (!hc_check(c, HC_TOK_RPAREN)) {

        while (!c->error && !hc_check(c, HC_TOK_RPAREN) && !hc_check(c, HC_TOK_EOF)) {
            if (hc_check(c, HC_TOK_ELLIPSIS)) { hc_advance(c);  break; }
            unsigned char ptype = 1;
            if (hc_is_type_tok(c->cur.type)) { ptype = hc_type_byte_from_tok(c->cur.type); hc_advance(c); }

            while (hc_accept(c, HC_TOK_STAR)) {  }
            if (!hc_check(c, HC_TOK_IDENT)) {  break; }
            if (fn->param_count < HC_MAX_PARAMS) {
                strncpy(fn->params[fn->param_count], c->cur.text, HC_MAX_NAME-1);
                fn->param_types[fn->param_count] = ptype;
                fn->param_count++;
            }
            hc_advance(c);

            if (hc_accept(c, HC_TOK_LBRACKET)) { while(!c->error && !hc_check(c,HC_TOK_RBRACKET) && !hc_check(c,HC_TOK_EOF)) hc_advance(c); hc_expect(c,HC_TOK_RBRACKET,"']'"); }

            if (hc_accept(c, HC_TOK_ASSIGN)) {
                int depth=0;
                while(!c->error && !hc_check(c,HC_TOK_EOF)) {
                    if (hc_check(c,HC_TOK_LPAREN)) depth++;
                    if (hc_check(c,HC_TOK_RPAREN)) { if(depth==0) break; depth--; }
                    if (depth==0 && hc_check(c,HC_TOK_COMMA)) break;
                    hc_advance(c);
                }
            }
            if (!hc_accept(c, HC_TOK_COMMA)) break;
        }
    }

    if (hc_check(c, HC_TOK_KW_U0)) {

        HCLexer sl=c->lex; HCToken sc=c->cur; HCToken sp=c->prev;
        hc_advance(c);
        if (hc_check(c, HC_TOK_RPAREN)) {  }
        else { c->lex=sl; c->cur=sc; c->prev=sp; }
    }
    hc_expect(c, HC_TOK_RPAREN, "')'");

    if (!hc_check(c, HC_TOK_LBRACE)) {

        hc_expect(c, HC_TOK_SEMI, "';' or '{'");
        return;
    }

    if (fn->emit_idx >= 0) {
        char msg[256]; unsigned p=0; msg[0]=0;
        hc_str_append(msg,sizeof(msg),&p,c->filename?c->filename:"<source>");
        hc_str_append(msg,sizeof(msg),&p,": function '");
        hc_str_append(msg,sizeof(msg),&p,name);
        hc_str_append(msg,sizeof(msg),&p,"' defined twice");
        hc_set_error(c,msg);
        return;
    }
    fn->emit_idx = c->emit_count++;
    c->current_owner = fi;
    hc_emit_byte(c, OP_FUNC_BEGIN);
    hc_emit_u32(c, (unsigned int)fn->emit_idx);

    /* the user's main() is emitted as "__main"; the real "main" the VM starts
       at is a wrapper emitted at the end (see hc_emit_main_wrapper) */
    const char* emit_name = (strcmp(name,"main")==0) ? "__main" : name;
    unsigned char nlen = (unsigned char)strlen(emit_name);
    hc_emit_byte(c, nlen);
    for (int i=0;i<nlen;i++) hc_emit_byte(c, (unsigned char)emit_name[i]);
    hc_emit_byte(c, ret_type);
    hc_emit_byte(c, (unsigned char)fn->param_count);
    for (int i=0;i<fn->param_count;i++) {
        int slot = hc_add_sym(c, fn->params[i], fi, fn->param_types[i]);
        if (slot < 0) slot = 0;
        hc_emit_u32(c, (unsigned int)slot);
        hc_emit_byte(c, fn->param_types[i]);
        hc_emit_byte(c, 0);
    }

    hc_parse_block(c);

    hc_emit_byte(c, OP_FUNC_END);
    c->current_owner = c->main_func >= 0 ? c->main_func : 0;
}

/* The VM starts at the function named "main" with call depth 0.  Variables that
   are first bound at depth > 0 are shadowed and wiped when that function
   returns, so globals must be bound at depth 0: the wrapper declares them all,
   runs the global initializers, then calls the user's main(). */
/* WindowLoop is a call to __winloop, generated last because only then are
   all GrButton sites known. */
static void hc_emit_window_loop(HCCompiler* c)
{
    int fi = hc_add_func(c, "__winloop", 1);
    hc_emit_call(c, fi, 0);
    hc_emit_byte(c, OP_POP);
}

static void hc_emit_gfx(HCCompiler* c, unsigned char sub)
{
    hc_emit_byte(c, OP_GFX3D);
    hc_emit_byte(c, sub);
}

static void hc_emit_winloop_func(HCCompiler* c)
{
    int fi = hc_find_func(c, "__winloop");
    static const char name[] = "__winloop";
    if (fi < 0) return;
    c->funcs[fi].emit_idx = c->emit_count++;
    hc_emit_byte(c, OP_FUNC_BEGIN);
    hc_emit_u32(c, (unsigned int)c->funcs[fi].emit_idx);
    hc_emit_byte(c, sizeof(name)-1);
    for (unsigned i=0;i<sizeof(name)-1;i++) hc_emit_byte(c, (unsigned char)name[i]);
    hc_emit_byte(c, 0); hc_emit_byte(c, 0);
    if (c->button_count == 0) {
        hc_emit_byte(c, OP_WINDOW_LOOP);
    } else {
        unsigned int top = c->code_size;
        hc_emit_gfx(c, G3D_BTN_WAIT);
        unsigned int done = hc_emit_jump(c, OP_JUMP_IF_ZERO);
        for (int i=0;i<c->button_count;i++) {
            hc_emit_int(c, i);
            hc_emit_gfx(c, G3D_BTN_TAKE);
            unsigned int next = hc_emit_jump(c, OP_JUMP_IF_ZERO);
            hc_emit_call(c, c->button_func[i], 0);
            hc_emit_byte(c, OP_POP);
            hc_patch_u32(c, next, c->code_size);
        }
        hc_emit_byte(c, OP_JUMP); hc_emit_u32(c, top);
        hc_patch_u32(c, done, c->code_size);
    }
    hc_emit_byte(c, OP_RETURN_VOID);
    hc_emit_byte(c, OP_FUNC_END);
}

/* GrButton(x, y, width, height, Function, color [, "label"]);
   the "(" has been consumed. */
static void hc_parse_button(HCCompiler* c)
{
    char fname[HC_MAX_NAME];
    int i, site, fi;

    for (i=0;i<4;i++) {
        hc_parse_expression(c);
        hc_expect(c, HC_TOK_COMMA, "','");
    }
    if (!hc_check(c, HC_TOK_IDENT)) { hc_set_error(c, "GrButton: 5th argument must be a function name"); return; }
    strncpy(fname, c->cur.text, HC_MAX_NAME-1); fname[HC_MAX_NAME-1]='\0';
    hc_advance(c);
    fi = hc_find_func(c, fname);
    if (fi < 0) fi = hc_add_func(c, fname, 1);
    hc_expect(c, HC_TOK_COMMA, "','");
    hc_parse_expression(c);                         /* color */
    if (hc_accept(c, HC_TOK_COMMA)) hc_parse_expression(c);   /* label */
    else hc_emit_string(c, "");
    hc_expect(c, HC_TOK_RPAREN, "')'");

    if (c->button_count >= HC_MAX_BUTTONS) { hc_set_error(c, "too many GrButton calls (max 32)"); return; }
    site = c->button_count++;
    c->button_func[site] = fi;
    hc_emit_int(c, site);
    hc_emit_gfx(c, G3D_BUTTON);
    unsigned int skip = hc_emit_jump(c, OP_JUMP_IF_ZERO);
    hc_emit_call(c, fi, 0);
    hc_emit_byte(c, OP_POP);
    hc_patch_u32(c, skip, c->code_size);
}

static void hc_emit_main_wrapper(HCCompiler* c, int user_main)
{
    int idx = c->emit_count++;
    hc_emit_byte(c, OP_FUNC_BEGIN);
    hc_emit_u32(c, (unsigned int)idx);
    hc_emit_byte(c, 4); hc_emit_byte(c,'m'); hc_emit_byte(c,'a'); hc_emit_byte(c,'i'); hc_emit_byte(c,'n');
    hc_emit_byte(c, 0); hc_emit_byte(c, 0);
    for (int i=0;i<c->gslot_count;i++) {
        const HCSymbol* s = &c->syms[c->gslot[i]];
        hc_emit_byte(c, s->is_array ? OP_DECLARE_ARR : OP_DECLARE);
        hc_emit_u32(c, (unsigned int)c->gslot[i]);
        hc_emit_byte(c, s->type);
        if (s->is_array) hc_emit_u32(c, s->array_size);
    }
    for (int i=0;i<c->ginit_count;i++) {
        hc_emit_byte(c, OP_CALL); hc_emit_u32(c, (unsigned int)c->ginit[i]); hc_emit_u32(c, 0);
        hc_emit_byte(c, OP_POP);
    }
    hc_emit_byte(c, OP_CALL); hc_emit_u32(c, (unsigned int)c->funcs[user_main].emit_idx); hc_emit_u32(c, 0);
    hc_emit_byte(c, OP_POP);
    hc_emit_byte(c, OP_RETURN_VOID);
    hc_emit_byte(c, OP_FUNC_END);
}

static void hc_parse_toplevel(HCCompiler* c)
{

    if (hc_is_type_tok(c->cur.type)) {
        HCTokenType tt = c->cur.type;
        hc_advance(c);

        if (!hc_check(c, HC_TOK_IDENT)) { hc_set_error(c,"expected identifier after type"); return; }

        HCLexer sl=c->lex; HCToken sc=c->cur; HCToken sp=c->prev;
        char name[HC_MAX_NAME]; strncpy(name,c->cur.text,HC_MAX_NAME-1); name[HC_MAX_NAME-1]='\0';
        hc_advance(c);
        if (hc_check(c, HC_TOK_LPAREN)) {

            c->lex=sl; c->cur=sc; c->prev=sp;
            hc_parse_function(c, tt);
            return;
        }

        c->lex=sl; c->cur=sc; c->prev=sp;

        do {
            if (!hc_check(c, HC_TOK_IDENT)) break;
            char gname[HC_MAX_NAME]; strncpy(gname,c->cur.text,HC_MAX_NAME-1); gname[HC_MAX_NAME-1]='\0';
            hc_advance(c);
            int slot = hc_add_sym(c, gname, 0 , hc_type_byte_from_tok(tt));
            if (slot >= 0 && c->gslot_count < 256) c->gslot[c->gslot_count++] = slot;
            if (hc_accept(c, HC_TOK_LBRACKET)) {
                if (!hc_check(c, HC_TOK_NUMBER) || c->cur.num < 1 || c->cur.num > 4096) {
                    hc_set_error(c, "array size must be a number from 1 to 4096");
                    return;
                }
                if (slot >= 0) {
                    c->syms[slot].is_array = 1;
                    c->syms[slot].array_size = (unsigned int)c->cur.num;
                }
                hc_advance(c);
                hc_expect(c, HC_TOK_RBRACKET, "']'");
                continue;
            }
            if (hc_accept(c, HC_TOK_ASSIGN)) {
                /* initializer: compiled as a tiny synthetic function that the
                   main wrapper calls once at startup */
                if (slot >= 0 && c->ginit_count < 256) {
                    int gi = c->emit_count++;
                    int saved_owner = c->current_owner;
                    c->ginit[c->ginit_count++] = gi;
                    hc_emit_byte(c, OP_FUNC_BEGIN);
                    hc_emit_u32(c, (unsigned int)gi);
                    hc_emit_byte(c, 4); hc_emit_byte(c,'_'); hc_emit_byte(c,'_'); hc_emit_byte(c,'g'); hc_emit_byte(c,'i');
                    hc_emit_byte(c, 0); hc_emit_byte(c, 0);
                    hc_parse_expression(c);
                    hc_emit_byte(c, OP_STORE); hc_emit_u32(c, (unsigned int)slot);
                    hc_emit_byte(c, OP_RETURN_VOID);
                    hc_emit_byte(c, OP_FUNC_END);
                    c->current_owner = saved_owner;
                } else {
                    hc_set_error(c, "too many global initializers");
                }
            }
        } while (hc_accept(c, HC_TOK_COMMA));
        hc_expect(c, HC_TOK_SEMI, "';'");
        return;
    }

    if (hc_check(c, HC_TOK_STRING)) {

        hc_advance(c);
        while (!c->error && !hc_check(c,HC_TOK_SEMI) && !hc_check(c,HC_TOK_EOF)) hc_advance(c);
        hc_accept(c, HC_TOK_SEMI);
        return;
    }

    if (hc_check(c, HC_TOK_IDENT)) {

        HCLexer sl=c->lex; HCToken sc=c->cur; HCToken sp=c->prev;
        char name[HC_MAX_NAME]; strncpy(name,c->cur.text,HC_MAX_NAME-1); name[HC_MAX_NAME-1]='\0';
        hc_advance(c);
        if (hc_check(c, HC_TOK_SEMI)) {

            hc_advance(c);

            (void)name;
            return;
        }
        if (hc_check(c, HC_TOK_LPAREN)) {

            c->lex=sl; c->cur=sc; c->prev=sp;

            hc_advance(c);
            hc_advance(c);
            int depth=1;
            while(!c->error && depth>0 && !hc_check(c,HC_TOK_EOF)) {
                if (hc_check(c,HC_TOK_LPAREN)) depth++;
                else if (hc_check(c,HC_TOK_RPAREN)) { depth--; if(depth==0){ hc_advance(c); break; } }
                hc_advance(c);
            }
            hc_accept(c, HC_TOK_SEMI);
            return;
        }
        c->lex=sl; c->cur=sc; c->prev=sp;
    }

    if (!hc_check(c, HC_TOK_EOF)) {
        hc_advance(c);
    }
}

static void hc_skip_preprocessor_line(HCCompiler* c)
{

    while (c->lex.src[c->lex.pos] && c->lex.src[c->lex.pos] != '\n') c->lex.pos++;
}

#ifdef __KERNEL__
static unsigned char hc_kernel_code[128*1024];
#endif

static void hn_b(unsigned char* c,unsigned int cap,unsigned int* sz,unsigned char v,int* err){ if(*err) return; if(*sz>=cap){*err=1;return;} c[(*sz)++]=v; }
static void hn_u32(unsigned char* c,unsigned int cap,unsigned int* sz,unsigned int v,int* err){ hn_b(c,cap,sz,(unsigned char)v,err); hn_b(c,cap,sz,(unsigned char)(v>>8),err); hn_b(c,cap,sz,(unsigned char)(v>>16),err); hn_b(c,cap,sz,(unsigned char)(v>>24),err); }
static void hn_u64b(unsigned char* c,unsigned int cap,unsigned int* sz,unsigned long long v,int* err){ hn_u32(c,cap,sz,(unsigned int)v,err); hn_u32(c,cap,sz,(unsigned int)(v>>32),err); }
static void hn_rex(unsigned char* c,unsigned int cap,unsigned int* sz,int w,int r,int x,int b,int* err){ hn_b(c,cap,sz,(unsigned char)(0x40|(w?8:0)|((r&8)?4:0)|((x&8)?2:0)|((b&8)?1:0)),err); }
static void hn_modrm(unsigned char* c,unsigned int cap,unsigned int* sz,int mod,int reg,int rm,int* err){ hn_b(c,cap,sz,(unsigned char)(((mod&3)<<6)|((reg&7)<<3)|(rm&7)),err); }
static void hn_push(unsigned char* c,unsigned int cap,unsigned int* sz,int r,int* err){ if(r>=8) hn_rex(c,cap,sz,0,0,0,r,err); hn_b(c,cap,sz,(unsigned char)(0x50+(r&7)),err); }
static void hn_pop(unsigned char* c,unsigned int cap,unsigned int* sz,int r,int* err){ if(r>=8) hn_rex(c,cap,sz,0,0,0,r,err); hn_b(c,cap,sz,(unsigned char)(0x58+(r&7)),err); }
static void hn_mov_rr(unsigned char* c,unsigned int cap,unsigned int* sz,int dst,int src,int* err){ hn_rex(c,cap,sz,1,src,0,dst,err); hn_b(c,cap,sz,0x89,err); hn_modrm(c,cap,sz,3,src,dst,err); }
static void hn_mov_ri32(unsigned char* c,unsigned int cap,unsigned int* sz,int r,int imm,int* err){ hn_rex(c,cap,sz,1,0,0,r,err); hn_b(c,cap,sz,0xC7,err); hn_modrm(c,cap,sz,3,0,r,err); hn_u32(c,cap,sz,(unsigned int)imm,err); }
static void hn_mov_ri64(unsigned char* c,unsigned int cap,unsigned int* sz,int r,unsigned long long imm,int* err){ hn_rex(c,cap,sz,1,0,0,r,err); hn_b(c,cap,sz,(unsigned char)(0xB8+(r&7)),err); hn_u64b(c,cap,sz,imm,err); }
static void hn_sub_rsp(unsigned char* c,unsigned int cap,unsigned int* sz,unsigned int imm,int* err){ hn_rex(c,cap,sz,1,0,0,4,err); hn_b(c,cap,sz,0x81,err); hn_modrm(c,cap,sz,3,5,4,err); hn_u32(c,cap,sz,imm,err); }
static void hn_add_rsp(unsigned char* c,unsigned int cap,unsigned int* sz,unsigned int imm,int* err){ hn_rex(c,cap,sz,1,0,0,4,err); hn_b(c,cap,sz,0x81,err); hn_modrm(c,cap,sz,3,0,4,err); hn_u32(c,cap,sz,imm,err); }
static void hn_lea_rip(unsigned char* c,unsigned int cap,unsigned int* sz,int reg,unsigned int* disp_pos,int* err){ hn_rex(c,cap,sz,1,reg,0,5,err); hn_b(c,cap,sz,0x8D,err); hn_modrm(c,cap,sz,0,reg,5,err); *disp_pos=*sz; hn_u32(c,cap,sz,0,err); }
static void hn_syscall(unsigned char* c,unsigned int cap,unsigned int* sz,int* err){ hn_b(c,cap,sz,0x0F,err); hn_b(c,cap,sz,0x05,err); }
static void hn_ret(unsigned char* c,unsigned int cap,unsigned int* sz,int* err){ hn_b(c,cap,sz,0xC3,err); }
static void hn_store_rbp(unsigned char* c,unsigned int cap,unsigned int* sz,int off,int reg,int* err){ hn_rex(c,cap,sz,1,reg,0,5,err); hn_b(c,cap,sz,0x89,err); if(off>=-128&&off<=127){ hn_modrm(c,cap,sz,1,reg,5,err); hn_b(c,cap,sz,(unsigned char)off,err);} else { hn_modrm(c,cap,sz,2,reg,5,err); hn_u32(c,cap,sz,(unsigned int)off,err);} }
static void hn_load_rbp(unsigned char* c,unsigned int cap,unsigned int* sz,int reg,int off,int* err){ hn_rex(c,cap,sz,1,reg,0,5,err); hn_b(c,cap,sz,0x8B,err); if(off>=-128&&off<=127){ hn_modrm(c,cap,sz,1,reg,5,err); hn_b(c,cap,sz,(unsigned char)off,err);} else { hn_modrm(c,cap,sz,2,reg,5,err); hn_u32(c,cap,sz,(unsigned int)off,err);} }
static void hn_alu_rr(unsigned char* c,unsigned int cap,unsigned int* sz,unsigned char op,int dst,int src,int* err){ hn_rex(c,cap,sz,1,src,0,dst,err); hn_b(c,cap,sz,op,err); hn_modrm(c,cap,sz,3,src,dst,err); }

static void hn_emit_write_cstr(unsigned char* code,unsigned int cap,unsigned int* sz,
                               unsigned char* data,unsigned int dcap,unsigned int* dsz,
                               const char* s, unsigned int len, int* err)
{
    if(*err) return;
    if(*dsz + len > dcap){ *err=1; return; }
    unsigned int data_off = *dsz;
    for(unsigned int i=0;i<len;i++) data[(*dsz)++] = (unsigned char)s[i];
    
    hn_mov_ri32(code,cap,sz,0,1,err); 
    hn_mov_ri32(code,cap,sz,7,1,err); 
    unsigned int disp_pos=0; hn_lea_rip(code,cap,sz,6,&disp_pos,err); 
    hn_mov_ri32(code,cap,sz,2,(int)len,err); 
    hn_syscall(code,cap,sz,err);
    if(!*err){
    }
    (void)data_off; (void)disp_pos;
}

static void hn_patch32(unsigned char* code,unsigned int pos,int rel){ code[pos]=(unsigned char)(rel&0xFF); code[pos+1]=(unsigned char)((rel>>8)&0xFF); code[pos+2]=(unsigned char)((rel>>16)&0xFF); code[pos+3]=(unsigned char)((rel>>24)&0xFF); }

int holyc_compile_native_source(const char* source, unsigned int source_size,
                         unsigned char* out_buf, unsigned int out_cap,
                         unsigned int* out_size)
{
    (void)source_size;
    if (out_size) *out_size = 0;
    g_hc_err[0] = '\0';
    const char* src = source ? source : "";
    const char* p = strstr(src, "main");
    if(!p){ unsigned q=0; g_hc_err[0]=0; hc_str_append(g_hc_err,sizeof(g_hc_err),&q,"native HolyC: only a simple main() is supported for now"); return 0; }
    p = strstr(p, "{");
    if(!p){ unsigned q=0; g_hc_err[0]=0; hc_str_append(g_hc_err,sizeof(g_hc_err),&q,"native HolyC: expected function body"); return 0; }
    p++;

    unsigned char code[16384]; unsigned int csz=0; int err=0;
    unsigned char data[8192]; unsigned int dsz=0;
    
    hn_push(code,sizeof(code),&csz,5,&err); 
    hn_mov_rr(code,sizeof(code),&csz,5,4,&err); 
    hn_sub_rsp(code,sizeof(code),&csz,512,&err);

    char vnames[16][64]; int voffs[16]; int vcount=0;

    while(*p && !err){
        while(*p==' '||*p=='\t'||*p=='\n'||*p=='\r') p++;
        if(!*p || *p=='}') break;
        if(p[0]=='/'&&p[1]=='/'){ while(*p && *p!='\n') p++; continue; }
        if(p[0]=='/'&&p[1]=='*'){ p+=2; while(*p && !(p[0]=='*'&&p[1]=='/')) p++; if(*p) p+=2; continue; }

        
        if((*p=='I'||*p=='U'||(*p=='B'&&p[1]=='o'&&p[2]=='o'&&p[3]=='l')) && ( (p[1]>='0'&&p[1]<='9') || (*p=='B') || (*p=='U'&&p[1]=='0') )){
            while(*p && *p!=' ' && *p!='\t' && *p!='*') p++;
            while(*p==' '||*p=='\t'||*p=='*') p++;
            char name[64]; int ni=0; while((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p=='_')||(*p>='0'&&*p<='9')){ if(ni<63) name[ni++]=*p; p++; } name[ni]=0;
            while(*p==' '||*p=='\t') p++;
            int val=0;
            if(*p=='='){ p++; while(*p==' '||*p=='\t') p++; int sign=1; if(*p=='-'){sign=-1;p++;} while(*p>='0'&&*p<='9'){ val=val*10+(*p-'0'); p++; } val*=sign; }
            while(*p && *p!=';') p++; if(*p==';') p++;
            if(vcount<16){ strncpy(vnames[vcount],name,63); vnames[vcount][63]=0; voffs[vcount]= -8*(vcount+1); hn_mov_ri32(code,sizeof(code),&csz,0,val,&err); hn_store_rbp(code,sizeof(code),&csz,voffs[vcount],0,&err); vcount++; }
            continue;
        }

        if(*p=='"'){
            p++;
            char buf[2048]; unsigned bl=0; buf[0]=0;
            while(*p && *p!='"'){
                char ch=*p++;
                if(ch=='\\'){
                    char e=*p++; if(!e) break;
                    if(e=='n') ch='\n';
                    else if(e=='t') ch='\t';
                    else if(e=='r') ch='\r';
                    else if(e=='\\') ch='\\';
                    else if(e=='"') ch='"';
                    else if(e=='{') { if(bl+1<sizeof(buf)) buf[bl++]=0x01; continue; }
                    else if(e=='}') { if(bl+1<sizeof(buf)) buf[bl++]=0x02; continue; }
                    else ch=e;
                }
                if(bl+1<sizeof(buf)) buf[bl++]=ch;
            }
            if(*p=='"') p++;

            unsigned i=0;
            while(i<bl && !err){
                if(buf[i]==0x01){ unsigned doff=dsz; if(dsz+1>sizeof(data)){err=1;break;} data[dsz++]='{';
                    hn_mov_ri32(code,sizeof(code),&csz,0,1,&err); hn_mov_ri32(code,sizeof(code),&csz,7,1,&err);
                    hn_rex(code,sizeof(code),&csz,1,0,0,6,&err); hn_b(code,sizeof(code),&csz,(unsigned char)(0xB8+6),&err); hn_u64b(code,sizeof(code),&csz,(unsigned long long)doff,&err);
                    hn_mov_ri32(code,sizeof(code),&csz,2,1,&err); hn_syscall(code,sizeof(code),&csz,&err); i++; continue; }
                if(buf[i]==0x02){ unsigned doff=dsz; if(dsz+1>sizeof(data)){err=1;break;} data[dsz++]='}';
                    hn_mov_ri32(code,sizeof(code),&csz,0,1,&err); hn_mov_ri32(code,sizeof(code),&csz,7,1,&err);
                    hn_rex(code,sizeof(code),&csz,1,0,0,6,&err); hn_b(code,sizeof(code),&csz,(unsigned char)(0xB8+6),&err); hn_u64b(code,sizeof(code),&csz,(unsigned long long)doff,&err);
                    hn_mov_ri32(code,sizeof(code),&csz,2,1,&err); hn_syscall(code,sizeof(code),&csz,&err); i++; continue; }
                if(buf[i]=='{' && i+1<bl && buf[i+1]=='}'){
                    
                    while(*p==' '||*p=='\t') p++; if(*p==',') p++; while(*p==' '||*p=='\t') p++;
                    char an[64]; int ai=0; while((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p=='_')||(*p>='0'&&*p<='9')){ if(ai<63) an[ai++]=*p; p++; } an[ai]=0;
                    int found=-1; for(int k=0;k<vcount;k++) if(strcmp(vnames[k],an)==0) found=k;
                    if(found>=0) hn_load_rbp(code,sizeof(code),&csz,0,voffs[found],&err); else hn_mov_ri32(code,sizeof(code),&csz,0,0,&err);
                    
                    
                    hn_mov_rr(code,sizeof(code),&csz,8,0,&err); 
                     hn_mov_rr(code,sizeof(code),&csz,10,5,&err);
                     hn_rex(code,sizeof(code),&csz,1,0,0,10,&err); hn_b(code,sizeof(code),&csz,0x81,&err); hn_modrm(code,sizeof(code),&csz,3,5,10,&err); hn_u32(code,sizeof(code),&csz,256,&err);
                     hn_mov_rr(code,sizeof(code),&csz,11,10,&err);
                     
                    hn_rex(code,sizeof(code),&csz,1,0,0,8,&err); hn_b(code,sizeof(code),&csz,0x83,&err); hn_modrm(code,sizeof(code),&csz,3,7,8,&err); hn_b(code,sizeof(code),&csz,0,&err); 
                    unsigned int jnz_pos = csz; hn_b(code,sizeof(code),&csz,0x0F,&err); hn_b(code,sizeof(code),&csz,0x85,&err); hn_u32(code,sizeof(code),&csz,0,&err); 
                     
                    hn_rex(code,sizeof(code),&csz,1,0,0,11,&err); hn_b(code,sizeof(code),&csz,0xFF,&err); hn_modrm(code,sizeof(code),&csz,3,1,11,&err); 
                    hn_rex(code,sizeof(code),&csz,0,0,0,11,&err); hn_b(code,sizeof(code),&csz,0xC6,&err); hn_modrm(code,sizeof(code),&csz,0,0,11,&err); hn_b(code,sizeof(code),&csz,'0',&err); 
                    unsigned int jmp_done1 = csz; hn_b(code,sizeof(code),&csz,0xE9,&err); hn_u32(code,sizeof(code),&csz,0,&err);
                    
                    unsigned int nonzero = csz; hn_patch32(code, jnz_pos, (int)nonzero - (int)(jnz_pos+4));
                    
                    hn_mov_ri32(code,sizeof(code),&csz,9,0,&err); 
                    hn_rex(code,sizeof(code),&csz,1,0,0,8,&err); hn_b(code,sizeof(code),&csz,0x83,&err); hn_modrm(code,sizeof(code),&csz,3,7,8,&err); hn_b(code,sizeof(code),&csz,0,&err); 
                    unsigned int jge_pos = csz; hn_b(code,sizeof(code),&csz,0x0F,&err); hn_b(code,sizeof(code),&csz,0x8D,&err); hn_u32(code,sizeof(code),&csz,0,&err); 
                    hn_mov_ri32(code,sizeof(code),&csz,9,1,&err);
                    hn_rex(code,sizeof(code),&csz,1,0,0,8,&err); hn_b(code,sizeof(code),&csz,0xF7,&err); hn_modrm(code,sizeof(code),&csz,3,3,8,&err); 
                    unsigned int ge_target = csz; hn_patch32(code,jge_pos,(int)ge_target-(int)(jge_pos+4));
                    
                    unsigned int loop = csz;
                    
                    hn_mov_rr(code,sizeof(code),&csz,0,8,&err); 
                    hn_rex(code,sizeof(code),&csz,1,2,0,2,&err); hn_b(code,sizeof(code),&csz,0x31,&err); hn_modrm(code,sizeof(code),&csz,3,2,2,&err); 
                    hn_mov_ri32(code,sizeof(code),&csz,1,10,&err); 
                    hn_rex(code,sizeof(code),&csz,1,0,0,1,&err); hn_b(code,sizeof(code),&csz,0xF7,&err); hn_modrm(code,sizeof(code),&csz,3,6,1,&err); 
                    hn_mov_rr(code,sizeof(code),&csz,8,0,&err); 
                    
                    hn_b(code,sizeof(code),&csz,0x80,&err); hn_modrm(code,sizeof(code),&csz,3,0,2,&err); hn_b(code,sizeof(code),&csz,'0',&err); 
                    hn_rex(code,sizeof(code),&csz,1,0,0,11,&err); hn_b(code,sizeof(code),&csz,0xFF,&err); hn_modrm(code,sizeof(code),&csz,3,1,11,&err); 
                    hn_rex(code,sizeof(code),&csz,0,0,0,11,&err); hn_b(code,sizeof(code),&csz,0x88,&err); hn_modrm(code,sizeof(code),&csz,0,2,11,&err); 
                    
                    hn_rex(code,sizeof(code),&csz,1,0,0,8,&err); hn_b(code,sizeof(code),&csz,0x83,&err); hn_modrm(code,sizeof(code),&csz,3,7,8,&err); hn_b(code,sizeof(code),&csz,0,&err);
                    unsigned int jne_loop = csz; hn_b(code,sizeof(code),&csz,0x0F,&err); hn_b(code,sizeof(code),&csz,0x85,&err); hn_u32(code,sizeof(code),&csz,0,&err);
                    hn_patch32(code,jne_loop,(int)loop-(int)(jne_loop+4));
                    
                    hn_rex(code,sizeof(code),&csz,1,0,0,9,&err); hn_b(code,sizeof(code),&csz,0x83,&err); hn_modrm(code,sizeof(code),&csz,3,7,9,&err); hn_b(code,sizeof(code),&csz,0,&err); 
                    unsigned int jz_sign = csz; hn_b(code,sizeof(code),&csz,0x0F,&err); hn_b(code,sizeof(code),&csz,0x84,&err); hn_u32(code,sizeof(code),&csz,0,&err);
                    hn_rex(code,sizeof(code),&csz,1,0,0,11,&err); hn_b(code,sizeof(code),&csz,0xFF,&err); hn_modrm(code,sizeof(code),&csz,3,1,11,&err); 
                    hn_rex(code,sizeof(code),&csz,0,0,0,11,&err); hn_b(code,sizeof(code),&csz,0xC6,&err); hn_modrm(code,sizeof(code),&csz,0,0,11,&err); hn_b(code,sizeof(code),&csz,'-',&err);
                    unsigned int sign_done = csz; hn_patch32(code,jz_sign,(int)sign_done-(int)(jz_sign+4));
                    
                    unsigned int done = csz; hn_patch32(code,jmp_done1,(int)done-(int)(jmp_done1+4));
                    
                    hn_mov_ri32(code,sizeof(code),&csz,0,1,&err); 
                    hn_mov_ri32(code,sizeof(code),&csz,7,1,&err); 
                    hn_mov_rr(code,sizeof(code),&csz,6,11,&err);  
                    hn_mov_rr(code,sizeof(code),&csz,2,10,&err);  
                    hn_alu_rr(code,sizeof(code),&csz,0x29,2,11,&err);  
                    hn_syscall(code,sizeof(code),&csz,&err);
                    i+=2; continue;
                }
                
                char chunk[1024]; unsigned cl=0;
                while(i<bl && !(buf[i]=='{'&&i+1<bl&&buf[i+1]=='}') && buf[i]!=0x01 && buf[i]!=0x02){ if(cl+1<sizeof(chunk)) chunk[cl++]=buf[i]; i++; }
                if(cl>0){
                    unsigned doff=dsz; if(dsz+cl>sizeof(data)){err=1;break;} for(unsigned k=0;k<cl;k++) data[dsz++]=(unsigned char)chunk[k];
                    hn_mov_ri32(code,sizeof(code),&csz,0,1,&err); hn_mov_ri32(code,sizeof(code),&csz,7,1,&err);
                    hn_rex(code,sizeof(code),&csz,1,0,0,6,&err); hn_b(code,sizeof(code),&csz,(unsigned char)(0xB8+6),&err); hn_u64b(code,sizeof(code),&csz,(unsigned long long)doff,&err);
                    hn_mov_ri32(code,sizeof(code),&csz,2,(int)cl,&err); hn_syscall(code,sizeof(code),&csz,&err);
                }
            }
            while(*p && *p!=';') p++; if(*p==';') p++;
            continue;
        }

        if(strncmp(p,"return",6)==0){ while(*p && *p!=';') p++; if(*p==';') p++; break; }
        
        while(*p && *p!=';' && *p!='}' ) { if(!*p) break; p++; }
        if(*p==';') p++;
    }

    
    hn_mov_ri32(code,sizeof(code),&csz,0,60,&err);
    hn_mov_ri32(code,sizeof(code),&csz,7,0,&err);
    hn_syscall(code,sizeof(code),&csz,&err);

    if(err){ unsigned q=0; g_hc_err[0]=0; hc_str_append(g_hc_err,sizeof(g_hc_err),&q,"native HolyC: unsupported construct or output too large (native subset)"); return 0; }

    
    unsigned int image_size = csz + dsz;
    unsigned int relocs[512]; unsigned int reloc_count=0;
    for(unsigned int i=0;i+10<=csz;i++){
        if(code[i]==0x48 && code[i+1]==0xBE){
            unsigned long long val = (unsigned long long)code[i+2] | ((unsigned long long)code[i+3]<<8) | ((unsigned long long)code[i+4]<<16) | ((unsigned long long)code[i+5]<<24) | ((unsigned long long)code[i+6]<<32) | ((unsigned long long)code[i+7]<<40) | ((unsigned long long)code[i+8]<<48) | ((unsigned long long)code[i+9]<<56);
            if(val < dsz){
                unsigned long long patched = (unsigned long long)csz + val;
                code[i+2]=(unsigned char)(patched&0xFF); code[i+3]=(unsigned char)((patched>>8)&0xFF); code[i+4]=(unsigned char)((patched>>16)&0xFF); code[i+5]=(unsigned char)((patched>>24)&0xFF);
                code[i+6]=(unsigned char)((patched>>32)&0xFF); code[i+7]=(unsigned char)((patched>>40)&0xFF); code[i+8]=(unsigned char)((patched>>48)&0xFF); code[i+9]=(unsigned char)((patched>>56)&0xFF);
                if(reloc_count<512) relocs[reloc_count++] = ((1u<<30) | (i+2));
            }
        }
    }
    unsigned int header_size = 64;
    unsigned int image_off = header_size;
    unsigned int reloc_off = image_off + image_size;
    unsigned int total = reloc_off + reloc_count*4;
    if(total > out_cap){ unsigned q=0; g_hc_err[0]=0; hc_str_append(g_hc_err,sizeof(g_hc_err),&q,"native HolyC: output too small"); return 0; }
    memset(out_buf,0,total);
    out_buf[0]='N'; out_buf[1]='W'; out_buf[2]='O'; out_buf[3]='6'; out_buf[4]='4'; out_buf[5]=0; out_buf[6]=0; out_buf[7]=0;
    out_buf[8]=1;
     unsigned int v=csz; out_buf[16]=v&0xFF; out_buf[17]=(v>>8)&0xFF; out_buf[18]=(v>>16)&0xFF; out_buf[19]=(v>>24)&0xFF;
    v=dsz; out_buf[20]=v&0xFF; out_buf[21]=(v>>8)&0xFF; out_buf[22]=(v>>16)&0xFF; out_buf[23]=(v>>24)&0xFF;
     out_buf[28]=0; out_buf[29]=0; out_buf[30]=0; out_buf[31]=0;
    v=image_off; out_buf[32]=v&0xFF; out_buf[33]=(v>>8)&0xFF; out_buf[34]=(v>>16)&0xFF; out_buf[35]=(v>>24)&0xFF;
    v=image_size; out_buf[36]=v&0xFF; out_buf[37]=(v>>8)&0xFF; out_buf[38]=(v>>16)&0xFF; out_buf[39]=(v>>24)&0xFF;
    v=csz; out_buf[40]=v&0xFF; out_buf[41]=(v>>8)&0xFF; out_buf[42]=(v>>16)&0xFF; out_buf[43]=(v>>24)&0xFF;
    v=reloc_count; out_buf[44]=v&0xFF; out_buf[45]=(v>>8)&0xFF; out_buf[46]=(v>>16)&0xFF; out_buf[47]=(v>>24)&0xFF;
    v=reloc_off; out_buf[48]=v&0xFF; out_buf[49]=(v>>8)&0xFF; out_buf[50]=(v>>16)&0xFF; out_buf[51]=(v>>24)&0xFF;
    memcpy(out_buf+image_off, code, csz);
    memcpy(out_buf+image_off+csz, data, dsz);
    for(unsigned int i=0;i<reloc_count;i++){ unsigned int rv=relocs[i]; unsigned char* rp=out_buf+reloc_off+i*4; rp[0]=rv&0xFF; rp[1]=(rv>>8)&0xFF; rp[2]=(rv>>16)&0xFF; rp[3]=(rv>>24)&0xFF; }
    if(out_size) *out_size = total;
    return 1;
}

int holyc_compile_source(const char* source, unsigned int source_size,
                         unsigned char* out_buf, unsigned int out_cap,
                         unsigned int* out_size)
{
    (void)source_size;
    if (out_size) *out_size = 0;
    g_hc_err[0] = '\0';

    /* static: ~260 KB, far larger than the 128 KB kernel stack (overflow
       rebooted the machine). The compiler is not reentrant. */
    static HCCompiler c;
    memset(&c, 0, sizeof(c));
    c.filename = g_hc_filename ? g_hc_filename : "<source>";
    c.out = out_buf;
    c.out_cap = out_cap;
    c.code_cap = out_cap > 64 ? out_cap - 64 : 0;
#ifdef __KERNEL__
    if (c.code_cap > sizeof(hc_kernel_code)) c.code_cap = sizeof(hc_kernel_code);
    c.code = hc_kernel_code;
#else
    c.code = (unsigned char*)malloc(c.code_cap ? c.code_cap : 1);
    if (!c.code) { { unsigned p=0; g_hc_err[0]=0; hc_str_append(g_hc_err,sizeof(g_hc_err),&p,"out of memory"); } return 0; }
#endif
    c.code_size = 0;
    c.lex.src = source ? source : "";
    c.lex.pos = 0;
    c.lex.line = 1;
    c.lex.col = 1;
    c.main_func = -1;
    c.current_owner = 0;
    c.error = 0;
    c.func_count = 0;
    c.emit_count = 0;
    c.callfix_count = 0;
    c.gslot_count = 0;
    c.button_count = 0;
    c.ginit_count = 0;
    c.sym_count = 0;
    c.fixup_count = 0;
    c.loop_depth = 0;
    c.break_count = 0;
    c.continue_count = 0;

    hc_advance(&c);

    while (!c.error && !hc_check(&c, HC_TOK_EOF)) {

        if (c.cur.type == HC_TOK_ERROR && c.cur.text[0] == '#') {
            hc_skip_preprocessor_line(&c);
            hc_advance(&c);
            continue;
        }
        hc_parse_toplevel(&c);
    }

    if (c.error) {
#ifndef __KERNEL__
        free(c.code);
#endif
        return 0;
    }

    c.main_func = hc_find_func(&c, "main");
    if (c.main_func < 0) {
        { unsigned p=0; g_hc_err[0]=0; hc_str_append(g_hc_err,sizeof(g_hc_err),&p,c.filename?c.filename:"<source>"); hc_str_append(g_hc_err,sizeof(g_hc_err),&p,": no main() function"); }
#ifndef __KERNEL__
        #ifndef __KERNEL__
        free(c.code);
#endif
#endif
        return 0;
    }

    for (int i=0;i<c.sym_count;i++) {
        if (c.syms[i].owner == 0) c.syms[i].owner = c.main_func;
    }

    if (c.funcs[c.main_func].emit_idx < 0) {
        { unsigned p=0; g_hc_err[0]=0; hc_str_append(g_hc_err,sizeof(g_hc_err),&p,c.filename?c.filename:"<source>"); hc_str_append(g_hc_err,sizeof(g_hc_err),&p,": no main() function"); }
#ifndef __KERNEL__
        free(c.code);
#endif
        return 0;
    }
    hc_emit_winloop_func(&c);
    hc_emit_main_wrapper(&c, c.main_func);
    hc_resolve_calls(&c);
    if (!c.error) hc_process_fixups(&c);
    if (c.error) {
#ifndef __KERNEL__
        free(c.code);
#endif
        return 0;
    }

    hc_emit_byte(&c, OP_HALT);
    if (c.error) {
#ifndef __KERNEL__
        free(c.code);
#endif
        return 0;
    }

    unsigned int total = 20 + c.code_size;
    if (total > out_cap) {
        unsigned p=0; g_hc_err[0]=0; hc_str_append(g_hc_err,sizeof(g_hc_err),&p,"output too small");
#ifndef __KERNEL__
        free(c.code);
#endif
        return 0;
    }

    unsigned char* o = out_buf;
    o[0]='N'; o[1]='W'; o[2]='O'; o[3]='B';
    o[4]=NWO_VERSION;
    o[5]=0; o[6]=0; o[7]=0;

    unsigned int cs = c.code_size;
    o[8]=(unsigned char)(cs&0xFF); o[9]=(unsigned char)((cs>>8)&0xFF); o[10]=(unsigned char)((cs>>16)&0xFF); o[11]=(unsigned char)((cs>>24)&0xFF);

    o[12]=0; o[13]=0; o[14]=0; o[15]=0;

    o[16]=0; o[17]=0; o[18]=0; o[19]=0;
    memcpy(o+20, c.code, c.code_size);

    if (out_size) *out_size = total;
    #ifndef __KERNEL__
        free(c.code);
#endif
    return 1;
}

