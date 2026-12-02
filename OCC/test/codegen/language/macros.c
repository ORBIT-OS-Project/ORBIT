#include "../check.h"
#include "include1.h"

static int _return_three(void)
{
    return 3;
}
static int _square(int n)
{
    return n * n;
}
static int _add_two(int a, int b)
{
    return a + b;
}
static int _add_six(int a, int b, int c, int d, int e, int f)
{
    return a + b + c + d + e + f;
}

int main(void)
{
    CHECK(5, INCLUDE_ONE);
    CHECK(7, INCLUDE_TWO);

#if 0
#include "/no/such/file"
  CHECK(0, 1);
#if nested
#endif
#endif

    int m = 0;

#if 1
    m = 5;
#endif
    CHECK(5, m);

#if 1
#if 0
#if 1
    foo bar
#endif
#endif
    m = 3;
#endif
    CHECK(3, m);

#if 1 - 1
#if 1
#endif
#if 1
#else
#endif
#if 0
#else
#endif
    m = 2;
#else
#if 1
    m = 3;
#endif
#endif
    CHECK(3, m);

#if 1
    m = 2;
#else
    m = 3;
#endif
    CHECK(2, m);

#if 1
    m = 2;
#else
    m = 3;
#endif
    CHECK(2, m);

#if 0
  m = 1;
#elif 0
    m = 2;
#elif 3 + 5
    m = 3;
#elif 1 * 5
    m = 4;
#endif
    CHECK(3, m);

#if 1 + 5
    m = 1;
#elif 1
    m = 2;
#elif 3
    m = 2;
#endif
    CHECK(1, m);

#if 0
  m = 1;
#elif 1
#if 1
    m = 2;
#else
    m = 3;
#endif
#else
    m = 5;
#endif
    CHECK(2, m);

    int M1 = 5;

#define M1 3
    CHECK(3, M1);
#define M1 4
    CHECK(4, M1);

#define M1 3 + 4 +
    CHECK(12, M1 5);

#define M1 3 + 4
    CHECK(23, M1 * 5);

#define M 5
#if M
    m = 5;
#else
    m = 6;
#endif
    CHECK(5, m);

#define M 5
#if M - 5
    m = 6;
#elif M
    m = 5;
#endif
    CHECK(5, m);

    int M2 = 6;
#define M2 M2 + 3
    CHECK(9, M2);

#define M3 M2 + 3
    CHECK(12, M3);

    int M4 = 3;
#define M4 M5 * 5
#define M5 M4 + 2
    CHECK(13, M4);

#ifdef M6
    m = 5;
#else
    m = 3;
#endif
    CHECK(3, m);

#define M6
#ifdef M6
    m = 5;
#else
    m = 3;
#endif
    CHECK(5, m);

#ifndef M7
    m = 3;
#else
    m = 5;
#endif
    CHECK(3, m);

#define M7
#ifndef M7
    m = 3;
#else
    m = 5;
#endif
    CHECK(5, m);

#if 0
#ifdef NO_SUCH_MACRO
#endif
#ifndef NO_SUCH_MACRO
#endif
#else
#endif

#define M7() 1
    int M7 = 5;
    CHECK(1, M7());
    CHECK(5, M7);

#define M7 ()
    CHECK(3, _return_three M7);

#define M8(x, y) x + y
    CHECK(7, M8(3, 4));

#define M8(x, y) x *y
    CHECK(24, M8(3 + 4, 4 + 5));

#define M8(x, y) (x) * (y)
    CHECK(63, M8(3 + 4, 4 + 5));

#define M8(x, y) x y
    CHECK(9, M8(, 4 + 5));

#define M8(x, y) x *y
    CHECK(20, M8((2 + 3), 4));

#define M8(x, y) x *y
    CHECK(12, M8((2, 3), 4));

#define dbl(x) M10(x) * x
#define M10(x) _square(x) + 3
    CHECK(10, dbl(2));

#define M11(x) #x
    CHECK_TEXT("a !b `\"\" c", M11(a !b  `"" c));

#define paste(x, y) x##y
    CHECK(15, paste(1, 5));
    CHECK(255, paste(0, xff));
    {
        int foobar = 3;
        CHECK(3, paste(foo, bar));
    }
    CHECK(5, paste(5, ));
    CHECK(5, paste(, 5));

#define i 5
    {
        int i3 = 100;
        CHECK(101, paste(1 + i, 3));
    }
#undef i

#define paste2(x) x##5
    CHECK(26, paste2(1 + 2));

#define paste3(x) 2##x
    CHECK(23, paste3(1 + 2));

#define paste4(x, y, z) x##y##z
    CHECK(123, paste4(1, 2, 3));

#define M12
#if defined(M12)
    m = 3;
#else
    m = 4;
#endif
    CHECK(3, m);

#define M12
#if defined M12
    m = 3;
#else
    m = 4;
#endif
    CHECK(3, m);

#if defined(M12) - 1
    m = 3;
#else
    m = 4;
#endif
    CHECK(4, m);

#if defined(NO_SUCH_MACRO)
    m = 3;
#else
    m = 4;
#endif
    CHECK(4, m);

#if no_such_symbol == 0
    m = 5;
#else
    m = 6;
#endif
    CHECK(5, m);

#define STR(x) #x
#define M12(x) STR(x)
#define M13(x) M12(foo.x)
    CHECK_TEXT("foo.bar", M13(bar));

#define M13(x) M12(foo + x)
    CHECK_TEXT("foo + bar", M13(bar));

#define M12 foo
#define M13(x) STR(x)
#define M14(x) M13(x.M12)
    CHECK_TEXT("bar.foo", M14(bar));

#define M14(x) M13(x + M12)
    CHECK_TEXT("bar + foo", M14(bar));

#include "include3.h"
    CHECK(3, foo);

#include "include4.h"
    CHECK(4, foo);

#define M13 "include3.h"
#include M13
    CHECK(3, foo);

#define M13 < include4.h
#include M13>
    CHECK(4, foo);

#undef foo

    CHECK(1, __STDC__);

#define M14(...) 3
    CHECK(3, M14());

#define M14(...) __VA_ARGS__
    CHECK(2, M14() 2);
    CHECK(5, M14(5));

#define M14(...) _add_two(__VA_ARGS__)
    CHECK(8, M14(2, 6));

#define M14(...) _add_six(1, 2, __VA_ARGS__, 6)
    CHECK(21, M14(3, 4, 5));

#define M14(x, ...) _add_six(1, 2, x, __VA_ARGS__, 6)
    CHECK(21, M14(3, 4, 5));

#define M14(args...) 3
    CHECK(3, M14());

#define M14(x, ...) x
    CHECK(5, M14(5));

#define M14(args...) args
    CHECK(2, M14() 2);
    CHECK(5, M14(5));

#define M14(args...) _add_two(args)
    CHECK(8, M14(2, 6));

#define M14(args...) _add_six(1, 2, args, 6)
    CHECK(21, M14(3, 4, 5));

#define M14(x, args...) _add_six(1, 2, x, args, 6)
    CHECK(21, M14(3, 4, 5));

#define M14(x, args...) x
    CHECK(5, M14(5));

#define CONCAT(x, y) x##y
    {
        int f0zz = 5;
        CHECK(5, CONCAT(f, 0zz));
    }

    CHECK(12, sizeof(__DATE__));
    CHECK(9, sizeof(__TIME__));

    CHECK(0, __COUNTER__);
    CHECK(1, __COUNTER__);
    CHECK(2, __COUNTER__);

    CHECK(25, sizeof(__TIMESTAMP__));

    CHECK_TEXT("test/codegen/language/macros.c", __BASE_FILE__);

#define M31(x, y) (1, ##x y)
    CHECK(3, M31(, 3));

#define SECOND(first, second, ...) second
#define OPTIONAL(value, ...) SECOND(value __VA_OPT__(, ) __VA_ARGS__, value)
#define GNU_OPTIONAL(value, ...) SECOND(value, ##__VA_ARGS__, value)
    CHECK(5, OPTIONAL(5));
    CHECK(7, OPTIONAL(5, 7));
    CHECK(5, GNU_OPTIONAL(5));
    CHECK(7, GNU_OPTIONAL(5, 7));
    return 0;
}
