#include "../check.h"

int main(void)
{
    {
        const x = 5;
        CHECK(5, x);
    }
    {
        const x = 8;
        int *const y = &x;
        CHECK(8, *y);
    }
    {
        const x = 6;
        CHECK(6, *(const *const) &x);
    }
    return 0;
}
