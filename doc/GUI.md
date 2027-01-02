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

## Native packaging

`make package-gui` creates a native archive under `dist/` (override
`GUI_DIST`). It never includes the headless interpreter and does not
install or upload anything.

- Linux: the ordinary dynamically linked `kgui` in a tar.gz containing
  `bin/kgui`, a desktop entry, documentation, license and examples.
  The target system needs compatible FLTK/X11 system libraries. Extract
  the archive and run `bin/kgui`; or stage/install the desktop files
  with `make install-gui PREFIX=/usr/local DESTDIR=/path/to/stage`
  (omit DESTDIR for a real installation). The headless `make install`
  is unchanged.
- macOS: a zip containing `Kona.app`, with executable, Info.plist,
  embedded documentation and examples. The package uses the separate
  `kgui-static` target with static FLTK and system frameworks, checks
  dynamic dependencies via otool and applies a local ad-hoc signature.
  This is not a notarized Developer ID distribution. Extract and open
  locally, or launch `Kona.app/Contents/MacOS/kgui` from Terminal with
  ordinary K arguments. Examples are in Contents/Resources/examples.
- Windows (MinGW/MSYS2): a portable zip with `kgui.exe`, examples
  and documentation. The distinct `kgui-static.exe` target uses a
  Windows GUI subsystem and static FLTK/compiler runtimes; objdump
  validates that only Windows system DLLs are imported. It does not
  copy arbitrary runtime DLLs or require MSYS at launch.

On macOS and Windows, supply the FLTK license matching your static build:

    make package-gui FLTK_LICENSE=/path/to/fltk/COPYING

Also supply it on Linux when packaging a static-FLTK binary.
`FLTK_STATIC_LDFLAGS` defaults to `fltk-config --ldstaticflags` and
can be overridden for a nonstandard static installation. The regular
`kgui` target retains its existing link recipe; `kgui-static` is separate
so changing a packaging option cannot silently reuse the dynamic executable.
Override `GUI_PACKAGE_BIN` only with a native compatible build.
The packaging tool requires Python 3 and usual native tools (ldd,
otool/codesign, or objdump); no packaging dependencies enter the interpreter.
`make test-gui-package` checks all three archive layouts using fixtures
without building or running foreign-platform executables.

## Notebook

The main desktop window contains a single scrollable, editable text
notebook. Type K directly; Enter inserts a newline. **Control+Enter**
(Command+Enter also works on macOS) evaluates the current physical line
or exactly the selected text. The Notebook menu offers the same action.
Select multiple lines for a complete function or a sequence of commands:
the native completeness scanner groups multiline constructs and each
complete console unit executes in order, stopping at the first error.
Native assignment suppression, backslash commands, debugger input and
ordinary K result printing are preserved.

Results, explicit K stdout (including `0:` and `6:`), diagnostics and
display feedback appear as K comment lines beginning with `/ `, immediately
below the executed line or the last line of the selection. Existing text
is never replaced automatically. The caret advances past the new output.
Re-evaluation adds new output; edit/delete old output normally. Output
from timers, display actions or remote IPC outside notebook evaluation
is appended at the end without moving the caret or deleting a selection.
Control bytes and malformed UTF-8 output are escaped. Buffered native output
remains limited to 256 KiB per evaluation/refresh (or explicit debugger
prompt); excess output is marked as truncated. Notebook source is not
automatically trimmed.

File > New, Open, Save and Save As operate on plain UTF-8 text, including
the displayed results. The window title shows the filename and an asterisk
for edits; New, Open and Quit ask to save unsaved changes. Open does not
execute source or reset the interpreter. Files up to 32 MiB can be opened
and saved; CRLF and UTF-8 BOM input are normalized to UTF-8 with LF.
Binary or invalid UTF-8 input is rejected without replacing the notebook.
Save writes a sibling temporary file and replaces the target only after
a successful write. Notebook files do not persist the live K workspace,
display windows or IPC connections. Use ordinary K persistence for data.

Startup script/option output before the window is created, arbitrary
native-library/subprocess stdout, stderr, and output of worker threads
are not redirected. Use literal symbols `` `show `` and `` `hide `` as the
left argument of dyadic Form/Format (`$`) to open/close displays:

    a:1 2 3
    `show$`a
    a[1]:99
    `hide$`a
    `show$`a

