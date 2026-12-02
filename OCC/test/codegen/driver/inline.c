static inline int helper(void)
{
    return 42;
}

static inline int live(void)
{
    return helper();
}

static inline int unused(void)
{
    return 0;
}

static inline int dead(void)
{
    return unused();
}

int main(void)
{
    return live();
}
