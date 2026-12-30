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

**Thread safety:** the general word evaluator and namespace
are not reentrant. Positive counts parallelize only verified numeric
expressions, numeric native primitives/reductions and supported numeric
projections. Numeric local assignments and read-only numeric globals are
supported by private frames and snapshots; unsupported functions or input
types run ordinary serial each. The private verified thread program is
also used when `KONA_NO_IR=1` (which still disables ordinary bytecode
dispatch). Threads do not execute arbitrary K callbacks or foreign code.

Workers use private free lists with bounded refills from the central pool.
On join their unused blocks and allocation accounting are merged; returned
objects can be freed by the parent without copying. The ordinary release
allocator takes no per-object mutex. Symbol interning and whole grade,
group and distinct mark operations are serialized by a separate mutex
during thread batches. This does not make arbitrary shared K objects,
function caches or namespace changes safe (reference counts remain
non-atomic). Debug builds still serialize allocator tracking. Memory
statistics after join have exact live/reserved/mapped totals and a
conservative high-water estimate; no running-batch statistics are exposed.

**Process mode:** children inherit the caller's environment via POSIX fork.
Only ordinary data (types -4 through 6, including nested lists and
dictionaries) can cross back to the parent; function results are not
supported. Namespace, RNG and other child state changes do not merge back.
Use independent, side-effect-free functions; ordering of external effects
is unspecified and foreign libraries or interactive I/O in a child are
not supported. Nested each-parallel within a process worker is serial.
Worker failures are reported without re-executing the input. Threads or
processes are joined/reaped before returning.
