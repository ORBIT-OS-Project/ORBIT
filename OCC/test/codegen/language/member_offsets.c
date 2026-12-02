#include "../check.h"
#include <stddef.h>

typedef struct
{
    int a;
    char b;
    int c;
    double d;
} layout_t;

enum {
    OFFSET_A = offsetof(layout_t, a),
    OFFSET_B = offsetof(layout_t, b),
    OFFSET_C = offsetof(layout_t, c),
    OFFSET_D = offsetof(layout_t, d),
};

int main(void)
{
    CHECK(0, OFFSET_A);
    CHECK(4, OFFSET_B);
    CHECK(8, OFFSET_C);
    CHECK(16, OFFSET_D);
    return 0;
}
