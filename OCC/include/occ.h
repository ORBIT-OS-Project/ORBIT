/*
 * Copyright (c) 2026, Rui Ueyama <rui314@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#ifndef OCC_H
#define OCC_H

#define _POSIX_C_SOURCE 200809L
#include <VM/emitter.h>
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <libgen.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdnoreturn.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define MAX(x, y) ((x) < (y) ? (y) : (x))
#define MIN(x, y) ((x) < (y) ? (x) : (y))

#ifndef __GNUC__
#define __attribute__(x)
#endif

typedef struct _type type_t;
typedef struct _node node_t;
typedef struct _member member_t;
typedef struct _relocation relocation_t;
typedef struct _hideset hideset_t;

typedef struct
{
    char **data;
    int capacity;
    int len;
} string_array_t;

void strarray_push(string_array_t *arr, char *s);
char *format(char *fmt, ...) __attribute__((format(printf, 1, 2)));

typedef enum {
    TOKEN_IDENT,
    TOKEN_PUNCT,
    TOKEN_KEYWORD,
    TOKEN_STR,
    TOKEN_NUM,
    TOKEN_PP_NUM,
    TOKEN_EOF,
} token_kind_t;

typedef struct
{
    char *name;
    int file_no;
    char *contents;

    char *display_name;
    int line_delta;
} file_t;

typedef struct _token token_t;
struct _token
{
    token_kind_t kind;
    token_t *next;
    int64_t val;
    long double fval;
    char *loc;
    int len;
    type_t *ty;
    char *str;

    file_t *file;
    char *filename;
    int line_no;
    int line_delta;
    bool at_bol;
    bool has_space;
    hideset_t *hideset;
    token_t *origin;
};

noreturn void error(char *fmt, ...) __attribute__((format(printf, 1, 2)));
noreturn void error_at(char *loc, char *fmt, ...) __attribute__((format(printf, 2, 3)));
noreturn void error_tok(token_t *tok, char *fmt, ...) __attribute__((format(printf, 2, 3)));
void warn_tok(token_t *tok, char *fmt, ...) __attribute__((format(printf, 2, 3)));
bool equal(token_t *tok, char *op);
token_t *skip(token_t *tok, char *op);
bool consume(token_t **rest, token_t *tok, char *str);
void convert_pp_tokens(token_t *tok);
file_t **get_input_files(void);
file_t *new_file(char *name, int file_no, char *contents);
token_t *tokenize_string_literal(token_t *tok, type_t *basety);
token_t *tokenize(file_t *file);
token_t *tokenize_file(char *filename);

#define UNREACHABLE() error("internal error at %s:%d", __FILE__, __LINE__)

char *search_include_paths(char *filename);
void init_macros(void);
void define_macro(char *name, char *buf);
void undef_macro(char *name);
token_t *preprocess(token_t *tok);

typedef struct _obj obj_t;
struct _obj
{
    obj_t *next;
    char *name;
    type_t *ty;
    token_t *tok;
    bool is_local;
    int align;

    int offset;

    bool is_function;
    bool is_definition;
    bool is_static;
    bool is_constructor;

    bool is_tentative;
    bool is_tls;
    bool is_string_literal;
    char *init_data;
    relocation_t *rel;

    bool is_inline;
    obj_t *params;
    node_t *body;
    obj_t *locals;
    obj_t *va_area;
    obj_t *alloca_bottom;
    int stack_size;

    bool is_live;
    bool is_root;
    string_array_t refs;
};

typedef struct _relocation relocation_t;
struct _relocation
{
    relocation_t *next;
    int offset;
    int width;
    char **label;
    long addend;
};

typedef enum {
    NODE_NULL_EXPR,
    NODE_ADD,
    NODE_SUB,
    NODE_MUL,
    NODE_DIV,
    NODE_NEG,
    NODE_MOD,
    NODE_BITAND,
    NODE_BITOR,
    NODE_BITXOR,
    NODE_SHL,
    NODE_SHR,
    NODE_EQ,
    NODE_NE,
    NODE_LT,
    NODE_LE,
    NODE_ASSIGN,
    NODE_COND,
    NODE_COMMA,
    NODE_MEMBER,
    NODE_ADDR,
    NODE_DEREF,
    NODE_NOT,
    NODE_BITNOT,
    NODE_LOGAND,
    NODE_LOGOR,
    NODE_RETURN,
    NODE_IF,
    NODE_FOR,
    NODE_DO,
    NODE_SWITCH,
    NODE_CASE,
    NODE_BLOCK,
    NODE_GOTO,
    NODE_GOTO_EXPR,
    NODE_LABEL,
    NODE_LABEL_VAL,
    NODE_FUNCALL,
    NODE_EXPR_STMT,
    NODE_STMT_EXPR,
    NODE_VAR,
    NODE_VLA_PTR,
    NODE_NUM,
    NODE_CAST,
    NODE_MEMZERO,
    NODE_ASM,
    NODE_CAS,
    NODE_EXCH,
} node_kind_t;

struct _node
{
    node_kind_t kind;
    node_t *next;
    type_t *ty;
    token_t *tok;

    node_t *lhs;
    node_t *rhs;

    node_t *cond;
    node_t *then;
    node_t *els;
    node_t *init;
    node_t *inc;

    char *brk_label;
    char *cont_label;

    node_t *body;

    member_t *member;

    type_t *func_ty;
    node_t *args;
    bool pass_by_stack;
    obj_t *ret_buffer;

    char *label;
    char *unique_label;
    node_t *goto_next;

    node_t *case_next;
    node_t *default_case;

    long begin;
    long end;

    char *asm_str;
    uint32_t *asm_code;
    uint32_t asm_words;

    node_t *cas_addr;
    node_t *cas_old;
    node_t *cas_new;

    obj_t *atomic_addr;
    node_t *atomic_expr;

    obj_t *var;

    int64_t val;
    long double fval;
};

node_t *new_cast(node_t *expr, type_t *ty);
int64_t const_expr(token_t **rest, token_t *tok);
obj_t *parse(token_t *tok);

typedef enum {
    TYPE_VOID,
    TYPE_BOOL,
    TYPE_CHAR,
    TYPE_SHORT,
    TYPE_INT,
    TYPE_LONG,
    TYPE_FLOAT,
    TYPE_DOUBLE,
    TYPE_LDOUBLE,
    TYPE_ENUM,
    TYPE_PTR,
    TYPE_FUNC,
    TYPE_ARRAY,
    TYPE_VLA,
    TYPE_STRUCT,
    TYPE_UNION,
} type_kind_t;

struct _type
{
    type_kind_t kind;
    int size;
    int align;
    bool is_unsigned;
    bool is_atomic;
    type_t *origin;

    type_t *base;

    token_t *name;
    token_t *name_pos;

    int array_len;

    node_t *vla_len;
    obj_t *vla_size;

    member_t *members;
    bool is_flexible;
    bool is_packed;

    type_t *return_ty;
    type_t *params;
    bool is_variadic;
    type_t *next;
};

struct _member
{
    member_t *next;
    type_t *ty;
    token_t *tok;
    token_t *name;
    int idx;
    int align;
    int offset;

    bool is_bitfield;
    int bit_offset;
    int bit_width;
};

extern type_t *ty_void;
extern type_t *ty_bool;

extern type_t *ty_char;
extern type_t *ty_short;
extern type_t *ty_int;
extern type_t *ty_long;

extern type_t *ty_uchar;
extern type_t *ty_ushort;
extern type_t *ty_uint;
extern type_t *ty_ulong;

extern type_t *ty_float;
extern type_t *ty_double;
extern type_t *ty_ldouble;

bool is_integer(type_t *ty);
bool is_flonum(type_t *ty);
bool is_numeric(type_t *ty);
bool is_compatible(type_t *t1, type_t *t2);
type_t *copy_type(type_t *ty);
type_t *pointer_to(type_t *base);
type_t *func_type(type_t *return_ty);
type_t *array_of(type_t *base, int size);
type_t *vla_of(type_t *base, node_t *expr);
type_t *enum_type(void);
type_t *struct_type(void);
void add_type(node_t *node);

int align_to(int n, int align);

int encode_utf8(char *buf, uint32_t c);
uint32_t decode_utf8(char **new_pos, char *p);
bool is_ident1(uint32_t c);
bool is_ident2(uint32_t c);
int display_width(char *p, int len);

typedef struct
{
    char *key;
    int keylen;
    void *val;
} hash_entry_t;

typedef struct
{
    hash_entry_t *buckets;
    int capacity;
    int used;
} hash_map_t;

void *hashmap_get(hash_map_t *map, char *key);
void *hashmap_get2(hash_map_t *map, char *key, int keylen);
void hashmap_put(hash_map_t *map, char *key, void *val);
void hashmap_put2(hash_map_t *map, char *key, int keylen, void *val);
void hashmap_delete(hash_map_t *map, char *key);
void hashmap_delete2(hash_map_t *map, char *key, int keylen);
void hashmap_test(void);

bool file_exists(char *path);

extern string_array_t include_paths;
extern char *base_file;

#endif
