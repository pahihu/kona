# K2 reference manual compatibility review

Source: *K Reference Manual*, Kx Systems, version 2.0, edition 1 revision 4
(1998), supplied as `kreflite.pdf`. References below are printed page
numbers. Reviewed against `misc_fixes` at 5164a9f98923cdc62051a04d21ba619064294893.
Kona targets K3-style semantics plus local extensions, not exact K2 behavior.
The follow-up aligns reactive semantics and malformed reshape validation;
it does not change the original K3 idiom oracle.

## Permanent regressions

Run `make test-k2-reference` (Python 3, optimized `k`). It executes 147
reference-derived cases, 3 explicitly adapted expressions and 7 labeled Kona dialect checks in both the
normal execution mode and `KONA_NO_IR=1`. All cases are independently
reviewed against the manual's definition or result; examples are sometimes
minimized, combined, or extended with warm calls. Each expression runs in a
fresh interpreter and temporary directory, including each file I/O case.
Expected values are rendered separately by the word engine; outputs are
compared byte-for-byte, including whitespace in strings, without token
normalization or accepting an empty/error result as success. Nil is checked
with match rather than relying on its empty display. Selected numeric
algorithms are checked with explicit tolerances, and type codes are tested
separately. No case is expected to fail. The dialect cases pin the documented Kona behavior separately from K2 conformance, including typed integer/float division results, successful projections under a trap, narrow format overflow, empty seeded folds/scans and radix orientation. Warm calls retain earlier results and recover after trapped length errors.

| Manual chapter / pages | Coverage and observations |
| --- | --- |
| 2, 17–27 | Right-to-left compound and argument evaluation, left-to-right function statements, early return, minus tokenization; retain spaces around monadic `_` and `.` before identifiers. |
| 3, 29–46 | Recursive atomic scalar extension, comparison tolerance, escapes, depth recursion, typed empty values, reactive example and direct trigger. |
| 4, 47–120 | Repeated-index amendment order, whole vs nil-selector amendment, Cartesian paths, handles/dictionary construction, attributes, type/length/index errors, first prototypes, grade/group/range, reshape and irregular shape, rotation/modulus, numeric inverse, formatting/form and where. See differences below. |
| 5, 121–140 | Each, each-left/right/pair, multivalent folds and scans, fixed-point/count/predicate iteration, deep flattening, empty reduction identities. Existing Kona unary `':` extension remains distinct from dyadic each-pair. |
| 6–7, 141–158 | Assignment result vs full binding, repeat calls and retained input, projections, fixed-argument capture, niladic/explicit argument lists, snapshot of an enclosing local. |
| 8–10, 159–175 | Dependency and trigger attributes; lazy conditionals, do/if/while, return and trapped diagnostics. GUI display attributes not imported; see [DEBUGGER.md](../DEBUGGER.md) and the separate debugger suite. |
| 11, 177–195 | Text line roundtrip (including trailing blanks and empty line), native K data save, mapped/copy read, type tags and executable form. Existing native file layout and network suite remain authoritative; no historical proprietary binary format assumed. |
| 12–13, 197–205 | `\i` invalid/dependent variable inspection; `_n`, `_f` recursion and calendar epoch checked; no live timing, environment or remote host tests. |
| 14, 207–227 | Binary interval search, delete indices/values, character code conversion, leap-day conversion, dot/matrix/least-squares calculations, membership, radices, wildcard and nonoverlapping search, word/substr replacement. |

## Confirmed differences and compatibility decisions

These probes were run with both execution modes. They are not unexpected-failure cases in the passing suite. Do not
change Kona's established K3-compatible behavior simply to match this manual.

