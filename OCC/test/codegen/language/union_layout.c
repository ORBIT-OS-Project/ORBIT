#include "../check.h"

int main(void)
{
    {
        union {
            int a;
            char b[6];
        } x;
        CHECK(8, sizeof(x));
    }
    return 0;
}
