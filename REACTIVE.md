# Dependencies and triggers

Reactive attributes are ordinary global entry attributes:

```k
b:10 20 30
c:100
v..d:"b+c"
v
/ 110 120 130
v[2]:1000
v
/ 110 120 1000
b[1]:25
v
/ 110 125 130

x:0
last:0
x..t:"last:x"
x:42
last
/ 42
```

- A dependency is evaluated lazily on the first reference, after changing
  its definition or when any input changes. The result is stored in the
  ordinary entry. Reading a clean dependency does not evaluate it again.
  Ordinary or indexed specification leaves the definition installed; a
  manually specified value remains until an input changes.
- Inputs are global names resolved by the formula parser and by actual
  evaluation, including called functions and symbol value lookup. Changes
  invalidate cached dependents transitively without eager evaluation.
  Same-value simple-data specification does not invalidate dependents.
  Whole dictionary replacement is conservatively considered a change.
- A trigger executes synchronously after a successful specification or
  amendment, including same-value specifications. Installing a formula
  result does not execute the trigger (K2, p.164), nor does setting the
  trigger attribute itself. A trigger may write its own variable, directly
  or through another trigger; the already-active trigger is not invoked
  again.
  Its result is discarded; side effects are retained. The trigger sees the
  new value. The initiating write remains committed if the trigger fails.
- Both sources execute in the containing directory of the variable, not
  the attribute dictionary or the caller's local activation.
- Use `v..d:_n` or `x..t:_n` to remove the attribute. Invalid expressions
  and direct/indirect dependency cycles report an error on evaluation.
  A formula can explicitly specify its own binding while it runs, without
  re-entering itself or invoking its own trigger; actual reads of a busy
  dependency remain errors. Explicit writes to other variables may still
  invoke those variables' triggers.
  Replacing a strict ancestor of an active callback is rejected to preserve
  live slots. Callback nesting is bounded.

## Inspecting dependencies

`\i` returns the sorted symbol vector of invalid dependency names (absolute
K-tree paths), including cold definitions that have never been evaluated.
`\i name` gives the sorted direct dependents of that name; relative names
are resolved in the current directory and absolute names work across the
namespace. An unknown name returns an empty symbol vector unless explicitly
mentioned by a definition. These commands do not execute formulas, create
bindings, or warm caches. In expressions use `."\\i"` or `."\\i name"`.

For example, after `a:1;b..d:"a+1";c..d:"b+1"`, `\i` lists both `.k.b`
and `.k.c`, and `\i a` lists only `.k.b`. Reading `c` clears both invalid
flags; changing `a` invalidates both again. Removing a dependency attribute
removes its entry from these queries immediately.

Named inspection looks at lexical references in live formula definitions
using the existing parser token markers, including cold definitions, qualified
names and nested expressions. It skips quoted strings, symbol literals,
comments, system names, and inline-function parameter/local names. Called
functions and dynamically evaluated strings/handles may add runtime graph
edges (and invalidate formulas) without appearing in this *direct* source
query. Invalid syntax remains a lazy evaluation error; the inspection itself
never parses into executable words. Inline scope identification follows
explicit parameter lists, implicit x/y/z and simple local declarations,
not the evaluator's historical dynamic activation linkage.

## Runtime integration and limits

The ordinary K entry remains a three-element list. No hidden K data,
serialization change or owning K-object graph is introduced. C-side records
are keyed by live entries and record absolute interned inputs and dirty
flags. The allocator forgets records on entry destruction.

Parser name resolution does not evaluate dependencies. Actual word
evaluation, symbol dereference and namespace dictionary lookup do. The
native amendment path notifies writes, including functional/symbol-target
amendment and nested dictionary paths. Already-running bytecode checks
global reads and routes writes through the bridge if a callback installs
reactive attributes. New bytecode entries conservatively use the word
evaluator while reactive attributes are active; ordinary sessions and
subsequent entries after removing all reactive attributes retain their
existing compiled paths.

The console, timer and IPC share serialized global reactive state. General
thread each-parallel snapshots do not yet transfer the dirty cache and
dependency graph. Such jobs with active reactive attributes report
`parallel reactive binding` rather than silently losing overrides.
Independent certified numeric kernels remain available; POSIX process
snapshots inherit the cache. Creating reactive bindings in a general
worker reports an error.

The implementation does not introduce a transactional namespace model.
Replacing namespace dictionaries (including a trigger's own dictionary)
during evaluation of already parsed words is subject to existing word-cache
lifetime constraints. Use deferred lookup, e.g. `."d.a"`, after replacing
`d` in the same expression.
Reactive lookup searches the namespace tree to identify bindings; a
future optimization may index slots and compile reactive-aware global loads.
