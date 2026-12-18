set -eu
export PATH="$LLVM_BIN:$PATH"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for f in examples/*.sl tests/abi.sl; do
    name=$(basename "$f" .sl)
    ./sillc "$f" > "$d/$name.ll"
    opt -passes=verify -disable-output "$d/$name.ll"
done
for level in 0 3; do
    clang -Wno-override-module -O$level "$d/first.ll" -o "$d/first"
    "$d/first" > "$d/output"
    printf 'A\n' | cmp - "$d/output"
    clang -Wno-override-module -O$level "$d/abi.ll" "$d/device.ll" tests/abi.c -o "$d/abi"
    "$d/abi"
done
clang -Wno-override-module -O2 -target thumbv7m-none-eabi -S "$d/device.ll" -o "$d/device.s"
test "$(grep -Ec '^[[:space:]]+ldr[[:space:]]' "$d/device.s")" = 2
test "$(grep -Ec '^[[:space:]]+str[[:space:]]' "$d/device.s")" = 1
clang -Wno-override-module -O2 -target thumbv7m-none-eabi -c "$d/device.ll" -o "$d/device.o"
test -z "$(llvm-nm -u "$d/device.o")"
opt -S -passes='default<O2>' "$d/kernel.ll" -o "$d/opt.ll"
if grep -Eq 'alloca|noalias|call ' "$d/opt.ll"; then exit 1; fi
reject(){
    echo "$2" > "$d/bad.sl"
    status=0
    ./sillc "$d/bad.sl" > "$d/out" 2>"$d/error" || status=$?
    test "$status" = 1 && grep -Fq "$1" "$d/error" && test ! -s "$d/out" || { cat "$d/error"; exit 1; }
}
reject 'write requires' 'fn f(p: read *i32): i32 { let q = &*p; *q = 3; return 0; }'
reject 'incompatible pointer' 'extern fn g(x: edit *i32): i32; fn f(): i32 { let x = 0; return g(&x); }'
reject 'cannot read tx' 'fn f(p: tx *i32): i32 { let q = p; return *q; }'
reject 'write requires' 'fn f(p: rx *i32): i32 { *p = 0; return 0; }'
reject 'incompatible pointer' 'extern fn g(p: read *i32): i32; fn f(p: rx *i32): i32 { return g(p); }'
reject 'expected i32' 'fn f(): i32 { var x = 3; return &x; }'
reject 'expected i64' 'fn f(): i64 { return 2L + 1; }'
reject 'missing return' 'fn f(): i32 { if 1 < 2 { return 0; } }'
reject 'unknown variable' 'fn f(): i32 { if 1 < 2 { let x = 1; } return x; }'
reject 'expected bool' 'fn f(): i32 { while 1 {} return 0; }'
reject 'invalid character' '@'
reject "expected ';'" 'fn f(): i32 { return 0 }'
echo "PASS native O0/O3, C ABI, IR, Thumb object and assembly, 12 negative cases"
