int back(int n);
int missing(void);

static int _value(void)
{
    return 8;
}

int bounce(int n)
{
    return _value() + back(n);
}

static int _unused_helper(void)
{
    return missing();
}

int unused_export(void)
{
    return _unused_helper();
}
