#include "../check.h"

int main(void)
{
    CHECK(1, __builtin_types_compatible_p(int, int));
    CHECK(1, __builtin_types_compatible_p(double, double));
    CHECK(0, __builtin_types_compatible_p(int, long));
    CHECK(0, __builtin_types_compatible_p(long, float));
    CHECK(1, __builtin_types_compatible_p(int *, int *));
    CHECK(0, __builtin_types_compatible_p(short *, int *));
    CHECK(0, __builtin_types_compatible_p(int **, int *));
    CHECK(1, __builtin_types_compatible_p(const int, int));
    CHECK(0, __builtin_types_compatible_p(unsigned, int));
    CHECK(1, __builtin_types_compatible_p(signed, int));
    CHECK(0, __builtin_types_compatible_p(struct { int a; }, struct { int a; }));
    CHECK(1, __builtin_types_compatible_p(int (*)(void), int (*)(void)));
    CHECK(1, __builtin_types_compatible_p(void (*)(int), void (*)(int)));
    CHECK(1, __builtin_types_compatible_p(void (*)(int, double), void (*)(int, double)));
    CHECK(1, __builtin_types_compatible_p(int (*)(float, double), int (*)(float, double)));
    CHECK(0, __builtin_types_compatible_p(int (*)(float, double), int));
    CHECK(0, __builtin_types_compatible_p(int (*)(float, double), int (*)(float)));
    CHECK(0, __builtin_types_compatible_p(int (*)(float, double), int (*)(float, double, int)));
    CHECK(1, __builtin_types_compatible_p(double (*)(...), double (*)(...)));
    CHECK(0, __builtin_types_compatible_p(double (*)(...), double (*)(void)));
    {
        typedef struct
        {
            int a;
        } T;
        CHECK(1, __builtin_types_compatible_p(T, T));
    }
    {
        typedef struct
        {
            int a;
        } T;
        CHECK(1, __builtin_types_compatible_p(T, const T));
    }
    {
        struct
        {
            int a;
            int b;
        } x;
        CHECK(1, __builtin_types_compatible_p(typeof(x.a), typeof(x.b)));
    }
    return 0;
}
