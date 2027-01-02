# Kona contributor and agent instructions

## Workflow

- Work against the requested branch (currently `misc_fixes`); check the
  starting commit and repository status before editing. Preserve existing
  user changes.
- Always work through multiple related development steps in one batch.
  Continue implementing and testing without stopping between steps or
  individual successful tests; fix failures and complete the batch before
  delivering the patch series. Stop early only for an actual blocker or
  when the user explicitly requests a pause.
- Keep fixes small and separate unrelated changes into individual commits.
  Deliver numbered `git format-patch` files that apply with `git am` to the
  stated base. Verify the patch series on a clean checkout. Do not push or
  change remote branches without explicit authorization for this repository.
- Preserve the existing K language semantics and the Linux, macOS and
  Windows/MinGW build paths, including 32-bit configurations. Prefer the
  project's existing C style and ownership conventions over general rewrites.

## Building and testing

- From the repository root, run `make clean && make -j all`.
- `make test` only builds the test executable. Run
  `./k_test </dev/null` to execute the regression suite. Confirm the printed
  summary has zero failures and ends in `OK`; the process exit code alone is
  not a sufficient check. Preserve the existing skipped-test policy.
- Run relevant expressions with the optimized executable (`./k -x 'expression'`),
  including cold and warm caches when changing execution or memory management.
- Record the compiler/platform, baseline failure, test summary and any
  unverified platforms. Do not suppress a failure or change an expected
  result merely to make a test pass.

## K objects and execution caches

- The allocator in `src/km.c` stores the reference count and pool lane in
  `K->_c`. Use `rc()`, `ci()`, `cd()` and existing constructors; do not
  manipulate the encoded count directly. The shared type-6 nil is special.
- Each owning list/dictionary/function slot must hold one reference. On
  replacement acquire the new reference before releasing the old one.
  `KSET` in `src/kx.c` performs this replacement. Distinguish borrowed
  references, ownership transfers and retained references; `kap` retains
  inserted K objects. Never compensate for a leak by deleting an unrelated
  reference.
- Parsed word code can borrow pointers to dictionary entries. Keep the
  owning dictionaries alive for as long as that code can use them; invalidate
  dependent cached words when replacing their environment. Function cloning
  and copying must preserve the intended ownership of captured values.
- The evaluator's parent, grandparent and enclosing-function globals are
  owning references. Lazy, process-lifetime built-in functions must not
  capture the first caller's local environment. Preserve caller context while
  initializing them. Check both cold and warm execution.
- Debug `krec` tracks individual allocated K objects in each test.
  Scripted verbs currently truncate this tracking around their persistent
  caches; a zero-leak summary is therefore not a proof of complete
  allocator correctness. For cache bugs also inspect cache contents and
  trace `ci`/`cd` pairs. Keep diagnostics enabled and do not weaken the
  checks to hide retained objects.

## Live debugger

- Interactive error recovery retains the actual C evaluator activation.
  A replacement value completes the failed operation without replaying
  executed statements. Never resume by rerunning the source.
- Every live monitor command evaluates in an isolated namespace snapshot
  with its own frame chain, trap/error and cancellation state. A nested
  monitor may resume or abort that command, but its Signal and cancellation
  must not escape into the parent monitor. Keep the parent activation and
  parser sources live until the child command returns. Do not recurse into
  the ordinary console line handler while an evaluator is suspended.
- Preserve the bounded monitor depth, one-level backslash unwind and
  default/word-mode PTY regression tests (`make test-debugger test-k2-user`).

## Binary files and mapped vectors

- Preserve the native packed binary file format used by `1:`, `2:`, and
  `5:`. Record headers can be unaligned after strings/symbols; access
  serialized headers via byte copies and copy unaligned vector records
  rather than casting them to in-memory K objects.
- File-backed K vectors have a reserved allocator lane. They own a reference
  to a private view, not a pool block. One view may back several vectors;
  unmap it only after the last mapped object is released. Growing a mapped
  vector must detach to heap storage, preserving other owners and the
  original file. Never infer mapping ownership from a page offset.
- Native character vectors contain exactly one trailing NUL outside their
  logical length. Preserve embedded NULs and append only the supplied bytes
  plus the terminator. Keep the Windows `MAP_PRIVATE` shim copy-on-write.
- Files must remain valid while mapped; do not truncate or overwrite files
  that still have live mappings. Filesystem changes made concurrently by
  other processes are not synchronized by the interpreter.
- The debug suite creates and removes an exclusively named test file and
  checks mapping ownership, file lengths, malformed input, and evaluation
  of mapped values. Preserve this coverage.

## Networking

- IPC sockets are TCP streams: never assume one recv corresponds to one
  header, body or message. Preserve wire endianness and cap each read at
  the remaining frame length. Keep outbound synchronous response state
  separate from the inbound select connection pool.
- The native IPC header uses 64-bit K integers even on 32-bit builds.
  Decode packed fields without unaligned loads, validate lengths/types
  before allocating, and reject malformed response envelopes.
- Execute network callbacks under the recursive evaluator mutex, restore
  connection context, and release all owned K references. Do not construct
  K source text from HTTP request lines; pass literal character vectors.
- Run `make test-network` (Python 3, loopback only) in addition to the
  interpreter suite when changing the network paths. Preserve the trusted
  IPC execution model; it is not an authenticated or encrypted service.

## Compiled functions

- K obtains its performance primarily from native array primitives, not
  scalar looping. The bytecode compiler exists to avoid reparsing and
  streamline execution/dispatch. Preserve the native vector, array and
  adverb implementations (including alternate optimized kernels). Do not
  scalarize an array operation, replace it with a bytecode loop, or assume
  that scalar-loop benchmark speedups represent typical K performance.
  Benchmark representative array expressions and report workload sizes.

- The type-7 brace function retains its source and legacy word cache. Its
  optional CACHE_IR slot owns an immutable program (or an independent
  literal memo as described below). The program contains an instruction vector,
  constant pool, global-name symbol vector, and global role/call-kind flags; nil means the compiler declined the body. The program
  contains frame slot indices, never addresses of mutable dictionary entries.
  Function clones/projections can retain the same program reference.
- Preserve right-to-left evaluation, conditional short-circuiting, native
  primitive semantics, error reporting, execution context and cancellation.
  Only compile constructs whose semantics are represented explicitly.
  If a body or runtime argument is unsupported, use the existing evaluator.
  Do not execute part of a body and then restart it through the fallback.
- Run the debug regression suite both normally and with KONA_NO_IR=1,
  plus `make test-compiled` for differential tests. The debug suite checks
  that warm calls still work after discarding the parsed-word cache and
  that compiled programs and their constants are released.
- A compiled frame uses the existing parameter-then-local slot layout.
  Validate its names and shape before execution. Track definite assignment
  across every incoming conditional path; never assume a local has been
  initialized simply because the cached dictionary contains an old value.
  Stores and expression stack entries own separate references, and
  augmented assignment preserves the evaluator's copy-on-write and error
  behavior. Release discarded statement results and unwind the value
  stack on errors without replaying already executed stores.


### General stack-machine redesign (2026-12-29)

The long-term compiler model is postfix function application, not a growing
catalogue of source-pattern-specific interpreters. K expressions generally
evaluate right to left, while statements execute left to right. Compile an
argument sequence once, then apply an evaluated callable. A callable can
be a primitive, a derived function, a projection, a brace function, a
foreign function, or a subject for indexing (list, vector, dictionary).
Do not scalarize native array operations; specialize primitive calls only
when their semantics and context are identical to the general application.

- Use the existing type-7 CODE and CONJ representations. A projection
  owns its underlying function and supplied arguments; its remaining
  valence is the number of unfilled positions. A projection hole is a
  NULL K pointer, not type-6 nil. Preserve repeated projection and
  late-bound target lookup using vf_ex/_ex0 rather than building another
  projection engine. Never store borrowed word/dictionary pointers in IR.
- Separate evaluating operands from application. An owning operand stack,
  frame slot loads, constant loads, global-name loads, list construction,
  APPLY n, and control transfer form the general model. Native primitive
  and self-recursion dispatch are optimizations. Keep bracket and
  juxtaposition application modes where the legacy context differs.
- Adverbs construct derived callable descriptors; use existing type-7
  word functions and dv_ex/bv_ex native kernels. Static primitive chains
  can be described by dispatch indices; dynamic chains must preserve
  callable identity, evaluation order and owning environment linkage.
- Treat assignment as amendment of a binding, not ordinary application to
  the current value. An explicit binding reference or slot operand
  resolves the destination at the actual write. Compile indexed paths as
  argument lists before the RHS, with nil for all-item selectors. Delegate
  mutation and COW to dot_tetradic_2; plain STORE/MODIFY can remain fast
  paths where equivalent. Do not equate return ':' with replacement ':'.
- Control flow is not eager application: conditionals, if/while/do, early
  return and error scopes require verified branches and unwinding.
