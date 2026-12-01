int main(void)
{
    int sum = 0;
    for (int i = 0; i < 6; i = i + 1) {
        if (i == 2)
            continue;
        sum = sum + i;
        if (i == 4)
            break;
    }
    do {
        sum = sum + 1;
    } while (sum < 10);
    if (0 && (sum = 100))
        return 1;
    if (1 || (sum = 100))
        goto result;
    return 2;
result:
    return sum == 10 && (-8 >> 2) == -2 && (unsigned char) -1 == 255
                   && ((unsigned char) 128 << 1) == 256 && ~(unsigned char) 0 == -1 && 9U / 2U == 4
                   && -9 % 4 == -1
               ? 42
               : 3;
}
