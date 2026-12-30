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
perform branches, manage counted loops, return, assign or discard a statement result. The constant pool owns its K values; a separate symbol vector contains global names, with an integer vector of
role flags (data/bracket target) and a final call-kind flag. Each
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
on a previous invocation's local value. Assignment inside parenthesized
expressions still falls back.

Global reads resolve names in the function's defining context, including
qualified namespace paths. The parser records the names in the temporary
waiting word list; the program holds interned symbols, never pointers into
the namespace. Before running any instructions, the executor resolves all
global slots again and verifies that their values are eligible for their
roles (numeric data, or numeric/brace-function bracket targets). This makes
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

Simple named bracket calls (`g[x;y]`) and full-arity self calls
(`_f[x-1]`) now lower to CALL instructions. Bracket arguments are
evaluated right to left, then the named callee is resolved again in the
function's defining context. Bracket globals may be numeric data or brace
functions at entry; changing a target during argument evaluation is handled by native
index/call dispatch, not by repeating the caller. Existing
projection, valence, error and legacy parent-environment handling remain
in that evaluator. In call-bearing programs, all global loads and
stores resolve their paths again; no borrowed global slots are kept
over a call.

When a self-recursive program has no named calls and the actual
arguments and globals are eligible, it runs the same immutable
instructions in a private heap activation. The frame owns argument and
local references and its operand stack; returning or failing releases
the frame. The function's cached dictionary is not overwritten by
recursive arguments. Self-only recursion avoids function cloning,
dictionary construction and parsing, with the legacy 500 recursive-call
limit in optimized builds and five in DEBUG builds.

Other recursive bracket calls use a distinct function clone with shared
bytecode when a target is already active. The clone has a fresh
parameter/local tree when the original had an ordinary frame. The
native call bridge is limited to 128 nested calls to bound C stack use;
noneligible callees run in the interpreter without replaying the
compiled caller. Calls with explicit projection holes, juxtaposition
(`g x`), computed targets, and anonymous functions are still on the
word path, as are complex closure-dependent cases.

Control statements `if[test;body]`, `while[test;body]` and
`do[count;body]` compile to branches, including nested loops and
semicolon-separated bodies. For example, `{a:0;do[x;a+:1];a}`
evaluates the count once and increments `a` that many times. A
nonpositive count performs zero iterations. A while loop branches
back to reevaluate its test, and if executes its body at most once.
The test/count has the same singleton-integer requirement as the
legacy evaluator. Normal completion of these statements returns nil.

An explicit `:value` at a statement boundary, including in a
standalone conditional arm or loop body, leaves the current activation
immediately. A return in an inner recursive call does not leave its
caller. Compiler joins intersect only paths that continue; a local
created only in a loop body is not considered initialized after the
loop, since it may run zero times. A worklist verifier checks operand
stack heights and assignment/error-scope depths at joins and backward
branches. Counted-loop counters are private owned integer values,
released on normal exit, early return, or error. Execution also
preserves the interpreter's different error-result behavior for a
single-word control expression followed by a semicolon.

Returns embedded in operands, assignment RHS, control tests, bracket
arguments or parenthesized expressions and control constructs without
a body remain on the legacy path.

## Vector indexing and indexed amendment

A simple bracket application on a parameter, definitely initialized local,
or global (`x[y]`, `a[i+1]`, `g[x]`) uses the same CALL instruction as named
function calls. Local targets encode the frame slot rather than a global
name. Evaluate the bracket arguments first, right to left, then resolve the
live target. Numeric data without an active enclosing function goes directly through
native `of()` with the original bracket argument list; scalars, integer vector indices, duplicate
indices, and rank/type/index errors retain native semantics. The global
bracket role accepts a numeric value or brace function, so rebinding a
vector to a function and back does not invalidate the program. Other
entry-time target types fall back to the interpreter. Local bracket
applications conservatively count as calls for global-slot and recursion
safety (a local could hold a function returned by another call).

Single-index assignments and augmented assignments (`a[i]:v`, `a[i]+:v`)
compile for initialized locals/parameters and direct-context globals. The
index expression runs **before** the RHS, then INDEX_STORE consumes the two
owning operands. It uses the native `dot_tetradic_2()` amendment with a
one-element path list (distinct from a vector of path components), and
`of()` returns the amended selection just as in the word evaluator. This
preserves copy-on-write, repeated-index ordering, native RHS length/type
behavior, shared list/dictionary copying, and circular-reference protection.
A failed index expression does not evaluate the RHS, and an error after a
store cannot trigger a replay of the caller. The usual direct-global-write
restriction still applies to programs that amend a global.

Multi-component indexed amendments, empty bracket slots, computed targets,
and non-numeric argument types at entry are still fallback cases.
The debug tests assert real compilation and warm execution with CACHE_WD
removed, including alias and error cases, and the differential tests
exercise reads and writes with randomized index shapes and values.

## Primitive adverbs

