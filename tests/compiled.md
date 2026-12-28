# Compiled brace functions

Kona already builds a list of parsed words for brace functions, but some
word lists must be rebuilt because they borrow pointers into a mutable
function environment. The first compilation tier lowers eligible word lists
to an immutable, argument-indexed stack program on the first invocation.

For example, `{x-y*z}` becomes:

```
ARG 2       / z
ARG 1       / y
DYAD *      / y*z
ARG 0       / x
DYAD -      / x-(y*z)
```

Instructions are pairs of K integers. Positive opcodes are native dispatch
table indices, negative opcodes load arguments/constants, push nil or
perform forward branches. The constant pool owns its K values. Each
function clone and projection may retain the same bytecode; no program
references a particular activation's dictionary entries.

Supported: implicit and explicit parameters, integer/float scalars and
vectors, numeric literals, supported numeric monads and dyads, nested
parentheses, projections, and lazy `:[condition;then;else]` conditionals
(including chained conditions and omitted defaults). Existing primitive
implementations still do arithmetic, vector operations and type/length
checks. There is no native machine code generation or scalar unboxing.

Unsupported bodies (including local/global assignment, global names,
system names, arbitrary calls, bracket indexing, adverbs, loops and
nested functions) retain the existing evaluator. Non-numeric arguments
and incompatible environments also fall back before execution begins.
The compiler currently limits a program to 128 instructions and 128
levels of compiler recursion; larger expressions fall back.

The original function text, display and wire/file format do not change.

## Tests

```sh
make -j all
./k_test </dev/null
KONA_NO_IR=1 ./k_test </dev/null
make test-compiled
python3 tests/compiled.py ./k --bench
```

Setting the environment variable KONA_NO_IR (to any value) disables the
compiled path for normal execution; the dedicated C compiler tests still
run. The optional benchmark compares identical workloads in the same
executable with the feature disabled/enabled, reporting medians of five
runs including process startup and checking that their results agree.
