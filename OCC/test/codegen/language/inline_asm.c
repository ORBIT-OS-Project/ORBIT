#include "../check.h"

static int _add_from_asm(int value)
{
    asm inline("mov 0, r5\n"
               ".again: inc r5\n"
               "jlt.i32 r5, 5, .again\n"
               "add r0, r5, r0\n"
               "ret");
    return 0;
}

static unsigned long _wide(void)
{
    __asm__ __volatile__("mov.i64 0x1234567800000042, r0\n"
                         "ret");
    return 0;
}

static int _mix(int flag)
{
    int keep = 23;
    if (flag)
        asm volatile("mov 0, r0\n"
                     "mov 0, r1\n"
                     "mov 0, r6");
    else
        keep = 99;

    asm("mov 4, r2\n"
        "jump .done\n"
        "mov 0, r2\n"
        ".done:");
    if (keep != 23)
        return -1;

    asm("jump .done\n"
        "mov 0, r2\n"
        ".done: mov r2, r0\n"
        "ret");
    return 0;
}

int main(void)
{
    asm("");
    CHECK(42, _add_from_asm(37));
    CHECK(0x1234567800000042UL, _wide());
    CHECK(4, _mix(1));
    CHECK(-1, _mix(0));
    return 0;
}
