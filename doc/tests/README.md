# Kona regression and qualification tests

### User manual examples

Run `make test-manual` to test the marked `/ =>` examples directly in
[MANUAL.md](../MANUAL.md). Each is evaluated in a fresh temporary directory
against an explicit expected K value in default and word-evaluator modes.
Interactive, OS-specific and multi-process examples are separately identified
and are not covered by this value-example gate.

### Networking tests and limits

Run `make test-network` with Python 3 to exercise the IPC and HTTP
interfaces over loopback. Native IPC (`-i`) accepts frames with a payload
of at most 256 MiB and a maximum nesting depth of 256. The wire header
and K integer/float representations retain their existing sizes.

Kona IPC evaluates received expressions by default. It is intended for
trusted peers; do not expose it directly to untrusted networks. It has no
authentication or encryption. The raw HTTP interface (`-h`) is
line-oriented: a `.m.h` handler receives its first one to three request
lines as literal strings (up to 64 KiB of accumulated input). The raw
HTTP client collects the response until the peer closes the connection;
use HTTP/1.0 or a request with `Connection: close`. Neither interface is
a full HTTP protocol implementation.

### Combined K2/K3 compatibility gate

Run `make test-compat` to execute the oracle self-tests, K3 idioms and
both K2 manual suites. The shared helper compares each mode independently
against an explicit expected value, isolates file fixtures per process,
and rejects missing or untrapped diagnostic output. Deliberate Kona
dialect results are labeled separately from K2 conformance. The historical
audit remains unchanged.

### K idiom compatibility

Run `make test-idioms` with Python 3 to verify deterministic K3 idioms,
Kona-specific adaptations, and repeated-call regressions in both engines.
See [idioms.md](idioms.md) for dialect rules, tested rewrites and the
historical screening archive.

### K2 reference manual compatibility

Run `make test-k2-reference` with Python 3 to verify examples derived from
version 2.0 of the K reference manual in both execution modes. See
[k2-reference.md](k2-reference.md) for coverage, explicit dialect adaptations,
and unresolved semantic differences.

### K2 user manual compatibility

Run `make test-k2-user` for introductory language, sample data-table,
formatting and adverb examples, warm calls, native database/script tests,
and POSIX multiline/console tests. See [k2-user.md](k2-user.md) for the
historical comparison and known differences. This complements rather than
replaces `test-k2-reference`.
