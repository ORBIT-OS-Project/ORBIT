extern int shared_array[4];

int counter = 5;
int zeroed;
int zeroed;
int *alias = &counter;
int *element = shared_array + 2;
const char *text = "kept ORBIT literal" + 5;
_Alignas(32) long aligned_values[2] = {0x1234567800000042L, 9};

char unused_data[] = "unreachable initialized data";
const char *unused_literal = "unreachable string literal";

static struct mixed_t
{
    char bytes[3];
    unsigned short small;
    unsigned int word;
    unsigned long wide;
} _mixed = {{'O', 'S', '!'}, 0x1234, 0xa1b2c3d4u, 0x0123456789abcdeflu};

int check_mixed(void)
{
    const int *wide = L"ORBIT";
    const unsigned short *utf16 = u"ORBIT";
    const char *bytes = (const char *) &_mixed;
    enum {
        SMALL = (unsigned long) &((struct mixed_t *) 0)->small,
        WORD = (unsigned long) &((struct mixed_t *) 0)->word,
        WIDE = (unsigned long) &((struct mixed_t *) 0)->wide,
    };
    return bytes[0] == 'O' && bytes[2] == '!' && *(const unsigned short *) (bytes + SMALL) == 0x1234
           && *(const unsigned int *) (bytes + WORD) == 0xa1b2c3d4u
           && *(const unsigned long *) (bytes + WIDE) == 0x0123456789abcdeflu && wide[1] == 'R'
           && utf16[2] == 'B';
}

int next_counter(void)
{
    static int value = 12;
    return ++value;
}
