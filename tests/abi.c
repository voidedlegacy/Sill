#include <assert.h>
#include <stdint.h>
struct Mixed {
  int32_t a;
  int64_t b;
  int32_t c;
};
extern int64_t update(struct Mixed *, int64_t);
extern int32_t relay(volatile int32_t *, volatile int32_t *);
extern int32_t alias_test(const int32_t *, int32_t *);
extern int32_t factorial(int32_t);
int main(void) {
  struct Mixed m = {5, 1LL << 40, -2};
  assert(update(&m, 7) == (1LL << 40) + 7);
  assert(m.a == 5 && m.c == -2 && m.b == (1LL << 40) + 7);
  int32_t x = INT32_MAX;
  assert(alias_test(&x, &x) == INT32_MIN);
  volatile int32_t a = 7, b = 0;
  assert(relay(&a, &b) == 7 && b == 7);
  assert(factorial(6) == 720);
}
