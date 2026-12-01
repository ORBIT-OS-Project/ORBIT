static long fib(int);
static long fib(int n)
{
    if (n < 2)
        return n;
    return fib(n - 1) + fib(n - 2);
}

long mix(int a, unsigned long b, signed char c)
{
    return a + (long) (b >> 32) + c;
}

static void empty(void) {}

int main(void)
{
    empty();
    long wide = (long) -4;
    unsigned long high = 0x1234567800000000UL;
    if (mix(3, high, -2) != 0x12345679L || fib(10) != 55L)
        return 1;
    if (!(long) high || !(_Bool) high || (wide >> (long) 1) != -2)
        return 2;
    if ((high << 4) != 0x2345678000000000UL || (unsigned long) wide != 0xfffffffffffffffcUL)
        return 3;
    if (high / 0x100000000UL != 0x12345678UL || wide % 3L != -1L)
        return 4;
    return mix(3, fib(7), -2) + 41;
}
