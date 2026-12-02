#include "../check.h"

int main(void)
{
    {
        int a;
        a = 3;
        CHECK(3, a);
    }
    {
        int a = 3;
        CHECK(3, a);
    }
    {
        int a = 3;
        int z = 5;
        CHECK(8, a + z);
    }
    {
        int a;
        int b;
        a = b = 3;
        CHECK(6, a + b);
    }
    {
        int foo = 3;
        CHECK(3, foo);
    }
    {
        int foo123 = 3;
        int bar = 5;
        CHECK(8, foo123 + bar);
    }
    {
        int x;
        CHECK(4, sizeof(x));
    }
    {
        int x;
        CHECK(4, sizeof x);
    }
    {
        int *x;
        CHECK(4, sizeof(x));
    }
    {
        int x[4];
        CHECK(16, sizeof(x));
    }
    {
        int x[3][4];
        CHECK(48, sizeof(x));
    }
    {
        int x[3][4];
        CHECK(16, sizeof(*x));
    }
    {
        int x[3][4];
        CHECK(4, sizeof(**x));
    }
    {
        int x[3][4];
        CHECK(5, sizeof(**x) + 1);
    }
    {
        int x[3][4];
        CHECK(5, sizeof **x + 1);
    }
    {
        int x[3][4];
        CHECK(4, sizeof(**x + 1));
    }
    {
        int x = 1;
        CHECK(4, sizeof(x = 2));
    }
    {
        int x = 1;
        sizeof(x = 2);
        CHECK(1, x);
    }
    {
        char x = 1;
        CHECK(1, x);
    }
    {
        char x = 1;
        char y = 2;
        CHECK(1, x);
    }
    {
        char x = 1;
        char y = 2;
        CHECK(2, y);
    }
    {
        char x;
        CHECK(1, sizeof(x));
    }
    {
        char x[10];
        CHECK(10, sizeof(x));
    }
    {
        int x = 2;
        {
            int x = 3;
        }
        CHECK(2, x);
    }
    {
        int x = 2;
        {
            int x = 3;
        }
        int y = 4;
        CHECK(2, x);
    }
    {
        int x = 2;
        {
            x = 3;
        }
        CHECK(3, x);
    }
    {
        long x;
        CHECK(8, sizeof(x));
    }
    {
        short x;
        CHECK(2, sizeof(x));
    }
    {
        char *x[3];
        CHECK(12, sizeof(x));
    }
    {
        char (*x)[3];
        CHECK(4, sizeof(x));
    }
    {
        char(x);
        CHECK(1, sizeof(x));
    }
    {
        char(x)[3];
        CHECK(3, sizeof(x));
    }
    {
        char(x[3])[4];
        CHECK(12, sizeof(x));
    }
    {
        char(x[3])[4];
        CHECK(4, sizeof(x[0]));
    }
    {
        char *x[3];
        char y;
        x[0] = &y;
        y = 3;
        CHECK(3, x[0][0]);
    }
    {
        char x[3];
        char (*y)[3] = &x;
        y[0][0] = 4;
        CHECK(4, y[0][0]);
    }
    return 0;
}