The compiler handles a single adverb attached to a primitive from
the numeric and structural-verb whitelist:

- Unseeded and seeded reduction (`+/x`, `x+/y`).
- Unseeded and seeded scan (`+\x`, `x+\y`).
- Explicit monadic each (`-:'x`), dyadic each (`x+'y`), each-right
  (`x*/:y`) and each-left (`x*\:y`).
- Unseeded and seeded each-pair (`-':x`, `x-':y`).

ADVERB1 and ADVERB2 encode the native primitive and adverb indices,
evaluate operands right to left, then pass a short word array to
the existing `dv_ex()` dispatcher. This retains optimized native
reductions, scan seed conventions, scalar extension, empty-vector
behavior, native errors and ordinary reference ownership. No separate
numeric reduction algorithm or reassociation is introduced. Native
scan, each-right, each-left and each-pair also release partially
constructed results if an element operation fails.

Only source backslashes actually lowered to scan or each-left are
accepted: debugger/system backslashes, or unrecognized backslash
syntax, still decline compilation.

## Structural arrays and each chains

The bytecode compiler avoids reparsing and unnecessary dispatch; it
does not scalarize array operations. In addition to existing numeric
verbs, flip, enlist, join, grade up/down, group, take/reshape, floor and
drop/cut use the native dispatch table directly. These verbs also
participate in the permitted single-adverb forms. Augmented assignment
retains its previous whitelist. Standalone source underscores must
lower to floor/drop/cut; reserved/system names (other than the existing
self-call spelling `_f`) are still excluded.

`EACH_CHAIN` handles a prefix primitive followed by two to five adverbs,
where the first is an eligible unseeded primitive adverb and every
outer adverb is each. Examples:

- `{+/'x}`: sum each row of a nested array.
- `{+\'x}`: scan each row.
- `{+/''x}`: apply row reduction within another nesting level.
- `{+/'(2 3#x)}`: reshape a vector and reduce rows.
- `{+/'(+:2 3#x)}`: reshape, transpose and reduce columns.

It packs native dispatch indices into one instruction operand (checked
for range and maximum chain length), reconstructs a small stack-local word array, and calls
`dv_ex()` without creating or reparsing a derived function. The native
adverb machinery still decides how to traverse the array and selects
optimized inner kernels.

For a program with an each chain and no calls or stores, the preflight
also admits type-0 general-list arguments. This is a shallow type
check, not a traversal or validation pass over the array; the native
operations retain their element semantics. Incompatible argument
types still fall back without invalidating the program. Other chains,
monadic over/scan iteration/convergence, named/anonymous callable
adverbs and other unsupported forms remain on the legacy path.

The C tests assert cold compilation and warm execution without CACHE_WD,
including native element and length errors, empty vectors, global
rebinding, loops, and nonnumeric fallback. The Python suite compares
both modes for fixed and randomized operand shapes.

Unsupported bodies (including other system names, unsupported adverbs and nested
functions)
retain the existing evaluator. Arguments outside the supported numeric/
general-list entry cases and incompatible environments also fall back
before execution begins. The compiler limits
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


### Named user-defined function adverbs

A single adverb on a named global brace function now lowers to a
call-bearing instruction, e.g. `{g'x}`, `{g/x}` or `{x g/:y}`.
This tier supports direct operands (initialized local/parameter slots,
numeric literals and numeric globals) and projections of named brace
functions. It includes each, over, scan, each-pair, seeded forms and
each-left/right, with arity and iteration governed by the legacy evaluator.

The opcode references the global name and adverb index rather than a
specific function object. A non-brace binding at entry declines preflight;
a replacement brace function is resolved on the next call. The native
`ex2` path receives a short private word array, with owning references
to the operands and target, and performs its existing parent/grandparent
and closure linkage before entering `dv_ex`. In particular, a named
function can see a caller local, as it does in the interpreter.
The active compiled parent preserves the logical parsed-word presence
and one capture-shape flag when its word cache was evicted before entry.
No parsed-word pointers or mutable frame pointers are stored in bytecode.

Computed operands, inline/local callable targets, callable adverb chains
and nonnumeric entry arguments remain interpreted. This avoids changing
the order of context setup and left-operand evaluation. Native array
kernels, not bytecode loops, remain responsible for adverb iteration.
The differential suite and debug checks exercise warm execution with
the word cache discarded, rebinding, projections, captured locals,
length errors, mid-iteration errors and side effects without replay.


### General application and operand-stack redesign

The historical tiers above describe the initial numeric compiler. The
general path now shares one reverse-order argument compiler between
bracket application, parenthesized lists and indexed amendment.

- APPLY consumes a target plus argument positions; HOLE represents a
  NULL projection slot. Native vf_ex/_ex0 owns projection binding and
  valence checks. Local/global/computed bracket targets and projections
  use the same path; full-arity SELF retains its fast activation.
