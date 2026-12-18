# Evidence from the first build

Apple M5, arm64 macOS, Homebrew Clang/LLVM 22.1.8. Reproduce with
`make test` and `make -s bench`. Evidence captures one run. Reruns vary.

| Check | Observation |
|---|---|
| [First native program](examples/first.sl) | Printed A and newline, returned 0. [Unoptimized IR](evidence/first.ll) |
| [C caller](tests/abi.c) | Mixed-width record mutation, aliasing across wraparound, recursive factorial and volatile RAM simulation passed at O0 and O3 |
| [Register relay](examples/device.sl) | [IR](evidence/device.ll) retains two volatile reads and one volatile write. [Thumb assembly](evidence/device.s) has two ldr and one str. ELF object has no undefined symbols |
| [Negative tests](tests/test.sh) | 12 invalid programs rejected with expected diagnostics and no IR on stdout |
| [Optimized mix](evidence/kernel.ll) | Loop-carried values become phi nodes. Factor and offset loads move out of the loop. No call, noalias promise or stack slot remains |

## One arithmetic microbenchmark

[Raw times](evidence/timing.csv) · [harness](tests/bench.c) ·
[Sill kernel](examples/kernel.sl) · [C kernel](tests/kernel.c)

The recurrence is x = x * factor + offset modulo 2^32. Each timed batch
chains 20,000 calls of 1,000 iterations. Both objects were compiled separately
with Clang -O3, no LTO. C used -fwrapv to match Sill. The harness compared
lengths -1 through 1024 inclusive, discarded a warmup pair, alternated order
for 12 pairs, checked every final result and measured monotonic wall time.

| Language | Minimum ms | Median ms | Maximum ms |
|---|---:|---:|---:|
| Sill | 17.623 | 17.8945 | 19.836 |
| C | 17.587 | 17.9015 | 22.304 |

Every timed batch ended at -812578518. The 0.007 ms median difference is
smaller than observed variability. This test supports comparable performance
for one dependency chain on this host. It says little about memory bandwidth,
vectorization, compile time or other targets. CPU frequency and scheduling
were uncontrolled. The IR samples are separate inspections with opt.
Clang sets the actual target layout when consuming the original module.
Do not optimize target-neutral IR for layout-sensitive code before choosing
the target.
