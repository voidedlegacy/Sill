#include <stdint.h>
#include <stdio.h>
#include <time.h>
struct State {
  int32_t seed, factor, offset;
};
typedef int32_t Kernel(const struct State *, int32_t);
extern Kernel mix, mix_c;
static double run(Kernel *fn, int32_t *out) {
  struct State p = {42, 1664525, 1013904223};
  struct timespec a, b;
  clock_gettime(CLOCK_MONOTONIC, &a);
  for (int i = 0; i < 20000; i++)
    p.seed = fn(&p, 1000);
  clock_gettime(CLOCK_MONOTONIC, &b);
  *out = p.seed;
  return (b.tv_sec - a.tv_sec) * 1000. + (b.tv_nsec - a.tv_nsec) / 1e6;
}
int main(void) {
  struct State p = {42, 1664525, 1013904223};
  for (int n = -1; n <= 1024; n++)
    if (mix(&p, n) != mix_c(&p, n))
      return 1;
  puts("round,sill_ms,c_ms,result");
  for (int i = 0; i <= 12; i++) {
    int32_t x, y;
    double a, b;
    if (i % 2) {
      a = run(mix, &x);
      b = run(mix_c, &y);
    } else {
      b = run(mix_c, &y);
      a = run(mix, &x);
    }
    if (x != y)
      return 1;
    if (i)
      printf("%d,%.6f,%.6f,%d\n", i, a, b, x);
  }
}
