#include "../check.h"

int main(void)
{
    CHECK(1, sizeof(char));
    CHECK(2, sizeof(short));
    CHECK(2, sizeof(short int));
    CHECK(2, sizeof(int short));
    CHECK(4, sizeof(int));
    CHECK(8, sizeof(long));
    CHECK(8, sizeof(long int));
    CHECK(4, sizeof(char *));
    CHECK(4, sizeof(int *));
    CHECK(4, sizeof(long *));
    CHECK(4, sizeof(int **));
    CHECK(4, sizeof(int (*)[4]));
    CHECK(16, sizeof(int *[4]));
    CHECK(16, sizeof(int[4]));
    CHECK(48, sizeof(int[3][4]));
    CHECK(8, sizeof(struct {
              int a;
              int b;
          }));
    CHECK(8, sizeof(-10 + (long) 5));
    CHECK(8, sizeof(-10 - (long) 5));
    CHECK(8, sizeof(-10 * (long) 5));
    CHECK(8, sizeof(-10 / (long) 5));
    CHECK(8, sizeof((long) -10 + 5));
    CHECK(8, sizeof((long) -10 - 5));
    CHECK(8, sizeof((long) -10 * 5));
    CHECK(8, sizeof((long) -10 / 5));
    {
        char i;
        CHECK(1, sizeof(++i));
    }
    {
        char i;
        CHECK(1, sizeof(i++));
    }
    CHECK(4, sizeof(int (*)[10]));
    CHECK(4, sizeof(int (*)[][10]));
    CHECK(4, sizeof(struct { int x, y[]; }));
    CHECK(1, sizeof(signed char));
    CHECK(1, sizeof(signed char signed));
    CHECK(1, sizeof(unsigned char));
    CHECK(1, sizeof(unsigned char unsigned));
    CHECK(2, sizeof(signed short));
    CHECK(2, sizeof(int short signed));
    CHECK(2, sizeof(unsigned short));
    CHECK(2, sizeof(int short unsigned));
    CHECK(4, sizeof(signed int));
    CHECK(4, sizeof(signed));
    CHECK(4, sizeof(signed signed));
    CHECK(4, sizeof(unsigned int));
    CHECK(4, sizeof(unsigned));
    CHECK(4, sizeof(unsigned unsigned));
    CHECK(8, sizeof(signed long));
    CHECK(8, sizeof(signed long int));
    CHECK(8, sizeof(unsigned long));
    CHECK(8, sizeof(unsigned long int));
    CHECK(8, sizeof(long long));
    CHECK(8, sizeof(signed long long));
    CHECK(8, sizeof(signed long long int));
    CHECK(8, sizeof(unsigned long long));
    CHECK(8, sizeof(unsigned long long int));
    CHECK(1, sizeof((char) 1));
    CHECK(2, sizeof((short) 1));
    CHECK(4, sizeof((int) 1));
    CHECK(8, sizeof((long) 1));
    CHECK(4, sizeof((char) 1 + (char) 1));
    CHECK(4, sizeof((short) 1 + (short) 1));
    CHECK(4, sizeof(1 ? 2 : 3));
    CHECK(4, sizeof(1 ? (short) 2 : (char) 3));
    CHECK(8, sizeof(1 ? (long) 2 : (char) 3));
    CHECK(1, sizeof(char) << 31 >> 31);
    CHECK(1, sizeof(char) << 63 >> 63);
    CHECK(4, sizeof(float));
    CHECK(8, sizeof(double));
    CHECK(4, sizeof(1f + 2));
    CHECK(8, sizeof(1.0 + 2));
    CHECK(4, sizeof(1f - 2));
    CHECK(8, sizeof(1.0 - 2));
    CHECK(4, sizeof(1f * 2));
    CHECK(8, sizeof(1.0 * 2));
    CHECK(4, sizeof(1f / 2));
    CHECK(8, sizeof(1.0 / 2));
    CHECK(16, sizeof(long double));
    CHECK(1, sizeof(main));
    return 0;
}
