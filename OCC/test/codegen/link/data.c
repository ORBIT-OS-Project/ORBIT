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

int next_counter(void)
{
    static int value = 12;
    return ++value;
}
