# K3 idioms on Kona

The original `kidioms.txt` describes K2; the revised idiom book describes
K3 and includes updated expressions. Kona is a related dialect, not an
exact implementation of either. The historical corpus and screening tools
are frozen in [kona-k3-idioms-compatibility.zip](../../tests/kona-k3-idioms-compatibility.zip).
The archive records observations on commit 4a705d7; its results are not
the current test oracle.

## Running the permanent tests

From the repository root:

```sh
make test-compat  # all K2/K3 suites and harness checks
make test-compiled
./k_test </dev/null
KONA_NO_IR=1 ./k_test </dev/null
```

`test-idioms` requires Python 3 and the optimized interpreter. It runs
each fixed example in a fresh temporary working directory and process,
with bytecode enabled and disabled, against a separately rendered K
expected value. Exact canonical output is compared, including spaces in
strings. Expectations are reviewed literals or simple K value constructions,
not captured output of the tested expression. Cases include repeated
calls in a single process. This tests observable values/printing, not
every internal type tag or whether a particular expression used IR;
the C tests explicitly check cached compiled execution and word-cache
eviction. Randomness, dates, external data and network operations are
excluded. Failure exits nonzero; add a minimized example here and a C
cache regression when fixing a compiler bug.

The compatibility gate now shares one process/oracle helper with the K2
manual suites: isolated working directories for every invocation, no
inherited KINIT or mode override, bounded process execution, no empty
or untrapped diagnostic output as a value, and exact comparison in each
mode against the independently specified oracle. Diagnostic-only cases
use a separate raw-output path. A legitimate string containing "error"
or a trapped error pair is still ordinary data.

