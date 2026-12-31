#!/usr/bin/env python3
"""Each-parallel CLI/console checks (debug worker-count tests are in tests.c)."""
import os
import subprocess
import sys

K = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./k")
WINDOWS = os.name == "nt" or sys.platform.startswith("msys")


def run(mode, source, no_ir=False):
    env = dict(os.environ)
    env.pop("KONA_NO_IR", None)
    if no_ir:
        env["KONA_NO_IR"] = "1"
    result = subprocess.run([K, "-s", str(mode), "-x", source],
                            capture_output=True, text=True, env=env, timeout=15)
    assert result.returncode == 0, (mode, source, result)
    return result.stdout.strip()


cases = [
    ("{x*x}':!7", "0 1 4 9 16 25 36"),
    ("-:':!7", "0 -1 -2 -3 -4 -5 -6"),
    ("-':1 3 6 10", "2 3 4"),
    ("10 -'':2 3", "8 1"),
    ("f:{x*x};g:f':;g[1 2 3]", "1 4 9"),
    ("f:{x*x};g:f':;g 1 2 3", "1 4 9"),
    ("f:{a:x*x;a+1};f':!5", "1 2 5 10 17"),
    ("a:5;f:{x+a};f':!5", "5 6 7 8 9"),
    ("f:+[1;];f':!5", "1 2 3 4 5"),
    ("{+/x}':(1 2;3 4;5 6)", "3 7 11"),
    ("{x+1}':,4", ",5"),
    ("{x+1}':!0", "()"),
    ("{x+1}':4", "5"),
    ("({$x}':!3)~(,\"0\";,\"1\";,\"2\")", "1"),
    ("({$x}':(1 2 1;3 4 3))~((,\"1\";,\"2\";,\"1\");(,\"3\";,\"4\";,\"3\"))", "1"),
    ("({x}':(`aa;`bbbbbbbbb;2 3;(\"a\";4)))~(`aa;`bbbbbbbbb;2 3;(\"a\";4))", "1"),
    ("({x,x+1}':1 2 3)~(1 2;2 3;3 4)", "1"),
    ("{x+1}':!6", "1 2 3 4 5 6"),
    ("f:{x*x};do[10;r:+/f':!100];r", "328350"),
]
modes = [0, 1, 3, 16] + ([] if WINDOWS else [-1, -3, -16])
for no_ir in [False, True]:
    for mode in modes:
        for source, expected in cases:
            actual = run(mode, source, no_ir)
            assert actual == expected, (mode, no_ir, source, expected, actual)
print("Each-parallel expressions: %d PASS" % (2 * len(modes) * len(cases)))

# General evaluator on private worker snapshots, including cold/warm code,
# recursive lookup, captured activations, projections and nested adverbs.
general_cases = [
    "f:{:[x<2;1;x*_f[x-1]]};f':1 2 3 4 5",
    "g:{x*x};f:{g[x]+1};f':1 2 3 4",
    "maker:{[a]{x+a}};c:maker[7];c':1 2 3 4",
    "maker:{[a]{x+a}};f:{c:maker[x];c[10]};f':1 2 3 4",
    "f:{[x;y]x,y};g:f[5;];g':1 2 3 4",
    "f:{(+/x;#x)};f':(1 2;3 4 5;6 7)",
    "{?x}':(`a`b`a;`c`b`c;`b`a)",
    "{<x}':(`a`b`a;`c`b`c;`b`a)",
    "{(x _in 2 4)}':1 2 3 4",
    "{+/(-:':x)}':(1 2;3 4;5 6)",
    "f:{a:!x;do[2;a:a+1];a};f':1 2 3 4",
    "{x _rematch \"a.*\"}':(\"abc\";\"bbb\";\"acd\")",
    "f:{x+1};g:{(f[x];x)};do[5;r:g':1 2 3 4];r",
    "f:{a:x+1;a};f[0];g:{f[x],x};g':1 2 3 4",
    "outer:{[a]c:{x+a};c':1 2 3 4};outer[10]",
    "f:{:[x<2;1;x*_f[x-1]]};do[20;r:f':!12];r",
]
for no_ir in [False, True]:
    for source in general_cases:
        expected = run(0, source, no_ir)
        for mode in [1, 3, 16]:
            assert run(mode, source, no_ir) == expected, (mode, no_ir, source)
    source = "g:0;f:{.k.g+:x;.k.g};r:f':1 2 3 4 5 6;(r;g)"
    assert run(3, source, no_ir) == "(1 3 3 7 5 11\n 0)"
    # Seed a deterministic independent stream per chunk. Parent seed is
    # stable across invocations, so scheduling cannot reorder the draws.
    source = "{3 _draw x}':10 20 30 40"
    assert run(3, source, no_ir) == run(3, source, no_ir)
