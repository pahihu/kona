# Console stepping, Stop/Trace and Signal

K2 reference manual chapter 10 (pp. 171–175) and Step (p. 202).

## Step

The argument selects the operation:

- `\s` reports the each-parallel subtask count.
- A complete signed decimal argument changes that count, including zero.
  Overflow and negative counts on native Windows remain domain errors.
- `\s file` steps through a script, using normal load resolution
  (explicit extensions, compiled sibling before source, then KHOME).
  Source scripts pause before each physical line; compiled scripts pause
  before each stored source record. Press Return to execute, or enter
  a single backslash to abort without executing that item.
- If no file matches, `\s name` arms the next fully-applied brace call
  resolved through that binding, including a qualified name. The function
  is not invoked until the user calls it with its arguments. The full
  function is displayed followed by statement prompts. Enter Return
  for each statement or backslash to abort. Completed side effects are
  not rolled back. Stepping is one-shot and includes nested word-evaluator
  statement sequences. A new named request replaces the old one.

Numeric settings do not clear a pending named step. A matching filename
takes precedence over a function with the same name; use the qualified
function name to distinguish them. Debug stepping declines native IR
dispatch and each-parallel for the duration of a pending/active request,
without discarding cached programs or changing the configured count.

## Stop / Trace

A prefix backslash in a function expression takes effect after evaluation
of the expression, with or without leading whitespace; postfix scan and
each-left retain their existing meaning. The break flag is:

    \b t     / print the value, then continue with the same value
    \b s     / stop; : resumes with the value, \ aborts
    \b n     / do nothing to the value

The stop prompt is a live continuation. Enter a K expression to inspect
the current parameters, locals and globals (for example `x+a`). A plain
colon resumes with the previous value, and `: expression` can replace it.
Each prompt evaluation uses an isolated workspace snapshot with the
innermost visible local bindings overlaid; prompt assignments are not
committed to the live activation. This avoids overwriting borrowed word
slots or parser state. The snapshot is not an external I/O sandbox.

## Signal

    SQRT:{:[x<0;' `"domain error";x^0.5]}
    @[SQRT;-4.0;:]     / (1;"domain error")

A prefix apostrophe evaluates its right expression and raises an error
with the supplied symbol or character message. Ordinary each, each-pair
and each-parallel remain postfix adverbs. Explicit signals preserve
their message in error traps; the console does not add a second "error"
suffix. The existing diagnostic buffer bounds the message to 255 bytes.

Interactive `\e 1` suspends before leaving the failing primitive or
application. Its C evaluator activation is the continuation: the saved
operands and caller statements remain live, and already executed side
effects are never replayed.

    4#3+"a"
    type error
    4#3+"a"
    at +
    >  :100
    100 100 100 100

Enter a bare apostrophe or apostrophe followed by a message to abandon
the current function and signal the caller; the next prompt can inspect
that caller's own locals and replace the failed call. Repeat to propagate
through multiple callers. Explicit function signals first suspend at
the calling application. A backslash aborts only the current suspension.
Errors caught by @ or . error traps do not suspend.

The interactive error mode intentionally uses word evaluation so native
IR fast paths cannot unwind a live continuation. `\e 0` restores ordinary
native bytecode eligibility; noninteractive and worker execution is unchanged.
The source/body and operation label are displayed rather than an exact
source-token caret. Parse-time failures at the top-level console still use the old monitor
because there is no executed primitive to resume.

Errors in a live prompt command under `\e 1` create a nested suspension:

    4#3+"a"
    type error
    4#3+"a"
    at +
    >  "abc"[3]
    index error
    "abc"[3]
    at application
    >>  \
    abort
    >  :100
    100 100 100 100

Each extra `>` denotes an independently suspended prompt command.
One backslash cancels that command and returns to the preceding live
monitor. A replacement resumes the innermost failed operation; if the
child command was itself a replacement, its completed result resumes the
parent. For parse errors within a prompt command, a replacement stands for
the entire command result, not a primitive; no text is replayed.
Apostrophe propagates only within the child command's caller chain.
Each command has its own evaluator snapshot, and a child command cannot
modify the suspended parent bindings. The live-monitor depth is limited
to 16; a further failure cancels only the attempted command. Error mode
zero does not introduce nested error suspensions during stop inspection.

Replacement values
must be ordinary data (not functions); snapshot cloning of callable
descriptors follows existing Kona clone semantics, so captured-function
evaluation in inspection is not guaranteed. Prompt changes to locals and
globals are intentionally not committed.

Run `make test-debugger` for default and word-mode expressions and
POSIX console regressions, plus the normal debug, bytecode, K2, idiom,
reactive, persistent-script and each-parallel suites.
