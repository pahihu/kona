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
objects instead of holding a script-sized compiler heap. At load time the entire artifact is checked and decoded before any of
its records execute. Global names are resolved in the execution
directory, not the compiler's scratch directory. The native IR entry
preflight still applies. References to unknown names retain the original
parser behavior; execution is never retried as source after a bytecode
instruction has run.

The first format is deliberately hybrid. Each record also contains its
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

## On-disk format, version 1

All integer fields are little-endian. The 32-byte header is:

| Offset | Size | Description |
| --- | ---: | --- |
| 0 | 8 | `KONAKR`, version byte 1, reserved zero |
| 8 | 8 | FNV-1a hash of dispatch table arities, adverb classes and text |
| 16 | 8 | Payload size in bytes |
| 24 | 8 | FNV-1a checksum of payload |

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

The format is independent of pointer width and endianness; identical
dispatch ABI and opcode semantics are required. Bump the format version
when layout or opcode meanings change. Checksums detect accidental
corruption, not authenticity. The decoder bounds file size, entry size,
nesting, allocations, record counts, operand ranges, frame and constant
indices, and the verifier checks stack/control flow before execution.
The original native binary/mapped vector formats remain unchanged.

Run `make test-kr` for round-trip, namespace, fallback, format rejection
and file-resolution coverage. The debug test suite also checks actual
file IR dispatch and cold brace execution without a parsed word cache.