print("General thread snapshot expressions: %d PASS" % (2 * 3 * len(general_cases)))
print("Worker namespace isolation and deterministic chunk RNG: PASS")

# COW semantics: explicit global changes accumulate within each chunk,
# ordinary reads and in-place primitive optimizations must not alter the
# parent or another chunk. Also test modifying a returned shared value
# after joining, when it must behave like ordinary reference-counted data.
cow_cases = [
    "g:10 20 30;f:{.k.g[0]+:x;.k.g};r:f':1 2 3 4 5 6;(r;g)~((11 20 30;13 20 30;13 20 30;17 20 30;15 20 30;21 20 30);10 20 30)",
    "g:(10 20;30 40);f:{.k.g[0;1]+:x;.k.g};r:f':1 2 3 4 5 6;(r;g)~(((10 21;30 40);(10 23;30 40);(10 23;30 40);(10 27;30 40);(10 25;30 40);(10 31;30 40));(10 20;30 40))",
    "g:(1 2 3;4 5 6);f:{x;|:'g};r:f':1 2 3 4;(r;g)~((4#,(3 2 1;6 5 4));(1 2 3;4 5 6))",
    "g:(1 2 3;4 5 6);f:{x;+\\'g};r:f':1 2 3 4;(r;g)~((4#,(1 3 6;4 9 15));(1 2 3;4 5 6))",
    "g:(1 2;3 4);f:{.k.g[0]:x,x+1;.k.g};r:f':1 2 3 4;(r;g)~(((1 2;3 4);(2 3;3 4);(3 4;3 4);(4 5;3 4));(1 2;3 4))",
    ".k.d.v:10 20 30;f:{.k.d.v[0]+:x;.k.d.v};r:f':1 2 3 4 5 6;(r;.k.d.v)~((11 20 30;13 20 30;13 20 30;17 20 30;15 20 30;21 20 30);10 20 30)",
    "g:(10 20;30 40);f:{a:g;a[0;1]+:x;a};r:f':1 2 3 4;(r;g)~(((10 21;30 40);(10 22;30 40);(10 23;30 40);(10 24;30 40));(10 20;30 40))",
    "g:10 20 30;f:{.k.g,:x;.k.g};r:f':1 2 3 4 5 6;(r;g)~((10 20 30 1;10 20 30 1 2;10 20 30 3;10 20 30 3 4;10 20 30 5;10 20 30 5 6);10 20 30)",
    "g:(10 20;30 40);f:{x;g};r:f':1 2 3;r[0;0;0]:99;(r;g)~(((99 20;30 40);(10 20;30 40);(10 20;30 40));(10 20;30 40))",
]
for no_ir in [False, True]:
    for source in cow_cases:
        actual = run(3, source, no_ir)
        assert actual == "1", (no_ir, source, actual)
print("Shared binding copy-on-write expressions: %d PASS" % (2 * len(cow_cases)))

# Repeated general batches must start with a fresh parser, RNG, regex and
# private namespace even when reusing the same physical worker.
persistent_cases = [
    ("g:0;f:{.k.g+:x;.k.g};do[40;r:f':1 2 3 4 5 6];(r;g)", "(1 3 3 7 5 11\n 0)"),
    ("g:{x*x};f:{g[x],x};do[50;r:f':!8];r~((0 0;1 1;4 2;9 3;16 4;25 5;36 6;49 7))", "1"),
    ("f:{x _rematch \"a.*\"};do[40;r:f':(\"abc\";\"bbb\";\"acd\")];r", "1 0 1"),
]
# Test alternating numeric/general jobs and variable input lengths.
for no_ir in [False, True]:
    for source, expected in persistent_cases:
        actual = run(3, source, no_ir)
        assert actual == expected, (source, no_ir, expected, actual)
    source = "g:{x*x};f:{g[x],x};do[100;r:-:':!2;r:f':!8;r:-:':!4];r"
    assert run(3, source, no_ir) == "0 -1 -2 -3"
    source = "f:{(?x;3 _draw 100)};do[50;r:f':(1 1 2;3 4 3;5 5 6)];r"
    assert run(3, source, no_ir) == run(3, source, no_ir)
print("Persistent worker repeated, mixed-size and RNG batches: PASS")

