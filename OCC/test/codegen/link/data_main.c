#include "../check.h"

extern int counter;
extern int zeroed;
extern int *alias;
extern int *element;
extern const char *text;
extern long aligned_values[2];
int next_counter(void);
int check_mixed(void);

int shared_array[4] = {3, 7, 9, 11};

int main(void)
{
    CHECK(5, counter);
    ++*alias;
    CHECK(6, counter);
    CHECK(0, zeroed);
    zeroed = 27;
    CHECK(27, zeroed);
    CHECK(9, *element);
    *element = 17;
    CHECK(17, shared_array[2]);
    CHECK('O', text[0]);
    CHECK('T', text[4]);
    CHECK(0, (unsigned long) &aligned_values % 32);
    CHECK(0x1234567800000042L, aligned_values[0]);
    unsigned long index = 1;
    CHECK(9, aligned_values[index]);
    CHECK(0x42u, (unsigned int) aligned_values[0]);
    long signed_value = -3;
    CHECK(-2L, signed_value >> index);
    CHECK(1, check_mixed());
    CHECK(13, next_counter());
    CHECK(14, next_counter());
    return 0;
}
