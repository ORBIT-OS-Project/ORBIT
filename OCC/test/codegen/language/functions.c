#include "../check.h"
#include <stdbool.h>

static int _return_three(void)
{
    return 3;
    return 5;
}
static int _add_two(int a, int b)
{
    return a + b;
}
static int _subtract_two(int a, int b)
{
    return a - b;
}
static int _add_six(int a, int b, int c, int d, int e, int f)
{
    return a + b + c + d + e + f;
}
static int _fib(int n)
{
    if (n <= 1)
        return 1;
    return _fib(n - 1) + _fib(n - 2);
}
static char _subtract_char(char a, char b, char c)
{
    return a - b - c;
}
static long _subtract_long(long a, long b, long c)
{
    return a - b - c;
}
static short _subtract_short(short a, short b, short c)
{
    return a - b - c;
}
static char _to_char(int n)
{
    return n;
}
static int _divide_long(long a, long b)
{
    return a / b;
}
static bool _bool_add(bool n)
{
    return n + 1;
}
static bool _bool_subtract(bool n)
{
    return n - 1;
}
static int _first_element(int a[])
{
    return a[0];
}
static int _function_name_size(void)
{
    return sizeof(__func__);
}
static void _return_void(void)
{
    return;
}
static bool _true_value(void)
{
    return 513;
}
static bool _false_value(void)
{
    return 0;
}
static char _char_value(void)
{
    return (2 << 8) + 3;
}
static short _short_value(void)
{
    return (2 << 16) + 5;
}
static unsigned char _unsigned_char_value(void)
{
    return (2 << 10) - 5;
}
static unsigned short _unsigned_short_value(void)
{
    return (2 << 20) - 8;
}
static signed char _signed_char_value(void)
{
    return (2 << 10) - 5;
}
static signed short _signed_short_value(void)
{
    return (2 << 20) - 8;
}
static int _add_ten(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j)
{
    return a + b + c + d + e + f + g + h + i + j;
}
static int _eight_args(int a, int b, int c, int d, int e, int f, int g, int h)
{
    return g / h;
}
static int _ten_args(int a, int b, int c, int d, int e, int f, int g, int h, int i, int j)
{
    return i / j;
}

int main(void)
{
    CHECK(3, _return_three());
    CHECK(8, _add_two(3, 5));
    CHECK(2, _subtract_two(5, 3));
    CHECK(21, _add_six(1, 2, 3, 4, 5, 6));
    CHECK(66, _add_six(1, 2, _add_six(3, 4, 5, 6, 7, 8), 9, 10, 11));
    CHECK(136, _add_six(1, 2, _add_six(3, _add_six(4, 5, 6, 7, 8, 9), 10, 11, 12, 13), 14, 15, 16));
    CHECK(7, _add_two(3, 4));
    CHECK(1, _subtract_two(4, 3));
    CHECK(55, _fib(9));
    {
        CHECK(1, _subtract_char(7, 3, 3));
    }
    CHECK(1, _subtract_long(7, 3, 3));
    CHECK(1, _subtract_short(7, 3, 3));
    CHECK(5, _to_char(261));
    CHECK(-5, _divide_long(-10, 2));
    CHECK(1, _bool_add(3));
    CHECK(0, _bool_subtract(3));
    CHECK(1, _bool_add(-3));
    CHECK(0, _bool_subtract(-3));
    CHECK(1, _bool_add(0));
    CHECK(1, _bool_subtract(0));
    CHECK(3, _return_three());
    {
        int x[2];
        x[0] = 3;
        CHECK(3, _first_element(x));
    }
    CHECK(1, _true_value());
    CHECK(0, _false_value());
    CHECK(3, _char_value());
    CHECK(5, _short_value());
    CHECK(251, _unsigned_char_value());
    CHECK(65528, _unsigned_short_value());
    CHECK(-5, _signed_char_value());
    CHECK(-8, _signed_short_value());
    CHECK(5, (_add_two) (2, 3));
    CHECK(sizeof("_function_name_size"), _function_name_size());
    CHECK(55, _add_ten(1, 2, 3, 4, 5, 6, 7, 8, 9, 10));
    CHECK(4, _eight_args(1, 2, 3, 4, 5, 6, 40, 10));
    CHECK(4, _ten_args(1, 2, 3, 4, 5, 6, 7, 8, 40, 10));
    CHECK(5, (***_add_two)(2, 3));
    _return_void();
    return 0;
}
