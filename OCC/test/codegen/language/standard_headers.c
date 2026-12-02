#include "../check.h"
#include <float.h>
#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdnoreturn.h>

int main(void)
{
    bool yes = true;
    size_t size = sizeof(size);
    ptrdiff_t delta = -1;
    alignas(8) char storage;
    CHECK(1, yes);
    CHECK(8, size);
    CHECK(-1, delta);
    CHECK(8, alignof(double));
    CHECK(0, (unsigned long) &storage % 8);
    CHECK(0, (unsigned long) NULL);
    CHECK(2, FLT_RADIX);
    return 0;
}
