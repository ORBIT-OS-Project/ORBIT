#include "libtest.h"
#include <assert.h>
#include <oasm.h>
#include <string.h>

static void expect(lexer_t *lexer, token_type_t type, const char *value)
{
    token_t token = lexer_next(lexer);
    assert(token.type == type);
    assert(strcmp(token.value, value) == 0);
}

TEST("Lex identifiers")
{
    lexer_t lexer = lexer_init_from_string("mov r0 _name jlt i32");
    expect(&lexer, TOKEN_IDENTIFIER, "mov");
    expect(&lexer, TOKEN_IDENTIFIER, "r0");
    expect(&lexer, TOKEN_IDENTIFIER, "_name");
    expect(&lexer, TOKEN_IDENTIFIER, "jlt");
    expect(&lexer, TOKEN_IDENTIFIER, "i32");
    expect(&lexer, TOKEN_EOF, "");
}

TEST("Lex punctuation")
{
    lexer_t lexer = lexer_init_from_string(". : , = -");
    expect(&lexer, TOKEN_DOT, ".");
    expect(&lexer, TOKEN_COLON, ":");
    expect(&lexer, TOKEN_COMMA, ",");
    expect(&lexer, TOKEN_EQUAL, "=");
    expect(&lexer, TOKEN_MINUS, "-");
}

TEST("Lex integer literals")
{
    lexer_t lexer = lexer_init_from_string("0 42 0xdeadbeef 0b1010");
    expect(&lexer, TOKEN_INTEGER, "0");
    expect(&lexer, TOKEN_INTEGER, "42");
    expect(&lexer, TOKEN_INTEGER, "0xdeadbeef");
    expect(&lexer, TOKEN_INTEGER, "0b1010");
}

TEST("Lex floating-point literals")
{
    lexer_t lexer = lexer_init_from_string("3.14 1e+9 2.5E-2");

    expect(&lexer, TOKEN_FLOAT, "3.14");
    expect(&lexer, TOKEN_FLOAT, "1e+9");
    expect(&lexer, TOKEN_FLOAT, "2.5E-2");
}

TEST("Lex string literals")
{
    lexer_t lexer = lexer_init_from_string("\"\" \"a\\n\\\"b\"");
    expect(&lexer, TOKEN_STRING, "\"\"");
    expect(&lexer, TOKEN_STRING, "\"a\\n\\\"b\"");
}

TEST("Preserve newlines and skip comments")
{
    lexer_t lexer = lexer_init_from_string("; comment\r\n\tmov ; another\n\r");
    token_t token = lexer_next(&lexer);
    assert(token.type == TOKEN_NEWLINE && !strcmp(token.value, "\r\n"));
    assert(token.line == 1 && token.column == 10);
    expect(&lexer, TOKEN_IDENTIFIER, "mov");
    expect(&lexer, TOKEN_NEWLINE, "\n");
    expect(&lexer, TOKEN_NEWLINE, "\r");
    token = lexer_next(&lexer);
    assert(token.type == TOKEN_EOF && token.line == 4 && token.column == 1);
}

TEST("Reject malformed numeric literals")
{
    lexer_t lexer = lexer_init_from_string("0x 0b102 1e+");
    expect(&lexer, TOKEN_INVALID, "0x");
    expect(&lexer, TOKEN_INVALID, "0b102");
    expect(&lexer, TOKEN_INVALID, "1e+");
}

TEST("Reject invalid strings and characters")
{
    lexer_t lexer = lexer_init_from_string("\"bad\\q\" @ \"unterminated");
    expect(&lexer, TOKEN_INVALID, "\"bad\\q\"");
    expect(&lexer, TOKEN_INVALID, "@");
    expect(&lexer, TOKEN_INVALID, "\"unterminated");
}
