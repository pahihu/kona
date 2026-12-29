# K3 idioms on Kona

The original `kidioms.txt` describes K2; the revised idiom book describes
K3 and includes updated expressions. Kona is a related dialect, not an
exact implementation of either. The historical corpus and screening tools
are frozen in [kona-k3-idioms-compatibility.zip](kona-k3-idioms-compatibility.zip).
The archive records observations on commit 4a705d7; its results are not
the current test oracle.

## Running the permanent tests

From the repository root:

```sh
make test-idioms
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
| Dynamic evaluation, #98 | In the survey context `. "y1:x1"` returned a value but did not make y1 visible to the subsequent read. This requires further scoping investigation, not an established general incompatibility. |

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
