#include <stdint.h>
struct State {
  int32_t seed, factor, offset;
};
int32_t mix_c(const struct State *p, int32_t n) {
  int32_t x = p->seed;
  for (int32_t i = 0; i < n; ++i)
    x = x * p->factor + p->offset;
  return x;
}