Show and hide requests are queued until the evaluator returns. A symbol
or symbol vector names the window(s); the last request for a path wins
within a refresh. Hiding an unopened path is a no-op; hiding a window
cancels its editor and releases view snapshots without deleting K data.
These symbols do not require or reserve K-tree variables. Relative names
are resolved in the caller's directory. Multiple windows for different
paths may be open simultaneously; showing an existing path raises its
window. A non-symbol value supplied to `show` creates an ordinary,
fresh binding in the current K directory and returns its absolute symbol
(e.g. `.k.s1`):

    h:`show$1 2 3
    `hide$h

Names `s0`, `s1`, etc. are allocated without overwriting existing
bindings, including nil-valued bindings. Assign attributes or amend the
generated binding by its returned name. Hiding leaves the binding intact;
normal K lifetime and deletion rules apply. Symbols and symbol vectors
continue to name existing bindings, not anonymous symbol-valued data.
The desktop supports ordinary K startup scripts and IPC.

## IPC

Ordinary outgoing K IPC operations are available with or without a
listener. Use `-i PORT` (defaults to localhost) or `-i HOST:PORT` to
enable incoming native Kona requests as well, for example:

    ./kgui -i 127.0.0.1:1234 misc/gui-demo.k

A separate Kona process may update GUI variables or evaluate a display
request using normal remote K operations. The existing IPC frame
decoder, message filters (`.m.g` and `.m.s`), close callback, and
`_p` / message context are reused. The GUI polls socket readiness
with a short (10 ms) FLTK timeout only when the listener is enabled.
A bounded batch of ready fragments is consumed per poll, avoiding an
extra timeout between a ready header and its body. Complete requests
and connection-close callbacks execute on the owning GUI evaluator
thread and refresh the views; partial frames do not
evaluate K or invalidate snapshots. IPC and timers pause during modal
debugger input. There is no background GUI interpreter thread.
The protocol permits remote K execution: enable the listener only on a
trusted, appropriately restricted interface. Synchronous outgoing calls,
large responses to slow peers and lengthy remote K operations can block
the GUI thread; use asynchronous requests where appropriate. A synchronous
call waiting for a peer that must first call this same GUI back can
deadlock because its listener is not pumped during the call. HTTP
listening (`-h`) remains a headless feature.

Double-click a data cell (or select it and press Enter), edit the text,
and press Enter to commit or Escape to cancel. The scroll bar addresses
the full vector, and mouse wheel scrolls the viewport. Blank ragged
cells cannot be edited. A character vector is treated as one string
cell, while a list of strings is a column. A directory is displayed as
independent named columns, without padding its underlying vectors.
Use arrow keys, Home/End, Page Up/Down, and Tab to navigate (including
across pages). Ctrl+C / Command+C copies the current rectangular page
selection as tab-separated text, quoting tabs, newlines and quotes.
Column labels and row indices are not included. Selection/copy is
limited to the current viewport and 1 MiB of text.

Ctrl+V / Command+V pastes rectangular TSV starting at the selected cell.
Quoted fields, embedded tabs/newlines, doubled quotes and CRLF are
supported. Paste is limited to 1 MiB and 4096 cells; it can extend beyond
the page into existing rows, but never into ragged holes or new columns.
The bridge preflights all targets, static editable flags, and default
typed conversions. It then applies ordinary native amendments in row-major
order, with exactly one normal validation/update/trigger path per attempted
cell. Function-valued editability and custom validators execute only
during actual amendment. If a callback fails or a previous trigger changes
a later cell, paste stops and reports the number of successful edits.
This is not a transaction: completed writes remain, and a trigger error
can occur after its own amendment was applied.

Plain brace functions and dispatch-only primitive/adverb functions display
their bounded source text in data cells. Enter or double-click edits that
source (rather than a custom display format). Submitting evaluates the
replacement expression in the cell's owning directory; it must return a
function. This intentionally permits K code execution on an explicit
single-cell edit, and any side effects of the expression are not rolled
back. Normal editability, custom validators, update functions and
triggers still apply. The editor checks function identity before commit.
An unchanged source retains the existing function. A changed source can
create a new function; it does not preserve the old
closure's captured environment. Projections, foreign or general composed
word functions and oversized sources show a noneditable placeholder.
Clipboard paste into function cells is rejected (no speculative evaluation).

