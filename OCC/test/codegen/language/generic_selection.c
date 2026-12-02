#include "../check.h"

int main(void)
{
    CHECK(1, _Generic(100.0, double: 1, int *: 2, int: 3, float: 4));
    CHECK(2, _Generic((int *) 0, double: 1, int *: 2, int: 3, float: 4));
    CHECK(2, _Generic((int[3]){}, double: 1, int *: 2, int: 3, float: 4));
    CHECK(3, _Generic(100, double: 1, int *: 2, int: 3, float: 4));
    CHECK(4, _Generic(100f, double: 1, int *: 2, int: 3, float: 4));
    return 0;
}
