#include "../check.h"

int main(void)
{
    CHECK(131585, (int) 8590066177);
    CHECK(513, (short) 8590066177);
    CHECK(1, (char) 8590066177);
    CHECK(1, (long) 1);
    CHECK(0, (long) &*(int *) 0);
    {
        int x = 512;
        *(char *) &x = 1;
        CHECK(513, x);
    }
    {
        int x = 5;
        long y = (long) &x;
        CHECK(5, *(int *) y);
    }
    CHECK(-1, (char) 255);
    CHECK(-1, (signed char) 255);
    CHECK(255, (unsigned char) 255);
    CHECK(-1, (short) 65535);
    CHECK(65535, (unsigned short) 65535);
    CHECK(-1, (int) 0xffffffff);
    CHECK(0xffffffff, (unsigned) 0xffffffff);
    CHECK(1, -1 < 1);
    CHECK(0, -1 < (unsigned) 1);
    CHECK(254, (char) 127 + (char) 127);
    CHECK(65534, (short) 32767 + (short) 32767);
    CHECK(-1, -1 >> 1);
    CHECK(-1, (unsigned long) -1);
    CHECK(2147483647, ((unsigned) -1) >> 1);
    CHECK(-50, (-100) / 2);
    CHECK(2147483598, ((unsigned) -100) / 2);
    CHECK(9223372036854775758, ((unsigned long) -100) / 2);
    CHECK(0, ((long) -1) / (unsigned) 100);
    CHECK(-2, (-100) % 7);
    CHECK(2, ((unsigned) -100) % 7);
    CHECK(6, ((unsigned long) -100) % 9);
    CHECK(65535, (int) (unsigned short) 65535);
    {
        typedef short short_t;
        short_t x = 65535;
        CHECK(-1, (int) x);
    }
    {
        typedef unsigned short unsigned_short_t;
        unsigned_short_t x = 65535;
        CHECK(65535, (int) x);
    }
    return 0;
}