- General bytecode must not contain activation pointers. Eventually use
  explicit owning activation/closure environments and common application
  interfaces for interpreted and compiled execution. Do not silently
  change Kona's legacy dynamic parent/grandparent capture behavior.
  Keep interpreter fallback before starting a body, never replay a
  partially executed body; a callee may continue on its own word path.
- Develop cohesive batches spanning several related forms, then run the
  full normal and KONA_NO_IR debug suites, cache-eviction assertions and
  differential tests in one qualification cycle. Deliver numbered
  git-am patches and a test log; the user independently applies/tests.
  Do not push. Record actual coverage, decisions and remaining gaps.

### Bytecode implementation and next stages

- Current tier: numeric monads/dyads, explicit and implicit arguments,
  projections, single parenthesized expressions, lazy conditionals, local
  assignment/augmented assignment, statement sequencing, and late-bound
  global numeric reads plus direct-context global stores/augmented stores,
  named bracket calls, full-arity _f recursion, if/while/do control
  statements, statement-boundary early return, and bracket indexing plus
  single-index local/direct-global replacement and augmented amendment.
  The instruction stream uses pairs of K integers; the first is a native
  dispatch-table index or an IR opcode, the second is a slot/index/target.
  Keep the existing 128-instruction, slot and compiler-depth limits.
- A waiting word list may use CACHE_IR as a temporary symbol vector of
  global source names. It is not a program: only a brace function owns
  compiled code. The compiler checks name-to-entry identity against the
  parsed word; never infer a constant from a global's current value.
- Resolve globals in the function's defining context before execution,
  with no namespace creation or diagnostic side effects. Keep only the
  symbol names in the immutable program. Resolved slots are borrowed for
  the current invocation only in call-free programs. A missing or
  incompatible global (even one in a nonselected arm) declines preflight
  without changing evaluator state;
  reparse rather than using a word cache with stale global entry pointers.
- Global store operands share the local slot encoding with an IR_MAX
  offset. Read the slot after evaluating the RHS, preserve assignment
  ownership and COW, and don't replay side effects after an error.
  Programs containing global writes currently reject qualified names,
  because replacing a namespace can invalidate other resolved slots.
  New/nil globals and nonnumeric values use the legacy evaluator.
- Bracket APPLY consumes an owning target and n argument positions,
  emitted right-to-left including HOLE for missing positions. Resolve
  local/global/computed targets after the argument expressions. Native
  primitive brackets retain their dispatch index (PRIMITIVE); SELF
  retains the full-arity recursion optimization. Global role flags
  distinguish data, bracket targets and callable adverb targets.
  A type-7 projection is an ordinary target. All call-bearing programs
  re-resolve globals, including store destinations, after arbitrary calls.
- Self-only recursion enters the same IR with a fresh heap activation
  (owning parameter/local slots and operand stack), not CACHE_TREE.
  Release every slot on all exits. Preserve the legacy 500 recursion
  limit (five in DEBUG). A recursive named call uses a separate function
  clone sharing IR; if the original has a plain frame, give its clone a
  fresh frame rather than accidentally capturing caller locals.
- Native bracket dispatch remains authoritative for projection, valence
  and legacy dynamic parent/environment linkage. The call bridge
  preserves evaluator stack counters, holds the live target and active
  frame across arbitrary callees, and has a conservative 128 nested-call
  limit. Unsupported callee bodies may execute via the interpreter;
  do not replay the caller. Compile computed bracket targets when their
  expression is supported; explicit holes share the native projection
  machinery. PREFIX handles two-word juxtaposition and prefix adverb
  chains on resolved local/global targets, including computed RHS.
  Ambiguous longer juxtaposition and capturing closure literals remain
  interpreted (see independent-literal tier below).
- Control statements use backward JUMP (while) or DO_ENTER/DO_NEXT
  (do), with a private owning integer counter on the operand stack for
  each active counted loop. Evaluate the count once; negative/zero counts
  skip the body. Preserve the native scalar-integer condition check.
  Every normal control-statement completion pushes nil. Only assignments
  definitely made during the test/count survive the zero-trip join.
- RETURN exits only the current activation, without setting the legacy
  global fer return flag. Unwind all remaining stack references, including
  nested loop counters; self callers must be able to continue. Only
  lower returns at statement boundaries or standalone conditional/control
  arms, never in primitive operands, tests, parenthesized expressions or
  bracket arguments. Definite-assignment joins exclude returning paths.
- irVerify checks operand height, pending assignment depth and error-scope
  depth at each reachable instruction and merge (including backedges).
  A normal exit owns exactly one result, while RETURN may discard active
  loop counters. Respect the legacy single-word control error rule:
  a following semicolon changes how fer==2 results escape the evaluator.
  Error scopes preserve this behavior without replay; cancellation remains
  checked on each instruction. Keep missing/truncated control bodies and
  other unsupported constructs on the word path.
- AMEND packs a local/direct-global slot and native operator. PATH
  collects the right-to-left index expressions into an uncollapsed
  list before the RHS, including nil selectors. Use dot_tetradic_2
  and native of() for the assignment result; preserve circular-reference
  and shared-list protections. The verifier consumes path and value
  and produces one result. Empty brackets and qualified writes remain
  interpreted. Plain STORE/MODIFY remain direct-binding optimizations.
- General application programs accept materialized nonnumeric arguments
  and callable targets (but not waiting type-7 words). LIST makes
  parenthesized lists; VERB and DERIVED build native type-7 primitive
  descriptors, including bounded static adverb chains. DERIVE captures
  a resolved/evaluated target in the descriptor's owning LOCALS entry,
  not a binding pointer; later rebinding cannot change it. Bracketed
  adverb chains build these descriptors and then APPLY. Empty bracket
  applications pass native nil (distinct from a list of holes).
  NATIVE delegates ordinary non-whitelisted primitives to ex2 with
  already evaluated operands and marks the body call-bearing. General
  data reads admit nonfunction objects; dynamically captured function
  values outside explicit application remain conservative. Numeric-only
  specialized bodies retain their existing entry policy.
- ADVERB1/ADVERB2 pack native primitive and adverb indices. Lower only
  a single adverb on the numeric/structural-verb whitelist: dyadic
  over/scan/each-pair with optional seed, explicit monadic each,
  dyadic each/each-right/each-left. Evaluate right before left and
  reuse dv_ex with a temporary word array (including native each
  context handling). The verifier checks the pair and stack effect.
  Accept source backslashes only when each lowers to scan/each-left;
  preserve debugger/system fallback. Own and release stack operands
  and partially constructed native adverb results on all error paths;
  never replay a caller after execution begins.
- Native structural primitives now lower directly: flip, enlist, join,
  grade up/down, group, take/reshape, floor, drop/cut. Their single
  adverbs reuse the same whitelist. Augmented stores retain the narrower
  existing whitelist. A standalone source underscore must lower to its
  native primitive; reserved/system names and unrecognized underscores
  still decline (the _f exception is unchanged).
