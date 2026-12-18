# Sill design notebook

## Hypothesis

A driver author should be able to audit a helper's authority over a register
from its signature. Copying an address must preserve that authority. A plain
integer load and a destructive device read deserve different contracts.
Test this by trying to compile forbidden accesses and counting instructions
for permitted ones. The design combines existing capability and effect ideas.
No claim of historical priority or measured reduction in programmer errors.

## Implemented decisions

| Problem | Rule and guarantee | Runtime and compiler work | Why choose it here and where it breaks |
|---|---|---|---|
| Accidental writes through aliases | read permits ordinary loads, edit permits loads and stores. Calls may narrow edit to read. Field selection, dereference and readdressing propagate permission. | Ordinary pointers. One mode comparison per pointer argument and checks on places. | Aliasing remains legal for C-style code. A read path can observe changes through another path. No global immutability or exclusivity. |
| Lifetime and provenance | Locals own their storage. Addresses originate at local objects or incoming pointers. No integer casts, pointer fields, pointer reassignment, pointer results or captured closures. | Stack slots in entry block, often promoted. Structural checks avoid lifetime solving. | In closed Sill code an inner address has no channel to outlive its scope. This excludes linked lists, returning slices and general allocation. A dishonest import defeats the rule. |
| Device reads with side effects | rx and tx require exact matching at calls. Only 32-bit loads from rx and stores to tx. Ordinary modes cannot substitute. | LLVM volatile on each access. Small mode check. No wrapper representation. | Cannot accidentally read back a command or discard a stale sample during optimization. Volatile provides no atomicity, fence, bus-width proof or guarantee of exactly one source access. |
| Overflow and evaluation surprises | Signed comparisons, modular arithmetic, fixed left-to-right evaluation. Comparisons cannot mix with integers. | Plain LLVM arithmetic without source-level overflow flags. Local equality checks. | Stable across optimization levels. Wrap may hide a size bug and constrain optimization. No division until zero and signed overflow have a policy. |
| Layout and ABI | Named records lower to unpacked LLVM structs. No reordering. External boundary limited to integers and pointers. | Native alignment and padding, GEP field addresses. Field lookup scans declarations. Copies may cost the entire record. | Supports natural C structs on tested ABI. Padding is unspecified. No serialization guarantee, bitfields, fixed offsets or general ABI classifier. |
| Control flow and initialization | Required initializers, bool branches, while loops, recursion, explicit returns. | Branches and calls. Checker copies scope maps per block and tracks definite return. | No hidden cleanup or exceptions. Conservative return check, unbounded recursion and stack exhaustion remain possible. |
| Separate compilation | All signatures collected before bodies. Other files use extern declarations and native linking. | Ordinary external calls. Map lookup per call. No module initialization. | Works with existing object linkers. Mismatched declarations across files can silently corrupt execution. |

**Scope of the guarantee.** Modes describe accesses through an argument.
An external function can also perform unrelated I/O. A caller passing two
aliases authorizes the union of both paths. The checker tracks permission,
not address identity. There is no runtime provenance table. Invalid addresses,
expired storage, misalignment, forbidden hardware accesses, data races and
incorrect foreign contracts are outside defined execution. No runtime traps
are promised. Scalar LLVM loads require suitable alignment. Sill has no
thread primitives. Host code must synchronize shared mutable objects.

## Alternatives considered

These are comparisons of mechanisms, not rankings of whole languages.

| Baseline | Relevant mechanism | Sill trade |
|---|---|---|
| [C11 draft, sections 6.5, 6.7.3 and 7.17](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n1570.pdf) | const, volatile, restrict and atomics express different promises. | Keep volatile semantics for device operations. Add write-only access and avoid restrict obligations. Give up general pointer manipulation. |
| [C++ unique ownership](https://eel.is/c++draft/unique.ptr) | A movable owner can invoke a deleter automatically. | Stack ownership needs no deleter machinery. Sill currently cannot enforce cleanup of a file or heap object. |
| [Rust references](https://doc.rust-lang.org/book/ch04-02-references-and-borrowing.html) | Safe mutable borrowing constrains competing borrows. | Accept the same address as read and edit. This simplifies some C interop and forfeits exclusivity-based reasoning. |
| [Zig language reference](https://ziglang.org/documentation/master/) | Volatile pointers, error unions and compile-time execution cover a broader domain. | Directional device permissions restrict the operations allowed through the pointer. Avoid a general compile-time evaluator until needed. |
| [Odin overview](https://odin-lang.org/docs/overview/) | Explicit allocation, defer, multiple results and parametric polymorphism support systems code. | A smaller signature and storage subset lets us test permission propagation separately. Odin supports many more practical data structures. |

The [LLVM language reference](https://llvm.org/docs/LangRef.html) defines the
backend contracts for volatile operations, GEP, arithmetic and alias attributes.
The emitter never asserts noalias. LLVM may infer narrower effects from bodies.

## Experiments pending, in priority order

Each proposal needs a failing example, positive and negative checks, IR
inspection and a C comparison before adoption. Costs below are predictions.

1. **Interfaces and layout.** Generate a C header and a target-specific manifest
   with sizes, offsets and permissions. Compare imports at build time to catch
   drift without changing the call ABI. Costs one layout pass and metadata.
   Stale C binaries can bypass it. Test mismatched layouts across two objects.
2. **Resources and errors.** Model a handle as a local obligation. Opening on
   success introduces it, closing consumes it, all exits must discharge it.
   Return an integer status and a success-only output. Check output initialization
   and obligations at branch joins. Expect explicit branches and close calls,
   with dataflow work per edge. Prefer visible exits for drivers. Partial
   acquisition, cancellation and ambiguous ownership transfer may defeat it.
3. **Buffers and ownership.** Introduce caller-provided storage with length
   and a single checked range split. Let each child view live only in the split
   block. One bounds branch, then ordinary addresses. Track split ancestry
   statically. Avoid per-element checks where loop bounds prove safety.
   Independent foreign aliases still prevent unrestricted noalias annotations.
4. **Constants and polymorphism.** Evaluate pure bounded integer and layout
   expressions, then specialize a finite list of numeric kernel signatures.
   Reject arbitrary build-time I/O and implicit instantiation. Expect no
   dispatch, with compile time and code size proportional to variants.
   Compare two widths against handwritten C. Recursive types and large
   variant sets may make the scheme impractical.
5. **Concurrency.** Start with distinct atomic words and explicit acquire
   loads and release stores. Reject mixed ordinary access through these
   paths. Check order on each operation and inspect target instructions.
   Restrict to supported lock-free widths to avoid hidden library calls.
   Test message passing on real hardware. Foreign aliases, interrupt
   reentrancy and device ordering need separate contracts.

Defer tracing GC, unwinding, implicit shared ownership, automatic alias
exclusivity and unrestricted compile-time interpretation. None solves the
first driver experiment at a cost justified by the measurements available.
