#include "../check.h"

int main(void)
{
#line 500 "foo"
    CHECK(501, __LINE__);
    CHECK_TEXT("foo", __FILE__);

#line 800 "bar"
    CHECK(801, __LINE__);
    CHECK_TEXT("bar", __FILE__);

#line 1
    CHECK(2, __LINE__);

# 200 "xyz" 2 3
    CHECK(201, __LINE__);
    CHECK_TEXT("xyz", __FILE__);
    return 0;
}
