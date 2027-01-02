# Persistent K scripts (.kr)

Kona can compile a script without running it, and later load that artifact
using the existing stack IR evaluator:

```k
  \\kr myscript
  \\l myscript
```

The first command reads `myscript.k` and atomically publishes
`myscript.kr` alongside it. An explicit `\\kr myscript.k` works too.
An existing artifact is replaced only after the new one has been written
successfully. No statements, commands, nested loads, triggers or other user
code execute at compile time. The compiler uses a private scratch namespace;
ordinary application bindings are neither captured nor changed.

For `\\l name`, the search order in each directory is `name.kr`,
`name.k`, then the legacy bare filename. The current directory precedes
`KHOME`. Absolute paths do not search `KHOME`. Explicit `.kr` and `.k`
paths select just that format. The same resolution rules apply to script
arguments at startup and nested loads. `\\kr` searches only for source,
first `.k` then the bare filename (or an explicit `.k`).

An existing `.kr` wins even if its sibling source is newer. Recompile it
explicitly after editing the source; use `\\l name.k` to bypass it.
An invalid or incompatible artifact is an error, not a reason to run the
sibling source. A valid artifact does not require the source file to exist.

## Compilation tier

The artifact holds one record per complete source entry (including
multiline entries). Eligible records contain the existing stack
instructions, typed constant pool, symbolic global relocations, parser
name-creation plan, and result-display flag. Independent brace literals
can contain their own precompiled programs with ordered parameter and
local names. No K pointers, dictionary addresses, borrowed parser words,
native code addresses, or activation frames are written to disk.

Compilation emits records incrementally, releasing their temporary K
objects instead of holding a script-sized compiler heap. The compact
writer retains encoded pools and an execution-order list. At load time
the entire artifact is checked and decoded before any of its records
execute. Global names are resolved in the execution
directory, not the compiler's scratch directory. The native IR entry
preflight still applies. References to unknown names retain the original
parser behavior; execution is never retried as source after a bytecode
instruction has run.

The persistent format is deliberately hybrid. Each record also contains its
normalized source text for diagnostics and semantic fallback. Unsupported
forms (for example qualified and attribute paths, system names, capturing
or global-dependent brace literals, projection holes and long inline
compositions) are stored as source-only records. Commands execute at load
time, including commands that change directory. The active reactive
namespace, debugger and `KONA_NO_IR=1` use the ordinary source path even
for compiled records. This preserves existing dependency/trigger
semantics, rather than snapshotting their values or executing callbacks
at compile time. Syntax errors in source-only records remain load-time
errors; malformed multiline grouping is a compile-time error.

This is not a native executable, source-obfuscation scheme or application
snapshot. It is an executable script artifact; like `.k`, load only files
you trust. Missing external files or dynamically referenced names still
need to be supplied at run time.

## On-disk header (versions 1 and 2)

The integers in the 32-byte header are little-endian:

| Offset | Size | Description |
| --- | ---: | --- |
| 0 | 8 | `KONAKR`, version byte (1 or 2), reserved zero |
| 8 | 8 | FNV-1a hash of dispatch table arities, adverb classes and text |
| 16 | 8 | Payload size in bytes |
| 24 | 8 | FNV-1a checksum of payload |

The writer produces version 2. The reader also accepts existing version 1
artifacts with the same dispatch ABI. A version 1 interpreter cannot read
version 2 files; recompile from source with the old interpreter if needed.

### Version 1 (legacy reader)

The payload uses portable typed K values: a one-byte tag (K type + 4)
and unsigned 64-bit element count, followed by type-specific data:
recursive lists, signed 64-bit integers, IEEE binary64 bits, raw
characters, length-prefixed symbol bytes or nil. Functions and dictionaries
do not appear as native serialized K objects. The record list contains
five-element records: source, parser names, create flags, suppress-output
flag, program. For source-only records the last four fields are nil.
A program contains the opcode/operand integer vector, tagged constant
pool, symbol relocations and role/flag vector. A tagged brace constant
contains its source body, parameter names, local names and program.

### Version 2 (compact pooled writer and direct reader)

All counts, indices and flags below use canonical unsigned LEB128
(7 bits per byte, low group first, at most ten bytes, no redundant zero
groups). Signed integers use zigzag: nonnegative n maps to 2*n, negative
n maps to -2*n-1. Fixed-width numeric payloads remain little-endian.

