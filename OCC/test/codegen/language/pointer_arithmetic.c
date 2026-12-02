#include "../check.h"

int main(void)
{
    {
        int x = 3;
        CHECK(3, *&x);
    }
    {
        int x, y;
        x = 3;
        y = 5;
        CHECK(8, x + y);
    }
    {
        int x = 3, y = 5;
        CHECK(8, x + y);
    }
    {
        int x[3];
        *x = 3;
        *(x + 1) = 4;
        *(x + 2) = 5;
        CHECK(3, *x);
    }
    {
        int x[3];
        *x = 3;
        *(x + 1) = 4;
        *(x + 2) = 5;
        CHECK(4, *(x + 1));
    }
    {
        int x[3];
        *x = 3;
        *(x + 1) = 4;
        *(x + 2) = 5;
        CHECK(5, *(x + 2));
    }
    {
        int x[3];
        *x = 3;
        x[1] = 4;
        x[2] = 5;
        CHECK(3, *x);
    }
    {
        int x[3];
        *x = 3;
        x[1] = 4;
        x[2] = 5;
        CHECK(4, *(x + 1));
    }
    {
        int x[3];
        *x = 3;
        x[1] = 4;
        x[2] = 5;
        CHECK(5, *(x + 2));
    }
    {
        int x[3];
        *x = 3;
        x[1] = 4;
        2 [x] = 5;
        CHECK(5, *(x + 2));
    }
    return 0;
}