- PRIMITIVE preserves native explicit bracket dispatch, including
  triadic and tetradic @ and . operations. VERB and DERIVED construct
  ordinary type-7 callable objects using only immutable dispatch indices.
  Native adverb kernels remain authoritative; no scalar bytecode loops
  replace array operations.
- LIST collapses a parenthesized list exactly once. PATH does not
  collapse: a single vector index is not a multidimensional path.
  AMEND takes a path and RHS, delegates COW to dot_tetradic_2, returns
  the native of() result and uses nil rather than projection holes for
  all-item path selectors. Subscripts precede the RHS. Direct STORE
  and MODIFY are still optimized whole-binding operations.
- PREFIX delegates two-word juxtaposition and explicit prefix adverb
  chains to ex2 after evaluating the RHS and resolving the target,
  preserving its context setup. Historically, direct named dyadic adverbs retained the
  earlier bridge, since legacy context setup precedes the left operand.
- General programs admit nonnumeric materialized operands (including
  dictionaries, lists and callable arguments). Existing restricted
  numeric/array paths retain their prior entry policy. Globals are
  resolved by name and not retained across calls; compiled programs
  contain no captured frame addresses.
- Remaining fallback: empty bracket invocations/amendments, ambiguous
  longer juxtaposition, computed left operands of callable adverbs,
  inline/nested brace closure construction, qualified writes, system
  names, assignments/returns inside argument elements and unsupported
  legacy context/entry combinations. A callee may execute its own word
  body; no caller is replayed. Full language coverage and completely
  independent activation/closure representation are not yet claimed.

The debug suite checks these generalized forms cold and warm after
evicting CACHE_WD, including successive projections, callable arguments,
primitive/derived function values, general-list/dictionary indexing,
multidimensional paths with nil selectors, and prefix application.
Differential tests compare error cases, aliases and order of side effects
with the original evaluator.


### General application continuation

Empty brackets now pass the native nil conjunction (not a single hole
or an empty list) to the application bridge, including zero-parameter
brace functions. Bracketed primitive and resolved-callable adverb chains
build native descriptors and use APPLY, for both seeded and unseeded
forms. DERIVE captures an evaluated target (including a projection)
as an owning LOCALS entry, using the existing type-7 CODE representation.
The descriptor does not retain a source binding pointer.

NATIVE executes ordinary non-fast-path primitive expressions through
ex2; this includes find, enumerate, distinct, formatting, at and dot.
Mark these programs call-bearing so global slots are re-resolved when
a native primitive can invoke K code. Existing positive dispatch
instructions remain the optimized route. No array iteration was moved
into bytecode. Explicit dyadic callable adverbs with direct left operands
and a computed right operand, or with a local callable, use INFIX,
sharing the PREFIX bridge and its owning temporary words. Computed left
operands still require staged legacy context setup.

The native amendEvaluated helper is shared by ex2 and IR, including COW,
circular-reference protection and extraction of the amended value.
AMEND accepts absence of RHS for monadic modification. Nonindexed
non-fast-path modifiers use an empty path; indexed empty brackets
snapshot the current dictionary keys before RHS (whole value for vectors).
Numeric direct augmented stores and plain replacement retain existing
fast paths. Qualified writes and nested closure construction remain on
the word path. Debug tests require cold compilation and cache-evicted warm
execution for the new forms; differential tests also cover rebinding,
aliasing and error paths.

### Independent nested literals and computed target continuation

LITERAL_CALLABLE places an independent, unactivated brace template in
the immutable constant pool and clones it on each execution. The raw
target can participate in bracket calls, two-word prefix calls, prefix
and direct-left infix adverbs, and construction of derived callables.
The native bridge retains projection binding and the existing context
rules. The independent-literal subset accepts parameter-only numeric
primitive expressions; free-name capture, standalone brace values,
nested literal bodies and complex closures remain interpreted. This is
not general lexical closure conversion. Fresh nested instances may
still compile/parse their own bodies.

Computed prefix targets, including projections returned by bracket
application and parenthesized derived primitives, are evaluated after
the RHS. Arbitrary computed infix targets and computed left operands
still decline compilation.

Single-index numeric-vector APPLY now calls the same native at_verb
kernel that of() would use, skipping construction and collapse of the
singleton argument list. No vector elements are evaluated in bytecode.
Debug tests assert cold compilation and cache-evicted warm execution,
including escaped projections, numeric index shape, a trapped index
error and subsequent successful execution. Dynamic capture cases stay
on the legacy path; the existing reference-release assertion remains.

### Staged dyadic calls and shared inner programs

Computed straight-line left nouns of a callable adverb are lowered as
RHS, target, PREP_INFIX, left expression, FINISH_INFIX. PREP_INFIX and
legacy ex2 share dyadicContext; FINISH_INFIX applies the same left
context and native dv_ex kernel. The verifier protects both suspended
operands and checks that finish sees exactly one additional result.
A failing left expression releases both operands via normal IR cleanup.
Left-side calls, stores and control flow and arbitrary computed infix
targets remain conservative. Computed right arguments of named adverbs
can use general application instead of the direct-operand-only fast
path.