# Same-shape payload changes, changed callable layouts, qualified namespace
# replacement, attributes, and previously returned private dictionaries.
template_cases = [
    "g:10;f:{x,g};a:f':1 2;g:20;b:f':1 2;(a;b)~((1 10;2 10);(1 20;2 20))",
    "g:1 2;f:{x,g};a:f':1 2;g:3 4 5;b:f':1 2;(a;b)~((1 1 2;2 1 2);(1 3 4 5;2 3 4 5))",
    "g:{x+1};f:{g[x],x};a:f':1 2;g:{x+10};b:f':1 2;(a;b)~((2 1;3 2);(11 1;12 2))",
    "g:+[1;];f:{g[x],x};a:f':1 2;g:+[10;];b:f':1 2;(a;b)~((2 1;3 2);(11 1;12 2))",
    "g:{x+1};f:{g[x],x};a:f':1 2;g:+[10;];b:f':1 2;(a;b)~((2 1;3 2);(11 1;12 2))",
    ".k.d.v:10;f:{x,.k.d.v};a:f':1 2;replace:{.k.d::`v`w!20 30;x};replace[0];b:f':1 2;(a;b)~((1 10;2 10);(1 20;2 20))",
    ".k.a:1;.k.a..note:10;f:{x,.k.a..note};a:f':1 2;.k.a..note:20;b:f':1 2;(a;b)~((1 10;2 10);(1 20;2 20))",
    "maker:{[a]{x+a}};c:maker[7];f:{c[x],x};a:f':1 2;c:maker[20];b:f':1 2;(a;b)~((8 1;9 2);(21 1;22 2))",
    "g:`a`b!1 2;f:{x;g};r:f':1 2 3;do[10;t:f':1 2];r[0;`a]:99;(r;g)~((`a`b!99 2;`a`b!1 2;`a`b!1 2);`a`b!1 2)",
]
for no_ir in [False, True]:
    for workers in [1, 3, 8]:
        for source in template_cases:
            actual = run(workers, source, no_ir)
            assert actual == "1", (workers, no_ir, source, actual)
print("Versioned namespace template refresh and isolation: %d PASS" % (6 * len(template_cases)))

# Large namespace selects the worker-side shell path. Include transient
# callable and dictionary graphs, external word anchors and warm batches.
large_namespace = ";".join("pad%d:{x+%d}" % (i, i) for i in range(180))
worker_recipe_cases = [
    ("f:{x[2]};f':({x+1};{x*3};{x-1})", "3 6 1"),
    ("g:{[a]{x+a}};f:{x[2]};f':(g[5];g[10];g[20])", "7 12 22"),
    ("f:{x[`a],x[`b]};f':(`a`b!1 2;`a`b!3 4;`a`b!5 6)", "(1 2\n 3 4\n 5 6)"),
    ("outer:{[a]c:{x+a};c':1 2 3 4};outer[10]", "11 12 13 14"),
    ("g:0;f:{.k.g+:x;.k.g};do[20;r:f':1 2 3 4 5 6];(r;g)~(1 3 3 7 5 11;0)", "1"),
    ("d:`a`b!1 2;h:{x[`a]+:10;x};a:h':(d;d;d);a[0;`a]:99;(a;d)~((`a`b!99 2;`a`b!11 2;`a`b!11 2);`a`b!1 2)", "1"),
]
for no_ir in [False, True]:
    for source, expected in worker_recipe_cases:
        actual = run(3, large_namespace + ";" + source, no_ir)
        assert actual == expected, (no_ir, source, actual)
print("Worker-side shell, transient graph and retained result: %d PASS" % (2 * len(worker_recipe_cases)))

