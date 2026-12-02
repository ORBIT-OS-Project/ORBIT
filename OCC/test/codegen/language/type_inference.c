#include "../check.h"

int main(void)
{
    {
        typeof(int) x = 3;
        CHECK(3, x);
    }
    {
        typeof(1) x = 3;
        CHECK(3, x);
    }
    {
        int x;
        typeof(x) y;
        CHECK(4, sizeof(y));
    }
    {
        int x;
        typeof(&x) y;
        CHECK(4, sizeof(y));
    }
    {
        typeof("foo") x;
        CHECK(4, sizeof(x));
    }
    CHECK(12, sizeof(typeof(struct { int a, b, c; })));
    return 0;
}
