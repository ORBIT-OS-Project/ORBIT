#include "../check.h"

int main(void)
{
    CHECK((long) -5, -10 + (long) 5);
    CHECK((long) -15, -10 - (long) 5);
    CHECK((long) -50, -10 * (long) 5);
    CHECK((long) -2, -10 / (long) 5);
    CHECK(1, -2 < (long) -1);
    CHECK(1, -2 <= (long) -1);
    CHECK(0, -2 > (long) -1);
    CHECK(0, -2 >= (long) -1);
    CHECK(1, (long) -2 < -1);
    CHECK(1, (long) -2 <= -1);
    CHECK(0, (long) -2 > -1);
    CHECK(0, (long) -2 >= -1);
    CHECK(0, 2147483647U + 2147483647U + 2);
    {
        long x;
        x = -1;
        CHECK((long) -1, x);
    }
    {
        char x[3];
        x[0] = 0;
        x[1] = 1;
        x[2] = 2;
        char *y = x + 1;
        CHECK(1, y[0]);
    }
    {
        char x[3];
        x[0] = 0;
        x[1] = 1;
        x[2] = 2;
        char *y = x + 1;
        CHECK(0, y[-1]);
    }
    return 0;
}
