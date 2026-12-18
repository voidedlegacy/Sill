set -eu
export PATH="$LLVM_BIN:$PATH"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
./sillc examples/kernel.sl > "$d/kernel.ll"
clang -O3 -Wno-override-module -c "$d/kernel.ll" -o "$d/sill.o"
clang -O3 -fwrapv -c tests/kernel.c -o "$d/c.o"
clang -O3 tests/bench.c "$d/sill.o" "$d/c.o" -o "$d/run"
"$d/run"
