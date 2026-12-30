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

The stop prompt is a live continuation. It intentionally accepts only
resume/abort, not arbitrary K expressions: reentering the old console
monitor during a live activation would overwrite evaluator state.

## Signal

    SQRT:{:[x<0;' `"domain error";x^0.5]}
    @[SQRT;-4.0;:]     / (1;"domain error")

A prefix apostrophe evaluates its right expression and raises an error
with the supplied symbol or character message. Ordinary each, each-pair
and each-parallel remain postfix adverbs. Explicit signals preserve
their message in error traps; the console does not add a second "error"
suffix. The existing diagnostic buffer bounds the message to 255 bytes.

The legacy error monitor still opens only after failed evaluation has
unwound. A standalone apostrophe in that prompt leaves one monitor
level; a prefix signal with a message reports it and leaves that level.
Full K2 caller-stack reconstruction, replacement-value resume after
a failed primitive, and exact caller-frame source/caret reporting are
not implemented. They require a separate resumable evaluator design.
The live stop prompt does not depend on that error monitor.

Run `make test-debugger` for default and word-mode expressions and
POSIX console regressions, plus the normal debug, bytecode, K2, idiom,
reactive, persistent-script and each-parallel suites.