An independent literal's constant-pool template owns a one-slot memo
shared by cloned native brace objects and escaped projections. The
first eligible invocation publishes a global-free immutable program,
or nil when compilation declines. The template owns neither words nor
frame slots; the functions continue to allocate their own activation
trees and conjunctions. Compiling in legacy capture context does not
publish into the memo. Debug tests observe the shared inner program,
distinct projections, and a fresh invocation that does not acquire
CACHE_WD after the outer cache is evicted. Legacy context can still
cause interpretation; this is not general closure conversion.

### Calling staged left operands and terminal capture

The staged infix verifier admits straight-line bracket and prefix calls,
native primitives and adverb applications inside the protected operand
region. The target and RHS remain owned until FINISH_INFIX; the target
is not resolved again after a left call which rebinds its global.
FINISH observes the native context resulting from those calls. Nested
suspensions, stores and control flow in the left still decline.

IR_CAPTURE lowers a terminal, explicit-parameter brace value with a
read-only expression referring to definitely initialized outer names
(other than implicit x/y/z). The interpreter and IR share
braceValueContext: each instance owns its native captured dictionary
snapshot (CACHE_TREE), not a borrowed frame or word pointer. Such
templates have no shared independent-literal memo. The captured function
body still uses the legacy evaluator and retains its existing dynamic
context and native projection rules. General capture conversion is not
yet implemented.

Independent memo clones retain immutable CODE, PARAMS and LOCALS
declarations, avoiding recursive copying and redundant empty dictionaries.
They still have private conjunctions and activation/word caches. Regression
assertions cover sharing of declarations, independent captured environments
after word eviction, captures surviving replacement of the outer function,
target rebinding during a left call, exactly-once side effects, and recovery
after an error. Differential tests also exercise vectors, projections,
prefix and bracket left calls and randomized native adverb applications.

### Captured body bytecode, nested staging and conditional left operands

Terminal capturing closures with explicit inner parameters now carry an
optional two-slot CACHE_IR memo: the exact ordered symbol layout of the
owning native CACHE_TREE and a lazily published immutable program. A
read-only, global-free, call-free body can load captured numeric values
from the same indexed frame as its parameters. Values are not frozen
into constants. A fresh sibling with the same layout can execute the
shared program without parsing. Different layouts use private memos,
and an existing memo cannot execute against a changed layout. Legacy
clones discard capture-specific code along with their captured tree.
Unsupported argument/value types or native capture contexts continue
on the legacy evaluator.

The staged verifier tracks nested preparations using their instruction
identity and incoming protected height. It permits nested application
and forward conditional branches between PREP_INFIX and FINISH_INFIX.
Branch merges must agree on the complete preparation chain; no branch
may consume an outer pair. FINISH consumes only its own pair and one
left result. No runtime context save/restore is added: the native
evaluation order remains authoritative. Local stores, loops and returns
in suspended regions still decline before execution.

Debug tests verify actual compiled outer/captured bodies and cache-evicted
warm execution, captured layout reordering fallback and resumption,
sibling memo reuse with distinct environments, nested errors and
short-circuit side effects. Additional randomized differential tests
exercise nested reductions with alternative left branches and distinct
captured values. General lexical closure conversion and top-level
compilation are not yet claimed.

### Captured calls and numeric amendments

Explicit-parameter terminal capture templates may contain bracket
applications or semicolon-separated numeric amendments. Captured body
bytecode distinguishes target loads from data loads, so a captured
callable can be applied without requiring it to be numeric; numeric vector
index targets still use the existing native kernels. Parameters and data
slots retain numeric preflight. A call-free captured body may update its
own numeric bindings using STORE/MODIFY, including across invocations.
A sibling shares only the exact-layout memo and immutable bytecode.
Mixed calling/mutating bodies, projection holes, global references,
new inner locals and unsupported capture contexts remain on words.

Call-bearing IR activations retain individual frame entries across
arbitrary native calls instead of relying on the address of an expandable
dictionary. Capture creation builds the final owning dictionary directly
with the same entry-copy semantics as the previous unmake/join/make
sequence. It preserves the native capture order and clone policy while
eliminating intermediate containers and duplicate entry allocation.

The debug suite checks actual compiled captured bracket calls and indexing,
warm execution after eviction, bracket error recovery and mutation of
independent sibling environments sharing one layout memo. Differential
cases exercise numeric amendments, multiple sibling values, captured
callables, native vector index/error semantics and unsupported forms.

### Nonterminal captures, closure assignments and mixed calls/stores

The compiler now lowers explicit-parameter capture literals as whole
nonterminal statements and direct local assignment right-hand sides,
including escaping assigned closures. IR_CAPTURE_BREAK shares the
native semicolon-specific context helper with ex2. IR_NEXT preserves the
statement-boundary parent transition before discarding the result.
Native invalidation of parsed words disables the logical word-cache
surrogate in the active IR frame.

