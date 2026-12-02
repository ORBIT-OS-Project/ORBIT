#include "../check.h"

int main(void)
{
    {
        enum { ten = 1 + 2 + 3 + 4 };
        CHECK(10, ten);
    }
    {
        int x[1 + 1];
        CHECK(8, sizeof(x));
    }
    {
        char x[8 - 2];
        CHECK(6, sizeof(x));
    }
    {
        char x[2 * 3];
        CHECK(6, sizeof(x));
    }
    {
        char x[12 / 4];
        CHECK(3, sizeof(x));
    }
    {
        char x[12 % 10];
        CHECK(2, sizeof(x));
    }
    {
        char x[0b110 & 0b101];
        CHECK(0b100, sizeof(x));
    }
    {
        char x[0b110 | 0b101];
        CHECK(0b111, sizeof(x));
    }
    {
        char x[0b111 ^ 0b001];
        CHECK(0b110, sizeof(x));
    }
    {
        char x[1 << 2];
        CHECK(4, sizeof(x));
    }
    {
        char x[4 >> 1];
        CHECK(2, sizeof(x));
    }
    {
        char x[(1 == 1) + 1];
        CHECK(2, sizeof(x));
    }
    {
        char x[(1 != 1) + 1];
        CHECK(1, sizeof(x));
    }
    {
        char x[(1 < 1) + 1];
        CHECK(1, sizeof(x));
    }
    {
        char x[(1 <= 1) + 1];
        CHECK(2, sizeof(x));
    }
    {
        char x[1 ? 2 : 3];
        CHECK(2, sizeof(x));
    }
    {
        char x[0 ? 2 : 3];
        CHECK(3, sizeof(x));
    }
    {
        char x[(1, 3)];
        CHECK(3, sizeof(x));
    }
    {
        char x[!0 + 1];
        CHECK(2, sizeof(x));
    }
    {
        char x[!1 + 1];
        CHECK(1, sizeof(x));
    }
    {
        char x[~-3];
        CHECK(2, sizeof(x));
    }
    {
        char x[(5 || 6) + 1];
        CHECK(2, sizeof(x));
    }
    {
        char x[(0 || 0) + 1];
        CHECK(1, sizeof(x));
    }
    {
        char x[(1 && 1) + 1];
        CHECK(2, sizeof(x));
    }
    {
        char x[(1 && 0) + 1];
        CHECK(1, sizeof(x));
    }
    {
        char x[(int) 3];
        CHECK(3, sizeof(x));
    }
    {
        char x[(char) 0xffffff0f];
        CHECK(15, sizeof(x));
    }
    {
        char x[(short) 0xffff010f];
        CHECK(0x10f, sizeof(x));
    }
    {
        char x[(int) 0xfffffffffff + 5];
        CHECK(4, sizeof(x));
    }
    {
        char x[(int *) 0 + 2];
        CHECK(8, sizeof(x));
    }
    {
        char x[(int *) 16 - 1];
        CHECK(12, sizeof(x));
    }
    {
        char x[(int *) 16 - (int *) 4];
        CHECK(3, sizeof(x));
    }
    {
        char x[(-1 >> 31) + 5];
        CHECK(4, sizeof(x));
    }
    {
        char x[(unsigned char) 0xffffffff];
        CHECK(255, sizeof(x));
    }
    {
        char x[(unsigned short) 0xffff800f];
        CHECK(0x800f, sizeof(x));
    }
    {
        char x[(unsigned int) 0xfffffffffff >> 31];
        CHECK(1, sizeof(x));
    }
    {
        char x[(long) -1 / ((long) 1 << 62) + 1];
        CHECK(1, sizeof(x));
    }
    {
        char x[(unsigned long) -1 / ((long) 1 << 62) + 1];
        CHECK(4, sizeof(x));
    }
    {
        char x[(unsigned) 1 < -1];
        CHECK(1, sizeof(x));
    }
    {
        char x[(unsigned) 1 <= -1];
        CHECK(1, sizeof(x));
    }
    return 0;
}
