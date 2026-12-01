/*
 * Copyright (c) 2026, Rui Ueyama <rui314@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "occ.h"

static file_t *_current_file;
static file_t **_input_files;
static bool _at_bol;
static bool _has_space;

void error(char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    exit(1);
}

static void _verror_at(char *filename, char *input, int line_no, char *loc, char *fmt, va_list ap)
{
    char *line = loc;
    while (input < line && line[-1] != '\n')
        line--;

    char *end = loc;
    while (*end && *end != '\n')
        end++;

    int indent = fprintf(stderr, "%s:%d: ", filename, line_no);
    fprintf(stderr, "%.*s\n", (int) (end - line), line);

    int pos = display_width(line, loc - line) + indent;

    fprintf(stderr, "%*s", pos, "");
    fprintf(stderr, "^ ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
}

void error_at(char *loc, char *fmt, ...)
{
    int line_no = 1;
    for (char *p = _current_file->contents; p < loc; p++)
        if (*p == '\n')
            line_no++;

    va_list ap;
    va_start(ap, fmt);
    _verror_at(_current_file->name, _current_file->contents, line_no, loc, fmt, ap);
    exit(1);
}

void error_tok(token_t *tok, char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    _verror_at(tok->file->name, tok->file->contents, tok->line_no, tok->loc, fmt, ap);
    exit(1);
}

void warn_tok(token_t *tok, char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    _verror_at(tok->file->name, tok->file->contents, tok->line_no, tok->loc, fmt, ap);
    va_end(ap);
}

bool equal(token_t *tok, char *op)
{
    return memcmp(tok->loc, op, tok->len) == 0 && op[tok->len] == '\0';
}

token_t *skip(token_t *tok, char *op)
{
    if (!equal(tok, op))
        error_tok(tok, "expected '%s'", op);
    return tok->next;
}

bool consume(token_t **rest, token_t *tok, char *str)
{
    if (equal(tok, str)) {
        *rest = tok->next;
        return true;
    }
    *rest = tok;
    return false;
}

static token_t *_new_token(token_kind_t kind, char *start, char *end)
{
    token_t *tok = calloc(1, sizeof(token_t));
    tok->kind = kind;
    tok->loc = start;
    tok->len = end - start;
    tok->file = _current_file;
    tok->filename = _current_file->display_name;
    tok->at_bol = _at_bol;
    tok->has_space = _has_space;

    _at_bol = _has_space = false;
    return tok;
}

static bool _startswith(char *p, char *q)
{
    return strncmp(p, q, strlen(q)) == 0;
}

static int _read_ident(char *start)
{
    char *p = start;
    uint32_t c = decode_utf8(&p, p);
    if (!is_ident1(c))
        return 0;

    for (;;) {
        char *q;
        c = decode_utf8(&q, p);
        if (!is_ident2(c))
            return p - start;
        p = q;
    }
}

static int _from_hex(char c)
{
    if ('0' <= c && c <= '9')
        return c - '0';
    if ('a' <= c && c <= 'f')
        return c - 'a' + 10;
    return c - 'A' + 10;
}

static int _read_punct(char *p)
{
    static char *kw[] = {
        "<<=", ">>=", "...", "==", "!=", "<=", ">=", "->", "+=", "-=", "*=", "/=",
        "++",  "--",  "%=",  "&=", "|=", "^=", "&&", "||", "<<", ">>", "##",
    };

    for (int i = 0; i < sizeof(kw) / sizeof(*kw); i++)
        if (_startswith(p, kw[i]))
            return strlen(kw[i]);

    return ispunct(*p) ? 1 : 0;
}

static bool _is_keyword(token_t *tok)
{
    static hash_map_t map;

    if (map.capacity == 0) {
        static char *kw[] = {
            "return",    "if",         "else",
            "for",       "while",      "int",
            "sizeof",    "char",       "struct",
            "union",     "short",      "long",
            "void",      "typedef",    "_Bool",
            "enum",      "static",     "goto",
            "break",     "continue",   "switch",
            "case",      "default",    "extern",
            "_Alignof",  "_Alignas",   "do",
            "signed",    "unsigned",   "const",
            "volatile",  "auto",       "register",
            "restrict",  "__restrict", "__restrict__",
            "_Noreturn", "float",      "double",
            "typeof",    "asm",        "_Thread_local",
            "__thread",  "_Atomic",    "__attribute__",
        };

        for (int i = 0; i < sizeof(kw) / sizeof(*kw); i++)
            hashmap_put(&map, kw[i], (void *) 1);
    }

    return hashmap_get2(&map, tok->loc, tok->len);
}

static int _read_escaped_char(char **new_pos, char *p)
{
    if ('0' <= *p && *p <= '7') {
        int c = *p++ - '0';
        if ('0' <= *p && *p <= '7') {
            c = (c << 3) + (*p++ - '0');
            if ('0' <= *p && *p <= '7')
                c = (c << 3) + (*p++ - '0');
        }
        *new_pos = p;
        return c;
    }

    if (*p == 'x') {
        p++;
        if (!isxdigit(*p))
            error_at(p, "invalid hex escape sequence");

        int c = 0;
        for (; isxdigit(*p); p++)
            c = (c << 4) + _from_hex(*p);
        *new_pos = p;
        return c;
    }

    *new_pos = p + 1;

    switch (*p) {
    case 'a':
        return '\a';
    case 'b':
        return '\b';
    case 't':
        return '\t';
    case 'n':
        return '\n';
    case 'v':
        return '\v';
    case 'f':
        return '\f';
    case 'r':
        return '\r';

    case 'e':
        return 27;
    default:
        return *p;
    }
}

static char *_string_literal_end(char *p)
{
    char *start = p;
    for (; *p != '"'; p++) {
        if (*p == '\n' || *p == '\0')
            error_at(start, "unclosed string literal");
        if (*p == '\\')
            p++;
    }
    return p;
}

static token_t *_read_string_literal(char *start, char *quote)
{
    char *end = _string_literal_end(quote + 1);
    char *buf = calloc(1, end - quote);
    int len = 0;

    for (char *p = quote + 1; p < end;) {
        if (*p == '\\')
            buf[len++] = _read_escaped_char(&p, p + 1);
        else
            buf[len++] = *p++;
    }

    token_t *tok = _new_token(TOKEN_STR, start, end + 1);
    tok->ty = array_of(ty_char, len + 1);
    tok->str = buf;
    return tok;
}

static token_t *_read_utf16_string_literal(char *start, char *quote)
{
    char *end = _string_literal_end(quote + 1);
    uint16_t *buf = calloc(2, end - start);
    int len = 0;

    for (char *p = quote + 1; p < end;) {
        if (*p == '\\') {
            buf[len++] = _read_escaped_char(&p, p + 1);
            continue;
        }

        uint32_t c = decode_utf8(&p, p);
        if (c < 0x10000) {
            buf[len++] = c;
        } else {
            c -= 0x10000;
            buf[len++] = 0xd800 + ((c >> 10) & 0x3ff);
            buf[len++] = 0xdc00 + (c & 0x3ff);
        }
    }

    token_t *tok = _new_token(TOKEN_STR, start, end + 1);
    tok->ty = array_of(ty_ushort, len + 1);
    tok->str = (char *) buf;
    return tok;
}

static token_t *_read_utf32_string_literal(char *start, char *quote, type_t *ty)
{
    char *end = _string_literal_end(quote + 1);
    uint32_t *buf = calloc(4, end - quote);
    int len = 0;

    for (char *p = quote + 1; p < end;) {
        if (*p == '\\')
            buf[len++] = _read_escaped_char(&p, p + 1);
        else
            buf[len++] = decode_utf8(&p, p);
    }

    token_t *tok = _new_token(TOKEN_STR, start, end + 1);
    tok->ty = array_of(ty, len + 1);
    tok->str = (char *) buf;
    return tok;
}

static token_t *_read_char_literal(char *start, char *quote, type_t *ty)
{
    char *p = quote + 1;
    if (*p == '\0')
        error_at(start, "unclosed char literal");

    int c;
    if (*p == '\\')
        c = _read_escaped_char(&p, p + 1);
    else
        c = decode_utf8(&p, p);

    char *end = strchr(p, '\'');
    if (!end)
        error_at(p, "unclosed char literal");

    token_t *tok = _new_token(TOKEN_NUM, start, end + 1);
    tok->val = c;
    tok->ty = ty;
    return tok;
}

static bool _convert_pp_int(token_t *tok)
{
    char *p = tok->loc;

    int base = 10;
    if (!strncasecmp(p, "0x", 2) && isxdigit(p[2])) {
        p += 2;
        base = 16;
    } else if (!strncasecmp(p, "0b", 2) && (p[2] == '0' || p[2] == '1')) {
        p += 2;
        base = 2;
    } else if (*p == '0') {
        base = 8;
    }

    int64_t val = strtoul(p, &p, base);

    bool l = false;
    bool u = false;

    if (_startswith(p, "LLU") || _startswith(p, "LLu") || _startswith(p, "llU")
        || _startswith(p, "llu") || _startswith(p, "ULL") || _startswith(p, "Ull")
        || _startswith(p, "uLL") || _startswith(p, "ull")) {
        p += 3;
        l = u = true;
    } else if (!strncasecmp(p, "lu", 2) || !strncasecmp(p, "ul", 2)) {
        p += 2;
        l = u = true;
    } else if (_startswith(p, "LL") || _startswith(p, "ll")) {
        p += 2;
        l = true;
    } else if (*p == 'L' || *p == 'l') {
        p++;
        l = true;
    } else if (*p == 'U' || *p == 'u') {
        p++;
        u = true;
    }

    if (p != tok->loc + tok->len)
        return false;

    type_t *ty;
    if (base == 10) {
        if (l && u)
            ty = ty_ulong;
        else if (l)
            ty = ty_long;
        else if (u)
            ty = (val >> 32) ? ty_ulong : ty_uint;
        else
            ty = (val >> 31) ? ty_long : ty_int;
    } else {
        if (l && u)
            ty = ty_ulong;
        else if (l)
            ty = (val >> 63) ? ty_ulong : ty_long;
        else if (u)
            ty = (val >> 32) ? ty_ulong : ty_uint;
        else if (val >> 63)
            ty = ty_ulong;
        else if (val >> 32)
            ty = ty_long;
        else if (val >> 31)
            ty = ty_uint;
        else
            ty = ty_int;
    }

    tok->kind = TOKEN_NUM;
    tok->val = val;
    tok->ty = ty;
    return true;
}

static void _convert_pp_number(token_t *tok)
{
    if (_convert_pp_int(tok))
        return;

    char *end;
    long double val = strtold(tok->loc, &end);

    type_t *ty;
    if (*end == 'f' || *end == 'F') {
        ty = ty_float;
        end++;
    } else if (*end == 'l' || *end == 'L') {
        ty = ty_ldouble;
        end++;
    } else {
        ty = ty_double;
    }

    if (tok->loc + tok->len != end)
        error_tok(tok, "invalid numeric constant");

    tok->kind = TOKEN_NUM;
    tok->fval = val;
    tok->ty = ty;
}

void convert_pp_tokens(token_t *tok)
{
    for (token_t *t = tok; t->kind != TOKEN_EOF; t = t->next) {
        if (_is_keyword(t))
            t->kind = TOKEN_KEYWORD;
        else if (t->kind == TOKEN_PP_NUM)
            _convert_pp_number(t);
    }
}

static void _add_line_numbers(token_t *tok)
{
    char *p = _current_file->contents;
    int n = 1;

    do {
        if (p == tok->loc) {
            tok->line_no = n;
            tok = tok->next;
        }
        if (*p == '\n')
            n++;
    } while (*p++);
}

token_t *tokenize_string_literal(token_t *tok, type_t *basety)
{
    token_t *t;
    if (basety->size == 2)
        t = _read_utf16_string_literal(tok->loc, tok->loc);
    else
        t = _read_utf32_string_literal(tok->loc, tok->loc, basety);
    t->next = tok->next;
    return t;
}

token_t *tokenize(file_t *file)
{
    _current_file = file;

    char *p = file->contents;
    token_t head = {};
    token_t *cur = &head;

    _at_bol = true;
    _has_space = false;

    while (*p) {
        if (_startswith(p, "//")) {
            p += 2;
            while (*p != '\n')
                p++;
            _has_space = true;
            continue;
        }

        if (_startswith(p, "/*")) {
            char *q = strstr(p + 2, "*/");
            if (!q)
                error_at(p, "unclosed block comment");
            p = q + 2;
            _has_space = true;
            continue;
        }

        if (*p == '\n') {
            p++;
            _at_bol = true;
            _has_space = false;
            continue;
        }

        if (isspace(*p)) {
            p++;
            _has_space = true;
            continue;
        }

        if (isdigit(*p) || (*p == '.' && isdigit(p[1]))) {
            char *q = p++;
            for (;;) {
                if (p[0] && p[1] && strchr("eEpP", p[0]) && strchr("+-", p[1]))
                    p += 2;
                else if (isalnum(*p) || *p == '.')
                    p++;
                else
                    break;
            }
            cur = cur->next = _new_token(TOKEN_PP_NUM, q, p);
            continue;
        }

        if (*p == '"') {
            cur = cur->next = _read_string_literal(p, p);
            p += cur->len;
            continue;
        }

        if (_startswith(p, "u8\"")) {
            cur = cur->next = _read_string_literal(p, p + 2);
            p += cur->len;
            continue;
        }

        if (_startswith(p, "u\"")) {
            cur = cur->next = _read_utf16_string_literal(p, p + 1);
            p += cur->len;
            continue;
        }

        if (_startswith(p, "L\"")) {
            cur = cur->next = _read_utf32_string_literal(p, p + 1, ty_int);
            p += cur->len;
            continue;
        }

        if (_startswith(p, "U\"")) {
            cur = cur->next = _read_utf32_string_literal(p, p + 1, ty_uint);
            p += cur->len;
            continue;
        }

        if (*p == '\'') {
            cur = cur->next = _read_char_literal(p, p, ty_int);
            cur->val = (char) cur->val;
            p += cur->len;
            continue;
        }

        if (_startswith(p, "u'")) {
            cur = cur->next = _read_char_literal(p, p + 1, ty_ushort);
            cur->val &= 0xffff;
            p += cur->len;
            continue;
        }

        if (_startswith(p, "L'")) {
            cur = cur->next = _read_char_literal(p, p + 1, ty_int);
            p += cur->len;
            continue;
        }

        if (_startswith(p, "U'")) {
            cur = cur->next = _read_char_literal(p, p + 1, ty_uint);
            p += cur->len;
            continue;
        }

        int ident_len = _read_ident(p);
        if (ident_len) {
            cur = cur->next = _new_token(TOKEN_IDENT, p, p + ident_len);
            p += cur->len;
            continue;
        }

        int punct_len = _read_punct(p);
        if (punct_len) {
            cur = cur->next = _new_token(TOKEN_PUNCT, p, p + punct_len);
            p += cur->len;
            continue;
        }

        error_at(p, "invalid token");
    }

    cur = cur->next = _new_token(TOKEN_EOF, p, p);
    _add_line_numbers(head.next);
    return head.next;
}