Direct raw capturing bracket and unadorned prefix applications compile
the enclosing application with a fresh literal instance and use the
existing native context bridge. They do not pre-create a standalone
snapshot or guarantee that the inner body runs compiled. Captured
layout programs can now combine supported bracket calls with numeric
STORE/MODIFY (including a call in the RHS of an amendment); entries
remain owned across calls, and an error never replays a pending store.

Both independent and capturing compiler templates now instantiate
via a single function object allocation, retaining private-template
source and declaration dictionaries instead of cloning them. Each
instance still has its own mutable frame and conjunction; capturing
layout memos are attached only after native capture. Ordinary kclone
preserves the prior policy of dropping captured layouts and trees.

Debug assertions exercise actual compiled forms, repeated warm calls
with outer and captured word caches evicted, sibling declaration
sharing and private snapshots, mixed mutation and bracket error
recovery. Differential coverage includes multiple captures, escaped
local closures, call/store ordering, external side effects, numeric
vector arguments and randomized direct and assigned capture applications.

This is still a bounded tier: implicit enclosing-parameter capture,
arbitrary capturing values in argument/return/conditional contexts,
captured raw adverbs, inner local declarations, projection holes and
global references in captured bodies remain conservative. Top-level
expression compilation and general activation redesign are not included.

### Shared raw capture programs and broader captured application bodies

A raw capturing literal instance retains its unactivated template in
CACHE_IR until native application establishes the actual frame.
The pending reference is consumed at vf_ex entry; a matching captured
layout attaches the existing memo, a different one uses a private
memo, and an absent capture follows the ordinary entry policy.
Native cloning/projection discards the pending reference as well as a
captured layout. The debug suite counts raw warm entry hits to show
the inner program really runs without parsing, not just that the outer
application has bytecode. The fixture also tests layout mismatch,
recovery, independent per-invocation values, and error unwinding.

A raw capture target must be fully applied in this tier: bracket arity
must match with no holes, and raw prefix capture requires one
parameter. Partial raw applications stay on native words. This also
corrects a differential mismatch in the preceding raw bracket tier
for a capturing literal with an omitted argument.

Captured frames now support the existing verified conditional
branches/error scopes, primitive reductions/scans/each chains and
projection holes on existing captured targets, without changing native
application dispatch. General bracket-bearing bodies can load
materialized nonfunction data for arguments and indexable/callable
targets; pure each-chain programs accept general-list data.
Mutation destinations retain numeric entry checking. Inner locals,
implicit enclosing parameters, global references and arbitrary
context-sensitive callable adverbs remain conservative.

Native Djoin builds the final private dictionary in one allocation,
using exactly the prior left kcopy and right retain-or-clone
semantics. No mutation is moved into bytecode array loops.
The initial top-level entry is described below; no synthetic
brace wrapper is introduced.

## Top-level expression entry

`exTop` compiles an eligible single source statement directly from its
parsed words, with no synthetic brace function and no activation frame.
`wdTop` records namespace-name metadata only at an idle source entry;
private dictionary text evaluation and debugger stepping remain native.
The existing compiler, verifier, bytecode stack and array primitives
handle arithmetic, structural primitives, primitive adverbs, lists,
relative/qualified namespace reads, direct simple replacement and
numeric augmented assignment, and one final native bracket or plain
prefix application. The program and its constants are released at the
end of the entry. No code or namespace slot is cached across lines.

The debug tests assert actual top-level bytecode hits, not just results,
including new and existing bindings, numeric indexing, named calls,
namespace changes, copy-on-write aliases, assignment failure without
replay, and exactly-once call effects. The differential suite also
runs independent `-x` expressions and a script with separate source
lines and persistent bindings. `KONA_NO_IR=1` retains the native entry
(the debug IR fixtures enable IR explicitly to test the compiler).

In the initial tier, multiple statements, control forms, indexed/qualified
writes, arbitrary capture values, system commands and compositions of
dynamic calls or calls with stores stayed on native words. See the extension
below. This tier is a correctness
foundation, not a claim that one-shot compilation saves parsing time;
only cached brace programs amortize compilation today.

## Top-level statement sequences and data indexing/amendment

The one-shot entry now invokes the existing sequence builder with return
lowering disabled, admitting direct numeric namespace statements,
conditionals, `if`, `while` and `do`, including nested controls and empty
statements. All bytecode is verified and all referenced bindings are
checked before executing the first statement. The extended `IR_TOP_DATA`
tier checks that each initial binding and constant is numeric or nil;
new parser-created nil destinations are allowed. Lists may be produced
by the program, but pre-existing nested objects remain conservative.
Dyadic `!` is excluded from this tier because even numeric arrays can
construct dictionaries. Qualified writes and arbitrary user functions,
raw closures, holes, empty application brackets, primitive projections
and prefix applications remain outside the extended tier.

