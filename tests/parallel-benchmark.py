#!/usr/bin/env python3
"""Compare persistent each-parallel against an earlier optimized executable.

Run: python3 tests/parallel-benchmark.py ./k /path/to/old/k
"""
import os
import statistics
import subprocess
import sys
import time

new, old = map(os.path.abspath, sys.argv[1:3])
cases = [
    ("numeric 2000 x 32", "f:{x*x};do[2000;r:f':!32];+/r"),
    ("general 1000 x 32", "g:{x*x};f:{g[x],x};do[1000;r:f':!32];#r"),
    ("mixed 500 x 2/32/4", "g:{x*x};f:{g[x],x};do[500;r:-:':!2;r:f':!32;r:-:':!4];+/r"),
]
env = dict(os.environ)
env.pop("KONA_NO_IR", None)
for name, source in cases:
    times = {old: [], new: []}
    expected = None
    for repeat in range(7):
        for exe in ([old, new] if repeat % 2 == 0 else [new, old]):
            start = time.perf_counter()
            result = subprocess.run([exe, "-s", "4", "-x", source], env=env,
                                    capture_output=True, check=True, timeout=60)
            times[exe].append(time.perf_counter() - start)
            if expected is None:
                expected = result.stdout
            assert result.stdout == expected and not result.stderr, (exe, result)
    a, b = map(statistics.median, (times[old], times[new]))
    print("%s: %.3f ms -> %.3f ms (%.2fx), result %s"
          % (name, 1000*a, 1000*b, a/b, expected.decode().strip()))
