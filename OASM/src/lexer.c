/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <ctype.h>
#include <stdbool.h>
#include <oasm.h>

static lexer_t _init(void)
{
    lexer_t lexer = {0};
    lexer.line = 1;
    lexer.column = 1;
    return lexer;
}

lexer_t lexer_init_from_string(const char *source)
{
    lexer_t lexer = _init();
    lexer.source.type = OASM_SOURCE_STRING;
    lexer.source.data.string = source;
    return lexer;
}

lexer_t lexer_init_from_file(FILE *file)
{
    lexer_t lexer = _init();
    lexer.source.type = OASM_SOURCE_FILE;
    lexer.source.data.file = file;
    return lexer;
}

static int _string_peek_at(const lexer_t *lexer, size_t offset)
{
    const char *source = lexer->source.data.string;
    if (source == NULL)
        return EOF;
    for (size_t i = 0; i <= offset; i++) {
        if (source[lexer->position + i] == '\0')
            return EOF;
    }
    return (unsigned char) source[lexer->position + offset];
}

static int _string_next(lexer_t *lexer)
{
    int current = _string_peek_at(lexer, 0);
    if (current != EOF)
        lexer->position++;
    return current;
}

static int _file_peek_at(lexer_t *lexer, size_t offset)
{
    if (lexer->source.data.file == NULL || offset >= LEXER_BUFFER_SIZE)
        return EOF;
    while (lexer->buffer_len <= offset) {
        int c = fgetc(lexer->source.data.file);
        if (c == EOF)
            return EOF;
        lexer->buffer[lexer->buffer_len++] = (char) c;
    }
    return (unsigned char) lexer->buffer[offset];
}

static int _file_next(lexer_t *lexer)
{
    int current = _file_peek_at(lexer, 0);
    if (current == EOF)
        return EOF;
    for (size_t i = 1; i < lexer->buffer_len; i++)
        lexer->buffer[i - 1] = lexer->buffer[i];
    lexer->buffer_len--;
    lexer->position++;
    return current;
}

static int _peek_at(lexer_t *lexer, size_t offset)
{
    if (lexer->source.type == OASM_SOURCE_STRING)
        return _string_peek_at(lexer, offset);
    return _file_peek_at(lexer, offset);
}

static int _peek(lexer_t *lexer)
{
    return _peek_at(lexer, 0);
}

static int _next(lexer_t *lexer)
{
    int current = lexer->source.type == OASM_SOURCE_STRING ? _string_next(lexer)
                                                           : _file_next(lexer);

    if (current == '\n') {
        lexer->line++;
        lexer->column = 1;
    } else if (current != EOF) {
        lexer->column++;
    }
    return current;
}

static bool _is_escape_character(int c)
{
    return c == '"' || c == '\\' || c == 'n' || c == 't' || c == 'r' || c == '0';
}

static void _append(token_t *token, size_t *length, int c)
{
    if (*length < sizeof(token->value) - 1) {
        token->value[(*length)++] = (char) c;
        token->value[*length] = '\0';
    } else {
        token->type = TOKEN_INVALID;
    }
}

static void _read_digits(lexer_t *lexer, token_t *token, size_t *length)
{
    while (isdigit((unsigned char) _peek(lexer)))
        _append(token, length, _next(lexer));
}

token_t lexer_next(lexer_t *lexer)
{
    token_t token = {
        .type = TOKEN_EOF,
        .value = "",
        .line = lexer->line,
        .column = lexer->column,
    };
    size_t length = 0;
    int current;

    /* Preserve newlines so the parser can identify statement boundaries. */
    for (;;) {
        token.line = lexer->line;
        token.column = lexer->column;
        current = _next(lexer);
        if (current == EOF)
            return token;
        if (current == ' ' || current == '\t' || current == '\v' || current == '\f')
            continue;
        if (current == ';') {
            while (_peek(lexer) != EOF && _peek(lexer) != '\n' && _peek(lexer) != '\r')
                _next(lexer);
            continue;
        }
        break;
    }

    if (current == '\n' || current == '\r') {
        token.type = TOKEN_NEWLINE;
        _append(&token, &length, current);
        if (current == '\r') {
            if (_peek(lexer) == '\n')
                _append(&token, &length, _next(lexer));
            else {
                lexer->line++;
                lexer->column = 1;
            }
        }
        return token;
    }

    if (current == '_' || isalpha(current)) {
        token.type = TOKEN_IDENTIFIER;
        _append(&token, &length, current);
        while (_peek(lexer) == '_' || isalnum(_peek(lexer)))
            _append(&token, &length, _next(lexer));
        return token;
    } else if (isdigit((unsigned char) current)) {
        int base = 10;
        size_t digits = 0;
        _append(&token, &length, current);
        token.type = TOKEN_INTEGER;

        if (current == '0'
            && (_peek(lexer) == 'x' || _peek(lexer) == 'X' || _peek(lexer) == 'b'
                || _peek(lexer) == 'B')) {
            current = _next(lexer);
            _append(&token, &length, current);
            base = current == 'x' || current == 'X' ? 16 : 2;
            while ((base == 16 && isxdigit((unsigned char) _peek(lexer)))
                   || (base == 2 && (_peek(lexer) == '0' || _peek(lexer) == '1'))) {
                _append(&token, &length, _next(lexer));
                digits++;
            }
            if (digits == 0)
                token.type = TOKEN_INVALID;
        } else {
            _read_digits(lexer, &token, &length);
            if (_peek(lexer) == '.' && isdigit((unsigned char) _peek_at(lexer, 1))) {
                if (token.type != TOKEN_INVALID)
                    token.type = TOKEN_FLOAT;
                _append(&token, &length, _next(lexer));
                _read_digits(lexer, &token, &length);
            }
            if (_peek(lexer) == 'e' || _peek(lexer) == 'E') {
                if (token.type != TOKEN_INVALID)
                    token.type = TOKEN_FLOAT;
                _append(&token, &length, _next(lexer));
                if (_peek(lexer) == '+' || _peek(lexer) == '-')
                    _append(&token, &length, _next(lexer));
                if (!isdigit((unsigned char) _peek(lexer)))
                    token.type = TOKEN_INVALID;
                _read_digits(lexer, &token, &length);
            }
        }
        while (_peek(lexer) == '_' || isalnum(_peek(lexer))) {
            token.type = TOKEN_INVALID;
            _append(&token, &length, _next(lexer));
        }
        return token;
    } else if (current == '"') {
        token.type = TOKEN_STRING;
        _append(&token, &length, current);
        while (_peek(lexer) != EOF && _peek(lexer) != '\n' && _peek(lexer) != '\r') {
            current = _next(lexer);
            _append(&token, &length, current);
            if (current == '"')
                return token;
            if (current == '\\') {
                current = _peek(lexer);
                if (current == EOF || current == '\n' || current == '\r')
                    break;
                if (!_is_escape_character(current))
                    token.type = TOKEN_INVALID;
                _append(&token, &length, _next(lexer));
            }
        }
        token.type = TOKEN_INVALID;
        return token;
    }

    switch (current) {
    case '.':
        token.type = TOKEN_DOT;
        break;
    case ':':
        token.type = TOKEN_COLON;
        break;
    case ',':
        token.type = TOKEN_COMMA;
        break;
    case '=':
        token.type = TOKEN_EQUAL;
        break;
    case '-':
        token.type = TOKEN_MINUS;
        break;
    default:
        token.type = TOKEN_INVALID;
        break;
    }
    _append(&token, &length, current);
    return token;
}
