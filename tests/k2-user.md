# K2 user manual compatibility review

Source: *K User Manual*, Kx Systems, version 2.0, edition 1 revision 4
(July 1998), supplied as `kusrlite.pdf` (86 PDF pages). References below are
printed page numbers. Current branch: `misc_fixes` at
`668434950465bc4fcb76ae1898e203f35367d26f` (including the worker-stack
formatting fix). Historical comparator: `81df18a4ca83a1983aa3e7d857403a3b186d422d`,
the immediate parent of the first numeric brace-bytecode compiler commit.

Run `make test-k2-user`. The suite checks 58 independent value cases and
4 explicitly labeled adaptations in both default and KONA_NO_IR=1 modes.
The reference-manual harness renders expected K values independently,
rejects missing output and compares exact bytes. Cases are selected,
combined and sometimes minimized rather than a verbatim transcript.
Two additional script/database checks and five POSIX console sessions
per mode check actual source lines, directory restoration, multiline
input and debugger recovery. All data and files are synthetic and local.

| Manual pages | Review |
| --- | --- |
| 5–10 | List expression results, type and index errors; multiline list/string/braces, trailing line in brace, abort incomplete input; see nested debug suspension difference below. |
| 12–27 | Atom/vector distinctions, mixed and nil list entries, scalar extension, boolean/min/max, floor, joins, nested indexing, duplicate index replacement, heterogeneous amendments, Where and right-to-left arithmetic. |
| 30–43 | Reduced three-column sample table, native binary write/read in private temporary directory, actual directory commands and load restoration, symbolic and cross-sectional index, dictionary copy and replacement. |
| 44–51 | Attribute dictionaries, nested attributes, copying attributes separately from value assignments, chained metadata assignments; no GUI display implementation. |
| 53–64 | Shape and count, typed empty values, cyclic take, enum, match versus equality, find, grading, permuting all table columns while preserving attributes, formatting/form and string sorting. |
| 65–76 | Each-right/left, dyadic and monadic Each, zero-length padding, equivalent explicit/implicit brace definitions, warm and derived calls, three-argument Each, nil return, delete Over/Scan, seeded and unseeded reductions, Some/All. |
| 77–82 | Selected source-load and console behavior only; platform-specific GUI, licensing, historical backing store, and IPC setup excluded. Existing networking tests cover Kona's own protocol. |

## Results and known distinctions

The 58 value checks and four adaptations all pass on the current optimized
binary in both modes and on the pre-IR historical binary. No new
value-result regression was identified in this sample. The following
raw compatibility probes are **not** silently changed into passing K2 cases.
To reproduce the three main value differences:

    python3 tests/k2-user.py ./k --audit-differences

This optional diagnostic intentionally exits nonzero while the original K2
oracles differ. It should not be included in the passing regression target.

| Page | K2 example or rule | Observed Kona behavior and disposition |
| --- | --- | --- |
| 42–43 | Whole-list replacement with `a[]:7` replicates the atom across existing items, preserving length. | `a:1 2 3;a[]:7;a` gives scalar 7; a differently sized vector similarly replaces the list. Both pre-IR and current versions do this; existing compiled tests explicitly require the result. For K2 behavior use `a[!#a]:7`. Dictionary whole-value assignment does preserve keys and replicate the atom. |
| 44–45 | Attribute copy `b.:a.` and later lookup. | Correct when entered as separate console lines (tested). Collapsing creation, attribute copy and lookup into one parsed statement can give no output in both modes and pre-IR; this is the known stale/eager namespace resolution limitation, not failure of the manual's separate-line example. Defer both copy and subsequent reads with Execute. Deferring only the copy passed in default mode but not in word mode; do not rely on that compiler-specific improvement. |
| 61 | Grade mixed-length strings first by length, then lexically. | Both current and pre-IR sort strings lexically, without the length-first rule. The two manual alphabetical sorting methods (pad strings or convert to symbols) also pass. To reproduce the K2 length-first ordering: lexically sort into `d`, then `d[< #:'d]`. |
| 67 | Bare Take-Each used monadically raises a valence error. | Both current and pre-IR return a list of projections; use explicit monadic Count-Each `#:'`. This is consistent with the previously documented K3 projection behavior. |
| 74 | Mean expression uses division of integers yielding a float. | Known K2/K3 division difference from the reference-manual review; use a floating operand for a real mean. |
| 75 | Printed maximum-string-length expression omits the Each adverb. | The stated result requires `|/#:'c`, not `|/#c` (which reduces the scalar count). Test the corrected expression. |

Some manual examples contain typographical inconsistencies (p. 18's
intermediate vector, p. 62's displayed padding widths, p. 75's missing
Each). Oracles follow the stated arithmetic/width semantics, not an
inconsistent typeset display.

## Debugger compatibility regression / deliberate limitation

The historical executable implements the p. 8 nested-error prompt:
an error entered while suspended opens a second suspension (`>>`).
Entering one backslash clears only the inner suspension.

The current live-continuation debugger reports the second error in the
same monitor. A backslash abandons the original continuation rather than
popping an inner frame. This is a genuine change from the historical
console behavior, already qualified in DEBUGGER.md (failures during prompt
evaluation return to the same suspended frame). The new test verifies a
useful guarantee instead: a failed inspection must not destroy the live
outer continuation, so supplying a replacement value still completes the
original expression. Exact token carets are also replaced by operation
labels, as documented there.

No runtime changes are made by this review. Nested interactive error
suspensions could be restored as a separate debugger enhancement, but
would require careful snapshot/context ownership and abort/resume
semantics. Do not revert live continuation behavior to regain nested
prompts. The new suite is selective, not proof of complete K2 conformance.
