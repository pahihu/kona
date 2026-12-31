# Kona desktop (kgui)

FLTK is the desktop toolkit. It was chosen over Nuklear to reduce the
amount of platform, text-editing and widget maintenance needed. The
ordinary `k` executable, `make all`, library, and server builds remain
headless and do not require FLTK or a C++ compiler. No GUI objects enter
the K object format or the persistent-script dispatch ABI.

## Build and run

Install FLTK development headers and libraries (1.3 or 1.4) and a C++11
compiler, then:

    make kgui
    ./kgui misc/gui-demo.k

FLTK's `fltk-config --cxxflags` and `--ldflags` supply the platform
requirements. Override `FLTK_CONFIG`, `FLTK_CXXFLAGS` or `FLTK_LDFLAGS`
when using a nonstandard installation. For example, on macOS with
Homebrew, use `make kgui FLTK_CONFIG="$(brew --prefix fltk)/bin/fltk-config"`
if fltk-config is not on PATH. On MinGW use an FLTK build for the same
compiler/architecture as Kona (and override LDFLAGS if the existing
static runtime option is incompatible with the installed FLTK library).
Nothing installs automatically, and the headless target remains default.

The desktop command field accepts K expressions and ordinary backslash
commands. The Show field opens an existing K-tree variable. K scripts can
also use the desktop-only binding `show`:

    a:1 2 3
    show$`a
    a[1]:99

The show request is queued until the evaluator returns. Relative names
are resolved in the caller's directory. Multiple windows for different
paths may be open simultaneously; showing an existing path raises its
window. The desktop supports normal K startup scripts; listening flags
`-i` and `-h` are rejected (use `k` for the server side).

Double-click a data cell (or select it and press Enter), edit the text,
and press Enter to commit or Escape to cancel. The scroll bar addresses
the full vector, and mouse wheel scrolls the viewport. Blank ragged
cells cannot be edited. A character vector is treated as one string
cell, while a list of strings is a column. A directory is displayed as
independent named columns, without padding its underlying vectors.

## Implemented tier

- `data`: scalar, homogeneous vector, mixed scalar/string list,
  dictionary of uneven columns. Unsupported nested items are visibly
  marked and cannot be edited. Columns can resize. The grid retains
  only the visible page's FLTK row geometry, not one row/widget per
  element. The absolute scroll position is a K-width integer; the
  FLTK scrollbar maps proportionally for ranges beyond its int limit.
  There is one reusable cell editor. Up to 4096 columns are displayed.
- `check`: scalar integer checkbox.
- `radio`: symbol atom and symbol-vector `..o` options.
- `button`: execute a character-vector expression in the owner's
  directory or invoke a K function.
- `chart` and `plot`: initial bar and line renderers using index-based
  numeric series and pixel-column extrema; dictionary columns can be
  separate series. This is not yet K2's full coordinate/interaction
  contract. Paint currently scans numeric series; cache the reduced
  samples and extend axes, legends, coordinate pairs and zoom later.
- `form`: explicitly classified dictionary, with a launcher for each
  child display; not yet recursive in-window form arrangement.

The `..c`, `..l`, `..e` (integer scalar/vector), `..o`, `..g` (validation)
and `..u` (update) attributes are supported at the indicated tier.
Validation gets literal edited text and amendment context, not generated
source code. Native amend handles the update function and triggers.
Without a validator, default typed conversion checks numeric input,
including special K null/infinity spelling. User-defined formatting
(`..f`), function-valued editable attributes and click callbacks remain
future work, as do exact K2 automatic form classification, layouts,
vector controls and complete plotting semantics.

## Ownership and refresh

The pure C bridge owns all evaluator interactions. Frontend values are
read-only owning references, and there are no retained dictionary slots
or vector pointers across evaluator events. Before evaluating K or
amending a cell, drop the views' references to avoid forcing expensive
copy-on-write copies. The native amendment path remains authoritative;
it handles aliases, mapped data, dependency invalidation, update and
trigger functions. Validation may execute K, so resolve the target
again afterward. A failed trigger does not roll back a completed native
specification.

K evaluation, FLTK and timer callbacks run on the same thread.
The GUI does not run the terminal debugger or a network listener.
The FLTK timeout implements the existing `\\t` / `.m.ts` timer callback
on the desktop thread. There is no permanent rendering loop: after
evaluation, a coalesced refresh reads displayed values (including lazy
dependencies), and FLTK then draws damaged windows. On a timer refresh,
an editor can remain active when its original cell remains unchanged;
a conflicting rebind cancels the edit rather than overwriting new data.
Long-running K operations still block this thread; the initial tier
does not provide an asynchronous stop/debugger frontend.

## Tests

    make test-gui        # C binding, no FLTK or display needed
    make kgui
    ./kgui --gui-self-test # construct widgets, assert bounded 10M-row page

The first target tests both native and word evaluation, including
aliases, dependencies/triggers, indexed edits, validation/update,
read-only cells, ragged columns, strings, symbol options and timer
callbacks. The second self-test constructs FLTK widgets and checks the
large table viewport without showing windows. Actual interaction and
the macOS and Windows backends require testing on the target systems.

Next priorities: recursive form arrangement, exact K2 chart/plot and
attribute semantics, keyboard/selection/clipboard improvements, cached
plot reduction, desktop error presentation and native packaging.