The payload, in order, is:

1. Symbol pool: count, then length-prefixed raw symbol bytes.
2. Typed data constant pool: count, then length-prefixed values.
3. Record-definition pool: count, then length-prefixed records.
4. Execution order: count, then zero-based record-definition indices.

Pool definitions are length-delimited; the reader must consume each
definition exactly. The writer interns symbols, immutable data constants
and eligible complete record definitions using exact encoded byte equality.
A hash collision cannot merge unequal objects. The symbol pool is shared
by parser names, global relocations, parameter/local declarations and
symbol constants. The data pool is shared by top-level and independent
brace programs. No numeric coercion, approximate floating comparison or
dictionary traversal participates in interning.

Typed data values have a one-byte tag (K type + 4). Atom and nil counts
are implicit (one); vectors and lists carry an element count. Integers
use zigzag varints, floats use eight IEEE binary64 bytes, characters use
raw bytes, symbols use symbol-pool indices, and lists contain recursively
encoded values. Tag 11 denotes an integer vector with fixed eight-byte
elements, selected when it is smaller than the varint representation.
The reader limits data nesting to 16. The constant pool cannot contain
native type-7 function objects, dictionaries, or activation state.

A record definition contains a length-prefixed normalized source string
and a one-byte mode: 0 is source-only, 1 is compiled/display,
2 is compiled/suppress-display. A compiled record then has a name-plan
count, one (symbol-index * 2 + create-bit) varint per name, and a program.
A program contains:

- Instruction count, then instruction codes. The instruction code is
  (zigzag(opcode) * 2 + nonzero-operand-bit); a separate unsigned operand
  follows only when the bit is set. The native opcode semantics and
  branch instruction indices are unchanged.
- Constant count, then one reference per constant. Nonzero references
  are data-pool index plus one; zero introduces an independent brace
  (length-prefixed body, counted parameter and local symbol-index vectors,
  then its program). Braces cannot nest inline in the current tier.
- Global count, then a symbol index and role for each global, followed by
  the program flags.

The reader allocates the native instruction vector, owning constant
references, relocations and roles directly. It does not construct and
then unwrap the version 1 tagged K program tree. Each data definition is
structurally decoded once, each record definition is verified once, and
the execution-order vector retains record references. Only immutable data
and records without brace templates can be shared. A record with a brace
has a fresh native template, declaration dictionaries and memo; the
reader rejects a second execution-order reference to such a definition.
Data objects are retained with normal K ownership and copy-on-write
rules, so editing a variable cannot change a different variable's constant.

Repeated record references are **not** an execution cache: each occurrence
is executed separately, resolves current bindings in its current directory,
and preserves error handling, display and fallback. All definitions and
execution-order references are validated before the first record executes.
The parser still sees a private mutable copy of fallback source.

The file remains bounded to 64 MiB payload, 100,000 record occurrences
and definitions, 1,000,000 symbol and data definitions each, 1 MiB source
entries/symbol strings, and the original IR limits. The decoder also
charges a conservative heap budget. Compact counts and references are
checked before allocating; overflowed, noncanonical or truncated
varints, out-of-range references and invalid stack/branch operands
are errors.

The format is independent of pointer width and endianness; identical
dispatch ABI and opcode semantics are required. Bump the format version
when layout or opcode meanings change. Checksums detect accidental
corruption, not authenticity. The decoder bounds file size, entry size,
nesting, allocations, record counts, operand ranges, frame and constant
indices, and the verifier checks stack/control flow before execution.
The original native binary/mapped vector formats remain unchanged.

Run `make test-kr` for round-trip, namespace, fallback, version 1
compatibility, pool sharing, copy-on-write, format rejection and
file-resolution coverage. The debug suite checks actual loaded-record
and data-pointer sharing, private brace templates, native dispatch and
cold brace execution without a parsed word cache.

For comparative qualification, retain an optimized version 1 executable,
then run `python3 tests/kr-benchmark.py /path/to/old/k ./k`. It times
fresh processes, including file decoding, verification and execution,
and checks the result of every workload. The repeated-record case is a
synthetic best case; distinct expressions and native array operations
also exercise nonidentical definitions and shared vector constants.