## Implemented tier

- `data`: scalar, homogeneous vector, mixed scalar/string list,
  dictionary of uneven columns, and general lists containing numeric
  or other non-string vectors as columns. The outer list index is the
  column and the inner index is the row, so editing row 1 in column 0
  of `m:(1 2;3 4)` performs the native equivalent of `m[0;1]:...`.
  Scalar values and strings use a label beside an edit box.
  Unsupported deeper nested items are visibly marked and cannot be
  edited. Columns can resize. The grid retains only visible-page FLTK
  row geometry (at most 1000 rows), not one row/widget per element.
  Its absolute scroll position is a K-width integer; the scrollbar maps
  proportionally for ranges beyond FLTK's int limit. There is one
  reusable editor. Up to 4096 columns are displayed.
- `check`: scalar integer checkbox or integer vector (up to 512
  controls; indexed edits preserve the vector).
- `radio`: symbol atom and symbol-vector `..o` options (up to 512).
- `button`: execute a character-vector expression in the owner's
  directory or invoke a K function. A dictionary explicitly classified
  as `button` creates a group of up to 512 buttons, one for each child
  expression/function. Child `..l` labels affect presentation, never
  the action path.
- `chart`: line series plotted against their zero-based indices.
  `plot`: coordinate scatter series: first numeric column is X,
  subsequent columns are independent Y series sharing X. A single
  vector remains an indexed line series. A dictionary whose displayed
  children are all two-column lists of coordinate vectors instead
  supplies independent named (X;Y) pairs, each with its own X coordinate vector.
  For example, ``p.a:(0 1 2;10 20 30);p.b:(0 2;3 4);p..c:`plot``
  plots two series; its Y callback addresses are `p.a` and `p.b`
  with `_i=(1;row)`. An unnamed list of pairs, e.g.
  `((0 2 4;10 20 30);(1 3;40 50))`, also supplies independent
  X/Y series; its callback path is the root binding and
  `_i=(pair;1;row)`. For ordinary shared-X columns the previous
  representation and callback indices are unchanged.
  Mixed general lists of numeric atoms are accepted as series;
  nonnumeric, null and infinite items are skipped. Ragged X/Y pairs
  stop at the shorter column. Up to 32 series.
  The axes show numeric ticks and the legend identifies series.
  Wheel zooms horizontally around the cursor; drag pans; double-click
  resets the horizontal view unless a selected point defines a double-
  click action. Click near a point to mark it and report the original
  index and coordinates. Picking examines representatives retained by
  nearby pixel buckets (first, last, minimum, maximum), so a dense plot
  does not promise the exact nearest hidden point. Click callbacks use
  the Y series binding and actual source index. Static series-level
  `..fg` overrides the palette. A graph-level integer `..bg` sets
  the plot background. Indexed or function-valued foreground colors
  and point backgrounds are evaluated only for distinct visible cached
  representatives (at most four per pixel bucket per series); a child
  series' scalar background also styles its markers. Unstyled series
  allocate no point-style cache. Lines use the series color, and styled
  representatives are marked individually; stem segments use their
  point color. The selected point's `..f` formats its Y value in
  point feedback, not every point or the axis labels. The optional Kona extension `..style` accepts
  the symbols `line`, `points` and `stem` (vertical lines to zero).
  A graph-level setting supplies the default for its series, and a
  series binding can override it. The default is line for indexed
  series and scatter for XY series. Explicit line style connects unordered
  X coordinates in source order. Sparse paths retain every vertex; dense
  paths use consecutive source blocks with first, last and X/Y extrema
  (up to six representatives per horizontal cache pixel). Missing samples
  break paths; visible segments are clipped at the X viewport even when
  both endpoints are outside. Dense paths are approximations, not a
  guarantee of every hidden turn. Stem style includes zero
  in the Y range. Dictionary `..l` labels name table columns and plot
  series; an explicit empty character vector suppresses the label instead
  of falling back to its name. The range is reset on a change to the X
  bounds. Dense samples
  retain per-pixel extrema; ordered lines do not connect across
  missing indices between pixel buckets. Ordinary repaint uses only
  the prepared cache, even while K is suspended and the owning data
  references have been released. Evaluation refresh recalculates
  bounds. Monotonically increasing (or equal), finite X coordinates
  use binary searches to delimit the visible interval before reduction.
  Unordered or missing X coordinates still require a scan. Picking uses
  the existing bounded per-X bucket cache, independently of path reduction.
  No new graph library is required.

  Graph-level `..xf` and `..yf` are Kona extensions for custom X and Y
  tick labels: a monadic function receives the numeric tick (float), or a
  niladic function supplies a fixed label. The result must be character
  text; invalid/oversized results fall back to numeric labels. For example
  `p..xf:{($x)," s"};p..yf:{($x)," V"}`. Callbacks run only while
  preparing ticks after data/viewport/tick-count changes, never in paint.
  They receive the graph's absolute path in `_v` and an empty index
  in `_i`. Labels are bounded and may be clipped to the available margin.
- `form`: embedded recursive child displays. A dictionary defaults to
  `form` if an immediate child has a non-data display class (including
  one recursively inferred as a form); otherwise it is a column
  dictionary. Explicit `data` alone does not force a form.
  Explicit `..c` overrides the inferred class. Forms default to a
  vertical arrangement in dictionary order; `..a` supplies nested
  symbols, with alternating vertical/horizontal groups. For example:

      desk.price:10 20 30
      desk.price..c:`data
      desk.enabled:1
      desk.enabled..c:`check
      desk.graph:10 20 30
      desk.graph..c:`chart
      desk..a:(`price;`enabled`graph)
      `show$`desk

  This puts price above enabled and graph, which sit next to each other.
  Multiple scalar edit boxes in a form share a label-column width and
  a common edit width (limited by the narrowest scalar pane), including
  horizontal groups and empty labels. They realign on refresh and resize.
  A nested form aligns its own immediate scalar children independently.
  A form can contain another form. Arrangement leaves refer to immediate
  child keys; unknown, duplicate or malformed names fall back to
  dictionary order. An explicit arrangement can omit children. Unchanged
  arrangements retain their widgets; structural changes rebuild the
  affected form. The outer window scrolls when the preferred dimensions
  exceed the available space. At most 256 immediate children and 24
  levels of embedded forms are supported.

See `misc/gui-form-demo.k` for a single-window reactive example.

## Display attributes

In addition to `..c`, `..a`, `..l` (label) and `..o` (options),
`..h` provides a tooltip. Positive integer `..x` and `..y` set
minimum preferred dimensions in approximate character and line units,
respectively; these are practical FLTK layout hints, not exact K2 font
metrics.

- `..e`: editable integer atom/vector/list or niladic/monadic function
  returning an integer flag. For nested matrices, list attributes can
  supply per-column and per-row values.
- `..f`: formatter, a niladic or monadic function returning character
  text, or indexed static character text.
- `..fg`, `..bg`: foreground and background colors, as six decimal
  digits RR GG BB (each channel 00..99), either integers, indexed
  attributes, or niladic/monadic functions returning an integer.
- `..ins`, `..del`, `..f1` through `..f12`, and `..ctrl_a` through
  `..ctrl_z`: keyboard events on a selected grid cell. Explicit callbacks
  take precedence over built-in keyboard shortcuts, including copy/paste.
  No insertion/deletion occurs by default.
- `..k`, `..kk`, `..kr`: K character-vector expressions executed
  in the owner's directory on a left click, double click, or right
  click respectively. A custom double-click action replaces default
  double-click editing; Enter still starts the editor.
- `..kl` and `..klr`: optional text labels for left/double and right
  click actions on table cells or plot points. Kona now displays nonempty
  labels in a native FLTK message popup (plot labels include the selected
  coordinates). Dismissing it runs the deferred action once, if present.
  Labels can also appear without a click expression. Double-click editing
  remains available when there is no double-click action; unlabelled plot
  picks continue to report notebook feedback. Popup placement and modality
  are Kona's interpretation of the historical attributes, not an exact
  reproduction of the original GUI.
- `..g` (validation) and `..u` (update): retain native typed
  conversion, validation and amendment behavior. Validation gets the
  literal edited text and amendment context, not generated source code.
  Native amend handles the update function and triggers.

Monadic format/color/editability functions receive the actual cell
value. Callback context uses `_v` (absolute binding symbol) and
`_i` (empty list for whole-object, scalar index for one dimension,
two integers for matrix cells or named XY pairs, and three for unnamed
independent XY pairs). Explicit empty `..l` labels suppress headings and control/column
labels where applicable; missing labels retain their name fallback.
Integer `..bg` and `..fg` style form backgrounds and headings.
Native check, radio and button controls also accept colors, including
indexed check colors and monadic or niladic color functions. Dictionary
button children can override their group's scalar colors.

Presentation functions should be
read-only and inexpensive: the frontend evaluates them only while
preparing visible cells or plotted representatives (or reporting a picked
point), outside the FLTK paint routine. This tier does
not enforce callback purity; mutations from a formatter may only appear
on a subsequent refresh. Format failure is indicated in the cell;
invalid colors fall back to defaults. A statically read-only grid cell
will not start an editor; function-valued editability is evaluated only
before actual native mutation.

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
The optional native IPC listener is driven by the GUI thread as above.
The existing live-continuation
debugger is available when a command is submitted in the console:
`\e 1` enables error suspension, `\b s` enables Stop, and `\s name`
arms function stepping. A small modal input dialog reads the native
debugger prompt; diagnostics and inspected values appear in the notebook.
Enter an expression to inspect the suspended context, `:` to resume
Stop, `:expr` to replace the failing value, or apostrophe to propagate
an error. Cancel (or a single backslash) aborts the current suspension.
At a step prompt, Return continues and Cancel aborts. Nested debugger
prompts retain the existing independent continuations.
The monadic zero applied to an empty symbol reads one line via the same modal
input path; Cancel returns nil. Explicit raw stdin streams are rejected.
Timers and deferred refreshes are paused during a prompt; widget
callbacks cannot evaluate K recursively. Display requests from debugger
inspection are rejected because inspection owns temporary K state.
Display callbacks, validators, timers and presentation functions are
noninteractive; they do not open input/debugger dialogs.
The FLTK timeout implements the existing `\\t` / `.m.ts` timer callback
on the desktop thread. There is no permanent rendering loop: after
evaluation, a coalesced refresh reads displayed values (including lazy
dependencies), and FLTK then draws damaged windows. On a timer refresh,
an editor can remain active when its original cell remains unchanged;
a conflicting rebind cancels the edit rather than overwriting new data.
Long-running K operations still block this thread; the initial tier
does not provide asynchronous interruption of running K operations.

## Tests

    make test-gui        # C binding, no FLTK or display needed
    make test-gui-path   # standalone bounded path/cache and clipping tests
    make test-gui-ipc    # loopback IPC pump, no FLTK or display needed
    make test-gui-package # portable archive layout fixtures
    make kgui
    ./kgui --gui-self-test # construct widgets, assert bounded 10M-row page
    make test-gui-notebook # both evaluator modes, notebook file roundtrip (no display)

The first target tests both native and word evaluation, including
aliases, dependencies/triggers, indexed edits, validation/update,
read-only cells, ragged columns, strings, symbol options, matrix
amendments, format/color/editability functions, clicks, automatic forms
and timer callbacks. The second self-test constructs FLTK widgets and
checks the large table viewport, recursive arrangement, stable child
identity, scalar edit-box alignment on resize and refresh, matrix
copy/paste, quoted TSV, dictionary buttons, display request order,
coordinate sample cache/picking, independent series,
graph styles, empty labels, native control colors, bounded point styles,
anonymous bindings, sorted zoom and gaps, and notebook line/selection
execution and output bounds
without showing windows. Bridge tests also cover paste preflight,
trigger-induced conflicts, native callbacks and partial completion, plus scripted
console output, input, nested suspension, resume, stepping and abort. Actual interaction and
the macOS and Windows backends require testing on the target systems.

See also `misc/gui-events-demo.k` for keyboard callbacks, point picking
and a dictionary of show/hide buttons; `misc/gui-plot-demo.k` demonstrates
independent series, styles, missing samples and click labels.

Next priorities: native interactive and packaging qualification on target
platforms, and further K2 compatibility where a demonstrated application
needs it.
Dense arbitrary paths and point styling remain display-resolution
approximations; exact historical popup presentation, projected/foreign
function source reconstruction and native interactive qualification remain
outside the implemented tier.

Compatibility references: [K user manual, display classes](https://nsl.com/k/k2/k295/kusrlite.pdf#page=46) and [K graphical-display attribute overview](https://habr.com/en/articles/205844/).