Full bracket applications can index data inside a sequence, expression,
control test, index or mutation RHS. Use the existing native application
bridge and resolve names conservatively across applications. Indexed
replacement and numeric dyadic amendments delegate to the native
amendment helper, preserving path evaluation order and alias/COW
semantics. Numeric whole-binding updates keep the direct primitive path;
if a previous statement changed a binding to a nonnumeric constructed
value, use the same amendment helper on the already evaluated RHS.
Never restart a partially executed sequence on the native words.

The debug suite checks actual dispatch for all control forms, nested
loops, single/vector/multidimensional updates, indexing inside mutation
and control flow, list-producing programs, aliases, and error unwinding
with prior bindings intact. It verifies fallback for dictionary creation
and pre-existing nested inputs. The differential suite includes generated
numeric control and array cases, invalid tests/indices, and a persistent
script with a mixed indexing/amendment sequence. Top-level bytecode is
still ephemeral and has no persistent source cache.

## Mixed top-level sequences, general data and allocation reduction

The straight-line tier now supports named explicit bracket and plain
prefix applications mixed with mutations, including multiple calls in
one expression, calls on assignment RHSs and indexed amendments.
Materialized character/symbol arrays, lists and dictionaries use the
same native primitives; the control-flow tier deliberately retains its
previous numeric/nil entry restrictions. Call-free qualified writes can
target sibling bindings in one namespace, but ancestor/descendant
replacement and qualified writes mixed with calls remain on words.
No partially executed source entry is retried.

Top-level bytecode uses a borrowed view of the verified compiler
builder, whose constants belong to the still-live parsed word list.
This eliminates the five temporary owning K allocations (program,
instruction vector, constant pool, name vector and role vector).
Cached brace bytecode still uses its existing immutable owning format.
The initial implementation used a bounded thread-local verified
instruction-shape memo; this has since been removed (see below). Fresh
names and constants are resolved before every entry and bindings are
re-resolved during execution.

Dispatch tests check call and mutation results, exactly-once effects,
dictionary aliasing and indexed updates, character amendments, qualified
sibling writes, and independent entries with different constants
and destinations. Persistent script differential tests exercise dynamic
rebinding, function-returning calls, mixed prefix/bracket applications,
native arrays and dictionaries. No generalized source cache or
performance claim is made.

## Callable top-level controls, projections and derived applications

The one-shot top-level tier now supports named calls and native
applications inside conditional arms/tests, if/while/do bodies and
counts, including nested controls and general data/dictionaries.
Single-word tests, arms, arguments and nested body statements use the
same terminal or separator transition as native ex1. On normal
completion a nested loop body restores the parent's context as native
ex0 does, without clearing the enclosing top-level context. The
verifier checks every branch and loop merge before execution; failed
calls stop the current source entry rather than replaying effects.

Explicit holes retain the native NULL representation. Existing
projection machinery handles user and primitive projections, repeated
partial applications, and data indexing with missing selectors.
Derived descriptors retain evaluated targets; the native application
and adverb machinery handles named, prefix, infix and bracket
applications, including staged computed left operands. No new adverb
iteration engine or scalarized array implementation is introduced.

The former instruction-shape memo has been removed. Top-level source
entries are parsed, lowered and verified once, run directly from the
transient builder, then discarded. Only reusable brace functions retain
their ordinary immutable bytecode or existing literal/layout memos.
The debug suite checks actual dispatch for the new forms, correct
short-circuit and zero-trip behavior, failed calls in conditions and
loop bodies, target rebinding, captured/returned callables, and holes.
A separate persistent-script differential suite compares every
callable-control/projection/derived result against known values and
the native execution path, including generated loops and projections.

Raw brace-literal creation, empty application brackets, arbitrary
callable values in ordinary data positions and complex qualified
writes remain conservative. The general function cache is unchanged.

## Top-level literal values, empty brackets and native amendments

A one-shot program may borrow a parser-owned raw brace literal at an
ex1 value boundary or direct application target. IR_TOP_LITERAL retains
the original object at execution, so normal parent/context transitions,
loop reuse and escaped function lifetimes follow the native evaluator.
The source words stay live until execution finishes. No top-level
template instantiation, cache or persistent bytecode is introduced.
The reusable function-body compiler retains its existing ownership rules.

Direct callable-valued assignment, arguments, list members and control
arms use a separate global access role; ordinary primitive values are
lowered at ex1 boundaries. Raw verbs in arbitrary operand positions
remain conservative because the native evaluator may build a
composition instead. Replacing an existing callable binding is allowed.

Empty application brackets pass K nil (not a NULL projection hole).
Explicit ordinary primitive bracket calls use the native valence,
including triadic and tetradic forms, and existing native application
machinery. Native whole-value and indexed monadic/dyadic amendments
admit ordinary modifiers as well as the earlier numeric fast path.
No new array kernel or scalar loop is introduced.

