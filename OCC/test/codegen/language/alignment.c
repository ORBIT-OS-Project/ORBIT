#include "../check.h"

int main(void)
{
    CHECK(1, _Alignof(char));
    CHECK(2, _Alignof(short));
    CHECK(4, _Alignof(int));
    CHECK(8, _Alignof(long));
    CHECK(8, _Alignof(long long));
    CHECK(1, _Alignof(char[3]));
    CHECK(4, _Alignof(int[3]));
    CHECK(1, _Alignof(struct {
              char a;
              char b;
          }[2]));
    CHECK(8, _Alignof(struct {
              char a;
              long b;
          }[2]));
    {
        char x;
        CHECK(1, _Alignof(x));
    }
    {
        int x;
        CHECK(4, _Alignof(x));
    }
    {
        char x;
        CHECK(1, _Alignof x);
    }
    {
        int x;
        CHECK(4, _Alignof x);
    }
    CHECK(1, (unsigned long) _Alignof(char) << 31 >> 31);
    CHECK(1, _Alignof(char) << 63 >> 63);
    {
        char x;
        CHECK(1, _Alignof(x) << 63 >> 63);
    }
    return 0;
}
