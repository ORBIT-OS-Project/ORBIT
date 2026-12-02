#include "../check.h"

int main(void)
{
    {
        struct
        {
            int a;
        } x;
        CHECK(4, sizeof(x));
    }
    {
        struct
        {
            int a;
            int b;
        } x;
        CHECK(8, sizeof(x));
    }
    {
        struct
        {
            int a, b;
        } x;
        CHECK(8, sizeof(x));
    }
    {
        struct
        {
            int a[3];
        } x;
        CHECK(12, sizeof(x));
    }
    {
        struct
        {
            int a;
        } x[4];
        CHECK(16, sizeof(x));
    }
    {
        struct
        {
            int a[3];
        } x[2];
        CHECK(24, sizeof(x));
    }
    {
        struct
        {
            char a;
            char b;
        } x;
        CHECK(2, sizeof(x));
    }
    {
        struct
        {
        } x;
        CHECK(0, sizeof(x));
    }
    {
        struct
        {
            char a;
            int b;
        } x;
        CHECK(8, sizeof(x));
    }
    {
        struct
        {
            int a;
            char b;
        } x;
        CHECK(8, sizeof(x));
    }
    {
        struct t
        {
            int a;
            int b;
        } x;
        struct t y;
        CHECK(8, sizeof(y));
    }
    {
        struct t
        {
            int a;
            int b;
        };
        struct t y;
        CHECK(8, sizeof(y));
    }
    {
        struct t
        {
            char a[2];
        };
        {
            struct t
            {
                char a[4];
            };
        }
        struct t y;
        CHECK(2, sizeof(y));
    }
    {
        struct
        {
            char a;
            long b;
        } x;
        CHECK(16, sizeof(x));
    }
    {
        struct
        {
            char a;
            short b;
        } x;
        CHECK(4, sizeof(x));
    }
    {
        struct foo *bar;
        CHECK(4, sizeof(bar));
    }
    {
        struct T *foo;
        struct T
        {
            int x;
        };
        CHECK(4, sizeof(struct T));
    }
    {
        typedef struct T T;
        struct T
        {
            int x;
        };
        CHECK(4, sizeof(T));
    }
    return 0;
}