The suite contains 147 deterministic cases, plus the eager-name diagnostic
and separate-entry loader checks in both modes. Added archive-derived
cases cover masked replacement with adjacent blanks (#504), stable merge
(#31), segmented sums (#257) and grades (#15), extension by the last item
(#377), paired marks (#305), divisors (#164), row addition (#192) and
minimum tables (#183). Additional typed checks distinguish first-axis
versus depth indexing, mixed versus float amendments and singleton
character rank. Historical archive/CSV observations are unchanged.

## Compatibility rules and tested adaptations

Use original Kona semantics consistently in both modes. The examples below
are based on the revised K3 idiom numbers; not all differences apply to
every historical K implementation.

| Area / idiom | Kona behavior or rewrite |
| --- | --- |
| First-axis indexing, #170 | `x@y` indexes the first axis, whereas `x y` indexes at depth for a nested array; `x[1;0]` also selects at depth. For `x:(1 2;3 4)`, `x@1 0` is `(3 4;1 2)`, while `x 1 0` is `3`. Preserve function application; do not mechanically insert @ between all juxtaposed tokens. |
| Integer division, #82, #170 | `5%100` is 0; `5%100.0` is 0.05. Introduce a floating operand before division for proportions, averages and interest. Chart scaling: `ad:{_ x*y%1.0*z}`; select characters using `" X"@ad[x;y;z]>\:!y`. |
| Base conversion, #49, #51, #52, #389 | Kona's vector _vs layout and scalar-radix lengths differ. Use a fixed-width radix vector and transpose when needed: `tt:{+(x#2)_vs!_2^x}`, `ix:{+((^x)_vs!*/^x)}`, `hex@(2#16)_vs x`. These also repair the bit-reversal permutation in #389. |
| Rowwise find, #153 | Use `{x?/:y}'[x;y]` instead of `x ?/:'y`, which produces projections in Kona. |
| Pair cells, #204 | Use `{x,'y}'[x;-x]` instead of `x,''-x`. |
| Reduction through depth, #511 | Primitive `+//x` works; `ao:{[f;x]f//x}` does not provide the same generic reduction. For an associative atomic reduction write `ao:{[f;x]f/(,//x)}`. This is not a general equivalence for arbitrary nonassociative f. |
| Conditional operation, #518, #533 | Use `y {+x}/x` and `y {\|x}/x` (vertical bar is the K reverse verb) for zero or one applications of transpose/reverse. The published `y +:/x` and `y \|:/x` did not yield the intended result. |
| Empty-index assignment, #608 | `x[]:0` replaces the whole binding with scalar 0. Use `x[!#x]:0` for elementwise vector zeroing, or `x*0` for a numerical array. |
| Amendment types, #569 | An integer replacement of selected float items can produce a heterogeneous list; use `1.0` instead of `1` to preserve a float vector. |
| Null min/max, #331, #337 | `-0i\|0n` and `0i&0n` return 0n. Do not assume the historical K3 null/infinity ordering. |
| Character singleton reduction, #371 | `+/,"a"` returns the character in Kona rather than the published type error. |
| Formatting, #111 | The exponent prints as `1e-12`, not `1e-012`. This is a presentation difference. |
| Trapped result, #96 | Heterogeneous pair output has different line layout. Judge the value rather than the visual layout. |
| Dynamic evaluation, #98 | Dynamic evaluation creates the binding in the current namespace and returns the assigned value. The outer source entry resolves bare names before running any statements, so a bare read of a newly created name in that same entry fails. Use a deferred lookup (`."y1"` or  `` .`y1 ``), or a separate source entry. The loader and qualified namespace regressions verify visibility. |

## Fixed evaluator bugs (not dialect differences)

* #48/#262 and #73/#76/#205: a raw leading monad is not a noun to the
  left of a dyadic adverb. For example, `&,/x` means `&(,/x)`.
  The compiler now distinguishes these forms, and pure unseeded join
  reductions on lists use the existing native list kernel. No scalar
  array-operation loops were introduced.
* #76: repeated nested calls such as
  `nctb:{-+/&\|" "=x};rj:{(nctb x)!x};rj'rows` could use stale
  borrowed dictionary-entry pointers in cached legacy words after a
  context join. Invalidate those words before dropping the old tree;
  immutable IR retains slot indices and checks the new layout at entry.
  Also test the simpler `g:{+/x};f:{(g x)}` across multiple calls.

## Survey limitations and further triage

The archive has 1,236 extracted observations (1,201 executed; 35 dynamic
skips) across 465 IDs. It uses token comparison with numeric tolerances,
not exact typed equality. Incomplete helper definitions, missing fixtures,
transcription, display formatting and genuine dialect differences are
mixed together. After the two fixes, the replay has 1,025 matches, 165
nonmatching observations, 11 diagnostic cases, and 35 dynamic skips. All
1,201 executed observations give identical stdout, stderr and process
status in the two modes (not merely token-equivalent output). Do not classify all nonmatches as defects or change
expected values to match Kona without reviewing the supplied input.

In particular, #42 contains five spaces, not one; #205's interior blank
row must retain its width of five; #76's literal with one trailing space
has count -1, not -4. #7's middle segment 16 13 15 grades to indices
4 5 3, not 4 3 5. The permanent tests preserve those input-derived results.

For exploratory replay, unpack the archive outside the checkout:

```sh
unzip tests/kona-k3-idioms-compatibility.zip -d /tmp/kona-survey
cd /tmp/kona-survey/kona-k3-idioms
python3 replay.py /absolute/path/to/k
```

This writes k3-results.json in the current directory and reports all
nonmatches. The archive also contains separate K2 screening and targeted
probes. Keep the historical report unchanged; promote independently
reviewed, deterministic cases into the permanent suite.

## Second-pass review

[idiom-audit.csv](../../tests/idiom-audit.csv) records a separate disposition and
reason for each of the 165 nonmatches and 11 diagnostic observations
reproduced on 8950f45. Observation numbers are one-based indices into the
archived cases.json (not idiom numbers, which can repeat). Each record
includes the exact extracted setup, expression, expected text and actual
Kona output, so that a later reviewer can reproduce or correct it.
These were working triage decisions, not 176 conformance assertions. The third-pass review below updates the CSV dispositions without modifying the archived observations.

| Disposition | Observations |
| --- | ---: |
| Dialect or rank/type behavior | 68 |
| Missing/inconsistent fixture or helper | 32 |
| Input or literal discrepancy | 32 |
| Extraction mixed commands/prose/results | 20 |
| Further investigation | 12 |
| Formatting/precision | 11 |
| Dynamic name resolution | 1 |

A blank display in the historical runner is not proof of a successful
calculation: the runner concatenates source entries and may lose
diagnostics or suppress assignment output. The 12 investigation rows were subsequently minimized as described below; do not promote the historical extraction itself to an expected-value test. No changes were made to historical
expectations or to Kona's dialect.

For #98, compare the single entry
`x1:4;."y1:x1";y1` (parse-time value error) with
`x1:4;."y1:x1";."y1"` (4). In a script with separate source
lines, `y1` is visible after the assignment has executed. The same
holds in a selected namespace. Tests cover both modes, the original
two-row matrix, a qualified destination, and the fresh-source case.

The permanent suite also tests composition application, captured nouns,
repeated projections, projected each, warm nested reductions, and
multidimensional replacements/augmented amendments on a local copy.

## Third-pass minimization of 12 investigation observations

The CSV now records an explicit explanation and adaptation for each of the
12 former investigation rows. All archived expected/actual fields remain
unchanged. Current dispositions: 75 dialect, 35 input, 32 fixture, 20
extraction, 11 format, 2 numerical and 1 scope. These classifications are
not a claim that Kona implements every K3 idiom.

- #182 and #195: use explicit brace bracket application to the grouped
  indices or enumeration; juxtaposition with a verb is not the same
  application in Kona.
- #256: use `+\(>':0,y)` for the scanned run labels. The second
  extracted marker vector lacks the 1 at index 3; restoring it gives
  the two published masks. The tests distinguish the input correction
  from the required parentheses.
- #95: explicitly branch on digit validation so the invalid-input
  case returns 0 instead of evaluating a string consisting of a zero
  and trailing space. Valid input still parses the numeric vector.
- #126: the SVD solver discards singular values below 1e-6 times the
  maximum. The unscaled cubic design is ill-conditioned; normalize
  x by 100.0 and rescale the fitted coefficients. Both solvers use
  the same native _lsq kernel. The cutoff is unchanged.
- #173: a floating denominator before ceiling fixes both histogram
  formulas. Preserve integer division in Kona; a leading negative
  literal after a parameter list also needs separating whitespace or
  parentheses.
- #201: the actual each-left operands give four rows of three elements,
  not the extracted four-element expected vector. The intended
  original context for that expected vector is unknown; regression
  tests assert the actual explicit matrix operation.

While investigating #126, an independent native _lsq bounds issue
was identified: the SVD pads the design matrix to m rows for an
underdetermined system, but the RHS contains only r actual observations.
Back-substitution now sums over r, implicitly treating absent rows as
zero. This preserves the mathematical solution and avoids reading beyond
the RHS. Tests cover a single RHS and multiple RHS vectors with a
known minimum-norm solution.
