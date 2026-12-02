#include "../check.h"

int main(void)
{
    {
        enum { zero, one, two };
        CHECK(0, zero);
    }
    {
        enum { zero, one, two };
        CHECK(1, one);
    }
    {
        enum { zero, one, two };
        CHECK(2, two);
    }
    {
        enum { five = 5, six, seven };
        CHECK(5, five);
    }
    {
        enum { five = 5, six, seven };
        CHECK(6, six);
    }
    {
        enum { zero, five = 5, three = 3, four };
        CHECK(0, zero);
    }
    {
        enum { zero, five = 5, three = 3, four };
        CHECK(5, five);
    }
    {
        enum { zero, five = 5, three = 3, four };
        CHECK(3, three);
    }
    {
        enum { zero, five = 5, three = 3, four };
        CHECK(4, four);
    }
    {
        enum { zero, one, two } x;
        CHECK(4, sizeof(x));
    }
    {
        enum t { zero, one, two };
        enum t y;
        CHECK(4, sizeof(y));
    }
    return 0;
}
