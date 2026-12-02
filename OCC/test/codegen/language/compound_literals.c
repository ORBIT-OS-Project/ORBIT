#include "../check.h"

int main(void)
{
    CHECK(1, (int){1});
    CHECK(2, ((int[]){0, 1, 2})[2]);
    {
        int x = 3;
        CHECK(3, (int){x});
    }
    return 0;
}
