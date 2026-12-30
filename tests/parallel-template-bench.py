#!/usr/bin/env python3
"""Compare warm general each-parallel setup with a growing callable namespace.

Usage: python3 tests/parallel-template-bench.py BASELINE CANDIDATE
POSIX only; CPU time includes all worker threads. Keep both executables
built with the same compiler/flags. Each batch maps a general named function
over eight integers; extra brace bindings are not invoked.
"""
import argparse
import os
import resource
import statistics
import subprocess
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("baseline")
parser.add_argument("candidate")
parser.add_argument("--batches", type=int, default=300)
parser.add_argument("--workers", type=int, default=4)
parser.add_argument("--runs", type=int, default=3)
args = parser.parse_args()
assert args.batches > 0 and args.workers > 0 and args.runs > 0
executables = [os.path.abspath(p) for p in (args.baseline, args.candidate)]
expected = "(0 0\n 1 1\n 4 2\n 9 3\n 16 4\n 25 5\n 36 6\n 49 7)"
env = dict(os.environ)
env.pop("KONA_NO_IR", None)


def cpu():
    usage = resource.getrusage(resource.RUSAGE_CHILDREN)
    return usage.ru_utime + usage.ru_stime


print(f"{args.batches} batches x 8 items, {args.workers} threads, "
      f"{args.runs} alternating runs (median seconds)")
print("extra braces | base wall | new wall | speedup | base CPU | new CPU")
for size in (0, 50, 200, 500):
    source = ";".join(
        [f"g{i}:{{x+{i}}}" for i in range(size)]
        + ["g:{x*x}", "f:{g[x],x}", f"do[{args.batches};r:f':!8]", "r"]
    )
    timings = [[], []]
    for run in range(args.runs):
        for i in ([0, 1] if run % 2 == 0 else [1, 0]):
            c0, t0 = cpu(), time.monotonic()
            result = subprocess.run(
                [executables[i], "-s", str(args.workers), "-x", source],
                env=env, capture_output=True, text=True, timeout=180, check=True
            )
            elapsed, used = time.monotonic() - t0, cpu() - c0
            assert result.stdout.strip() == expected and not result.stderr, result
            timings[i].append((elapsed, used))
    base, new = [statistics.median(t[0] for t in ts) for ts in timings]
    bc, nc = [statistics.median(t[1] for t in ts) for ts in timings]
    print(f"{size:12d} | {base:9.3f} | {new:8.3f} | {base/new:7.2f}x | "
          f"{bc:8.3f} | {nc:7.3f}", flush=True)
