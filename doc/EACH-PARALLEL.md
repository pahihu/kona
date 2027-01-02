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
Negative counts are rejected on native Windows. Nonnumeric `\s file`
step-loads a script, and `\s name` arms function stepping (see DEBUGGER.md).

**Thread mode:** a persistent pool is created lazily, using at most one
thread per nonempty chunk. Consecutive batches reuse existing threads,
including batches that switch between numeric kernels and general functions.
A smaller input parks surplus threads without destroying them; a lower
positive `\s` limit retires surplus threads, and `\s 0` or a negative
count retires the entire pool. Increasing the limit does not create threads
until a batch needs them. Normal interpreter shutdown joins idle threads.
All active jobs finish before returning from each-parallel; failures never
replay an already executed chunk. An unsuccessful pool expansion starts
no jobs from the failed batch.

Verified numeric expressions, native kernels and numeric
projections still use the lightweight private-frame path, even with
`KONA_NO_IR=1`. General functions execute in independent interpreter
contexts, including named calls, recursion, projections, captured functions,
nested adverbs, and symbol and mixed data. Each chunk has private namespace
binding slots, mutable function state, lexical contexts and input slots;
the binding view preserves the relationships between borrowed word slots.
The parent publishes ordinary atoms, vectors and function/dictionary-free
list graphs once per batch. These payloads, immutable brace source and
eligible compiled programs are shared read-only with synchronized reference
counts; private objects use ordinary reference-count arithmetic. Mapped
vectors are sampled into one shared heap copy per batch, not published as
file-backed objects. Dictionaries and entries are still private because
the evaluator borrows their value/attribute addresses. Mutable function
caches and projection/activation containers also remain private.

Assignments replace private binding slots; indexed amendment detaches a
published payload on first write. For a published list, only the affected
path is copied, retaining unchanged descendants. Appending, reverse and
scan optimizations must not overwrite any published object during the
batch, including a borrowed child with reference count one. Shared data
can be retained and reused after join; the publication bit remains set
until replacement or release, since a returned list can still have
multiple owners while its child has a count of one. Reference-count
updates themselves return to the inexpensive serial path after join. Returned ordinary data crosses the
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

Each general job installs a fresh namespace view and random stream.
Parser, evaluator, regex and hash scratch state is reset at the job
boundary, so idle threads hold no owning interpreter references and do
not carry state into another batch.

Workers use private free lists with bounded refills from the central pool.
Persistent numeric and worker-preparation jobs keep up to 256 KiB of raw
free blocks per eligible size class (at most 3.5 MiB per worker); excess
blocks and allocation accounting are merged at batch completion. Small
coordinator-prepared jobs drain the worker lanes. All cached blocks are
returned to the central pool when the worker retires. No live K object
is retained merely to warm the allocator. Returned objects can be freed
by the parent without copying. The ordinary release allocator takes no
per-object mutex. Symbol interning and complete grade,
group and distinct mark operations are serialized by a separate mutex.
DEBUG builds still serialize allocator tracking. Memory statistics after
join have exact live/reserved/mapped totals and a conservative high-water
estimate; no running-batch statistics are exposed.

The general path now plans the common namespace and activation graph
once per batch. A versioned binding layout records private object shapes,
edges, and slot indices. One live traversal checks the layout without
hash-only identity assumptions and refreshes all payloads and source slot
addresses, including same-shape rebinding, attributes, namespace
replacement, captured callables and mapped samples. Layout changes rebuild
the recipe; unchanged layouts reuse its metadata. This deliberately does
not rely on mutation hooks, retained parent pointers, or a cached value
from a previous batch.

The coordinator prepares both the common recipe and per-chunk recipes
for transient input and external activation graphs. Common and chunk
indices preserve aliasing; borrowed code slots are resolved into indexed
relocations before dispatch, anchoring any slots outside the copied
graphs. A large snapshot (at least 512 planned nodes/items in a chunk,
with multiple workers) is sealed into immutable payload bytes and
relocation metadata, with parent private addresses removed before the
worker threads allocate and wire their fresh K shells in parallel.
The coordinator reserves one owning reference per worker to each shared
common edge in bulk, avoiding atomic increments during wiring. Failed
shell preparation returns unconsumed reservations; after wiring, the
normal owning slots release them. All workers rendezvous after private
shell preparation; no chunk evaluates K if any snapshot failed. Small
snapshots use the same recipe on the coordinator, avoiding the extra
rendezvous and sealing cost.

Large sealed views also defer independent brace-function values in
namespace dictionaries, including nested directories. The common graph
version caches the candidate ranges: every private node of a candidate
must form an exclusive contiguous graph with no raw-word relocations.
The coordinator rechecks live references from chunk inputs, anchors
and raw words on every batch; referenced candidates and aliased
directories remain eager. Entry/name/attribute slots and directory
order are still initialized before dispatch.

A worker materializes a deferred graph on first value-slot lookup
(including assignment, symbol/text evaluation and compiled global
resolution). Shared payload references for deferred graphs are acquired
only when the graph is installed; unused graphs need neither private K
shells nor shared-edge reservations. Before a directory is exposed as
a K value, the worker completes all remaining deferred bindings.
Directory growth can relocate dictionary storage, so this exposure
barrier tracks stable owning entry slots instead of dictionary addresses.
The slot index is worker-local and cleared before releasing the
namespace. It cannot escape with a result or survive into another batch.

The readiness barrier still covers all eager preparation; a later
allocation failure during lazy materialization aborts the batch even
if user code traps the diagnostic. No partially installed graph is
visible, and no work is retried in the parent. Small coordinator views,
numeric jobs, and all ineligible callable graphs retain their old
behavior. Actual savings depend on how many bindings are left unused.

The per-chunk shell-address array, graph buffers, context record and word
buffer are reused, but cleared of every K reference and borrowed address
at job completion. Raw layout/scratch
capacity is released when the thread mode is retired. K objects/entries
are always newly owned: a returned dictionary may retain a worker's
old entries after join, so recycling live K binding objects would violate
isolation. Large ordinary payloads still do not multiply by worker count,
and actual writes can require private copies. Small/cheap tasks may still cost more than serial each;
the numeric fast path avoids general binding setup. Snapshot failures and worker errors are propagated, not
replayed on the parent. There is no concurrent shared mutable namespace or
general-purpose concurrent external interpreter API.

**Process mode:** children inherit the caller's environment via POSIX fork.
Only ordinary data (types -4 through 6, including nested lists and
dictionaries) can cross back to the parent; function results are not
supported. Namespace, RNG and other child state changes do not merge back.
Use independent, side-effect-free functions; ordering of external effects
is unspecified and foreign libraries or interactive I/O in a child are
not supported. Nested each-parallel within a process worker is serial.
Worker failures are reported without re-executing the input. Processes
are reaped before returning, and the thread pool is stopped before fork.
