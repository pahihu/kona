# Kona documentation

- [Language and user reference](MANUAL.md): built-in help, descriptions,
  examples, extensions and a separate chapter on K2/K3 dialect differences.
- [In-memory database library](DATABASE.md): typed tables, bulk mutations,
  grouping, keys and enumerations.
- [C embedding and native extensions](FFI.md): shared runtime and foreign functions.
- [Debugger](DEBUGGER.md): breaks, tracing, stepping and live continuations.
- [Reactive dependencies and triggers](REACTIVE.md): calculation, caching
  and callbacks.
- [Desktop GUI](GUI.md): notebook, forms, data tables, plots and attributes.
- [Each-parallel](EACH-PARALLEL.md): thread and process worker semantics.
- [Compiled scripts](KR.md): persistent .kr format and script loading.
- [Regression and qualification tests](tests/README.md): compatibility,
  networking and manual example checks.
  - [Compiled evaluation](tests/compiled.md)
  - [K3 idioms](tests/idioms.md)
  - [K2 reference manual](tests/k2-reference.md)
  - [K2 user manual](tests/k2-user.md)

Build and run tests from the repository root. Start a console with `./k`
and type a backslash for built-in help. `make test-manual` checks the
marked examples in the language reference in both evaluator modes.
