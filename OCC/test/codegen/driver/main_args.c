#include "../check.h"

#ifdef PLAIN_MAIN
int main(int argc, char **argv)
#else
static int ready = 7;
int main(int argc, char *argv[])
#endif
{
#ifndef PLAIN_MAIN
    CHECK(7, ready);
#endif
    CHECK(0, argv[argc] != 0);
    if (!argc)
        return 0;
    if (argc == 1) {
        CHECK('a', argv[0][0]);
        CHECK('p', argv[0][1]);
        CHECK('p', argv[0][2]);
        CHECK(0, argv[0][3]);
        return 0;
    }
    CHECK(101, argc);
    CHECK('p', argv[0][0]);
    CHECK(0, argv[0][7]);
    CHECK('s', argv[1][2]);
    CHECK(0, argv[2][0]);
    CHECK('9', argv[9][0]);
    CHECK('A', argv[10][0]);
    CHECK('B', argv[99][0]);
    CHECK('L', argv[100][0]);
    CHECK('x', argv[100][1023]);
    CHECK('Z', argv[100][1024]);
    CHECK(0, argv[100][1025]);

    argv[0][0] = 'P';
    CHECK('P', argv[0][0]);
    argv[1] = argv[2];
    CHECK(0, argv[1][0]);
    return 0;
}
