int bounce(int n);

static int _value(void)
{
    return 7;
}

int back(int n)
{
    return n ? bounce(n - 1) : 11;
}

int main(void)
{
    return bounce(2) + _value();
}
