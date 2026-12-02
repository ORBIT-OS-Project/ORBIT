#include "../check.h"
#include <stddef.h>

typedef struct __attribute__((packed))
{
    char a;
    int b;
} packed_t;

typedef struct
{
    char a;
    int b[2];
} __attribute__((packed)) packed_array_t;

typedef struct __attribute__((aligned(8), packed))
{
    char a;
    int b;
} aligned_packed_t;

typedef struct
{
    char a;
    int b;
} __attribute__((aligned(8))) __attribute__((packed)) aligned_suffix_t;

enum {
    PACKED_A = offsetof(packed_t, a),
    PACKED_B = offsetof(packed_t, b),
    PACKED_ARRAY_B = offsetof(packed_array_t, b),
    ALIGNED_PACKED_B = offsetof(aligned_packed_t, b),
    ALIGNED_SUFFIX_B = offsetof(aligned_suffix_t, b),
};

int main(void)
{
    CHECK(5, sizeof(packed_t));
    CHECK(0, PACKED_A);
    CHECK(1, PACKED_B);
    CHECK(9, sizeof(packed_array_t));
    CHECK(1, PACKED_ARRAY_B);
    CHECK(1, _Alignof(packed_array_t));
    CHECK(8, _Alignof(aligned_packed_t));
    CHECK(8, _Alignof(aligned_suffix_t));
    CHECK(1, ALIGNED_PACKED_B);
    CHECK(1, ALIGNED_SUFFIX_B);
    CHECK(8, _Alignof(struct __attribute__((aligned(8))) { int a; }));
    CHECK(16, _Alignof(struct __attribute__((aligned(8 + 8))) {
              char a;
              int b;
          }));
    return 0;
}