- EACH_CHAIN encodes a primitive and up to five adverbs as checked
  byte-sized dispatch indices in a K integer, with at least two adverbs and
  outer each (e.g. +/' or +\' and nested each), or exactly +//, *//,
  ,// for the primitive over-all idioms. Unpack a short
  local array and call dv_ex once; retain native reduction and scan
  kernels and native convergence, not loops in bytecode. Only outer each
  performs the native grandparent context transition; double-over does not.
  The last roles entry now contains
  call-kind bits and a separate list-entry bit; mask the call-kind bits
  when deciding whether global slots can be borrowed.
- For programs with a primitive each chain, no calls and no stores,
  accept top-level general-list parameters as well as numeric data.
  Do not traverse or validate the contents before running: the native
  array primitives handle element types. Other programs retain the
  previous preflight. Programs with list input and stores/calls decline
  before execution, and remain eligible for numeric compiled calls.
- CALL_ADV1 historically paired with CALL_ADV2 to lower a single adverb on a named global brace
  function with direct, definitely initialized operands (parameter/local,
  numeric literal or numeric global). The target has its own global role;
  resolve it at runtime and retain it across native applications. Preflight
  declines a non-brace target. Numeric arguments remain the entry policy.
  Use ex2 on a private temporary word array of retained operand values,
  preserving its parent/grandparent/closure handling and dv_ex kernels.
  For an active parent whose word cache was absent on entry, retain only
  the logical word-cache presence and first-literal capture bit in the
  activation/program, not parsed word addresses. Never use that surrogate
  for a cold parent whose actual cache was subsequently invalidated.
  General PREFIX and staged infix forms cover computed RHS, local targets
  and bounded adverb chains. See the latest staged infix section below.
  Verify repeated callable application,
  dynamic rebinding, captured locals, projections and errors without
  replay, including with the outer word cache removed.
- Next: eliminate remaining argument-mode restrictions without changing
  legacy error/closure semantics; unify binding STORE/MODIFY/AMEND
  where native behavior permits; generalize dynamic juxtaposition,
  computed left operands and remaining derived-function forms, inline
  and nested functions/closures (explicit ownership), and top-level
  expression compilation.
  Do not claim complete language coverage until warmed IR execution
  and differential tests demonstrate it.
- For each stage extend testsIR with assertions that the function actually
  compiled and executes warm with CACHE_WD removed; a differential test
  alone could silently exercise fallback. Cover rebinding, errors,
  aliases, noneligible arguments, cold/warm caches, and reference release.
  Update doc/tests/compiled.md and this roadmap with actual coverage and
  remaining fallback cases. Deliver a numbered git-am patch and test log.

### Independent callable templates and single-index application

- LITERAL_CALLABLE refers to a private, unactivated type-7 brace template
  in the constant pool. Clone it at execution, so its CACHE_TREE, CACHE_WD
  and projection state never belong to the immutable outer program.
  Do not lower single-word brace returns or assignments as raw targets:
  ex2 performs additional parent/grandparent transitions there.
- The initial literal subset is deliberately independent: explicit or
  implicit parameters, numeric/primitive expressions, no free names,
  local bindings, nested literals, system names or control forms.
  Preserve fallback for dynamic capture (including earlier calls in a
  zero-argument parent). A literal's activation still uses the native
  application bridge, and its own body can compile or interpret normally.
  The first eligible literal activation parses its own body; subsequent
  independent instantiations share the memo described below.
- Use irTarget for named, computed and inline targets where applicable.
  Prefix accepts computed waiting expressions and independent literals;
  explicit infix adverbs accept independent literal or named targets
  with direct left operands. Keep arbitrary computed infix targets and left-side calls on words;
  straight-line computed left operands use the staged path below. Do not equate standalone brace-value semantics
  with raw bracket/prefix target semantics.
- Numeric vector APPLY with one evaluated non-hole index and no enclosing
  context uses at_verb directly: of(vector;enlist index) calls that same
  kernel and collapses the singleton outer list. Preserve scalar, vector,
  empty, nested-list and nil selectors, index errors and native kernels.
  Other targets, arities and projection holes use the existing bridge.
- Test independent inline bracket/prefix/adverb calls, partial application
  and computed prefix projections with CACHE_WD evicted, plus dynamic
  capture fallback, errors and reference release. Do not broaden closure
  support merely because basic arithmetic examples agree.

### Staged dyadic application and lazily shared nested programs

- Share dyadicContext between the legacy word evaluator and compiled
  dyadic application. For a computed left noun, evaluate the RHS and
  target, then PREP_INFIX establishes the target's native parent/frame
  context. Evaluate the left expression only after preparation.
  FINISH_INFIX establishes the left's native context and calls dv_ex
  directly, without repeating target preparation. The verifier protects
  the two suspended stack operands from consumption and requires exactly
  one computed result before finishing; errors unwind through the common
  owning-stack cleanup.
- Initially admit only straight-line noncalling left expressions (direct
  array primitives, constants, initialized slots/globals and list
  construction). A left expression that calls K code, stores, or branches
  stays on the word path, as does an arbitrary computed infix target.
  Named single-adverb specializations require direct operands; otherwise
  lower the computed RHS through the general native application bridge.
  Retain the specialized named-function role/preflight when eligible.
- The independent literal template now owns a one-element CACHE_IR memo
  cell. All native clones/projections of that template retain the cell,
  not one another. Only its first eligible normal-frame compilation
  publishes an immutable four-element program (or nil if unsupported).
  No captured slots, global names, cache trees or parsed words are
  published; a capture-context activation may parse independently.
  Ordinary brace functions retain their direct program slot; waiting
  words retain their temporary names vector. irProgramSlot distinguishes
  the two brace cache representations. The evaluator mutex serializes
  publication; the outer program's instructions and values are immutable
  except for this dedicated monotonic memo.
- Check independent escaped projections across separate top-level
  invocations, including a new projection after outer cache eviction:
  they share the memo and inner instruction vector while retaining
  distinct conjunctions; a warm inner call must leave CACHE_WD absent.
  Legacy enclosing-function context can require fallback within a
  multi-statement expression even for an independent literal. Do not
  override those rules merely to force memo reuse.
- Full captured environments, standalone brace-value lowering, arbitrary
  left-side calls, and top-level compilation remain future work.

### Calling left operands, terminal capturing values and lighter instances

- Extend PREP_INFIX/FINISH_INFIX to straight-line left expressions with
  supported bracket, prefix, native primitive and adverb applications.
  The suspended RHS/target are owning stack references, even if a left
  call rebinds the target's global. The verifier still forbids consuming
  those references, stores, control-flow edges and nested suspensions.
  Do not restore the pre-left parent context: the native word evaluator
  observes the transitions made by left-side calls. A callee can fall back
  without replaying the enclosing application.
- IR_CAPTURE is a terminal single-word brace value, distinct from a raw
  application target. The initial subset requires explicit inner parameters,
  a simple read-only expression, and free names verified against definitely
  initialized outer slots (excluding implicit x/y/z capture). The outer
  program owns an unactivated template, not an environment. Each execution
  instantiates a function and uses braceValueContext, shared with ex2,
  to create an owning native CACHE_TREE dictionary snapshot and perform
  exactly the legacy context transitions. No captured value is published
  in an independent-literal memo. Captured bodies still execute through
  the native word path; this is a first capture tier, not an independent
  lexical closure ABI or a change to legacy clone/projection capture rules.
- Independent memo instances now retain their immutable source and
  declaration dictionaries rather than deep-cloning them or allocating
  temporary empty Kv dictionaries. This is safe only for the compiler's
  independent-literal subset, whose declarations are complete before
  instantiation. Keep the conjunction, CACHE_TREE and CACHE_WD private.
  Capture-bearing templates continue to use normal cloning.
- Next: nested staged suspensions and branching left operands; general
  capture/environment representation and compilation of captured bodies,
  including raw targets/assignments/implicit enclosing names; further
  activation allocation reduction and top-level compilation.

### Captured body programs and nested staged conditionals

- A compiler-created terminal capturing function may own a two-element
  CACHE_IR layout memo [symbols; program], distinct from the ordinary
  four-element program and the one-element independent-literal memo.
  CACHE_TREE remains the owning native environment. The layout stores
  only the ordered interned symbols of that dictionary, never a borrowed
  entry pointer or captured value. Validate the entire layout and
  parameter prefix before using captured slots; the type/availability
  preflight checks every loaded captured slot and parameter. Decline
  before execution for mismatched layouts, nonnumeric values, native
  capture-context restrictions, or unsupported bodies.
- The captured body tier is read-only, global-free and call-free; capture
  names lower to ordinary indexed LOAD instructions, not frozen
  constants. The template retains at most one exact-layout memo: sibling
  instances with matching layouts share its immutable program, and
  different native capture shapes get their own memo. Never specialize a
  shared memo to the values or NULL entries of its first closure.
  Retain private CACHE_TREE/CONJ/CACHE_WD; no additional reference to the
  expandable tree is stored in the memo. The legacy kclone operation
  drops capture state, so it must also drop captured-layout memos rather
  than transfer a capture-specific program to a plain frame. The native
  projection/copy behavior is unchanged.
- IR verification represents a suspended operand region by its PREP
  instruction index plus one. The incoming state at that instruction
  gives its protected stack height and the enclosing PREP link. A second
  PREP is legal above the existing protected pair. FINISH requires
  exactly one result above its own pair and restores the enclosing
  verifier link. Forward JZ/JUMP edges may remain within the region;
  joins must agree on the precise preparation chain, and no branch or
  instruction may consume a protected operand. The runtime keeps the
  pair on the owning value stack, without extra context restoration.
  Stores, control loops, returns and non-forward edges in suspended
  regions remain unsupported.
- Test nested suspension, branch-dependent suspension, short-circuit
  call effects and trapped nested errors followed by successful warm
  calls. Check captured body slot execution, sibling memo reuse with
  words absent, layout replacement/recovery, numeric vectors, native
  clone behavior, and final reference release. General capturing
  literals, mutable/calling captured bodies, independent activation
  allocation and top-level compilation remain future work.

### Captured calls, amendments and snapshot construction

- Distinguish IR_TARGET_LOAD from IR_LOAD for frame-resident application
  targets. The captured preflight permits numeric targets or materialized
  type-7 callables in target-only slots. Data loads and parameters still
  require numeric values. A captured body may use explicit bracket APPLY
  (no holes), or direct numeric STORE/MODIFY in a call-free body. The
  captured tier has no global names, mixed call/store programs, derived
  callable creation, or new local declarations. Unsupported inner bodies
  decline independently of the outer terminal capture.
- Call-bearing activations keep owning references to individual frame
  entries until the operand stack unwinds. Retaining an expandable
  dictionary container alone does not keep its address valid across
  native calls that can enlarge or replace it. Call-free activations
  retain the container as before. Programs and layout memos own no
  entries or captured values.
- braceEnvironment constructs the final private native dictionary
  directly: copy each declaration/captured entry with the same kcopy
  semantics as dictionary unmake, retaining the original order and
  implicit enclosing-parameter mode. Avoid building two intermediate
  lists, joining them, then allocating a second set of entries. Do not
  turn the environment into a shared mutable dictionary or change the
  legacy function-copy behavior.
- Warm-cache tests verify captured callable and vector targets, bracket
  error recovery, and independent mutable slots with a shared program.
  Standalone nonterminal capture values, raw capture targets, capture
  bodies mixing arbitrary calls and stores, broader captured types,
  further activation allocation reduction and top-level compilation
  remain future work.

### Nonterminal captures, mixed captured bodies and lighter templates

- Distinguish terminal IR_CAPTURE from IR_CAPTURE_BREAK. The latter uses
  the native separator-specific join/linkage shared with ex2; it is not
  the terminal snapshot transition. Admit explicit-parameter capture
  literals as top-level single-word statements or direct local assignment
  RHSs. IR_NEXT performs the native statement-boundary parent restoration
  before releasing the discarded result. Explicit native word-cache
  invalidation also disables the active parent's evicted-word surrogate.
- Admit direct raw bracket and unadorned prefix capture targets using
  the existing application bridge. Do not apply a standalone capture
  transition early or attach a layout before the native call establishes
  its environment. Raw target bodies may still use the word evaluator.
  Arbitrary capture values in operands, conditional arms, return operands,
  implicit enclosing parameters and captured raw adverb targets remain
  conservative.
- The captured-frame whitelist now admits direct STORE/MODIFY together
  with explicit bracket APPLY. Entry ownership across native calls,
  runtime slot checks, exact layout validation, error unwinding and the
  numeric data/parameter preflight remain required. Do not replay a failed
  assignment RHS. New inner declarations, global references, holes and
  broader captured application forms remain unsupported.
- Instantiate private compiler literal templates directly by retaining
  immutable CODE/PARAMS/LOCALS for both independent and capture-bearing
  instances. CONJ, CACHE_TREE and CACHE_WD remain private. Capture layout
  memos are attached only after actual capture, and ordinary kclone
  still discards capture-specific state. This saves allocation/copying
  during instantiation, not native array processing.
- Next: attach a reusable exact-layout memo to raw capturing applications
  only after native linkage is established; extend supported closures
  and activation layouts; begin top-level expression compilation with
  an explicit eligibility/ownership and error-context design. Avoid a
  synthetic brace wrapper that changes top-level assignment or namespace
  semantics.

### Raw capture memos, conditional/array bodies, and direct native joins

- A compiler-instantiated raw capturing callable temporarily owns its
  unactivated template in CACHE_IR (a type-7 value, not a bytecode
  program). Consume that reference exactly once at vf_ex entry after
  native parent linkage has established the actual dictionary. A
  projection or general kclone drops the pending reference, along
  with native capture state. The template owns no runtime instance.
- Attach the existing two-slot exact-layout memo only for a valid
  captured frame, never for a substituted otree or disabled IR.
  A matching layout reuses the template's program without parsing;
  a different layout uses a private memo and cannot overwrite the
  template's published program. An absent native capture uses the
  ordinary entry/fallback path. Preserve the native context before
  checking eligibility; do not force a capture for direct vf_ex calls.
- Lower raw explicit-parameter capture targets only for complete
  applications: a bracket call must have the declared arity and no
  holes, and an unadorned prefix call must have arity one. A raw
  capturing projection is not interchangeable with a projection of
  an already evaluated target. Keep partial raw applications on words.
- Broaden captured-layout bytecode to native primitive adverbs and
  each chains, conditional branches and their error scopes, and holes
  in explicit bracket applications of existing captured targets.
  Preserve the verifier and the native projection path. A general
  bracket-bearing body can use materialized nonfunction data in LOAD
  and callable/indexable TARGET_LOAD; pure each chains can load lists.
  STORE/MODIFY destinations still require numeric values on entry.
  Captured functions as ordinary data operands, global references,
  new inner declarations and general staged callable adverbs are
  conservative. Nested literal scan characters are accounted for by
  the parent compiler but validated independently when compiling the
  literal body; do not treat debugger backslashes as native scans.
- Djoin allocates the final dictionary once. Its left entries use
  kcopy (the former unmake semantics); the right entries retain data
  and clone function values exactly as before. Preserve order,
  duplicate names, private entries and distinct terminal snapshot
  semantics. Test both interpreter and bytecode paths.
- Next: begin top-level compilation with an explicit one-shot program
  entry for the already parsed word expression, separating local
  frame accesses from namespace bindings. Preserve the top-level
  entry's output/error/assignment state and never synthesize an
  enclosing brace or attempt to cache mutable global pointers.
  Broaden capture environments (including inner locals and implicit
  params) only with dedicated native-context regression coverage.

### One-shot top-level bytecode entry

- Route explicit source entry (X/KX and interactive/script lines) through
  exTop. Only an idle evaluator may use wdTop to collect namespace-name
  metadata. Keep debugger stepping, private dictionary text evaluation,
  nested evaluations and function word fallback on their existing paths.
  The waiting word list supplies the defining namespace, not a synthetic
  brace or local frame. Failed parsing must not increment nfam.
- Compile a single statement using the existing builder/verifier and a
  zero-slot frame. Admit native array primitives/adverbs, parenthesized
  lists, namespace loads, simple direct namespace STORE and numeric
  MODIFY, and a single final bracket or plain prefix application (or
  whitelisted primitive bracket). A simple destination can start as nil;
  a numeric amendment requires numeric data. Resolve names against the
  parsed entries and validate current bindings before execution. No
  mutable global addresses survive the one-shot program.
- Use the native top-level fam rule, statement depth, terminal single-word
  brace transition and exFinish. Once bytecode starts, return its result
  or error; never retry the statement. Preserve copy-on-write and the
  native assignment failure convention. No multi-statement program,
  arbitrary dynamic call sequence, call plus store, indexed/qualified
  assignment, control form, raw capturing literal or system command in
  this initial tier. Unsupported cases stay on the original words.
- Top-level programs are ephemeral; unlike cached brace programs they
  do not yet avoid parsing or amortize compilation. Measure array-sized
  workloads rather than asserting a speedup. Next: reduce one-shot
  build/materialization cost; broaden statement sequencing and general
  assignments/applications with explicit error and context coverage.

### Top-level sequences, controls and data amendments

- Use irSequence with returns disabled to lower a whole source entry,
  verifying all statements and branches before starting it. The extended
  IR_TOP_DATA tier accepts numeric scalar/vector and nil constants and
  namespace bindings on entry (including parser-created nil destinations).
  Lists constructed by the program are allowed, but do not assume an
  arbitrary pre-existing nested object is free of callables. No function
  literal, dynamic callable, system verb, qualified write or raw return.
- Conditional, if, while and do use the existing verified branches,
  counted-loop counters, error scopes and statement cleanup. Do not retry
  any statement after a failed execution, including a failed loop body or
  indexed RHS. Keep the native top-level fam rule and final cleanup.
- Full explicit bracket applications in this tier are data indexing;
  allow them in expressions, indices, RHSs and loop tests. Exclude holes,
  empty bracket applications, prefix calls and primitive projections.
  The existing APPLY bridge retains conservative global re-resolution.
  Dyadic ! can construct dictionaries even from numeric vectors, so
  reject it in this tier (also under adverbs or as an amendment verb).
  This preserves the closed numeric/nil/list data domain; arbitrary
  callable applications still use the old single-final-application tier
  or native words. No data-domain check traverses array contents.
- Indexed replacement and numeric dyadic amendment use the already
  evaluated native path and RHS, including empty paths and multiple
  indices. Preserve COW and native errors. Numeric whole-binding MODIFY
  remains fast; if a prior statement changed that binding to a nonnumeric
  constructed value, use irAmend on the evaluated RHS and empty path,
  not a body restart. The helper also serves the existing IR_AMEND.
- Test explicit dispatch, new nil destinations, control loop errors and
  no replay, copy-on-write, data indexing combined with mutation, and
  fallback on callable/pre-existing nested/namespace-producing operands.
  Next: broaden mixed call/store and callable top-level sequencing with
  explicit native statement context, and reduce one-shot allocation cost.

### Mixed top-level statements, callable controls and projections

- Top-level entries admit explicit bracket and prefix calls, primitive
  bracket applications, and their combination with direct/augmented/
  indexed namespace mutation. All statements are lowered before execution.
  Preserve single-word terminal and separator context for statements and
  assignment RHSs, top-level statement-boundary enclosing-context cleanup,
  and error unwinding. The native bridge owns evaluated operands and uses
  late-bound targets. Native callees may interpret independently; never
  replay a caller.
- The same general data/application tier now covers conditional, if,
  while and do expressions and statements. Conditions and selected arms
  use the native ex1 single-word context rule; nested loop-body statement
  separators and terminal body results restore the native parent link
  without resetting the enclosing top-level context early. Test
  short-circuiting, zero-trip loops, nested controls, call errors in
  conditions/bodies, and exactly-once effects.
- Admit materialized character/symbol arrays, lists and dictionaries.
  Dictionary construction, indexing and amendment use the original
  kernels, including in controls. Use native whole-value amendment for
  nonnumeric general operands. User callables are admitted at entry in
  application-target bindings (including the named adverb role).
- Explicit bracket projection holes push NULL, not K nil. Use
  IR_APPLY/IR_PRIMITIVE and the native application bridge for both
  ordinary calls and projections, including repeated projection. Admit
  IR_DERIVED/IR_DERIVE and native named/prefix/infix adverb applications,
  including staged left operand evaluation where already supported by
  the verifier. Derived descriptors retain the evaluated target when its
  name is rebound later. Apply the native ex1 single-word context rule
  when lowering bracket/parenthesized arguments; holes remain NULL.
  Raw brace literals at top-level ex1 value boundaries or direct call
  targets borrow the parser-owned K7 object (IR_TOP_LITERAL); each use
  retains it, and escaped values retain their own reference. Do not
  instantiate reusable brace templates or share a top-level cache.
  Standalone ordinary primitive descriptors and named callable values
  are eligible at ex1 value boundaries, not arbitrary operands of
  direct primitives: raw verb pieces can form compositions. A separate
  global role permits callable-valued reads and replacement without
  weakening direct-data preflight. Empty brackets use native K nil
  rather than a list containing a NULL projection hole. Explicit
  ordinary primitive bracket calls admit native special valences, and
  ordinary monadic/dyadic amendments reuse the existing amendment
  machinery. Do not introduce separate projection or adverb engines.
- Qualified top-level writes may now combine independent/sibling paths,
  relative and absolute aliases, attributes, and native calls. Check
  explicit ancestor/descendant overlap using parser-resolved slot identity,
  not textual prefixes. Overlapping explicit source paths remain on words;
  independent qualified writes are eligible in reusable noncaptured
  brace bodies (IR_LIVE_WRITES). Such programs retain names only and
  re-resolve bindings after calls, including native global amendments.
  Re-resolve every top-level and dynamic function binding by symbol at use. If a call replaces
  a destination namespace, use its current live entry after the RHS;
  a missing entry fails without replay or dereferencing the old parser
  pointer. For a native amendment, retain the selected entry for the
  duration of that operation only (not its containing namespace).
- IR_COMPOSE implements short verb-ending ex1 pieces with
  native type-7 descriptors. Encode raw dispatch indices and a sentinel
  for each evaluated noun, evaluate nouns right to left, and retain them
  in owned local entries in native order. Do not treat raw verb words in
  arbitrary ex2 operands as evaluated functions. IR_COMPOSE_LONG uses
  inline IR_COMPOSE_WORD payloads beyond six words, bounded by IR_MAX.
  Verify each raw index, count nouns, skip payload on fallthrough and
  reject branch entry into it. Allocate the descriptor LOCALS once.
  Reusable ordinary brace bodies can compose initialized slots and
  globals, keeping short derived/literal templates on their existing
  path. Special/system forms and unhandled raw literals stay on words.
- Unbracketed ordinary native verbs use IR_NATIVE_STAGED with ex2
  staging at top level and in ordinary reusable bodies: perform the single-word RHS context transition before
  evaluation of the left word, then native dyadic context and dv_ex
  (including the existing dot/each special case). Do not reconstruct
  an ex2 call that repeats a callable RHS's transition. Keep the existing
  direct array primitive path for ordinary data, including the staged
  count, type, enlist, join and take paths when operands are not
  callables. Keep arbitrary callable operands of other fast paths
  conservative. Private dictionary text
  evaluation remains on its own evaluator, not exTop.
- The transient top-level program uses the verified builder arrays and
  borrows constants from the live parsed expression. Cached brace
  programs retain the original owning four-K representation; both
  execute the same IRProgram view. No K program, code vector, pools or
  role vector need allocation for an eligible top-level entry.
- Top-level expressions are one-shot: compile, verify, execute, discard.
  The former thread-local instruction-shape verification memo has been
  removed. Do not introduce caches for top-level source or bytecode;
  only reusable function bodies and their existing literal/layout memos
  retain compiled programs. Focus on compilation coverage and streamlined
  native array dispatch, not caching one-shot expressions.
- Next: remaining arbitrary callable operands, explicit overlapping
  namespace changes, callable-valued qualified destinations, system
  forms and general closure support. Do not retain native parser
  pointers in cached bytecode or broaden captured-layout eligibility
  without preserving its context and ownership invariants.

### K idiom compatibility

- Keep `doc/MANUAL.md` aligned with built-in help and implementation; run
  `make test-manual` to verify its marked examples in both evaluator modes.
- Run `make test-compat` when changing the compiler, parser, adverbs,
  array primitives or call context. This is a deterministic expected-value
  suite in both engines, separate from the historical K2/K3 screening
  archive. Consult doc/tests/idioms.md before changing dialect behavior.
  The combined gate includes K2 manual suites and oracle self-tests;
  keep separately labeled Kona dialect contracts and historical K2
  oracles. Use the shared isolated process helper; do not compare only
  the two engines or accept missing output as a successful value.
- In ex2-style lowering, raw leading verb words are monads/composition
  pieces, not left noun operands of a dyadic adverb. Pure unseeded join
  reduction on lists uses native array kernels. Preserve index-at-depth
  juxtaposition versus first-axis @ indexing.
- Before replacing a function's CACHE_TREE during native call linkage,
  invalidate CACHE_WD, which can borrow old dictionary-entry addresses
  even if the body begins with raw verbs. Retain immutable IR and validate
  its layout on entry; exercise repeated nested calls in both modes.

- The second-pass historical survey records one review per observation in
  tests/idiom-audit.csv; unresolved rows are not proposed language changes.
  Dynamic evaluation creates bindings in the current namespace, but the
  outer parser resolves bare names before execution. Preserve deferred
  lookup through dot on text or symbol and visibility in subsequent
  source entries. Do not execute statements during parsing to make #98
  pass. The idiom gate checks both the diagnostic and separate-line
  success.

### General named adverbs and seeded nested primitive chains

- Select the numeric monadic CALL_ADV1 specialization only if the
  global's currently resolved value is a brace function and the existing
  direct-operand and adverb restrictions hold. Other prefix targets use
  IR_PREFIX. Dyadic callable adverbs always use the staged pair:
  IR_PREP_INFIX / IR_FINISH_INFIX. Resolve a target at use, never capture
  its address or require a brace-only global for a computed callable.
- Use irNativeRight (including its single-word context transition)
  before resolving the target, prepare the target context, then evaluate
  the raw left noun. Accept waiting-word targets (projections,
  compositions, callable-returning applications) and materialized
  nonnumeric/callable operands. Preserve the staged stack ownership
  checks and existing runtime frame/context guards. Do not replay a
  failing partially evaluated application. The obsolete reconstructed
  dyadic IR_INFIX and IR_CALL_ADV2 bridges are removed.
- IR_SEEDED_CHAIN handles a raw whitelisted dyadic primitive followed
  by over or scan and one to four outer eachs (six dispatch indices
  maximum). Stage the RHS single-word context before evaluating the
  left word; then perform dyadicContext(left) and call dv_ex with the
  raw dispatch chain. The native nested seed behavior is authoritative:
  two outer eachs are not necessarily recursive seeded reductions.
  Do not construct a derived-function object, scalarize arrays or
  perform the monadic outer-each grandparent transition. The verifier
  checks the whole chain and consumes two owned operands, producing
  one result. Captured-layout and other chain forms remain conservative.
- The third-pass idiom audit documents all 12 former investigation rows
  with deterministic tests for the explicit adaptations. Preserve
  integer division and the existing SVD relative cutoff; when the
  design is underdetermined sum only over actual RHS observations,
  not padded SVD rows. No historical oracle was changed.

### Captured paths and native word dispatch

- Exact-layout captured bytecode accepts verified AMEND, PATH and
  EMPTY_PATH and staged native prefix/infix, primitive brackets, derived
  descriptors and seeded primitive chains. Resolve the destination only
  after evaluating the path and RHS; omitted path selectors are nil,
  not projection holes. Preflight checks each referenced destination
  and target; direct STORE/MODIFY still require numeric entry values.
  Native amendments and callable bridges pin individual entries over
  calls, not the expandable dictionary or a cached activation pointer.
- Detaching a shared list/dictionary in dot_ref must also refresh the
  local borrowed value used for recursive descent. Otherwise a nested
  amendment writes into the old shared object instead of its new slot.
  Test a retained result, a second warm call and private sibling capture
  slots even when both instances share the same exact-layout program.
- A materialized type-7 word function ending in a whitelisted array verb
  can enter vf_ex directly from IR when arguments have no holes and
  special enclosing, projection, error and debugger state is absent.
  The full native bridge remains authoritative for adverbs, explicit-hole
  projections and brace linkage. Reuse an already computed valence only
  when the target is unchanged; do not cache valence in descriptors.
- Captured globals, new inner declarations, nested capture literals,
  arbitrary composition construction in a captured frame and ambiguous
  multiword prefix targets retain fallback. Extend those separately with
  exact-layout, native-context and cache-eviction tests.

### Nested captures and allocation-free numeric word dispatch

- The capture-literal name recognizer accepts nested explicit-parameter
  braces with bounded name scopes. It checks eligibility only: native
  braceValueContext, braceBreakContext and raw application still establish
  the actual environment; no new lexical-capture semantics are introduced.
  Verify exact-layout memos for both levels and independent snapshots
  after invoking a sibling. Raw nested calls must reuse the inner memo
  after evicting the outer word cache.
- Admit short and long verified compositions, nested capture and raw
  callable creation instructions in captured bodies. Composition nouns
  retain evaluated values in native descriptor entries, never borrowed
  activation pointers. New inner declarations and captured globals remain
  conservative: native terminal/assigned/raw contexts can differ when a
  literal has LOCALS, so do not implicitly merge declarations into a
  captured tree.
- For a complete single-argument IR application of a materialized word
  descriptor, recognize a two-position arithmetic primitive projection
  with one hole, or a chain of bound numeric nouns and arithmetic dyads
  (+, -, *, %). Validate the whole descriptor and context before any
  kernel executes. The existing native array kernels take whole arrays;
  no shell verbs, adverbs, partial projections or callable operands enter
  the fast path. Own both operands through the stack/target, preserve
  diagnostic records and interrupt checks, and never retry a kernel error.
  Other forms retain the native bridge.
- Benchmark dispatch separately from array cost using
  tests/word_dispatch_bench.py (POSIX Python). Compare CPU and wall time,
  alternating executable order and validating checksums. Array workloads
  can be memory-bandwidth/allocator dominated; do not infer scalar-loop
  gains imply array-kernel speedups.

### Captured slot requirements and independent local declarations

- Captured program role metadata follows the global-role vector and flags:
  one mask per exact-layout slot (read, target, direct write, path).
  Build it from verified operations, reject out-of-layout indices and
  check the intersection of all required roles at activation. Unreferenced
  captured entries still need not have values. Never retain slot addresses
  or values in this metadata. Ordinary program metadata is unchanged.
- An explicit-parameter nested literal whose body mentions only its own
  parameters and parser-declared locals can share the independent one-slot
  program memo. Raw applications and terminal brace values use native
  linkage; assignment/separator literals with declarations remain
  conservative. Each instance creates its own frame entries. Shared
  programs require an actual plain layout and no globals. Do not treat
  an inner declaration as permission to capture free outer names.
- Extend allocation-free numeric dispatch to exact-arity primitive
  brackets, single-verb dyads, mixed numeric monads/bound dyads, and
  numeric min/max/comparison projections. Validate the entire word
  descriptor and complete argument positions before entering a kernel.
  Native special contexts, holes and nonnumeric inputs remain on the
  general bridge. A kernel error is never retried. Preserve the existing
  native merge for partial brace applications; complete unprojected
  calls can bind entries directly.

### Captured global bindings, controls and warm brace applications

- Capture-template eligibility may recognize existing bare or qualified
  namespace names and the bracketed if/while/do grammar tokens. It does
  not classify actual operands or create namespace entries. Exact native
  frame layout and parser-resolved global-name metadata still determine
  actual local slots and global references.
- Captured programs can read late-bound globals, invoke named global
  callables/adverbs, and augment numeric global bindings. A global
  MODIFY uses the separate global role vector, not captured slot
  requirements. Mark captured global mutation call-bearing; an operand
  type change may need the native amendment bridge. Re-resolve globals
  after calls and retain only the selected entry for native amendment.
  Existing explicit overlapping qualified-path checks still apply.
  General captured global replacement/indexed writes and new inner local
  declarations retain fallback.
- Admit verified counted and conditional loops, backward branches and
  statement-boundary returns for captured frames. The native control
  behavior and stack unwinding are unchanged. Test private sibling
  capture slots, zero/negative counts, nested loops, and early returns.
- A complete positive-valence bracket call to a warm materialized brace
  (including a projection) may skip the singleton target list in _ex0.
  Run braceValueContext first, retain the native enclosing-function
  selection and ownership rules, and enter vfKnown with the computed
  valence. Do not bypass normal argument merge, frame validation,
  error handling, recursion, or context checks. Cold targets, holes,
  partial applications and special linkage remain on the native bridge.


### Each-parallel extension

- Unary `':` maps with ordinary each result shape and retains the original
  dyadic each-pair semantics, including nested and seeded forms. Signed
  subtask counts are configured by `-s N` and `\s N`; zero is serial,
  and negative process counts are unavailable on Windows.
- Keep verified numeric IR/native kernels as the cheap parallel tier.
  General thread jobs install a TLS interpreter context with private
  namespace binding/attribute slots, input slots, lexical contexts, mutable
  callable state and remapped borrowed word slots. Never expose mutable
  parent slots or activation caches to workers. Classify and publish
  ordinary atoms/vectors and function/dictionary-free list graphs once per
  batch, along with immutable brace text and verified plain-data IR.
  Mapped vectors are sampled once into a shared heap payload. Keep
  dictionaries/entries, projection containers and mutable compiler
  publication memo slots private, even if they contain only ordinary data.
- Mark all shared graph nodes before publishing jobs. Shared counts use
  atomic updates (or a pool lock fallback); private counts use ordinary
  arithmetic. A published child can have rc==1 if the shared container
  owns its sole reference: never infer writability from rc alone; use
  kWritable/kReadOnly in mutating/reuse paths. The publication bit stays
  set after join as long as that object exists: an aliased returned list
  can still hold its child's only reference. Copy published lists along
  the changed amendment path, not their untouched descendants. Append
  detaches the published object and retains old storage until its source
  bytes are consumed; never memcpy a concurrently changing refcount word.
  Do not read an object after releasing a nonfinal reference.
- Positive each-parallel uses a lazy persistent pool under the existing
  evaluation gate. Publish jobs only after all required threads exist;
  wait for every job's cleanup before disabling the parallel allocator.
  Idle workers must retain no K objects or borrowed pointers. Clear TLS
  parser/evaluator/regex/hash state and reseed each general job; thread
  lifetime is not chunk lifetime. Shrinking `\s` retires surplus threads;
  zero/process mode and normal shutdown retire the pool. Nested jobs
  remain serial. Debug tests count physical starts separately from jobs.
- Worker-local allocator lanes refill from and return to the central pool
  in batches; release-build private allocation takes no central lock.
  Persistent workers may retain bounded raw free blocks per lane, not K
  objects; merge accounting on every leave and drain caches on retirement.
  Standalone/nonpersistent threads must use the draining leave API.
  DEBUG retains its global tracking gate. Protect interning and complete
  symbol scratch-mark operations with the symbol lock (always acquire it
  before the allocator lock); immutable symbol names/hashes are safe.
- General-worker global changes stay within their contiguous chunk, and
  nested parallel calls run serially inside that context. Reject foreign
  calls, external I/O, backslash commands, tracing, process/environment
  changes and workspace statistics before touching external state.
  Only ordinary data results may escape a general worker; functions may
  be invoked/created there but must not escape with borrowed slots.
- Never retry a failed snapshot or execution on the parent. Keep the
  console/timer/IPC evaluation gate held while workers are live.
  The private certification compiler may run even when ordinary IR
  dispatch is disabled. See doc/EACH-PARALLEL.md for the precise semantics.
- Process jobs inherit a snapshot and return only native serialized data
  from contiguous ranges through private temporary files. Reap all child
  PIDs on every exit and preserve input order, ordinary demotion and the
  parent namespace. Child effects are not merged; nested process jobs
  run serially. Process mode is not a general fork-safe FFI environment.
- Run the debug suite both ways; its worker-count assertions verify real
  dispatches and physical thread reuse rather than just equality with serial
  output. Also run `make test-parallel` for CLI, optimized allocator/symbol
  concurrency stress, and POSIX console/process coverage.

- Worker allocations can cross the join boundary without copying; free
  them on the receiving thread. Merge accounting at join, with a conservative
  peak-memory bound. Do not query global memory statistics mid-batch.

- General each-parallel preparation uses a versioned, pointer-free common
  binding layout with live per-batch validation and refreshed payloads/slot
  addresses. Do not rely on a namespace pointer, mutation hook or hash
  alone for cache validity. Preserve the clone order, alias mapping, and
  private-slot/IR/raw word rules in bindingVisit. Common and per-chunk
  recipes use indexed relocations; resolve outside-slot anchors only
  after planning the chunk input, including callable input. Seal worker
  recipes and clear parent private source/slot addresses before launch.
  Large views instantiate in worker allocator lanes, small views on the
  coordinator. Reserve shared common-edge ownership before launch; every
  worker must either transfer its reservations to initialized slots or
  return them on failure. The readiness rendezvous prevents evaluation
  if any shell allocation failed. Reusable per-chunk records and word
  buffers must contain no live references after join. Never recycle K
  entries that can escape inside an ordinary result dictionary. Test
  shape changes, same-shape rebinds, namespace replacement, attributes,
  captured callables and retained dictionaries across warm batches.

- Lazy worker binding candidates are pointer-free and versioned with the
  common graph topology, not the current payloads. Only exclusive
  contiguous brace graphs without raw words are deferred. Count all
  common owning references and check every live chunk input, anchor
  and raw-word target; a pin on a directory or its owner excludes all
  descendants. Keep real entry/name/attribute shells and order. The
  private NULL value slot is legal only until its first EVP lookup.
  denameDirectory is for internal parser namespace traversal only;
  denameD/denameS and irGlobalPath must complete lazy directories before
  returning them as K values. Track the owning directory slot across
  dictionary growth, not its old K pointer. Whole-directory exposure
  completes all deferred bindings before ordinary dictionary operations.
  Never bulk-reserve lazy shared edges; acquire them only when their
  graph is wired. Treat deferred allocation failure as an unretryable
  batch error, even if trapped inside K. Clear borrowed slot indices
  before releasing the namespace and test actual deferral, live input
  pins, nested growth/exposure, same-shape rebinds and failure recovery.

### Reactive globals

- Keep `..d` and `..t` as ordinary entry attributes. Never evaluate them
  during parse-time name resolution. Track dirty formulas by live entry and
  absolute input names, without retaining K values or changing the entry or
  binary format. Forget records on entry destruction. Evaluate callbacks in
  the owner's directory and restore caller parser/activation state.
- Keep the amendment bridge authoritative for notifications; verify same-value
  writes, dependency chains, overrides, cycles and namespace context.
  Trigger errors do not roll back a completed specification. Formula result
  installation never invokes triggers; an already-active trigger is
  suppressed on self-specification. Permit explicit self-writes of a
  running formula without invoking its trigger, not recursive reads or
  ancestor replacement. `\i` walks
  live attributes; named inspection uses lexical references, not executing
  formulas or confusing runtime/transitive edges with direct references.
- Preserve compiler and independent parallel fast paths when possible.
  General thread snapshots must not claim reactive semantics until their
  private dependency cache is faithfully transferred. See doc/REACTIVE.md.

### Persistent scripts

- Keep `\\kr` non-executing: compile entries against a private namespace,
  record name-creation policies and relocate at load time. Do not retain
  parser addresses or capture live globals. Preserve the source-only and
  preflight fallback paths; never replay an executed IR entry.
- Validate the entire .kr artifact (including all operand bounds and
  stack/control flow) before executing any record. Maintain the format
  version and dispatch ABI hash; do not extend the opcode whitelist
  without an equivalent validation rule. Do not alter native K data
  serialization to implement this separate format.
- Publish a complete artifact atomically. Explicit .k bypasses .kr;
  extensionless load prefers .kr even if the source is newer. Document
  any newly compiled or fallback constructs in doc/KR.md. Run make test-kr
  in addition to the normal debug, compiled, idiom, parallel and reactive
  regressions.

- .kr V2 writes canonical bounded varints and pools exact typed data and
  symbol definitions. Keep V1 readable. Validate the unique data trees
  before using any native references; don't rewalk a shared nested data
  tree per instruction. Materialize the native program directly.
- A record definition may be referenced repeatedly only without mutable
  brace templates. Keep brace context, declaration and memo identity
  private; share only immutable constants with normal ci/cd and COW.
  Never memoize execution or resolved global slots. Validate every
  definition and occurrence before starting evaluation; bound every
  length, count, operand and reference. Benchmark repeated and distinct
  entries and native array workloads against the previous format.

### Reshape validation

- Validate all shape components before allocating rows. Permit at most one
  -1, no other negative dimensions; infer only an integral extent from the
  logical right count. An explicit zero plus -1 is ambiguous; infer zero
  for an empty right argument with otherwise positive axes. Preserve Kona's
  prototype fill for explicit positive shapes and negative scalar take.
- Check reachable prefix/aggregate sizes before multiplication, keep the
  per-axis limit, and bound recursive construction depth. A zero extent
  ends construction but trailing dimension syntax must still be valid.
  Never take the signed absolute value of integer null. Release partially
  allocated rows on error.

### Optional desktop GUI

- FLTK is the selected toolkit to minimize development/maintenance cost.
  Keep `k`, `make all` and the embedding library headless. Only `kgui`
  compiles the desktop dollar hook, C bridge and C++ frontend.
- Keep the K-tree authoritative. Views hold read-only owned snapshots;
  release their payloads before writes or evaluation, resolve stable
  absolute paths at use, and use native amendment and reactive callbacks.
  Never mutate vector storage in a widget or retain a borrowed entry slot.
- Drive redraws and `.m.ts` from the FLTK thread; no unconditional frame
  loop or background GUI evaluator. Queue show requests and rebuild
  controls after the originating callback returns. Never invalidate
  unrelated active edits on refresh; discard conflicts explicitly.
- FLTK's own table geometry scales with its row count. The desktop grid
  must expose a bounded viewport with an independent absolute scroll
  position and a single reusable editor. Do not create per-element
  widgets or copy whole vectors to render a cell.
- See doc/GUI.md for the current tier and limitations. Run `make test-gui`
  in both evaluator modes (the target does both) and the FLTK
  construction self-test; qualify actual interactive behavior separately.
- Embed forms recursively using immediate child paths and alternating
  vertical/horizontal arrangement groups; retain widget identity on
  unchanged layout. Explicit data overrides automatic form inference.
  General-list columns edit via the native outer/inner dot path.
  Keep formatting and color callbacks outside paint, scoped to visible
  cells; click actions are deferred until the widget callback returns.
  Plot caches are bounded by display width and series count, retain
  extrema, and never invoke K from the paint routine. Rebuild the cache
  on data or horizontal viewport changes; do not retain borrowed K
  storage. Test recursive layout and reuse, matrix copy and coordinate
  sample reduction in addition to the large viewport.
- Queue show/hide together with last-request-wins semantics for a path.
  An explicit data child alone does not infer a form. A dictionary
  classified button uses each child path, not its label, for the action.
  Keep keyboard and graph selection callbacks deferred.
- Clipboard paste is bounded rectangular text with a full structural,
  static editability and plain-conversion preflight. Never execute
  validators or function-valued editable callbacks speculatively.
  Recheck each target against its original scalar/string value before
  its ordinary native amendment; stop on conflicts and errors. No
  rollback of completed specifications or trigger side effects.
  Plot picking uses original indices of nearby cached first/last/extreme
  samples, not a rescan of the entire series. Notebook output must be bounded and never retain K objects.

- Console output and prompt hooks belong only to optional GUI core objects;
  never redirect process descriptors or link FLTK into headless targets.
  Preserve the native live debugger continuation and nested inspections.
  Modal input is only for explicit console commands: pause timers and
  queued refreshes, reject reentrant evaluation, and do not enqueue
  display operations from temporary inspection state. Bound output and
  escape non-text bytes before passing them to FLTK.


- Independent XY series use named dictionary children containing (X;Y)
  vectors; preserve the existing shared-X format and native child path
  with (1;row) for callbacks. Numeric general lists accept only numeric
  atoms, skip missing values, and never allocate individual plot items.
  Validate monotonic finite X during range calculation; binary search
  the visible interval only for valid sorted coordinates. Keep samples
  and selected numeric coordinates in value-only caches: do not read K
  storage or rebuild samples in paint, including during modal input.
  Graph styling must remain lightweight and bounded. Document any Kona
  extensions and approximate historical display semantics.


- Use literal symbols `show and `hide on the left of dyadic Form/Format
  ($); never predefine or reserve global variables for the GUI commands.
  Keep examples and regressions in the literal-symbol form.
- `kgui -i` runs the existing native IPC decoder and filters using a
  zero-wait readiness check on the FLTK thread only when listening.
  Do not run attend() or start a competing GUI interpreter thread.
  Do not invalidate view snapshots or refresh for partial frames.
  Release snapshots before completed requests or close callbacks, pause
  the pump during modal debugger input, and keep HTTP listeners headless.
  Test loopback IPC in both evaluator modes with make test-gui-ipc.
- Package desktop builds separately from the headless executable. Linux
  uses the system FLTK; macOS/MinGW release builds prefer separate static
  FLTK targets and validate system-only dynamic dependencies. Preserve
  native architecture and licenses, keep package artifacts out of
  normal builds, and distinguish layout fixture tests from native tests.

- Keep the main kgui window as a single editable notebook, not separate
  command, display-name, transcript or result fields. Ctrl+Enter evaluates
  the current physical line or exact selection; use the native completeness
  scanner to group multiline console units and preserve normal per-unit
  output/assignment suppression. Insert output as K comments below the
  selected line(s); async output goes at the end without replacing edits,
  moving the caret or losing a selection. Never automatically trim source.
  Save/Open operate on plain text, never execute a file on Open, preserve
  existing files on a failed write, and confirm unsaved changes. Pause
  IPC, timers and deferred refresh while modal dialogs are active.
  Run make test-gui-notebook along with GUI and IPC regressions.

- Anonymous displays created by the symbol `show` applied to a
  nonsymbol value use a fresh ordinary K-tree binding in the caller's
  directory and return an absolute symbol handle. Never overwrite an
  existing binding; hiding preserves the data.
- Keep graph styling proportional to the viewport: evaluate colors only
  for distinct first/last/min/max representatives of each pixel bucket.
  Paint must not read K or run callbacks. For independent unnamed XY
  pairs, callbacks use the root path with (pair;coordinate;row) indices;
  preserve existing named and shared-X indices.

- Unordered XY line style keeps source order in a separate bounded
  consecutive-block cache (first/last and X/Y extrema), with missing-value
  run IDs and viewport clipping. Never sort vertices or replace the sorted
  X binary-search fast path. Picking retains the original per-X bucket
  indices. Run make test-gui-path without FLTK.
- Axis formatting (graph ..xf/..yf) is a bounded tick preparation callback;
  never evaluate a formatter from paint. Keep cached labels after releasing
  snapshots. Click-label popups are deferred: pause refresh, timers and
  IPC during the modal loop, then perform the native click action once.
- Function cells display bounded brace or dispatch-only source; explicit
  single-cell replacement evaluates in the owner's directory and requires
  a function result. Re-resolve the binding and verify the original
  function identity before amendment. No function evaluation during paste
  preflight or paint. Other function representations remain read-only.

- Align immediate scalar edit boxes after form placement using the common
  label column and the narrowest available scalar pane width. Recompute
  on update and resize without replacing existing input widgets. Empty
  labels reserve the shared column; nested forms align independently.
  Include actual field geometry in the FLTK construction self-test.

## Optional database subsystem

- Keep tables as column dictionaries with schema attributes. Implement the
  KSQL parser in K, translating statements into K functions/expressions.
  Keep the database optional; native IPC need not match KDBC wire bytes.
  JDBC and ODBC integration should use the FFI, not built-in driver stacks.
- `lib/db.k` is the first in-memory stage. Mutations construct validated
  replacement values; do not imply multi-table transaction guarantees.
  Preserve schema and typed empty columns, exact key lookup and row order.
  Run `make test-database test-kapi` for both evaluator modes.

### Database implementation roadmap

The database is an optional K library on top of the interpreter and its
array primitives, not a separate execution engine. Prefer K operations
whenever feasible: vector indexing and amendment, dictionary operations,
grade, group, find, hash lookup, reductions and adverbs. Compose these
operations rather than implementing row-by-row loops or duplicating them
in C. Introduce C primitives only for demonstrated missing capabilities
or measured bottlenecks, with equivalent semantics in both evaluators.

Complete several related steps per development batch; update milestone
status, documentation and tests with each patch series. Treat the KSQL
manual as the feature/semantics reference, documenting intentional Kona
differences rather than promising unsupported historical compatibility.

1. **Foundation — implemented.** Optional `lib/db.k` with typed column
   dictionaries, attributes, typed empty tables, validated bulk mutations,
   primary/composite keys, grouping, aggregate functions, enumerations
   and foreign-key lookup. C API and shared FFI support. Preserve the
   existing API and regression suite.
2. **KSQL front end — core implemented.** `lib/ksql.k` tokenizes and
   parses in K, returning reusable tagged statement/expression descriptors
   with source-offset diagnostics. Fixed dispatch executes K operations
   over explicit columns, catalog entries and bound literal/parameter
   values. Implements the ordered KSQL right-to-left expression rules,
   cascading where, basic projections, grouping, and functional
   update/delete/positional keyed insert; quoted mutation targets return
   a candidate catalog through `.ks.change`. See doc/KSQL.md for coverage,
   limits and the supplied manual/example review. Never interpolate input
   into executable K source or add a C SQL interpreter. Run test-ksql
   (also included in test-database) in both evaluator modes.
   Preserve expression errors across nested control bodies and trap
   boundaries; a rejected expression must not become a zero or empty
   result. Keep native array grouping and add regressions for zero keys.
3. **Catalog and DDL/DML — core implemented.** K dictionary catalog of
   named tables and shared append-only enum domains; typed CREATE/DROP/
   ALTER TABLE (add/drop column), named batch INSERT, positional upsert,
   UPDATE and DELETE. Enforce defaults, types, key uniqueness, nullability
   and declared scalar/composite foreign keys against the complete
   candidate catalog before publication. Restrict destructive schema
   changes; no cascading writes, general constraint alteration or type
   changes yet. Run test-catalog (included in test-database).
4. **Query execution — advanced ordered core implemented (partial).**
   SELECT, cascading WHERE and trailing WHERE BY, grouped reduction and
   grouped UPDATE, weighted aggregates, running scans, temporal bracket
   constructors and multi-hop nullable/composite foreign-key navigation;
   read-only primary-key indexing, exact inner/left equijoins (USING),
   and uncorrelated nested SELECTs resolved once per statement.
   Separate optional ANSI-style SELECT parser in lib/sql.k with standard
   precedence, aliases and qualified inner/left ON equijoins, GROUP BY,
   HAVING, DISTINCT, ORDER BY and three-valued predicates. Run test-sql
   (included in test-database); see doc/SQL.md.
   Remaining: historical literal spellings, correlated subqueries, broader
   join forms, additional uniform functions, and expansion of the ANSI
   subset. Do not claim complete KSQL or ANSI SQL coverage.
   Use native grouping, vector predicates, gather/scatter and keyed
   lookups; avoid materializing per-row dictionaries. Preserve documented
   null, duplicate, ordering and empty-result semantics. Test against
   equivalent direct K expressions and manual examples in both modes.
5. **Transactions and persistence — next milestone.** Implement the serialized transaction
   model below, first in memory, then with durable commit/recovery.
   Use existing K binary serialization, mapped vectors and filesystem
   operations when suitable. Add explicit schema/catalog persistence,
   reopen/recovery, and only then persistent indexes or partitioning
   where justified. Never overwrite/truncate files with live mappings.
6. **Database server and adapters.** Run database requests on the
   existing serialized native IPC evaluator, rather than recreating the
   KDBC wire protocol. Add explicit request/session boundaries, parameter
   binding, result and error transport, catalog access and transaction
   lifecycle. JDBC/ODBC support uses external adapters through the C
   API/FFI; no built-in driver stacks. Preserve the existing IPC trust
   model and clearly document deployment limitations.
7. **Qualification and optimization.** Maintain executable manual
   examples, feature coverage and intentional differences in doc/.
   Benchmark representative large-table filters, joins, grouping,
   updates and persistence against ordinary K operations. Profile before
   adding specialized native kernels, caching or indexes. Exercise
   default and KONA_NO_IR=1 modes, core regressions, FFI and IPC, plus
   native platform builds when available.

### Serialized database concurrency and transactions

- The interpreter already serializes normal evaluation. Take advantage
  of that design: use one database owner/evaluator, execute each request
  or statement to completion and publish changes only at an explicit
  boundary. Reuse existing evaluator synchronization; do not introduce
  row/table locks, lock managers, deadlock detection, MVCC, concurrent
  writers or a separate database scheduler without a demonstrated need.
- K's value semantics and copy-on-write are the first choice for atomic
  changes. Build and validate a replacement catalog/table value, retain
  the previously committed root, and publish by a single ordinary K
  assignment. Errors, cancellation and rollback discard the candidate
  and preserve the original root. Validate cross-table constraints
  against the complete candidate. Avoid deep-copying unchanged vectors.
- Start with autocommit. Provide explicit multi-statement transactions
  using a retained committed root and a private working root; begin,
  commit and rollback should be simple K-level operations. Serialize
  transactions across requests: at most one explicit writer transaction
  owns the catalog, and other sessions must not observe its uncommitted
  state or interleave writes. Reject conflicting requests with a clear
  busy error (rather than blocking the evaluator); release transaction
  ownership on rollback, disconnect or failure according to the
  documented semantics. Do not block unrelated read-only work on the
  committed root if it can be served safely.
- Serialization alone does not ensure atomicity: prevent reentrant
  callbacks, timers, triggers, debugger evaluations and IPC/FFI calls
  from publishing partial changes. Keep database mutation on the owner
  evaluator; parallel adverbs may compute read-only results only from
  stable values. Restrict or document arbitrary K/FFI side effects:
  rolling back database values cannot undo external I/O or independently
  mutated globals. Test failure and cancellation before publication,
  disconnect, session ownership and absence of dirty reads.
- Distinguish in-memory atomic visibility from crash durability. For
  durable commits, prefer immutable generation files plus a small
  atomically published catalog/manifest, or a simple serialized journal
  if required. Flush relevant data and metadata before acknowledging a
  durable commit, recover only complete committed generations, and
  preserve the previous consistent generation on failed publication.
  Cover crash/reopen and incomplete-write scenarios before claiming
  durability. Multiple processes must not write the same store unless
  a separate safe ownership protocol is implemented.
