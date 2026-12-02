#include "../check.h"

int main(void)
{
    {
        char x;
        CHECK(1, sizeof(x));
    }
    {
        short int x;
        CHECK(2, sizeof(x));
    }
    {
        int short x;
        CHECK(2, sizeof(x));
    }
    {
        int x;
        CHECK(4, sizeof(x));
    }
    {
        long int x;
        CHECK(8, sizeof(x));
    }
    {
        int long x;
        CHECK(8, sizeof(x));
    }
    {
        long long x;
        CHECK(8, sizeof(x));
    }
    {
        _Bool x = 0;
        CHECK(0, x);
    }
    {
        _Bool x = 1;
        CHECK(1, x);
    }
    {
        _Bool x = 2;
        CHECK(1, x);
    }
    CHECK(1, (_Bool) 1);
    CHECK(1, (_Bool) 2);
    CHECK(0, (_Bool) (char) 256);
    return 0;
}
