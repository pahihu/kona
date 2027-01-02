# Kona language and user reference

This manual describes the `misc_fixes` branch of [pahihu/kona](https://github.com/pahihu/kona).
Kona is an ASCII array language descended from K, principally K3-style,
with its own extensions. It is not a K2, K3 or kdb+/q product. The
interpreter's backslash help is the inventory for this reference; where
help and implementation differ, this manual describes the implementation.

## Contents

1. [Getting started](#1-getting-started)
2. [Data types and namespaces](#2-data-types-and-namespaces)
3. [Primitive verbs](#3-primitive-verbs)
4. [Adverbs](#4-adverbs)
5. [Functions, assignments and control](#5-functions-assignments-and-control)
6. [Reserved names and system functions](#6-reserved-names-and-system-functions)
7. [Files, serialization and communication](#7-files-serialization-and-communication)
8. [Console commands and debugger](#8-console-commands-and-debugger)
9. [Reactive applications and desktop GUI](#9-reactive-applications-and-desktop-gui)
10. [Execution, parallelism and persistent scripts](#10-execution-parallelism-and-persistent-scripts)
11. [K2, K3 and Kona differences](#11-k2-k3-and-kona-differences)

Each line with `/ =>` gives a K expression followed by its expected K value,
not necessarily its exact pretty-printed layout. These lines can be run
independently and are exercised by `make test-manual` in both default and
word-evaluator modes. Other examples are console transcripts, OS-dependent
operations or multi-process setups; run those in the stated context.
Examples that write files use disposable names in the current OS directory.

## 1. Getting started

Build from the repository root with `make all`, run `./k`, or build the
optional FLTK desktop with `make kgui`. On native Windows use the appropriate
`.exe` names. The headless executable does not require FLTK.

```sh
./k
./k -x '1+2*3'                # evaluate, print and exit
./k -e 'x:1+2'               # evaluate without printing the final value
./k example.k                # load script, then enter console
./k -q example.k             # quiet startup
./k -s 4                     # up to four each-parallel threads
./k -i 1234                  # trusted IPC service
./k -h 8080                  # raw HTTP service, mutually exclusive with -i
./k -2                       # enable APL-style named dyadic infix syntax
./k -g                       # diagnostic/debug output flag
```

At the console enter a single backslash (`\`) to display command help;
use `\0` for types, `\+` for primitive verbs, `\'` for adverbs, `\:`
for I/O, `\_` for reserved names and `\.` for assignment, functions
and control. Two backslashes (`\\`) or end-of-file exit. See chapter 8
for all commands. `KINIT` can name a startup script for an ordinary
interactive/script invocation; `KHOME` is a fallback script directory
(default under the user's home, `k/`). The immediate `-x` and `-e`
options exit before normal startup script loading.

K is an array language: one operation can act on a vector rather than
using a loop. Expressions normally evaluate right-to-left without the
usual arithmetic precedence; parentheses override this. Statement
sequences run from left to right. Bracket arguments evaluate right-to-left.

```k
1+2*3 / => 7
2*3+4 / => 14
(2*3)+4 / => 10
1 2 3+10 / => 11 12 13
1 2 3*4 5 6 / => 4 10 18
x:10;x+:2;x*3 / => 36
```

A space-separated run of numeric literals is a vector. Be careful with
negative literals: `3 -1` is a vector, `3-1` subtraction. A slash at
the beginning of a line or preceded by a space introduces a comment;
attached to a verb it can be an adverb. Semicolons separate general-list
items and arguments, or statements in a body. The console suppresses
ordinary assignment display; `-x` explicitly prints the final result.

## 2. Data types and namespaces

### 2.1 Type codes

Monadic `4:` returns the type code. An atom is a single item; homogeneous
vectors have negative type codes; general lists can contain any K values.
A one-character literal is an atom, not a length-one string vector:
enlist it when rank matters.

| Code | Type | Example literal |
| --- | --- | --- |
| 1 | integer atom | `42` |
| 2 | floating atom | `3.5` |
| 3 | character atom | `"a"` |
| 4 | interned symbol | `` `alpha `` |
| -1 | integer vector | `1 2 3` |
| -2 | float vector | `1.0 2.5 3.0` |
| -3 | character vector/string | `"abc"` |
| -4 | symbol vector | `` `a`b`c `` |
| 0 | general list | `(1;"abc";2 3)` |
| 5 | dictionary | `` .((`a;1);(`b;2)) `` |
| 6 | nil | `_n` |
| 7 | verb, projection, derived function or brace function | `{x+1}` |

```k
{4:x}'(1;1.0;"a";`a;1 2;1 2.0;"ab";`a`b;(1;"a");.();_n;{x}) / => 1 2 3 4 -1 -2 -3 -4 0 5 6 7
{4:x}'(!0;0#0.0;"";0#`;()) / => -1 -2 -3 -4 0
(4:"a";4:,"a";@"a";@,"a") / => 3 -3 1 0
^ (1 2 3;4 5 6) / => 2 3
^ (1 2;3 4 5) / => ,2
```

General lists use parentheses; commas enlist or join. Uniform items
may collapse into a homogeneous vector. The typed empty lists are
`!0`, `0#0.0`, `""`, `` 0#` `` and `()`; they are distinct.
Lists of lists can be rectangular or ragged. There is no separate
matrix object type. Numeric atoms extend over arrays recursively when
the operation supports it; incompatible list lengths report length errors.
Integers use the build's K integer representation; floats use doubles.
Special values: `0N` integer null, `0n` float null, `0I` and `-0I`
integer infinities, `0i` and `-0i` float infinities.

```k
(_n~_n;0N~0N;0n~0n) / => 1 1 1
_ic "ab\n" / => 97 98 10
```

Text uses double quotes, with backslash escapes such as `"\n"`,
`"\t"` and `"\""`. Symbols use a leading backtick, optionally a quoted
name. Symbols are convenient dictionary keys and handles on the K tree.

### 2.2 Dictionaries and the K tree

Monadic dot makes a dictionary from entry lists of the form
(key;value;optional attributes). To unmake a dictionary, use dot followed
by a space and the dictionary. Paths beginning with a dot are absolute
K-tree paths; the console normally begins in `.k`. Relative names refer
to the current directory or function scope. Use `\d` to navigate and
`\v` to list keys.

```k
d:.((`a;10);(`b;20));!d / => `a`b
d:.((`a;10);(`b;20));d[] / => 10 20
d:.((`a;10);(`b;20));d@`b / => 20
d:.();d[`k]:4;d[`k] / => 4
d:.((`a;10);(`b;20));d~.(. d) / => 1
```

Each entry can carry its own attribute dictionary. `a.` refers to
the attribute dictionary and `a..unit` to its unit entry. Attributes
are not the value of the variable. They can describe data and provide
dependency, trigger or GUI behavior (chapter 9).

```k
a:10;a..unit:`kg;(a;a..unit) / => (10;`kg)
```

For dynamic names, prefer a separate source entry following creation,
or explicitly evaluate a string/symbol. See the namespace caveat in
chapter 11.

## 3. Primitive verbs

The same glyph often names a **monad** (one argument) and a **dyad** (two
arguments). Context determines valence; append a colon to a primitive
to force the monad, for example `+:` is flip rather than plus.
Application uses juxtaposition for monads and infix for dyads, or brackets
(such as `+[2;3]`). Adverbs and amendment forms add further arities.
The following covers every primitive in the `\+` help menu.

### 3.1 Arithmetic and array operations

- `+`: monadic flip transposes a rectangular list of rows (scalar
  extension is allowed); dyadic plus adds numbers elementwise.
- `-`: monadic negate changes sign; dyadic minus subtracts.
- `*`: monadic first returns the first item, or the appropriate
  prototype for a typed empty list; dyadic times multiplies.
- `%`: monadic reciprocal computes floating 1/x; dyadic divide
  divides, using integer division for two integers.
- `^`: monadic shape reports the common dimensions of lists, stopping
  at an irregular dimension; dyadic power raises x to y.

```k
+(1 2 3;4 5 6) / => (1 4;2 5;3 6)
10+1 2 3 / => 11 12 13
-(1 2 -3) / => -1 -2 3
10-1 2 3 / => 9 8 7
*10 20 30 / => 10
*!0 / => 0
3*1 2 3 / => 3 6 9
%2 4 / => 0.5 0.25
5%3 / => 1
5%2.0 / => 2.5
^3 2#!6 / => 3 2
2^1 2 3 / => 2.0 4.0 8.0
```

### 3.2 Ordering, boolean masks and groups

- `|`: monadic reverse reverses item order; dyadic maximum also
  acts as OR on Boolean 0/1 data.
- `&`: monadic where expands nonnegative counts into indices;
  dyadic minimum acts as AND on Boolean masks.
- `<`: monadic grade up returns a permutation of indices for ascending
  order; dyadic less-than compares.
- `>`: monadic grade down gives descending grade; dyadic greater-than
  compares. Grade can reorder associated columns using a single permutation.
- `=`: monadic group returns lists of indices of equal values in first
  occurrence order; dyadic equals compares elements (numeric comparison
  is tolerant).
- `~`: monadic not maps numerical zero to 1 and nonzero to 0; a
  symbol argument can denote its attribute handle. Dyadic match
  tests entire values including their type and structure.

```k
|1 2 3 / => 3 2 1
2 5 1|3 4 2 / => 3 5 2
&0 2 0 1 / => 1 1 3
1 0 1&1 1 0 / => 1 0 0
<30 10 20 / => 1 2 0
x:30 10 20;x@<x / => 10 20 30
>30 10 20 / => 0 2 1
1 3 2<2 / => 1 0 0
1 3 2>2 / => 0 1 0
=3 4 3 4 4 / => (0 2;1 3 4)
1 2 3=1 2 4 / => 1 1 0
~0 1 0 2 / => 1 0 1 0
1 2~1.0 2.0 / => 0
```

### 3.3 Enumeration, indexing, find and randomness

- `!`: monadic enumerate produces zero-based indices for an integer
  count, or keys of a dictionary. Dyadic modulus is x modulo y, or
  rotation by x positions when y is a list. A symbol-vector key operand
  can also construct a dictionary where appropriate.
- `@`: monadic atom identifies an atom (a dictionary/function counts
  as an atom here); dyadic at indexes the first axis, selects dictionary
  keys or applies a monadic function. Triadic/tetradic at are amendment
  (chapter 5).
- `?`: monadic unique retains first occurrences. Dyadic find returns
  the first index, or the left count when absent. Other dyadic overloads
  draw/deal integers, floats, symbols or sample elements, and numerically
  invert monadic functions. A third argument gives an inverse guess.

```k
!5 / => 0 1 2 3 4
5!3 / => 2
d:`a`b!1 2;d[] / => 1 2
1!4 5 6 / => 5 6 4
-1!4 5 6 / => 6 4 5
(@1;@1 2;@.()) / => 1 0 1
10 20 30@2 0 / => 30 10
(1 2;3 4)@1 0 / => (3 4;1 2)
{x*x}@4 / => 16
?"raccoon" / => "racon"
10 20 30?20 / => 1
10 20 30?99 / => 3
x:-3?5;(#x;#?x;&/x<5) / => 3 3 1
x:5?10;(#x;&/x<10) / => 5 1
x:3?1.0;(#x;&/x<1.0) / => 3 1
x:-2?`a`b`c;(#x;#?x) / => 2 2
x:2?`"4";#x / => 2
1e-6>_abs 2.0-{x^2}?4.0 / => 1
1e-6>_abs 4.08746284125-(?[{2^x};17;4]) / => 1
```

Draw with replacement uses a nonnegative left count, deal without
replacement a negative count. `n?1.0` draws floats below one; `n?0`
uses a broad integer range. A symbol containing a single digit 1–8
requests randomly generated symbols of that length. Seed via `\r n`.
The inverse is numerical (secant iteration), not a symbolic solver;
non-invertible functions may fail or not converge.

### 3.4 Shape, strings and construction

- `_`: monadic floor (tolerant) or lowercase conversion; dyadic
  drop removes from the front for positive x and end for negative x.
  An index vector cuts y into segments at those offsets. Separate
  underscore from identifiers, which are reserved names.
- `,`: monadic enlist makes a one-item list; dyadic join concatenates.
- `#`: monadic count counts items (atoms count as one); dyadic take
  selects, cycles values if necessary, or reshapes using a dimension vector.
  A negative scalar takes from the end; a shape can have one inferred
  `-1` extent. Empty typed inputs supply their prototype for positive take.
- `$`: monadic format returns text; dyadic form parses text according to
  the left prototype (0, 0.0 or a symbol), or formats with a numeric width.
  Positive integer width pads left, negative pads right; a float such
  as 7.2 specifies width and decimal places. Short widths can overflow
  to asterisks. Desktop uses literal symbols for show/hide (chapter 9).

```k
_ 2.9 -2.1 / => 2 -3
_ "AbC" / => "abc"
2 _ "abcdef" / => "cdef"
-2 _ "abcdef" / => "abcd"
1 3 _ !6 / => (1 2;3 4 5)
,3 / => ,3
"ab","cd" / => "abcd"
#(1;"abc";2 3) / => 3
5#1 2 / => 1 2 1 2 1
-2#1 2 3 4 / => 3 4
2 3#!6 / => (0 1 2;3 4 5)
2 -1#"abcdef" / => ("abc";"def")
3#!0 / => 0 0 0
$123 / => "123"
0$"123" / => 123
0.0$"2.5" / => 2.5
`$"name" / => `name
5$123 / => "  123"
7.2$2.345 / => "   2.35"
```

Reshape validates dimensions before allocation: no negative extent other
than one -1, no ambiguous zero combined with -1, and an inferred
extent must divide the input count exactly. Excessive extent/depth
or overflow reports an error.

### 3.5 Execute, value and colon

- `.`: monadic execute evaluates source text, dereferences a symbol
  handle or makes/unmakes dictionaries as described in chapter 2.
  Dyadic dot selects by a path (including multiple axes, symbol keys,
  or nil selectors); it also applies a function to an argument list.
  Triadic and tetradic dot amend or trap errors (chapter 5).
- `:`: assignment, global assignment, early return, identity/replacement
  in amendments, forced monad, or conditional `:[...]` depending on
  context. The error-trap form uses bare colon.

```k
."2+3*4" / => 14
a:4;.`a / => 4
(1 2;3 4) . 1 0 / => 3
(1 2;3 4)[;1] / => 2 4
{x+y} . (2;5) / => 7
:[0;10;1;20;30] / => 20
```

Indexing is zero-based; `@` selects the first axis, brackets with
semicolons select at depth. In Kona, juxtaposing a data value and
a numeric vector can index at depth (unlike intended first-axis K3 idioms).

## 4. Adverbs

Adverbs derive functions from verbs/functions. Valence matters:
`+` is dyadic in `+/`, `+:` forces flip. A brace operand with one
argument invokes iteration or mapping rather than dyadic reduction.

### 4.1 Over and scan

- Over `/` with dyadic operand is a left-to-right reduction; with an
  explicit seed, start with the seed. Monadic over iterates to a fixed
  point or repeat; an integer left argument counts applications, a
  monadic predicate continues while true.
- Scan `\` with dyadic operand collects intermediate values; a seed is
  included for a nonempty argument. Monadic scan traces the iteration
  with the initial value and subsequent values; counted and
  predicate-controlled forms are also supported.
- Multivalent over/scan can take bracketed arguments, using the first
  argument as an accumulator and consuming the remaining lists together.
- Joining with `,/` concatenates a list of lists; string separator
  over joins strings and separator scan splits them.

```k
+/1 2 3 / => 6
10+/1 2 3 / => 16
*/1+!5 / => 120
+\1 2 3 / => 1 3 6
10+\1 2 3 / => 10 11 13 16
{x+y*z}/[0;1 2 3;10 20 30] / => 140
{x+y*z}\[0;1 2 3;10 20 30] / => 0 10 50 140
{:[x<2;x;_ x%2]}/16 / => 1
4 {x+2}/0 / => 8
{x<5} {x+1}/2 / => 5
4 {x+2}\0 / => 0 2 4 6 8
{x<5} {x+1}\2 / => 2 3 4 5
(1!)\1 2 3 / => (1 2 3;2 3 1;3 1 2)
,/(1 2;3 4) / => 1 2 3 4
","/("aa";"bb";"cc") / => "aa,bb,cc"
","\ "aa,bb,cc" / => ("aa";"bb";"cc")
```

Kona's seeded empty scan returns the seed atom instead of an enlisted
seed; see chapter 11. Use `+//` to reduce nested data with plus and
`,//` to flatten nested lists; a generic arbitrary function need not
have equivalent over-all behavior.

### 4.2 Each, each-right, each-left and each-pair

- Each `'` maps a monad over items, or applies a dyad pairwise to
  corresponding items (scalar extension). Compatible multivalent
  braces can be mapped via bracket arguments.
- Each-right `/:` holds the left operand constant and maps over the
  right. Each-left `\:` holds the right constant and maps over the left.
- Each-pair `':` applies a dyad to neighboring items (current with
  previous for subtraction); output length is one shorter than input.
  With a monadic function the same adverb is each-parallel (chapter 10).

```k
!:'2 3 4 / => (0 1;0 1 2;0 1 2 3)
"abc",' "def" / => ("ad";"be";"cf")
{x+y+z}'[1 2;10;100 200] / => 111 212
2#/:("alpha";"bravo";"charlie") / => ("al";"br";"ch")
0 1 2 3#\:"abc" / => ("";,"a";"ab";"abc")
-':1 3 4 8 10 / => 2 1 4 2
{x*x}':!5 / => 0 1 4 9 16
+/'(1 2;3 4) / => 3 7
+//(1 2;3 4) / => 10
```

Use an explicit monad (e.g. `#:'` counts lengths) where the bare
verb would otherwise create projections. Derived functions can be named
and reused: `sum:+/`, then `sum 1 2 3`.

## 5. Functions, assignments and control

### 5.1 Functions, scope, composition and projections

Brace functions take implicit `x,y,z` parameters inferred from the
body, or an explicit parameter list in brackets. Explicit `[]` can
define a nilad. Assignments inside functions are local by default;
`::` specifies a global. Return the last expression (a trailing
semicolon returns nil), or explicitly return with prefix colon.
Functions are first-class values. Missing arguments create projections;
operators can be partially applied, combined and composed. Use `_f`
for recursion referring to the active function. Nested functions can
capture enclosing bindings under Kona's historical context rules
(see chapter 11).

```k
f:{[a;b;c]a+b+c};f[1;2;3] / => 6
{x*x} 3 / => 9
f:{[]42};f[] / => 42
f:{a:x+1;a*2};f[4] / => 10
g:1;f:{g::x};f[7];g / => 7
f:{x+y+z};g:f[1;;3];(g[2];g[4]) / => 6 8
p:2*+;p[3;4] / => 14
f:{:[x>1;x*_f[x-1];1]};f[5] / => 120
f:{b:3;g:{b};b:4;g[]};f[] / => 3
f:{a:1;a;};_n~f[] / => 1
f:{:x+1;99};f[4] / => 5
```

With the optional `-2` mode, named dyadic functions may be used
infix as in APL, e.g. `over:{x/y}` followed by `(+)over 1 2 3`.
The default syntax is `over[+;1 2 3]`.

### 5.2 Assignment and amend

- `a:1` replaces a binding; `a::1` sets a global from a function.
  Augmented assignments such as `a+:1` apply the dyad to the old value.
  `a-:` applies monadic negate.
- `a[i]:v` replaces selected items; `a[i;j]+:v` amends at depth.
  Nil selectors choose all items in an axis. Repeated indices are
  visited in order. **List/vector `a[]:v` replaces the entire binding**
  (not necessarily elementwise replication).
- `@[a;i;f]` and `@[a;i;f;v]` return a copy amended at first-axis
  indices by a monad or dyad. `.[a;path;f]` and its four-argument
  version traverse a path; `()` denotes the entire object.
  Symbol handle targets amend the named binding instead and return the
  handle. A bare colon as the dyad replaces selected values.
- Conceptually `@[a;i;f;v]` is `.[a;,i;f;v]`; bracket indexed
  assignment to a global can be expressed through symbol-target dot.
  For an entire binding use empty path, distinct from a nil selector.

```k
a:10;a+:5;a / => 15
a:10;a-:;a / => -10
a:1 2 3;a[0]:7;a / => 7 2 3
a:2 2#1 2 3 4;a[0;1]+:2;a / => (1 4;3 4)
a:1 2 3;a[]:7;a / => 7
a:1 2 3;a[!#a]:7;a / => 7 7 7
@[1 2 3;1;-:] / => 1 -2 3
@[1 2 3;0 2;+;10] / => 11 2 13
.[(1 2;3 4);1 0;:;9] / => (1 2;9 4)
a:1 2;v:.[a;();+;1];(a;v) / => (1 2;2 3)
a:1 2;r:.[`a;();+;1];(r;a) / => (`a;2 3)
@[1 2 3;1 1;+;10 20] / => 1 32 3
```

Ordinary values have value semantics under amendment; retained copies
do not change as another binding is modified. Mapped files are treated
with native copy-on-write rules; do not overwrite or truncate a file
while a live mapping refers to it.

### 5.3 Conditional execution and errors

Conditional `:[test;then;test2;then2;else]` evaluates tests in sequence
and only the chosen branch. `if[test;statements...]` conditionally
executes a sequence, `do[count;statements...]` repeats it (count once),
and `while[test;statements...]` retests each iteration. Control tests
require a scalar integer; use vector reductions or counts for list tests.
Prefer array primitives to scalar loops when expressing data operations.

Trap errors with `@[f;arg;:]` (monadic) or `.[f;args;:]` (argument
list). Success returns (0;value), failure (1;message).
Prefix apostrophe signals a supplied string or symbol message. A prefix
backslash in a function is a stop/trace marker controlled by `\b`.
See [DEBUGGER.md](DEBUGGER.md) for continuation behavior.

```k
:[0;10;0;20;1;30;40] / => 30
x:1;if[x=1;x:9];x / => 9
x:0;do[5;x+:2];x / => 10
x:0;while[x<4;x+:1];x / => 4
@[{x+1};2;:] / => (0;3)
.[%;(3.0;4);:] / => (0;0.75)
@[.:;"1 2+3 4 5";:] / => (1;"length")
f:{:[x<0;' "negative";x]};@[f;-1;:] / => (1;"negative")
```

## 6. Reserved names and system functions

Names starting with underscore are reserved. These sections cover all
names listed by `\_`, including some whose valence in the help
listing is inaccurate.

### 6.1 System values

System values are evaluated without parentheses. Their values may depend
on the process, time, callback or current directory; the examples below
show how to inspect them, not portable fixed outputs.

| Name | Meaning and example |
| --- | --- |
| `_T` | UTC day count since 2035-01-01 plus fractional day, e.g. `_T` or `_dj _ _T` for today's UTC date. |
| `_t` | Integer UTC seconds relative to the same epoch (negative before 2035); `_gtime _t` gives date and time. |
| `_a` | Command-line argument strings, e.g. `#_a` counts them. |
| `_c` | Incoming message source address; inspect in `.m.g:{(_c;x)}`. |
| `_d` | Current K-tree directory symbol, e.g. `$ _d`. |
| `_f` | Current function, used for recursion: `{:[x=0;0;x+_f[x-1]]}`. |
| `_h` | Host name, e.g. `_h`. |
| `_i` | Current amendment/index callback context: GUI click handler `a..k:"last:_i"` reads the clicked index. |
| `_k` | Build date string, e.g. `_k`. |
| `_n` | Nil; check with `_n~value`. |
| `_p` | Local IPC port setting, e.g. `_p` in a server started with `-i 1234`. |
| `_s` | Workspace resource statistics (used, allocated, mapped, high-water); e.g. `_s`. |
| `_v` | Current global target under amendment; inspect `_v` in an amendment callback (or at the console). |
| `_w` | Current incoming message handle; e.g. `.m.g:{(_w;x)}`. |

`_m` and `_u` are reserved but not implemented. Do not rely on their
historical K meanings. Callback context is operation-specific, not
general implicit parameters; see GUI/event and IPC descriptions.

### 6.2 Numeric monads

The trigonometric functions use radians. The mathematical library
functions generally return floating results, also for integer
arguments, and operate itemwise over numeric data.

- `_acos`, `_asin`, `_atan`: inverse cosine, sine and tangent.
- `_cos`, `_sin`, `_tan`: circular cosine, sine and tangent.
- `_cosh`, `_sinh`, `_tanh`: hyperbolic functions.
- `_exp`, `_log`: natural exponential and logarithm.
- `_sqr`, `_sqrt`: square and positive square root.
- `_abs`: absolute value; preserves integer/float type.
- `_ceil`, `_floor`: intolerant mathematical ceil/floor, floating
  result. `_ceiling` is tolerant integer ceiling; primitive floor
  `_` is the complementary tolerant integer floor.

```k
_acos 1 / => 0.0
_asin 0 / => 0.0
_atan 0 / => 0.0
_cos 0 / => 1.0
_sin 0 / => 0.0
_tan 0 / => 0.0
_cosh 0 / => 1.0
_sinh 0 / => 0.0
_tanh 0 / => 0.0
_exp 0 / => 1.0
_log 1 / => 0.0
_sqr 1 2 3 / => 1.0 4.0 9.0
_sqrt 4 9 16 / => 2.0 3.0 4.0
_abs -2 3 -4 / => 2 3 4
_ceil 1.25 -1.25 / => 2.0 -1.0
_floor 1.25 -1.25 / => 1.0 -2.0
_ceiling 1.25 -1.25 / => 2 -1
```

### 6.3 Conversion, dates, environment, host and files

- `_bd`: serialize an ordinary K value to native IPC bytes.
  `_db`: decode that representation; not a historical K2/K3 binary
  interchange guarantee. Prefer data rather than executable objects.
- `_ci`: character from integer (low eight bits); `_ic` gives
  unsigned integer character codes.
- `_jd`: convert YYYYMMDD integer to the day count relative to
  2035-01-01, `_dj` is its inverse. `_gtime` converts UTC seconds to
  (YYYYMMDD;HHMMSS integers). `_lt` adds the host's implemented local
  offset (not a general DST calendar converter); `_ltime` combines
  that with `_gtime`.
- `_getenv`: read named environment variable; `_setenv` dyad sets
  a symbol name to a string value in this process.
- `_host`: symbol hostname/IPv4 address to integer, or integer
  to resolved hostname. Resolution is OS/network dependent.
- `_md5`: MD5 of text up to the first NUL byte, returned as 32 lowercase
  hexadecimal characters (not suitable for cryptographic security).
- `_size`: file size in bytes as a float, not K element count.
- `_exit`: exit the interpreter with an integer status; e.g.
  `./k -e '_exit 0'` returns success to the shell.

```k
x:(1 2;"ab";`name);x~_db _bd x / => 1
_md5 "abc" / => "900150983cd24fb0d6963f7d28e17f72"
_ci 65 66 67 / => "ABC"
_ic "ABC" / => 65 66 67
_dj 0 / => 20350101
_jd 20350101 / => 0
_dj _jd 20000229 / => 20000229
_gtime 3661 / => 20350101 10101
`KONA_MANUAL_TEMP _setenv "hello";_getenv `KONA_MANUAL_TEMP / => "hello"
"manual-size.txt" 6:"abc";_size "manual-size.txt" / => 3.0
```

For a real session try `_gtime _t`, `_lt _t`, `_ltime _t`,
and `` _host `localhost ``. Their exact outputs
depend on the environment or host representation; do not use
the local-time functions for arbitrary timezone/DST conversions.

### 6.4 Search, selection, deletion and hashing

- `_bin`: lower-bound insertion index of an item in an ascending
  sorted list; `_binl` searches a list of items.
- `_di`: delete indicated indices; for dictionaries delete indicated
  keys. `_dv` deletes all occurrences of a single value; `_dvl`
  deletes all values in the right list.
- `_hat`: without (list difference), or enumerate a numeric left
  count then remove the indicated values.
- `_in`: membership of one item in a list; `_lin` tests each item
  of the left list.
- `_hash`: **monadic** hash index builder. Pair the source list and
  hash table with `(x;_hash x)?y` for repeated exact-type lookups.
  Do not reuse the index after changing x; numeric tolerant find and
  hashed lookup need not agree.
- `_draw`: random integers from 0 to y-1 for positive y; a negative
  y draws without replacement from 0 to abs(y)-1; zero y draws floats.
  Left scalar count or dimension vector specifies output shape.

```k
10 20 30 _bin 25 / => 2
10 20 30 _binl 5 20 35 / => 0 1 3
"abcdef" _di 1 3 / => "acef"
1 2 1 3 _dv 1 / => 2 3
1 2 3 2 4 _dvl 2 4 / => 1 3
1 2 3 2 4 _hat 2 4 / => 1 3
3 _in 1 2 3 / => 1
1 4 2 _lin 1 2 3 / => 1 0 1
x:`a`b`c;(x;_hash x)?`b / => 1
a:2 3 _draw 10;(^a;&/(,/a)<10) / => (2 3;1)
a:4 _draw -10;(#a;#?a) / => 4 4
```

### 6.5 Matrix and radix functions

- `_dot`: vector inner product and compatible matrix/vector product.
- `_mul`: matrix multiplication.
- `_lsq`: least-squares solution using singular value decomposition;
  observations on the left and design **columns** on the right.
  Ill-conditioned problems may need scaling because small singular
  values are discarded. Supports multiple RHS.
- `_inv`: matrix inverse via least-squares machinery; prefer a
  well-conditioned nonsingular square matrix for an ordinary inverse.
- `_sv`: scalar from digits, mixed or repeated radix.
- `_vs`: vector from integer, scalar radix or mixed-radix vector;
  the vector-right case returns digits per source item.
- `_vsx`: extended vector-from-scalar, including a one-digit zero
  for scalar radix (ordinary `_vs` uses empty digits for zero).
  Positive fixed radices support bounded clock arithmetic.

```k
2 3 4 _dot 9 8 -2 / => 34
(2 3;4 5) _mul (1 0;0 1) / => (2 3;4 5)
a:1 2 3.0 _lsq (1 1 1.0;1 2 4.0);&/1e-10>_abs a-0.5 0.6428571428571429 / => 1
a:(2 0;0 4);&/,/1e-10>_abs (_inv a)-(0.5 0.0;0.0 0.25) / => 1
2 _sv 1 0 1 1 / => 11
24 60 60 _sv 1 3 25 / => 3805
2 _vs 11 / => 1 0 1 1
24 60 60 _vs 3805 / => 1 3 25
2 _vs 0 / => !0
2 _vsx 0 / => ,0
24 60 60 _vsx -60 / => 23 59 0
```

### 6.6 Text patterns

- `_sm`: string/symbol wildcard match, with `*`, `?` and bracket
  character classes. Supports applicable lists of strings/symbols.
- `_like`: glob-style matching with the implementation's alternate
  matcher, accepting strings and symbols/list of strings or symbols.
- `_rematch`: basic regular expression matching, not PCRE; returns
  flags, not capture groups. Use simple patterns and character classes.
- `_ss`: nonoverlapping starting offsets of a substring/pattern in
  a string; a symbol pattern can select whole words. Unlike glob
  matching it does not support a general arbitrary-length * wildcard.
- `_ssr[x;y;z]`: replace matches of y in x with z (string or supported
  replacement function); symbol pattern requests whole-word matching.

```k
("a.c";"foo.h";"bc") _sm "*.[ch]" / => 1 1 0
("roam";"rome") _like "r?me" / => 0 1
("roam";"rome") _rematch "r.me" / => 0 1
"Mississippi" _ss "issi" / => ,1
"Extract 15 words out of 1015." _ss `"15" / => ,8
_ssr["Adam had a pear";"a";"the"] / => "Adthem hthed the pether"
_ssr["Adam had a pear";`a;"the"] / => "Adam had the pear"
```

## 7. Files, serialization and communication

The numbered verbs `0:` through `6:` overload monadic and dyadic
operations. Paths are relative to the operating-system directory,
not the K tree. Use trusted data, disposable filenames and explicit
file formats. Native binary data and IPC are not compatible merely
because another product also calls its language K.

### 7.1 Text, native binary and raw bytes

| Verb and form | Operation |
| --- | --- |
| `0:f` | Read text file as a list of character vectors, split at line endings. An empty symbol reads one input line. |
| `f 0:t` | Write text; a string is written as-is, a list of strings writes a line for each item. Empty symbol writes to console. |
| `1:f` | Read native packed K data, using private memory mapping where eligible. |
| `f 1:x` | Write a native K value (overwrites the native file). |
| `2:f` | Read native K data into ordinary heap storage rather than retaining mapped data. |
| `f 3:x` | Append to native data without synchronous flush (filename left operand). |
| `f 5:x` | Append matching typed data with synchronous flush. Returns new item count when appending to an existing file. |
| `6:f` | Read raw bytes as character vector (no line splitting). |
| `f 6:x` | Write/overwrite raw character data, without implicit newline. Use an enlisted filename to append. |
| `4:x` | Return a type code (chapter 2). |
| `5:x` | Return a printable K representation of x, often executable for ordinary data. |

```k
"manual-lines.txt" 0:("alpha";"beta");0:"manual-lines.txt" / => ("alpha";"beta")
`manualdata 1:1 2 3;1:`manualdata / => 1 2 3
`manualdata 1:(1 2;"ab";`s);2:`manualdata / => (1 2;"ab";`s)
`manualdata 1:1 2;`manualdata 3:,3;2:`manualdata / => 1 2 3
`manualdata 1:1 2;`manualdata 5:3 4;2:`manualdata / => 1 2 3 4
"manual-raw.bin" 6:"abc";(,"manual-raw.bin")6:"de";6:"manual-raw.bin" / => "abcde"
4:"c" / => 3
5:1 2 3 / => "1 2 3"
x:(1 2;"abc";`b);x~. 5:x / => 1
```

For console output use `` ` 0: "hello\n" ``. For interactive input use
`` 0:` ``, where the symbol is empty. The notebook prompts for input when
the desktop is interactive; it is not a general stream redirection layer.

Native file extension and lookup are platform-dependent (notably automatic
extension addition); use the same path for save and read. Append requires
a matching compatible list/vector type, not an arbitrary scalar truncation
request. Never rewrite a file while live mapped data still refers to it.
Native data files are not transactional stores; there is no concurrent
writer locking contract. `_bd` and `_db` (chapter 6) provide native
wire representation in memory. `_size` reports raw disk bytes.

### 7.2 Field readers

Dyadic `0:` with a two-item descriptor supports simple text imports.
Text field codes: `I` integer, `F` float, `C` string, `S` interned symbol,
space to skip a field. Supply the descriptor and file name:

```k
"manual-fixed.txt" 0:("123abc";"456def");("IC";3 3)0:"manual-fixed.txt" / => (123 456;("abc";"def"))
"manual-table.csv" 0:("12,abc";"34,def");("IC";",")0:"manual-table.csv" / => (12 34;("abc";"def"))
```

For simple delimited text containing a header, use an enlisted delimiter:

```k
("IF";,",")0:"prices.csv"
```

This form returns a pair of column name symbols and column data. These
are simple field readers, not a fully general quoted CSV parser.
Use equal fixed widths and complete rows, with a single LF between
fixed-width text records.

Dyadic `1:` has two kinds of raw input descriptors: a character atom
(`"c"` bytes, `"i"` native integers, `"d"` native doubles), or
(types;widths) for binary fixed-width records.

```k
"manual-bytes.bin" 6:"ABCD";"c"1:"manual-bytes.bin" / => "ABCD"
"manual-bytes.bin" 6:"ABCD";("cc";1 1)1:"manual-bytes.bin" / => ("AC";"BD")
```

Binary field codes implemented for fixed widths are `c` one character,
`b` signed 8-bit, `s` signed 16-bit, `i` signed 32-bit, `j` native K
integer, `f` 32-bit float, `d` double, `C` fixed string, `S` symbol and
space to skip. Use native byte order and appropriate field alignment.
The help advertises additional codes (including date/time and `m`);
several are placeholders in the implementation. Do not use them as
working conversions. The fixed-width readers accept (name;byte
offset;byte length) as a file operand subject to mapping/alignment
limitations; ordinary monadic `0:`, `1:` and `2:` are not general
byte-range readers.

### 7.3 Native IPC

Start the server in a terminal:

```sh
./k -i 127.0.0.1:1234
```

In a second local Kona session:

```k
h:3:(`"127.0.0.1";1234)
h 3:"price:12.5"       / asynchronous send
h 4:"price*4"         / synchronous send, result 50.0
3:h                   / close outbound handle
```

Monadic `3:` opens an IPC connection using (host symbol;port integer),
or closes an integer handle. Dyadic `3:` sends asynchronously; dyadic
`4:` sends synchronously and returns the peer's result. The server
normally executes incoming K expressions; configure `.m.s` (monadic
asynchronous handler), `.m.g` (monadic synchronous handler) and `.m.c`
(connection-close expression) when an application needs custom handling.
For example on the server:

```k
.m.g:{x}              / echo incoming K data instead of executing it
.m.s:{last::x}
.m.c:"closed:1"
```

The system values `_w` (message handle) and `_c` (address) provide
incoming context. `_p` reports the configured port; listeners default
to localhost if no interface is specified. The native framing is
bounded (256 MiB payloads, nesting depth 256). There is **no
authentication or encryption**: remote evaluation is powerful.
Only enable it on a trusted, restricted network; never expose it
directly to an untrusted client or the public internet.

### 7.4 Raw HTTP and external calls

The headless HTTP listener `-h` is a minimal line-oriented service,
not a complete HTTP server, and is mutually exclusive with `-i`.
The handler `.m.h` receives the first one to three request lines as
literal strings (not executed request-source text). For a local
demonstration start `./k -h 127.0.0.1:8080` and define:

```k
.m.h:{[request] "HTTP/1.0 200 OK\r\nContent-Length: 5\r\n\r\nhello"}
```

The handler must be a brace function with one to three arguments,
and each argument receives a complete request line.
A raw client can use the dyadic `4:` host/port overload:

```k
(`"127.0.0.1";8080)4:"GET / HTTP/1.0\r\nConnection: close\r\n\r\n"
```

The client collects bytes until the peer closes the connection.
The listener is headless only; request accumulation is bounded and
there is no TLS or general HTTP parser/router. See the [network
tests](tests/README.md#networking-tests-and-limits).

Dyadic `2:` dynamically loads a native C entry point by library
filename and (function name;arity), up to seven arguments. This is
Kona's native K-object calling interface, **not** automatic conversion
to arbitrary C scalar prototypes. For example, given a trusted library
with a compatible three-argument function named add3:

```k
f:"./libexample.so" 2:(`add3;3)
f[1;2;3]
```

The library and symbol must exist and use the correct platform and
K-object ABI; loading executes native code. Consult the repository
[src/ckapi.txt](../src/ckapi.txt) and platform-specific build files.

For trusted local shell operations, `\echo hello` runs a command.
The empty-symbol variants `` ` 3:"echo hello" `` (launch) and
`` ` 4:"echo hello" `` (capture output lines) are additional
numbered-verb overloads. They are OS-dependent and not shell sandboxes;
never construct commands from untrusted input. Avoid these in parallel
workers. `_exit` exits the interpreter itself.

## 8. Console commands and debugger

All commands shown by a bare backslash are described here. Enter
these at the console as separate physical lines (not alongside ordinary
K source in a single semicolon sequence). A command can also be evaluated
from a correctly escaped string, e.g. `."\\p"`; backslashes in a string
are escaped.

| Command | Description / example |
| --- | --- |
| `\` | List commands; in a suspended/incomplete entry it instead cancels that level. |
| `\0` | Type help (chapter 2). |
| `\+` | Primitive verb help (chapter 3). |
| `\'` | Adverb help (chapter 4). |
| `\:` | Numbered I/O help (chapter 7). |
| `\_` | Reserved-name help (chapter 6). |
| `\.` | Assignment, amendment, brace functions and control help (chapter 5). |
| `\b [s/t/n]` | Show/set stop, trace or no-break mode. `\b t` traces marked expressions. |
| `\d [d/^]` | Show/change K directory. `\d .k` selects the usual root, `\d desk` enters a child, `\d ^` moves to its parent. |
| `\e [0/1/2]` | Show/set error handling: off, interactive suspension, or exit on error. `\e 1` enables inspection. |
| `\i [name]` | List invalid dependencies or direct source dependents of name, e.g. `\i price`. |
| `\l file` | Load a script using source/compiled resolution, e.g. `\l app.k`. |
| `\kr file` | Compile source to persistent .kr without running it, e.g. `\kr app`. |
| `\p [n]` | Show/set print precision; `\p 0` full setting, `\p 6` six significant digits. |
| `\r [seed]` | Set/query/reinitialize the PRNG seed; `\r 123` reproducible seed; `\r 0` random seed. |
| `\s [n]` | Show/set signed each-parallel subtask count; `\s 4` threads, `\s -4` POSIX processes, `\s 0` serial. |
| `\s file/name` | Step-load a file or arm a named brace for its next fully applied call. |
| `\t [n/expression]` | Show/set timer interval in milliseconds (`\t 0` disables); `\t +/!10000` times an expression. |
| `\v [d/^]` | List symbols in current, relative child or parent directory. |
| `\w` | Display workspace statistics. |
| `\command` | Run a trusted OS command, e.g. `\echo hello`; `\cd path` changes OS, not K-tree, directory. |
| `\\` | Exit; end-of-file also exits a normal console without listener. |

The `\a`, `\c`, `\m` and backtick backslash commands are currently
unimplemented. Do not confuse an unknown backslash shell command with
language-level execution. Use `\d` for namespace navigation.

Examples of interactive directory and timer usage:

```text
\d .k
\d demo
x:10
\v
\d ^
\d
ticks:0
.m.ts:{[] .k.ticks+:1}
\t 1000
\t
\t 0
```

A timer calls niladic `.m.ts` while the console/event loop is active.
Elapsed times, precision-dependent representations and resource
statistics are intentionally not fixed-value examples.

### Debugging and tracing

A prefix backslash expression in a brace marks a stop/trace point.
For instance this session prints the intermediate value and continues:

```text
\b t
f:{a:x+1;\ a;a*2}
f[4]
\b n
```

With `\b s` execution stops at the marked expression. Inspect local
values in the live monitor and enter `:` to resume with the original
value, `: expression` to substitute a value, or a single backslash
to abort. `\e 1` opens such a continuation on runtime errors;
`\e 0` returns to normal evaluation and `\e 2` exits on untrapped
error. Error traps do not suspend. Step with `\s f` or `\s app.k`,
then Return advances and backslash aborts.

```text
\e 1
4#3+"a"
type error
>  :100
100 100 100 100
\e 0
```

The monitor retains the actual evaluator continuation, not a replay of
the source, so completed side effects are not repeated. Nested prompt
errors open a new monitor; one backslash cancels that level. Inspection
uses isolated bindings, and changes are not committed to the suspended
call. It is not an external I/O sandbox. See [DEBUGGER.md](DEBUGGER.md)
for full prompt, Signal, cancellation and nested-step rules.

## 9. Reactive applications and desktop GUI

### 9.1 Dependencies and triggers

Add a formula string to a global variable's `..d` attribute.
The result is evaluated lazily when referenced, cached and invalidated
when an input changes. A manually specified value remains until an
input changes. Add a trigger expression to `..t` to execute after
successful ordinary specifications (same-value writes included).
Trigger execution is synchronous; a failed trigger does not roll back
the original write. Installing a formula result does not trigger;
active self-triggers are suppressed. Formulas/trigger expressions run in
the containing directory.

```k
a:10;b..d:"a+2";v:b;a:20;(v;b) / => 12 22
a:10;b..d:"a+2";b;b:99;v:b;a:20;(v;b) / => 99 22
a:1;last:0;a..t:"last:a";a:7;last / => 7
a:1;b..d:"a+1";b;last:0;b..t:"last:b";a:2;b;last / => 0
```

Use `\i` for sorted invalid dependency names, `\i a` for direct
lexical dependents (not a transitive runtime graph). To detach the
formula/trigger use `b..d:_n` or `a..t:_n`. Cycles error; dependency
installation and callbacks have explicit scope and reentrancy rules.
See [REACTIVE.md](REACTIVE.md).

### 9.2 Desktop (kgui)

Build with FLTK development libraries and `make kgui`. In the editable
notebook use Ctrl+Enter to run a physical line or exact selection;
results are inserted as K comments. Open/Save operate on plain-text
notebooks. The console language remains the same.

Literal symbol `show` applied with `$` opens a display on a symbol
handle or anonymous value; `hide` hides it without deleting the data.
Direct data edits use native assignment, dependencies and triggers.
A scalar/string displays as an aligned label and edit box, vectors
and column dictionaries as bounded scrollable grids. Other display
classes and attributes are available through `..c`:

```k
desk.price:10.0
desk.qty:3
desk.total..d:"price*qty"
desk.price..l:"Unit price"
desk.total..e:0
desk.enabled:1
desk.enabled..c:`check
desk.choice:`daily
desk.choice..c:`radio
desk.choice..o:`daily`weekly
desk.reset:" .k.desk.qty:3"
desk.reset..c:`button
desk.history:1 3 5 4
desk.history..c:`chart
desk..c:`form
desk..a:(`price;`qty;`total;`enabled`choice;`reset;`history)
`show$`desk
```

Forms arrange alternating vertical and horizontal groups; nested forms
align their own edit boxes. Additional classes include `plot` for XY,
`chart` for indexed Y series, `data`, `form`, `button`, `check` and
`radio`. Common attributes: `..l` label, `..h` tooltip, `..x`/`..y`
preferred dimensions, `..e` editability, `..f` format, `..fg`/`..bg`
colors, `..a` arrangement, `..o` options, `..k` click callback. Graph
attributes control line/point/stem styles and axis formats. Example:

```k
graph:(0 1 2;4 2 5)
graph..c:`plot
graph..style:`line
graph..xf:{($x)," s"}
`show$`graph
`hide$`graph
```

See [GUI.md](GUI.md) for all supported attributes, exact handler
arguments and constraints, plotting layouts, table clipboard, notebook
behavior, packaging, timers and optional IPC. Runnable examples are
in [misc/](../misc/). The desktop is not a complete historical K2 GUI.

## 10. Execution, parallelism and persistent scripts

### 10.1 Compiled evaluation

Kona automatically compiles supported expressions/functions into
verified stack instructions, allowing reusable brace functions to avoid
reparsing. Unsupported constructs retain the word-evaluator path.
Both are intended to implement the same K semantics; a program must
not assume any given form compiles. Array operations stay native and
should be preferred to scalar loops. Use `KONA_NO_IR=1 ./k` on shell
platforms supporting that syntax to disable normal native IR execution
for comparison/debugging. Interactive stepping intentionally uses the
word evaluator. See [compiled tests](tests/compiled.md).

### 10.2 Each-parallel extension

Monadic function `':` maps over items in order; dyadic `':` still means
each-pair. `-s n` at startup or `\s n` in the console sets subtasks.
Positive numbers reuse worker threads; negative counts use process
snapshots on POSIX; zero maps serially. Worker chunks have private
binding slots, and their global assignments do not merge back.
General worker functions can call ordinary functions and manipulate data,
but must not escape with callable objects or perform external I/O,
environment changes or process exit. Nested parallel calls run serially.
Reactive binding state has restrictions in general thread snapshots.

```text
\s 4
{x*x}':!8
0 1 4 9 16 25 36 49
\s 0
```

Use independent item computations for results stable across chunk
counts; the random streams are chunk-specific. See [EACH-PARALLEL.md](EACH-PARALLEL.md)
for thread/process and side-effect rules, and `make test-parallel`.

### 10.3 Persistent scripts

Save source as `example.k`, e.g.:

```k
square:{x*x}
answer:square 7
```

At the console:

```text
\kr example
\l example
answer
49
```

Compilation publishes `example.kr` without executing the script.
A load by extensionless name prefers the compiled sibling in each
searched directory, even if source is newer. Explicit `\l example.k`
bypasses it. Recompile explicitly after changes. Invalid compiled
artifacts fail before executing records; unsupported forms can be
kept as source fallback. This format is separate from native K data
serialization and has a version/dispatch ABI. See [KR.md](KR.md) for
format, validation, compatibility and `make test-kr`.

## 11. K2, K3 and Kona differences

Kona is not an exact reproduction of either historical interpreter.
This chapter records **reviewed** differences, not unverified claims
about every K release. K2 references are to the historical K2 reference
and user manuals as audited in [K2 reference review](tests/k2-reference.md)
and [K2 user review](tests/k2-user.md). K3 differences follow the revised
idiom corpus [K3 idiom review](tests/idioms.md). Those files preserve
source page/idiom numbers, comparison limits and original oracles.

### 11.1 Arithmetic, representation and formatting

| Topic | Historical behavior / porting guidance |
| --- | --- |
| Division | K2 integer division yields a float. Kona integer operands give an integer quotient; make either operand floating for means, proportions and rates. Kona integer 0%0 is 0N and float 0.0%0.0 is 0n, unlike the zero result documented for K2. |
| Null ordering | The tested K3 null/infinity examples differ. Kona returns 0n for max/min combinations below; do not assume historical null ordering. |
| Format width | K2 short positive width selects rightmost characters; Kona emits asterisks on insufficient width. Format first, then take a suffix for K2 truncation. |
| Exponent format | K3 example 1e-012 is printed as 1e-12 in Kona. Compare values, not old printer formatting or multiline layout of pairs. |
| Mixed-length string grade | The K2 user manual describes length-first then lexical order. Kona is lexical; sort by text, then stable grade by length for K2 ordering. |
| Radix expansion | K2 vector-from-scalar puts digits in rows and source values in columns. Kona returns digits per source item; transpose a rectangular result. K3 scalar-radix lengths likewise differ; specify a fixed radix vector if width matters. Zero with scalar radix gives empty digits in Kona's _vs; _vsx provides one zero digit. |
| Mixed numeric amendments | Replacing float items with integers can yield a heterogeneous list; use float replacement to stay homogeneous. |

```k
(5%3;0%0;0.0%0.0) / => (1;0N;0n)
5%2.0 / => 2.5
(-0i|0n;0i&0n) / => 0n 0n
2$2.345 / => "**"
-2# $2.345 / => "45"
c:("z";"aa";"b");c@<c / => ("aa";"b";"z")
c:("z";"aa";"b");d:c@<c;d@< #:'d / => ("b";"z";"aa")
+(10 _vs 1995 1996 1997) / => (1 1 1;9 9 9;9 9 9;5 6 7)
@[10 5 7 12 20.0;1 3 4;:;1] / => (10.0;1;7.0;1;1)
@[10 5 7 12 20.0;1 3 4;:;1.0] / => 10 1 7 1 1.0
```

### 11.2 Indexing, names, attributes and scope

- **K3 first-axis juxtaposition.** In ported K3 idioms, replace intended
  first-axis data indexing with explicit at; do not blindly rewrite
  function juxtaposition. Kona's data juxtaposition may traverse a path.
- **Whole-list replacement.** K2 examples use empty bracket assignment
  for scalar extension into existing list items. In Kona this replaces
  a list binding; explicit index selection replicates. Whole dictionary
  value assignment still preserves keys and can replicate a scalar.
- **Dynamic binding creation.** A parsed source entry resolves bare
  names before execution; dynamically creating a new name in a
  string evaluation does not make an already parsed bare-name read
  valid. Use a separate line or deferred text/symbol lookup. This
  also matters after replacing a namespace.
- **Attributes and unmake.** Use dot separated from an identifier for
  unmake; a leading dot attached to an identifier is an absolute name.
  Enter dictionary creation, attribute copy and qualified lookup as
  separate entries or evaluate copy and lookup dynamically. K2
  separate-line attribute examples work; a combined single-entry
  variant is not generally equivalent.
- **Scope.** The K2 captured-local snapshot example passes, but
  Kona retains its historical parent/grandparent linkage. Do not assume
  full strict lexical-closure equivalence.

```k
x:(1 2;3 4);x@1 0 / => (3 4;1 2)
x:(1 2;3 4);x 1 0 / => 3
x:1 2 3;x[]:0;x / => 0
x:1 2 3;x[!#x]:0;x / => 0 0 0
x1:4;."y1:x1";."y1" / => 4
a:1;a..note:"old";b:a;b..note:"new";."b.:a.";. "(a..note;b..note)" / => ("old";"old")
```

A single entry `x1:4;."y1:x1";y1` gives a value diagnostic in Kona.
The separate-line form works. This is not an assertion that all K2/K3
name-resolution semantics are implemented.

### 11.3 Functions, adverbs, traps and type/rank

| Topic | Kona behavior and porting approach |
| --- | --- |
| Underapplication and trap | K2 example traps a valence error from equality with one argument. Kona succeeds with a projection; supply the remaining argument. |
| Monadic Take-Each | K2 reports valence error for bare Take-Each; Kona returns projections. Use explicit monadic Count-Each `#:'` to get lengths. |
| Empty reductions | K2 describes a seeded empty fold returning an empty list (the text is inconsistent); seeded empty scan enlists the seed. Kona returns the seed scalar for both. |
| K3 rowwise find #153 | Use explicit brace mapping of each row instead of a chain that forms projections. |
| K3 pair cells #204 | Use a brace with explicit each-join at the inner level. |
| K3 over-all #511 | Native `+//` works; generic user-function over-all is not universally equivalent. Flatten first only for associative atomic reductions. |
| K3 conditional operation #518/#533 | Use an explicit monadic brace for counted zero/one transpose or reverse. |
| K3 singleton character reduction #371 | Kona returns the character instead of a type error. |

```k
r:.[=;0;:];(*r;4:r[1];r[1][0];r[1][1]) / => 0 7 1 0
#:'("tom";"alice";"mike") / => 3 5 4
(10+/!0;10+\!0) / => 10 10
x:(1 2;3 4);y:(2 1;4 3);{x?/:y}'[x;y] / => (1 0;1 0)
{x,'y}'[(1 2;3 4);(-1 -2;-3 -4)] / => ((1 -1;2 -2);(3 -3;4 -4))
ao:{[f;x]f/(,//x)};ao[+;2 3 4#1+!24] / => 300
1 {+x}/(1 2;3 4) / => (1 3;2 4)
0 {|x}/1 2 3 / => 1 2 3
+/,"a" / => "a"
```

K3 reshape malformed negatives and K2 inferred-dimension rules are
now validated by Kona. Primitive array operations, native binary layout,
rather than historical file/IPC products, are the compatibility target.
For formatting, numerical algorithms and remaining idiom rewrites such
as histogram rounding and normalized least squares, see the
[reviewed K3 idioms](tests/idioms.md).

### 11.4 Kona-specific facilities and limits

The following are modern branch facilities or local implementations,
not promises of historical K2/K3 interoperability:

- automatic bytecode and verified persistent scripts (`\kr`, .kr);
- each-parallel thread/process subtasks through monadic `':`;
- native live-continuation debugger and nested inspection;
- lazy dependencies and triggers with invalid-dependency inspection,
  consistent with the reviewed K2 rules for trigger suppression;
- optional FLTK desktop, notebook and locally implemented GUI classes;
- validated native IPC, raw HTTP and mapped binary data mechanisms;
- `-2` APL-style dyadic word mode and the alternate glob/regex and
  extended radix helpers.

No complete historical K2/K3 runtime or proprietary binary/IPC/GUI
interop is claimed. K2/K3 manual reviews record *observations*, not
blanket conformance. The deterministic regressions run with both
execution modes; historical mismatching K2 probes remain available via
`python3 tests/k2-user.py ./k --audit-differences` (intentionally nonzero).
Use `make test-compat` for the passing reviewed regression oracles,
`make test-manual` for this manual, and see the [test index](tests/README.md)
for further qualification.