| Pages | K2 rule | Current Kona behavior / disposition |
| --- | --- | --- |
| 62, 59 | Division of integers gives a float; zero divided by zero gives 0.0. | `5%3` gives integer 1; `0%0` gives integer null `0N`; `0.0%0.0` gives `0n`. For a real quotient use a floating operand. Trapped `.[%;(3.0;4);:]` works. |
| 59, 146–147 | Error trap example `.[=;0;:]` reports a valence error. | Kona returns a successful projection `(0;=[0;])`. This is consistent with Kona's partial-application rules; do not make all underapplication an error. |
| 74 | A short positive formatting width selects rightmost characters. | `2$2.345` yields `"**"`, not `"45"`; `-2# $2.345` gets that suffix. Width padding agrees in tested cases. |
| 96, 118 | Dictionary attributes and dynamic value access. | `. d` (unmake) requires separation from `d`; `.d` names an absolute referent. The manual enters dictionary creation and `c.b..c` in separate source entries. Combining them in the same parsed entry can yield nil in Kona (eager resolution of qualified names). Deferred ` ."c.b..c"` returns the intended value. This follows the known namespace limitation in `idioms.md`. |
| 115–116 | Reshape permits only one negative dimension, exactly -1, otherwise domain error. | Now enforced. The prior check added `-x` for every negative dimension and tested the wrong sign, also risking signed overflow. Inferred extents must divide the input count exactly. See below for intentional Kona extensions and resource guards. |
| 132, 137 | The text describes a seeded empty fold returning an empty list (but also gives a contradictory concatenation equivalence); seeded empty scan returns an enlisted seed. | `10+/!0` and `10+\!0` both return scalar 10. Preserve current fold behavior; distinguish the scan shape if pursuing K2 compatibility. |
| 157–158 | Strict local scope and a nested function captures the value at definition. | The published snapshot example passes, including repeated calls. This does not imply full lexical-scope equivalence; the evaluator deliberately retains its existing parent/grandparent linkage. |
| 226–227 | Vector-from-scalar puts digits in rows and source values in columns. | `10 _vs 1995 1996 1997` returns three rows of four digits. Transpose with `+(10 _vs 1995 1996 1997)` for the rectangular K2 result. Existing scalar-width differences documented in `idioms.md` still apply. |

## Reactive semantics and inspection

This was the most relevant mismatch in the initial review. The manual's dependency behavior on pages
35–36 is consistent with the new implementation: last computed value until
read, manual override until input changes, relative names in the owner's
directory. Its printed last vector on page 36 is inconsistent with `b[1]:25`;
the correct recomputation is `110 125 130`, also used in [REACTIVE.md](../REACTIVE.md).

Page 164 excludes dependency-result installation from trigger execution,
and says a trigger that writes its own variable is not invoked recursively.
Kona now follows these rules (see [REACTIVE.md](../REACTIVE.md) and `testsReactive`):

```k
/ c remains 0
 a:1;b..d:"a+1";b;b..t:"c+:1";c:0;a:2;b;c
/ Self-write succeeds without recursive triggering; a becomes 3.
 a:1;a..t:"a:3";a:2;a
```

The `\i [name]` invalid/dependent variable command (page 200) is now
implemented, including cold definitions, namespace qualification, direct
source references and transitive invalidation state. See [REACTIVE.md](../REACTIVE.md).
The `_d`, `_v`, `_i` callback context described on pages 203–204 still merits
a dedicated audit if full K2 reactive compatibility becomes a goal.

## Validated reshape construction

Malformed negative dimensions (multiple -1, values below -1, integer null)
now produce `domain`. Nonintegral inferred extents or an explicit zero
combined with -1 produce `length`. For empty right arguments and otherwise
positive extents an inferred zero is permitted (`^2 -1#!0` is `2 0`).
The inferred extent uses the right object's logical item count, including
an atom count of one for dictionaries/functions.

The existing 50-million per-axis bound also applies to the inferred axis.
Reachable prefix and aggregate slot counts are checked using division
before multiplication, against addressable/allocator size arithmetic.
Construction is bounded to 128 reachable dimensions to protect the native
recursion stack. A zero axis stops construction; valid trailing dimensions
are checked but cannot overflow a nonexistent subtree. These are resource
limits, not a guarantee that every representable allocation fits in memory.

Keep Kona's established K3-compatible empty-input prototype fill and empty
shape First behavior: for example `3 3#!0` still produces a 3-by-3 zero
matrix. Also preserve scalar negative take. Null scalar take is rejected
before computing its absolute value; infinite scalar take continues to
report `wsfull`. Recursive allocation failures now release partially
constructed rows rather than returning a list with missing items.

## Scope and next steps

This is a selective, deterministic language/runtime review, not a claim
that every example or error condition in the 242-page manual agrees.
GUI classes, K-Lite product limitations, proprietary file/IPC format
interop, foreign linking, full suspended-error continuation, clock and randomized
examples are intentionally outside the new suite. Existing compiled,
idiom, reactive, KR, and C tests still exercise their own contracts.
The remaining follow-ups include callback context variables and seeded
empty scan. Keep the tests with the existing
compiler/word differential workflow; no whole-array operations are replaced
by scalar execution.
