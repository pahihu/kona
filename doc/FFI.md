# C embedding and native extensions

Kona supports direct K-object calls to C, not automatic marshalling of
arbitrary SQL/ODBC/JDBC C signatures. Small native adapters may therefore
provide foreign functions that convert K types to the corresponding
library ABI and convert results back. The core interpreter has no driver
dependency. A JDBC bridge can use an external JVM/JNI adapter; an ODBC
bridge can use the platform's driver manager from a native adapter.

## Build and use

- `make lib` produces the static embedding library `libkona.a`.
- `make k_dyn` builds a separately compiled position-independent shared
  library and an interpreter linked against it. Keep the shared library
  next to `k_dyn`. Link native modules that call the Kona API against this
  same shared library, not another statically linked Kona instance.
- `make test-kapi` exercises the embedding API in both evaluators.
- `make test-ffi` builds and loads an external native fixture on supported
  POSIX shared-library toolchains (Linux qualified here).

For example, build this module against `src/kona.h` and `libkona.so`:

```c
#include "kona.h"
K plus2(K a, K b) {
    if (a->t != 1 || b->t != 1) return kerr("type");
    return gi(Ki(a) + Ki(b));
}
```

```sh
cc -shared -fPIC -Isrc example.c -L. -lkona -o example.so
./k_dyn
```

```k
f:"./example.so" 2:(`plus2;2)
f[20;22]
p:f[10;]
p[32]
```

The calls produce 42. A foreign function may be projected or nested in K
expressions. Only trusted libraries should be loaded. Native functions
must still respect the worker isolation restrictions: external I/O and
foreign calls in thread workers are not allowed.

## Embedding

Initialize on the owner thread before creating K objects, then use the
same interpreter instance throughout the process:

```c
K init = ksk("", 0);
if (!init) return 1;
cd(init);
K args = gnk(2, gi(20), gi(22));
K result = ksk("{x+y}", args);
cd(args);
if (!result) return 1;
/* Ki(result) is 42 */
cd(result);
```

`ksk` accepts ordinary source or a callable plus arguments. It borrows
its argument object and returns one owned result (C NULL on error).
Non-general-list arguments are treated as a single parameter; a general
list contains the positional arguments. Use `gnk(0)` for a niladic
application. Nested C-to-K calls isolate evaluator activations while
sharing the live global namespace. Initialization is idempotent on the
owner thread; this is not a multi-instance interpreter API.

`sfn(name, callback, arity)` registers a native K-object function
(0–7 arguments). It returns 0 on success and -1 on error. Callbacks
receive borrowed arguments and must return an owned K value or C NULL.
Retain borrowed values with `ci`. `gnk` and `gsk` transfer ownership
of their items on success; `kap` retains items and receives the address
of a K pointer for a general list or dictionary. Never change the raw
allocator field `c` or replace a managed value without correct ownership.

`gpn(ptr,n)` copies exactly n readable bytes, including embedded NUL.
`jd` and `dj` convert integer dates to/from Kona's 2035-01-01 epoch.

### Host-managed sockets

An embedding host can use `sdf(fd, callback)` (or negative fd for historical
read notation), `kpoll(milliseconds)` and `scd(fd)` for callback registration,
readiness dispatch and deregistration/close. Callbacks take one descriptor
argument. The host owns the event loop; ordinary console/GUI loops do not
automatically poll this registry yet. No worker or background interpreter
thread is launched. The API is intended for use on the embedding owner
thread and has not been natively qualified on Windows or macOS here.

See also [the existing C API notes](../src/ckapi.txt).