# Lazy namespace binding values retain real, ordered dictionary entries.
# Exercise both direct and dynamic name resolution, whole-directory
# exposure, dictionary growth, input pins and same-shape rebinding.
nested_namespace = ";".join(".k.nest.q%d:{x+%d}" % (i, i) for i in range(60))
lazy_cases = [
    ("f:{pad11[x],x};do[20;r:f':1 2 3];r", "(12 1\n 13 2\n 14 3)"),
    ("f:{x;(.`pad11)[x]};f':1 2 3", "12 13 14"),
    ('f:{x;."pad11[5]"};f\':1 2 3', "16 16 16"),
    ("f:{.k.newslot::x;((.`.k)@`pad11)[x]};f':1 2 3", "12 13 14"),
    ("f:{x;(! .`.k)[0 1 179]};f':1 2 3", "(`pad0 `pad1 `pad179\n `pad0 `pad1 `pad179\n `pad0 `pad1 `pad179)"),
    ("f:{x[2]};a:f':({x+1};{x*3};{x-1});b:f':(pad11;pad11;pad11);(a;b)~(3 6 1;13 13 13)", "1"),
    ("f:{pad11[x],x};a:f':1 2 3;pad11:{x+100};b:f':1 2 3;(a;b)~((12 1;13 2;14 3);(101 1;102 2;103 3))", "1"),
    ("f:{.k.nest.q11[x],x};f':1 2 3", "(12 1\n 13 2\n 14 3)"),
    ("f:{.k.nest.new::x;((.`.k.nest)@`q12)[x]};f':1 2 3", "13 14 15"),
    ("f:{x;((((.`)@`k)@`nest)@`q12)[x]};f':1 2 3", "13 14 15"),
    ("f:{x;(((.k)@`nest)@`q12)[x]};f':1 2 3", "13 14 15"),
    ("f:{x;(! .`.k.nest)[0 1 59]};f':1 2 3", "(`q0 `q1 `q59\n `q0 `q1 `q59\n `q0 `q1 `q59)"),
    ("a:.k.nest;f:{(a@`q12)[x],x};f':1 2 3", "(13 1\n 14 2\n 15 3)"),
    ("f:{.k.nest.q11..note::x;.k.nest.q11[x],.k.nest.q11..note};f':1 2 3", "(12 1\n 13 2\n 14 3)"),
    ("f:{x;.[`.k.nest;`q12;:;{x*10}];.k.nest.q12[x]};(f':1 2 3;.k.nest.q12[5])", "(10 20 30\n 17)"),
    (".k.nest.v:10;f:{x,.k.nest.v};a:f':1 2;replace:{.k.nest::`v`w!20 30;x};replace[0];b:f':1 2;(a;b)~((1 10;2 10);(1 20;2 20))", "1"),
]
for no_ir in [False, True]:
    for workers in [1, 3, 8]:
        for source, expected in lazy_cases:
            actual = run(workers, large_namespace + ";" + nested_namespace + ";" + source, no_ir)
            assert actual == expected, (workers, no_ir, source, actual)
print("Lazy callable bindings, namespace exposure and live pins: %d PASS" % (6 * len(lazy_cases)))

for args in [["-s"], ["-s", "junk"], ["-s", "2147483648"], ["-s", "-2147483648"]]:
    result = subprocess.run([K, *args], capture_output=True, timeout=5)
    assert result.returncode != 0, args
if WINDOWS:
    result = subprocess.run([K, "-s", "-2", "-x", "1"], capture_output=True, timeout=5)
    assert result.returncode != 0
else:
    # Each child sees the parent's initial namespace; no writes merge back.
    for no_ir in [False, True]:
        assert run(-4, "g:0;f:{.k.g+:x;.k.g};f':1 2 3 4", no_ir) == "1 2 3 4"
        assert run(-4, "g:0;f:{.k.g+:x;.k.g};r:f':1 2 3 4;g", no_ir) == "0"
    import pty
    import select
    import termios
    import time
    import errno

    master, slave = pty.openpty()
    attrs = termios.tcgetattr(slave)
    attrs[3] &= ~termios.ECHO
    termios.tcsetattr(slave, termios.TCSANOW, attrs)
    child = subprocess.Popen([K, "-q", "-s", "3"], stdin=slave, stdout=slave, stderr=slave)
    os.close(slave)
    try:
        # Worker error must not terminate the console or replay the call.
        os.write(master, b"\\e 0\n\\s\n{x+1 2}':(1 2;1 2 3;1 2)\n{_exit x}':1 2\n{`0:$x}':1 2\n{[x]{x}}':1 2\n{x*x}':1 2 3\n{x _rematch \"a.*\"}':(\"abc\";\"acd\")\n{x _rematch \"\"}':(\"abc\";\"acd\")\n{x*x}':1 2 3\n\\s 1\n{x*x}':1 2 3\n\\s 4\n{x*x}':1 2 3\n\\s -2\n\\s\n{x*x}':1 2 3\n{x+`bad}':!4\n{[x]{x}}':1 2\n{_exit x}':1 2\n\\s 0\n\\s\n1+1\n\\\\\n")
        data = bytearray()
        until = time.monotonic() + 15
        while time.monotonic() < until:
            if select.select([master], [], [], 0.1)[0]:
                try:
                    chunk = os.read(master, 8192)
                except OSError as e:
                    if e.errno == errno.EIO:
                        break
                    raise
                if not chunk:
                    break
                data.extend(chunk)
            elif child.poll() is not None:
                break
        assert child.wait(timeout=2) == 0
        lines = [line.strip() for line in data.decode().splitlines() if line.strip()]
        assert lines == ["3", "length error", "parallel side effect error", "parallel side effect error", "parallel result error", "1 4 9", "1 1", "No previous regular expression error", "1 4 9", "1 4 9", "1 4 9", "-2", "1 4 9", "type error", "nonce error", "subtask error", "0", "2"], lines
    finally:
        if child.poll() is None:
            child.kill()
            child.wait()
        os.close(master)
    print("POSIX console count, error recovery and namespace isolation: PASS")
print("Command-line validation: PASS")
