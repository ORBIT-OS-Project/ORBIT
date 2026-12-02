#include "../check.h"

typedef int my_int_t, my_int_array_t[4];

int main(void)
{
    {
        typedef int t;
        t x = 1;
        CHECK(1, x);
    }
    {
        typedef int t;
        t t = 1;
        CHECK(1, t);
    }
    {
        typedef t;
        t x;
        CHECK(4, sizeof(x));
    }
    {
        my_int_t x = 3;
        CHECK(3, x);
    }
    {
        my_int_array_t x;
        CHECK(16, sizeof(x));
    }
    return 0;
}
