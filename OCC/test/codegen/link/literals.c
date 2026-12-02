#include "../check.h"

int main(void)
{
    const char *text = "linked string";
    const unsigned short *wide = u"wide";
    CHECK('l', text[0]);
    CHECK('d', text[5]);
    CHECK('w', wide[0]);
    CHECK(0, (unsigned long) wide % _Alignof(unsigned short));
    return 0;
}