static char *_read_file(char *path)
{
    FILE *fp;

    if (strcmp(path, "-") == 0) {
        fp = stdin;
    } else {
        fp = fopen(path, "r");
        if (!fp)
            return NULL;
    }

    char *buf;
    size_t buflen;
    FILE *out = open_memstream(&buf, &buflen);

    for (;;) {
        char buf2[4096];
        int n = fread(buf2, 1, sizeof(buf2), fp);
        if (n == 0)
            break;
        fwrite(buf2, 1, n, out);
    }

    if (fp != stdin)
        fclose(fp);

    fflush(out);
    if (buflen == 0 || buf[buflen - 1] != '\n')
        fputc('\n', out);
    fputc('\0', out);
    fclose(out);
    return buf;
}

file_t **get_input_files(void)
{
    return _input_files;
}

file_t *new_file(char *name, int file_no, char *contents)
{
    file_t *file = calloc(1, sizeof(file_t));
    file->name = name;
    file->display_name = name;
    file->file_no = file_no;
    file->contents = contents;
    return file;
}

static void _canonicalize_newline(char *p)
{
    int i = 0, j = 0;

    while (p[i]) {
        if (p[i] == '\r' && p[i + 1] == '\n') {
            i += 2;
            p[j++] = '\n';
        } else if (p[i] == '\r') {
            i++;
            p[j++] = '\n';
        } else {
            p[j++] = p[i++];
        }
    }

    p[j] = '\0';
}

