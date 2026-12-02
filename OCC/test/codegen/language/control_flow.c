#include "../check.h"

int main(void)
{
    {
        int x;
        if (0)
            x = 2;
        else
            x = 3;
        CHECK(3, x);
    }
    {
        int x;
        if (1 - 1)
            x = 2;
        else
            x = 3;
        CHECK(3, x);
    }
    {
        int x;
        if (1)
            x = 2;
        else
            x = 3;
        CHECK(2, x);
    }
    {
        int x;
        if (2 - 1)
            x = 2;
        else
            x = 3;
        CHECK(2, x);
    }
    {
        int i = 0;
        int j = 0;
        for (i = 0; i <= 10; i = i + 1)
            j = i + j;
        CHECK(55, j);
    }
    {
        int i = 0;
        while (i < 10)
            i = i + 1;
        CHECK(10, i);
    }
    {
        1;
        {
            2;
        }
        CHECK(3, 3);
    }
    {
        ;
        ;
        ;
        CHECK(5, 5);
    }
    {
        int i = 0;
        int j = 0;
        while (i <= 10) {
            j = i + j;
            i = i + 1;
        }
        CHECK(55, j);
    }
    CHECK(3, (1, 2, 3));
    {
        int i = 2, j = 3;
        (i = 5, j) = 6;
        CHECK(5, i);
    }
    {
        int i = 2, j = 3;
        (i = 5, j) = 6;
        CHECK(6, j);
    }
    {
        int j = 0;
        for (int i = 0; i <= 10; i = i + 1)
            j = j + i;
        CHECK(55, j);
    }
    {
        int i = 3;
        int j = 0;
        for (int i = 0; i <= 10; i = i + 1)
            j = j + i;
        CHECK(3, i);
    }
    CHECK(1, 0 || 1);
    CHECK(1, 0 || (2 - 2) || 5);
    CHECK(0, 0 || 0);
    CHECK(0, 0 || (2 - 2));
    CHECK(0, 0 && 1);
    CHECK(0, (2 - 2) && 5);
    CHECK(1, 1 && 5);
    {
        int i = 0;
        goto a;
    a:
        i++;
    b:
        i++;
    c:
        i++;
        CHECK(3, i);
    }
    {
        int i = 0;
        goto e;
    d:
        i++;
    e:
        i++;
    f:
        i++;
        CHECK(2, i);
    }
    {
        int i = 0;
        goto i;
    g:
        i++;
    h:
        i++;
    i:
        i++;
        CHECK(1, i);
    }
    {
        typedef int foo;
        goto foo;
    foo:;
        CHECK(1, 1);
    }
    {
        int i = 0;
        for (; i < 10; i++) {
            if (i == 3)
                break;
        }
        CHECK(3, i);
    }
    {
        int i = 0;
        while (1) {
            if (i++ == 3)
                break;
        }
        CHECK(4, i);
    }
    {
        int i = 0;
        for (; i < 10; i++) {
            for (;;)
                break;
            if (i == 3)
                break;
        }
        CHECK(3, i);
    }
    {
        int i = 0;
        while (1) {
            while (1)
                break;
            if (i++ == 3)
                break;
        }
        CHECK(4, i);
    }
    {
        int i = 0;
        int j = 0;
        for (; i < 10; i++) {
            if (i > 5)
                continue;
            j++;
        }
        CHECK(10, i);
    }
    {
        int i = 0;
        int j = 0;
        for (; i < 10; i++) {
            if (i > 5)
                continue;
            j++;
        }
        CHECK(6, j);
    }
    {
        int i = 0;
        int j = 0;
        for (; !i;) {
            for (; j != 10; j++)
                continue;
            break;
        }
        CHECK(10, j);
    }
    {
        int i = 0;
        int j = 0;
        while (i++ < 10) {
            if (i > 5)
                continue;
            j++;
        }
        CHECK(11, i);
    }
    {
        int i = 0;
        int j = 0;
        while (i++ < 10) {
            if (i > 5)
                continue;
            j++;
        }
        CHECK(5, j);
    }
    {
        int i = 0;
        int j = 0;
        while (!i) {
            while (j++ != 10)
                continue;
            break;
        }
        CHECK(11, j);
    }
    {
        int i = 0;
        int j = 0;
        do {
            j++;
        } while (i++ < 6);
        CHECK(7, j);
    }
    {
        int i = 0;
        int j = 0;
        int k = 0;
        do {
            if (++j > 3)
                break;
            continue;
            k++;
        } while (1);
        CHECK(4, j);
    }
    return 0;
}