Dispatch assertions cover same-entry function definitions and calls,
literal and named callable values, previously bound callable replacement,
raw literal reuse in loops, empty function/data application, native
primitive brackets, and general amendments. Persistent-script and
independent expression differential checks cover these forms, projection
holes, aliasing, order of evaluation, failures and raw verb compositions.
Context-sensitive unbracketed native verbs, arbitrary callable operands
of direct primitives, special/system forms and complex qualified writes
remain conservative.

## Qualified call-bearing writes, native expressions and compositions

One-shot entries can now mutate independent namespace paths, including
relative/absolute aliases and entry attributes, mixed with calls,
ordinary stores and controls. The compiler compares parser-resolved slot
identity along namespace paths and declines explicit ancestor/descendant
overlap. The execution engine resolves each name afresh; if a RHS call
replaces a destination namespace, it writes to the new live entry or
reports a missing binding. This deliberately avoids the obsolete
parsed-word pointer (reproduced as a crash in the legacy evaluator).
A native amendment holds an owning reference to its selected entry
during the operation, without retaining its containing dictionary.
Qualified writes in cached function bodies remain conservative.

IR_COMPOSE represents a verb-ending ex1 piece of two to six words as
native dispatch indices and evaluated-noun markers. The compiler
evaluates noun words right to left using ex_ semantics, then creates
the existing type-7 CODE and owning LOCALS entries in native order.
The verifier counts the noun positions and checks all raw indices.
This is a runtime callable value, not retained top-level bytecode.

Ordinary native monads/dyads now compile without explicit brackets,
including enumerate, shape, find, format, dictionary evaluation, and
callable application via @ and dot. The top-level native opcode
performs the RHS terminal/separator context first, then evaluates the
left word, performs dyadic context and dispatches dv_ex. It does not
re-evaluate already materialized operands. Data-only array primitives
retain their fast path; the existing function-body native bridge is
unchanged. An outer dictionary/text application may compile while
the private expression itself retains its original evaluator.

Regression assertions verify actual dispatch, explicit overlap fallback,
relative/absolute aliasing, replacement of a namespace during a RHS,
missing destinations and no replay, callable values and compositions,
native argument order, and inner private dictionary evaluation. The
differential suite covers persistent bindings and independent expressions;
the legacy path's dangling-pointer case is tested only on compiled
execution. Remaining gaps include longer compositions, arbitrary
callable operands of fast paths, explicit overlapping writes, qualified
function-body writes and special/system forms. No top-level cache or
new array kernel has been introduced.


## Reusable qualified writes, longer compositions and staged operands

Noncaptured brace-body programs can now store and amend independent
qualified paths, including dictionary entries, attributes and indexed
data. They retain interned names, not parser addresses. Qualified stores
force live binding resolution, even after nested calls; global native
amendment retains its chosen entry only for the operation. Explicit
overlapping paths and callable-valued destinations at entry remain
conservative. DEBUG tests remove CACHE_WD before warm calls, check
program identity and clone an existing compiled function. A compiled-only
test exercises replacement of the destination namespace during a RHS
(the old evaluator can dereference a stale parser word), and another
checks a missing destination stops after the RHS without replay.

Verb-ending compositions now work inside ordinary reusable brace bodies
as well as one-shot entries. Beyond six words, IR_COMPOSE_LONG uses
verified inline word records within the existing instruction budget.
The verifier counts noun operands and skips the inline payload; a
payload word is not an executable opcode. Nouns are evaluated right to
left and the native descriptor allocates its owning LOCALS once. Test
conditional construction, escape from a function, warm reuse, and
over-budget fallback.

IR_NATIVE_STAGED extends the existing native ex2 bridge to ordinary
brace bodies. It stages the terminal RHS context before evaluating the
left word, including for callable-valued arguments of count, type,
enlist, join and take. Data-only operands continue to use the native
array kernels directly with no argument-list construction. No top-level
cache, replacement array kernel or general closure engine is introduced.
Captured-layout restrictions and unsupported raw/system forms remain.

## General named adverbs and seeded primitive chains

The numeric monadic named-brace specialization remains unchanged for its valid
inputs. If a target is a primitive, derived or composed descriptor, or
an uninitialized binding to be assigned by the current source entry,
lower through the general native application bridge instead of declining
the whole program. Global targets are late bound at each use.

The new verified IR_SEEDED_CHAIN opcode admits a whitelisted dyadic
primitive, inner over/scan and outer each, for example `10 +/'rows`
or `10 +\'rows`. It evaluates the RHS before the left, preserves
the single-word and dyadic context transitions, and calls the existing
native dv_ex on the raw dispatch chain. It does not instantiate a
derived function or replace native array kernels. The verifier admits one through four outer eachs, up to six packed
dispatch indices. Other dyadic chain shapes, captured-layout context
extensions and unsupported raw forms remain on words.

