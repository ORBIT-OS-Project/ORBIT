#include "../check.h"

struct bitfields
{
    short a;
    char b;
    int c : 2;
    int d : 3;
    int e : 3;
};

int main(void)
{
    CHECK(4, sizeof(struct { int x : 1; }));
    CHECK(8, sizeof(struct { long x : 1; }));
    CHECK(4, sizeof(struct bitfields));
    CHECK(4, sizeof(struct {
              int a : 3;
              int b : 1;
              int c : 5;
          }));
    CHECK(8, sizeof(struct {
              int a : 3;
              int : 0;
              int c : 5;
          }));
    CHECK(4, sizeof(struct {
              int a : 3;
              int : 0;
          }));
    return 0;
}
