#include "../check.h"

int main(void)
{
    CHECK(0, 0);
    CHECK(42, 42);
    CHECK(21, 5 + 20 - 4);
    CHECK(41, 12 + 34 - 5);
    CHECK(47, 5 + 6 * 7);
    CHECK(15, 5 * (9 - 6));
    CHECK(4, (3 + 5) / 2);
    CHECK(10, -10 + 20);
    CHECK(10, - -10);
    CHECK(10, - -+10);
    CHECK(0, 0 == 1);
    CHECK(1, 42 == 42);
    CHECK(1, 0 != 1);
    CHECK(0, 42 != 42);
    CHECK(1, 0 < 1);
    CHECK(0, 1 < 1);
    CHECK(0, 2 < 1);
    CHECK(1, 0 <= 1);
    CHECK(1, 1 <= 1);
    CHECK(0, 2 <= 1);
    CHECK(1, 1 > 0);
    CHECK(0, 1 > 1);
    CHECK(0, 1 > 2);
    CHECK(1, 1 >= 0);
    CHECK(1, 1 >= 1);
    CHECK(0, 1 >= 2);
    {
        int i = 2;
        i += 5;
        CHECK(7, i);
    }
    {
        int i = 2;
        CHECK(7, i += 5);
    }
    {
        int i = 5;
        i -= 2;
        CHECK(3, i);
    }
    {
        int i = 5;
        CHECK(3, i -= 2);
    }
    {
        int i = 3;
        i *= 2;
        CHECK(6, i);
    }
    {
        int i = 3;
        CHECK(6, i *= 2);
    }
    {
        int i = 6;
        i /= 2;
        CHECK(3, i);
    }
    {
        int i = 6;
        CHECK(3, i /= 2);
    }
    {
        int i = 2;
        CHECK(3, ++i);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        CHECK(2, ++*p);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        CHECK(0, --*p);
    }
    {
        int i = 2;
        CHECK(2, i++);
    }
    {
        int i = 2;
        CHECK(2, i--);
    }
    {
        int i = 2;
        i++;
        CHECK(3, i);
    }
    {
        int i = 2;
        i--;
        CHECK(1, i);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        CHECK(1, *p++);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        CHECK(1, *p--);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        (*p++)--;
        CHECK(0, a[0]);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        (*(p--))--;
        CHECK(0, a[1]);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        (*p)--;
        CHECK(2, a[2]);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        (*p)--;
        p++;
        CHECK(2, *p);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        (*p++)--;
        CHECK(0, a[1]);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        (*p++)--;
        CHECK(2, a[2]);
    }
    {
        int a[3];
        a[0] = 0;
        a[1] = 1;
        a[2] = 2;
        int *p = a + 1;
        (*p++)--;
        CHECK(2, *p);
    }
    CHECK(0, !1);
    CHECK(0, !2);
    CHECK(1, !0);
    CHECK(1, !(char) 0);
    CHECK(0, !(long) 3);
    CHECK(4, sizeof(!(char) 0));
    CHECK(4, sizeof(!(long) 0));
    CHECK(-1, ~0);
    CHECK(0, ~-1);
    CHECK(5, 17 % 6);
    CHECK(5, ((long) 17) % 6);
    {
        int i = 10;
        i %= 4;
        CHECK(2, i);
    }
    {
        long i = 10;
        i %= 4;
        CHECK(2, i);
    }
    CHECK(0, 0 & 1);
    CHECK(1, 3 & 1);
    CHECK(3, 7 & 3);
    CHECK(10, -1 & 10);
    CHECK(1, 0 | 1);
    CHECK(0b10011, 0b10000 | 0b00011);
    CHECK(0, 0 ^ 0);
    CHECK(0, 0b1111 ^ 0b1111);
    CHECK(0b110100, 0b111000 ^ 0b001100);
    {
        int i = 6;
        i &= 3;
        CHECK(2, i);
    }
    {
        int i = 6;
        i |= 3;
        CHECK(7, i);
    }
    {
        int i = 15;
        i ^= 5;
        CHECK(10, i);
    }
    CHECK(1, 1 << 0);
    CHECK(8, 1 << 3);
    CHECK(10, 5 << 1);
    CHECK(2, 5 >> 1);
    CHECK(-1, -1 >> 1);
    {
        int i = 1;
        i <<= 0;
        CHECK(1, i);
    }
    {
        int i = 1;
        i <<= 3;
        CHECK(8, i);
    }
    {
        int i = 5;
        i <<= 1;
        CHECK(10, i);
    }
    {
        int i = 5;
        i >>= 1;
        CHECK(2, i);
    }
    CHECK(-1, -1);
    {
        int i = -1;
        CHECK(-1, i);
    }
    {
        int i = -1;
        i >>= 1;
        CHECK(-1, i);
    }
    CHECK(2, 0 ? 1 : 2);
    CHECK(1, 1 ? 1 : 2);
    CHECK(-1, 0 ? -2 : -1);
    CHECK(-2, 1 ? -2 : -1);
    CHECK(4, sizeof(0 ? 1 : 2));
    CHECK(8, sizeof(0 ? (long) 1 : (long) 2));
    CHECK(-1, 0 ? (long) -2 : -1);
    CHECK(-1, 0 ? -2 : (long) -1);
    CHECK(-2, 1 ? (long) -2 : -1);
    CHECK(-2, 1 ? -2 : (long) -1);
    return 0;
}