DEBUG tests assert one-shot execution, cold compilation and warm reuse
after removing CACHE_WD, target rebinding (primitive, derived and
composed), exactly-once right-to-left effects, and recovery from a
trapped failure without replay. The seeded differential cases include
scalar/vector seeds, nested rows, empty inputs and error paths.


## Staged computed dyadic targets and deeper native chains

All general dyadic callable adverbs, including direct named braces,
use the same staged protocol: evaluate the right expression (including
its terminal or separator transition), resolve the target, prepare
the target context, evaluate the raw left word, then dispatch through
native dv_ex. Computed target word lists can return a projection,
composition or another callable. Non-numeric and callable-valued nouns
use the native path; the existing activation guards still apply if a
brace argument installs a different parent environment. The obsolete
IR_INFIX and IR_CALL_ADV2 reconstructed-word dyadic bridges are removed.
The direct monadic CALL_ADV1 path remains intact.

The deeper seeded reduction/scan lowering is deliberately bounded by
IR_CHAIN_MAX. In Kona, for example, 10 +/'' applied to ((1 2;3 4);
(5 6;7 8)) returns (3 7;11 15), not (13 17;21 25). Native dv_ex
alone defines that behavior. The tests cover the maximum packing
length, empty and invalid inputs, repeated calls, target rebinding,
numeric-to-character argument changes, callable operands, and
right/target/left order (including a trapped left failure). DEBUG
tests evict CACHE_WD to verify reusable eligible programs; a
context-changing callable-left case also checks safe reuse or fallback.

### Captured paths and native callable dispatch

The DEBUG suite checks cold publication and warm execution after removal
of CACHE_WD for multidimensional replacement and augmentation, wildcard
and empty paths, native primitive brackets, named prefix/adverb calls,
and seeded nested adverbs. A separate retained-result fixture verifies
copy-on-write and sibling environment independence with a callable RHS.
Repeated projection/composition calls assert direct native dispatch
without a synthetic singleton word-result list. The differential suite
also exercises dictionary paths, rank/length errors and both projection
hole positions. All native kernels are retained.

### Nested captured literals and numeric word execution

The debug suite checks nested escaped captures at two levels, raw nested
application reuse, short and long composition construction in a captured
frame, cache eviction and private sibling snapshots. The name recognizer
uses explicit nested parameter scopes solely for eligibility; native
context linkage, declared-local behavior and exact-layout ownership
remain authoritative.

Numeric projections of +, -, *, % with exactly one hole and bound
arithmetic compositions can consume the single evaluated IR argument
directly without constructing argument or conjunction lists. Diagnostic
counters assert direct execution, failure without replay, and warm error
recovery. Differential tests exercise numeric vectors, floats, empty
vectors, shape errors, nonnumeric fallbacks and rebinding.

For repeated-dispatch performance, run on Linux/macOS:
```sh
python3 tests/word_dispatch_bench.py /path/to/old/k ./k
```
The script compares validated scalar and vector checksums and reports
median child CPU and wall time from five alternating measured runs after
a warm-up. It does not claim that scalar gains imply array gains.

### Captured preflight and independent locals

Captured program metadata summarizes each ordered frame slot's read,
target, write and amendment-path requirements. Warm preflight checks
each role intersection once per slot, not once per instruction. Existing
captured target, retained-value, error and layout-change tests continue
to check the owning environment and warm cache eviction.

Explicit independent inner bodies with parser-declared locals now use
the one-slot program memo for raw applications and terminal brace values.
DEBUG tests check private local entries and shared warm bytecode across
instances, including a raw literal instantiated after outer word
eviction. Free-name and assignment/separator contexts still use native
linkage; no inner declaration is implicitly merged into a capture.

Numeric word dispatch also handles complete two-argument primitive
descriptors, mixed monadic/bound-dyadic compositions, comparison and
min/max projections, and complete raw primitive brackets. Differential
and warm-hit tests cover argument order, scalars, arrays, empty vectors,
errors, projections, and callable rebinding. All paths retain native
array kernels.

### Captured globals, controls and warm projected brace calls

The capture recognizer admits existing bare/qualified global names and
bracketed control grammar tokens without changing native linkage.
Captured code uses the ordinary defining-context global resolver for
read-only references and numeric augmentation. Tests check actual
publication, sibling memo sharing with private capture entries, qualified
namespace replacement before and during a call, raw template reuse,
and named target rebinding. Replacement during a call has a compiled-only
expected-value fixture because legacy parsed words may borrow obsolete
namespace entry addresses.

Verified captured loops and early returns share the ordinary stack
control machinery; test warm mutation, zero trips, nested loops, and
return from counted loops. The complete warm brace bracket tier bypasses
only the temporary singleton target wrapper; native brace context,
valence/argument merge and frame preflight remain authoritative. Warm
projected-brace hit, error and recovery checks enforce actual dispatch.
The dispatch benchmark includes warmed full/projected brace calls on
scalar and array inputs.
