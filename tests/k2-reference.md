# K2 reference manual compatibility review

Source: *K Reference Manual*, Kx Systems, version 2.0, edition 1 revision 4
(1998), supplied as `kreflite.pdf`. References below are printed page
numbers. Reviewed against `misc_fixes` at 5164a9f98923cdc62051a04d21ba619064294893.
Kona targets K3-style semantics plus local extensions, not exact K2 behavior.
This review does not change runtime semantics or the original K3 idiom oracle.

## Permanent regressions

Run `make test-k2-reference` (Python 3, optimized `k`). It executes 128
reference-derived cases and 3 explicitly adapted expressions in both the
normal execution mode and `KONA_NO_IR=1`. All cases are independently
reviewed against the manual's definition or result; examples are sometimes
minimized, combined, or extended with warm calls. Each expression runs in a
fresh interpreter and temporary directory, including each file I/O case.
Expected values are rendered separately by the word engine; outputs are
compared byte-for-byte, including whitespace in strings, without token
normalization or accepting an empty/error result as success. Nil is checked
with match rather than relying on its empty display. Selected numeric
algorithms are checked with explicit tolerances, and type codes are tested
separately. No case is expected to fail.

| Manual chapter / pages | Coverage and observations |
| --- | --- |
| 2, 17–27 | Right-to-left compound and argument evaluation, left-to-right function statements, early return, minus tokenization; retain spaces around monadic `_` and `.` before identifiers. |
| 3, 29–46 | Recursive atomic scalar extension, comparison tolerance, escapes, depth recursion, typed empty values, reactive example and direct trigger. |
| 4, 47–120 | Repeated-index amendment order, whole vs nil-selector amendment, Cartesian paths, handles/dictionary construction, attributes, type/length/index errors, first prototypes, grade/group/range, reshape and irregular shape, rotation/modulus, numeric inverse, formatting/form and where. See differences below. |
| 5, 121–140 | Each, each-left/right/pair, multivalent folds and scans, fixed-point/count/predicate iteration, deep flattening, empty reduction identities. Existing Kona unary `':` extension remains distinct from dyadic each-pair. |
| 6–7, 141–158 | Assignment result vs full binding, repeat calls and retained input, projections, fixed-argument capture, niladic/explicit argument lists, snapshot of an enclosing local. |
| 8–10, 159–175 | Dependency and trigger attributes; lazy conditionals, do/if/while, return and trapped diagnostics. GUI display attributes/debug prompt behavior not imported. |
| 11, 177–195 | Text line roundtrip (including trailing blanks and empty line), native K data save, mapped/copy read, type tags and executable form. Existing native file layout and network suite remain authoritative; no historical proprietary binary format assumed. |
| 12–13, 197–205 | `\i` compatibility gap noted below; `_n`, `_f` recursion and calendar epoch checked; no live timing, environment or remote host tests. |
| 14, 207–227 | Binary interval search, delete indices/values, character code conversion, leap-day conversion, dot/matrix/least-squares calculations, membership, radices, wildcard and nonoverlapping search, word/substr replacement. |

## Confirmed differences and compatibility decisions

These probes were run with both execution modes (or verified in source for
`\i`). They are not unexpected-failure cases in the passing suite. Do not
change Kona's established K3-compatible behavior simply to match this manual.

| Pages | K2 rule | Current Kona behavior / disposition |
| --- | --- | --- |
| 62, 59 | Division of integers gives a float; zero divided by zero gives 0.0. | `5%3` gives integer 1; `0%0` gives integer null `0N`; `0.0%0.0` gives `0n`. For a real quotient use a floating operand. Trapped `.[%;(3.0;4);:]` works. |
| 59, 146–147 | Error trap example `.[=;0;:]` reports a valence error. | Kona returns a successful projection `(0;=[0;])`. This is consistent with Kona's partial-application rules; do not make all underapplication an error. |
| 74 | A short positive formatting width selects rightmost characters. | `2$2.345` yields `"**"`, not `"45"`; `-2# $2.345` gets that suffix. Width padding agrees in tested cases. |
| 96, 118 | Dictionary attributes and dynamic value access. | `. d` (unmake) requires separation from `d`; `.d` names an absolute referent. The manual enters dictionary creation and `c.b..c` in separate source entries. Combining them in the same parsed entry can yield nil in Kona (eager resolution of qualified names). Deferred ` ."c.b..c"` returns the intended value. This follows the known namespace limitation in `idioms.md`. |
| 115–116 | Reshape permits only one negative dimension, exactly -1, otherwise domain error. | `2 -1 -1#1 2` yields shape `2 1 1`; `2 -2 3#1 2` yields two empty lists. This looks like relaxed or missing validation; review separately before tightening because callers may rely on current behavior. |
| 132, 137 | The text describes a seeded empty fold returning an empty list (but also gives a contradictory concatenation equivalence); seeded empty scan returns an enlisted seed. | `10+/!0` and `10+\!0` both return scalar 10. Preserve current fold behavior; distinguish the scan shape if pursuing K2 compatibility. |
| 157–158 | Strict local scope and a nested function captures the value at definition. | The published snapshot example passes, including repeated calls. This does not imply full lexical-scope equivalence; the evaluator deliberately retains its existing parent/grandparent linkage. |
| 226–227 | Vector-from-scalar puts digits in rows and source values in columns. | `10 _vs 1995 1996 1997` returns three rows of four digits. Transpose with `+(10 _vs 1995 1996 1997)` for the rectangular K2 result. Existing scalar-width differences documented in `idioms.md` still apply. |

## Reactive semantics deserve an explicit decision

This is the most relevant newly identified mismatch, since Kona recently
implemented dependencies/triggers. The manual's dependency behavior on pages
35–36 is consistent with the new implementation: last computed value until
read, manual override until input changes, relative names in the owner's
directory. Its printed last vector on page 36 is inconsistent with `b[1]:25`;
the correct recomputation is `110 125 130`, also used in `REACTIVE.md`.

Page 164 explicitly excludes dependency-result installation from trigger
execution, and says a trigger that writes its own variable is not invoked
recursively. Kona currently *includes* formula installation and rejects a
recursive write (`REACTIVE.md`, `src/reactive.c`, existing `testsReactive`).
These are observable incompatibilities, not new bytecode discrepancies:

```k
/ K2: c remains 0; Kona: 1
 a:1;b..d:"a+1";b;b..t:"c+:1";c:0;a:2;b;c
/ K2: self-write succeeds without recursive triggering; Kona: trigger cycle
 a:1;a..t:"a:3";@[.:;"a:2";:]
```

The `\i [name]` invalid/dependent variable command (page 200) is still
`NYI` in `src/c.c`. This could become a useful diagnostic for the existing
reactive graph. The `_d`, `_v`, `_i` callback context described on pages
203–204 also merits a dedicated audit if full K2 reactive compatibility
becomes a goal. No change to those semantics is made by this test patch.

## Scope and next steps

This is a selective, deterministic language/runtime review, not a claim
that every example or error condition in the 242-page manual agrees.
GUI classes, K-Lite product limitations, proprietary file/IPC format
interop, foreign linking, live console debugging, clock and randomized
examples are intentionally outside the new suite. Existing compiled,
idiom, reactive, KR, and C tests still exercise their own contracts.
Most important follow-ups: decide the trigger rules before making any
behavior change, implement/define `\i` if desired, audit malformed reshape
validation and seeded empty scan. Keep the tests with the existing
compiler/word differential workflow; no whole-array operations are replaced
by scalar execution.
