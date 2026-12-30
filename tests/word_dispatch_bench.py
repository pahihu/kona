#!/usr/bin/env python3
"""Compare optimized binaries on repeated numeric word applications.

Usage: python3 tests/word_dispatch_bench.py OLD_K NEW_K [OTHER_K ...]
The native array kernels receive whole vectors. Report child CPU time as
well as elapsed wall time to distinguish scheduler noise from execution cost.
"""
import os
import resource
import statistics
import subprocess
import sys
import time

if len(sys.argv) < 3:
    raise SystemExit(__doc__)
executables = [os.path.abspath(p) for p in sys.argv[1:]]
env = dict(os.environ)
env.pop("KONA_NO_IR", None)


def cpu():
    usage = resource.getrusage(resource.RUSAGE_CHILDREN)
    return usage.ru_utime + usage.ru_stime


for desc, word, count, size in [
    ("primitive projection", "+[10;]", 300000, 1),
    ("composition", "2*3+", 300000, 1),
    ("primitive projection", "+[10;]", 20000, 256),
    ("composition", "2*3+", 20000, 256),
    ("primitive projection", "+[10;]", 8000, 1024),
    ("composition", "2*3+", 8000, 1024),
]:
    start = f"p:{word};f:{{p[x]}};"
    if size == 1:
        expr = start + f"+/f'!{count}"
        n, total = count, count * (count - 1) // 2
    else:
        expr = start + f"v:!{size};+//f'{count}#,v"
        n, total = count * size, count * size * (size - 1) // 2
    expected = total + 10 * n if word.startswith("+") else 2 * (total + 3 * n)
    wall, cpus = [[] for _ in executables], [[] for _ in executables]
    for round_num in range(6):
        order = list(range(len(executables)))
        order = order[round_num % len(order):] + order[:round_num % len(order)]
        for idx in order:
            t, c = time.perf_counter(), cpu()
            p = subprocess.run([executables[idx], "-q", "-x", expr], env=env,
                               check=True, capture_output=True, timeout=60)
            elapsed, used = time.perf_counter() - t, cpu() - c
            assert p.stdout.strip() == str(expected).encode() and not p.stderr, (expr, p)
            if round_num:
                wall[idx].append(elapsed * 1000)
                cpus[idx].append(used * 1000)
    print(f"{desc}: {count} calls x {size} integer(s); checksum {expected}")
    for exe, w, c in zip(executables, wall, cpus):
        print(f"  {exe}: CPU {statistics.median(c):.2f} ms, wall {statistics.median(w):.2f} ms")
    print(flush=True)
