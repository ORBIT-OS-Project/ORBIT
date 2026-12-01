#if __SIZEOF_POINTER__ != 4 || !defined(__orbit__) || defined(__x86_64__)
#error wrong target macros
#endif

static long update(int delta, long value, short *out)
{
    long *p = &value;
    if ((unsigned long) p % _Alignof(long))
        return -100;
    *out += delta;
    *p += *out;
    return value;
}

int main(void)
{
    signed char bytes[4] = {-1, 2};
    short shorts[3] = {0x1203, 0x45ff, -6};
    int zeros[8] = {1};
    short *p = &shorts[1];
    char (*matrix)[3];
    char data[2][3] = {{1}, {2, 3, 4}};
    matrix = data;
    for (int i = 0; i < 4; i++)
        bytes[i] += 3;
    p[-1] = -4;
    *p = 0x3456;
    ++*p;
    if (bytes[0] != 2 || bytes[1] != 5 || bytes[3] != 3)
        return 1;
    if (p - shorts != 1 || shorts - p != -1 || shorts[0] != -4 || shorts[2] != -6)
        return 2;
    if (sizeof(p) != 4 || (*(&data + 0))[1][2] != 4 || matrix[1][1] != 3)
        return 3;
    if (update(2, 20, p) != 0x346dL || *p != 0x3459)
        return 4;
    if (zeros[0] != 1 || zeros[7] != 0)
        return 5;
    return 42;
}
