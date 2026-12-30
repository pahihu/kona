# Each parallel

The adverb `':` applies a dyadic verb to consecutive pairs as before. If
its operand has valence one, it instead maps that function over the argument,
as ordinary monadic each does, with optional parallel subtasks.

    ./k -s 4
    ./k -s -4

    \s             / report signed subtask count
    \s 4           / up to four threads
    \s -4          / up to four POSIX processes
    \s 0           / serial (default)
    {x*x}':!8       / 0 1 4 9 16 25 36 49
    {+/x}':(1 2;3 4;5 6) / 3 7 11

The input list/vector is split into contiguous, nearly equal nonempty ranges
(at most its length), and results are returned in input order with normal
each demotion. Atoms, empty lists and dictionaries use ordinary each.
Negative counts are rejected on native Windows. The old script stepping
command `\s f` has been replaced.

**Thread mode:** verified numeric expressions, native kernels and numeric
projections still use the lightweight private-frame path, even with
`KONA_NO_IR=1`. General functions execute in independent interpreter
contexts, including named calls, recursion, projections, captured functions,
nested adverbs, and symbol and mixed data. Each chunk has a private copy
of the namespace, mutable function state, lexical contexts and input range.
The snapshot preserves the relationships between borrowed word slots.
Immutable brace text and eligible plain-data compiled programs may instead
be shared; their reference counts are synchronized. Private objects use
ordinary reference-count arithmetic. Returned ordinary data crosses the
join boundary directly; function-valued results are rejected, including
functions nested within other results. Functions and closures can be
created and called inside a worker.

Global assignments affect the chunk's private namespace, are visible
to later calls in that chunk, and are never merged into the parent.
For predictable results independent of the subtask count, avoid global
writes and other cross-item dependencies. Nested each-parallel executes
serially inside its current worker; it does not spawn additional tasks.
General chunks have independent random streams seeded from one draw from
the parent's stream per batch; repeatability requires the same initial
seed, input and chunk count. A worker cannot perform external I/O, shell
commands, IPC, foreign calls, environment writes, process exit, backslash
commands, tracing or workspace statistics. Windows workers also reject
local-time conversion using the non-reentrant CRT fallback. The console,
timer and IPC evaluators remain serialized. Atoms, empty lists,
dictionaries, debugger/stepping execution and zero subtasks still use
ordinary each; in these cases ordinary serial effects apply.

Workers use private free lists with bounded refills from the central pool.
On join their unused blocks and allocation accounting are merged; returned
objects can be freed by the parent without copying. The ordinary release
allocator takes no per-object mutex. Symbol interning and complete grade,
group and distinct mark operations are serialized by a separate mutex.
DEBUG builds still serialize allocator tracking. Memory statistics after
join have exact live/reserved/mapped totals and a conservative high-water
estimate; no running-batch statistics are exposed.

The general path copies the namespace once per chunk, so large workspaces
and small/cheap tasks may cost more than serial each. The numeric fast path
avoids this cost. Snapshot failures and worker errors are propagated, not
replayed on the parent. There is no concurrent shared mutable namespace or
general-purpose concurrent external interpreter API.

**Process mode:** children inherit the caller's environment via POSIX fork.
Only ordinary data (types -4 through 6, including nested lists and
dictionaries) can cross back to the parent; function results are not
supported. Namespace, RNG and other child state changes do not merge back.
Use independent, side-effect-free functions; ordering of external effects
is unspecified and foreign libraries or interactive I/O in a child are
not supported. Nested each-parallel within a process worker is serial.
Worker failures are reported without re-executing the input. Threads or
processes are joined/reaped before returning.