static void _remove_backslash_newline(char *p)
{
    int i = 0, j = 0;

    int n = 0;

    while (p[i]) {
        if (p[i] == '\\' && p[i + 1] == '\n') {
            i += 2;
            n++;
        } else if (p[i] == '\n') {
            p[j++] = p[i++];
            for (; n > 0; n--)
                p[j++] = '\n';
        } else {
            p[j++] = p[i++];
        }
    }

    for (; n > 0; n--)
        p[j++] = '\n';
    p[j] = '\0';
}

static uint32_t _read_universal_char(char *p, int len)
{
    uint32_t c = 0;
    for (int i = 0; i < len; i++) {
        if (!isxdigit(p[i]))
            return 0;
        c = (c << 4) | _from_hex(p[i]);
    }
    return c;
}

static void _convert_universal_chars(char *p)
{
    char *q = p;

    while (*p) {
        if (_startswith(p, "\\u")) {
            uint32_t c = _read_universal_char(p + 2, 4);
            if (c) {
                p += 6;
                q += encode_utf8(q, c);
            } else {
                *q++ = *p++;
            }
        } else if (_startswith(p, "\\U")) {
            uint32_t c = _read_universal_char(p + 2, 8);
            if (c) {
                p += 10;
                q += encode_utf8(q, c);
            } else {
                *q++ = *p++;
            }
        } else if (p[0] == '\\') {
            *q++ = *p++;
            *q++ = *p++;
        } else {
            *q++ = *p++;
        }
    }

    *q = '\0';
}

token_t *tokenize_file(char *path)
{
    char *p = _read_file(path);
    if (!p)
        return NULL;

    if (!memcmp(p, "\xef\xbb\xbf", 3))
        p += 3;

    _canonicalize_newline(p);
    _remove_backslash_newline(p);
    _convert_universal_chars(p);

    static int file_no;
    file_t *file = new_file(path, file_no + 1, p);

    _input_files = realloc(_input_files, sizeof(char *) * (file_no + 2));
    _input_files[file_no] = file;
    _input_files[file_no + 1] = NULL;
    file_no++;

    return tokenize(file);
}
