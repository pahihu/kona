# Compiled brace functions

Kona already builds a list of parsed words for brace functions, but some
word lists must be rebuilt because they borrow pointers into a mutable
function environment. The first compilation tier lowers eligible word lists
to an immutable, frame-indexed stack program on the first invocation.

For example, `{x-y*z}` becomes:

```
LOAD 2       / z
LOAD 1       / y
DYAD *      / y*z
LOAD 0       / x
DYAD -      / x-(y*z)
```

Instructions are pairs of K integers. Positive opcodes are native dispatch
table indices; negative opcodes load frame slots/constants, push nil,
perform forward branches, assign or discard a statement result. The constant pool owns its K values; a separate symbol vector contains global names. Each
function clone and projection may retain the same bytecode; no program
references a particular activation's dictionary entries.

Supported: implicit and explicit parameters, integer/float scalars and
vectors, numeric literals, supported numeric monads and dyads, nested
parentheses, projections, and lazy `:[condition;then;else]` conditionals
(including chained conditions and omitted defaults). Existing primitive
implementations still do arithmetic, vector operations and type/length
checks. There is no native machine code generation or scalar unboxing.

Local statements are compiled using the parameter slots followed by the
function's local slots. For example, `{a:x+1;a*:2;a+3}` loads parameter
`x`, stores the first result in local slot `a`, updates that slot with
the native multiplication primitive, and returns the final expression.
The intermediate statement results are released as soon as the next
statement begins. Stores take a reference for the slot separately from
the expression result; augmented assignment follows copy-on-write rules.
Clones/projections share only the bytecode, not their local slots.

A control-flow analysis tracks definitely initialized slots. A conditional
can introduce locals if every path that reaches a subsequent read has
initialized them. The compiler declines a read that could instead depend
on a previous invocation's local value. Indexed amendment and assignment inside parenthesized expressions also
fall back.

Global reads resolve names in the function's defining context, including
qualified namespace paths. The parser records the names in the temporary
waiting word list; the program holds interned symbols, never pointers into
the namespace. Before running any instructions, the executor resolves all
global slots again and verifies that their values are numeric. This makes
rebinding and replacing a containing namespace visible on warm calls,
including clones with no parsed-word cache.

An explicit global assignment (`g::x`) and a global augmented assignment
(`g+:x`) use the same store/amend implementation as locals. Programs that
write globals currently support only unqualified global names in the
defining context. A qualified write could replace a namespace that owns
another slot, so a body mixing global writes with qualified global names
falls back. Undefined, nil or nonnumeric globals on entry also fall back,
including a first assignment to a new global; once initialized to a
numeric value, an eligible function can use its compiled program. A
failed preflight refreshes the parsed words instead of using stale global
entry addresses. No fallback is attempted after a bytecode store executes.

Unsupported bodies (including system names, arbitrary
calls, bracket indexing, adverbs, loops, early return and nested functions)
retain the existing evaluator. Non-numeric arguments and incompatible
environments also fall back before execution begins. The compiler limits
a program to 128 instructions, frame slots and compiler recursion levels;
larger expressions fall back.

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
