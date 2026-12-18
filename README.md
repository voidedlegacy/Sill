# Sill 0.1 · experimental systems language

**Make the permitted operations on each address visible at the call boundary.**
An ordinary pointer, a clear-on-read status word and a write-only device command
may each occupy one machine word. Treating them alike invites bugs.

```text
                    compile time                 machine code
status: rx *i32  -> load only, always volatile -> pointer + load
command: tx *i32 -> store only, always volatile -> pointer + store
```

## Run on this Mac

Requires C++20, Make and a full LLVM installation including Clang, opt and
llvm-nm. Tested with Homebrew LLVM 22.1.8 on Apple Silicon. Set LLVM_CONFIG
to the path to llvm-config for other installations.

```sh
make test
./sill examples/first.sl -O2 -o /tmp/sill-first
/tmp/sill-first
```

Expected output is `A` and a newline. The first command builds the compiler,
checks native execution and error diagnostics, and cross-compiles a device routine.

```sh
./sillc examples/device.sl > /tmp/device.ll
./sill examples/device.sl -target thumbv7m-none-eabi -O2 -ffreestanding -c -o /tmp/device.o
make -s bench
```

The driver accepts one Sill file followed by Clang options and link inputs.
Use -S for assembly or -c for separate compilation. Link objects with the
target toolchain. Supply your own startup code, linker script and device addresses.
There is no Sill runtime. Targets can still require compiler helper routines
or memcpy for some operations. Only the device example was checked for unresolved
symbols on Thumb. No board execution or full kernel boot has been tested.

## Read a program

```text
record Counter { value: i32 }
fn bump(c: edit *Counter): i32 {
    let p = &(*c).value;
    *p = *p + 1;
    return *p;
}
```

Change edit to read and the assignment fails at compile time. The alias p
retains the permission of its source. The pointer binding itself cannot move
to a different address. Two parameters can point at the same object.

* Decimal literals are i32 or i64 with L suffix. No coercions. Negation,
  +, - and * wrap. Comparisons are signed and yield internal bool values.
  Parentheses, unary operators, multiplication, addition/subtraction,
  ordering and equality bind in decreasing order. Binary operators associate left.
* let and var require initializers. Only var permits reassignment. Blocks
  scope names and active bindings cannot be shadowed. Arguments evaluate
  left to right. Assignment computes the destination before the source.
  if and while require bool. Every function path must explicitly return
  an integer, even after a syntactically infinite loop.
* Records have one or more named integer fields in declaration order.
  Construct by position, copy by value and select fields on addressable
  objects with a dot. Pointer dereference uses prefix *. Obtain addresses
  with &. Pointer locals require let. No nested pointers or pointer arithmetic.
* Function arguments are integers or annotated pointers. Signatures are
  checked across the file, including forward calls. Declare imports with
  `extern fn putchar(c: i32): i32;`. All definitions export C symbols.
  Match C int32_t, int64_t and pointers on the tested target. Pass records
  by pointer. No support for variadics, packed layouts or aggregate ABI lowering.
* C callers and imports are trusted. They must agree on signatures, supply
  live aligned objects, honor access modes and never retain borrowed addresses.
  Read DESIGN.md before using this boundary.

## Compiler map

```text
front.hpp   tokens with byte offsets -> recursive descent -> source AST
check.hpp   signatures -> scoped names, types, permissions and slot IDs
emit.hpp    typed tree -> LLVM IR with explicit blocks, loads and stores
main.cpp    LLVM assembly parser -> module verifier -> canonical IR
sill        Clang target lowering -> object, assembly or executable
```

LLVM IR serves as the control-flow IR. The compiler emits it as text before
loading it into LLVM. This adds parsing cost and keeps intermediate output
inspectable. No independent optimizer. Diagnostics stop at the first error
with file, line, byte column and caret. The prototype assumes trusted source
size and nesting depth. It has no parser resource limits or error recovery.

See [design and comparisons](DESIGN.md), [measurements](RESULTS.md) and
[tests](tests/test.sh). The language is experimental and unsuitable for
production safety boundaries.
