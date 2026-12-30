#!/usr/bin/env python3
"""Compare persistent-script formats on fresh processes, with checked results."""
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

if len(sys.argv) not in (3, 4):
    raise SystemExit("usage: kr-benchmark.py OLD_K NEW_K [timed-runs]")
old, new = (os.path.abspath(p) for p in sys.argv[1:3])
runs = int(sys.argv[3]) if len(sys.argv) > 3 else 7
if runs <= 0:
    raise SystemExit("timed-runs must be positive")
env = dict(os.environ)
env.pop("KONA_NO_IR", None)
env.pop("KINIT", None)


def run(exe, command):
    start = time.perf_counter()
    p = subprocess.run([exe, "-q"], input="\\e 2\n"+command+"\n",
                       text=True, capture_output=True, env=env, timeout=120)
    elapsed = time.perf_counter()-start
    assert p.returncode == 0, (command, p)
    return elapsed, p.stdout


def timed(exe, path, expected):
    cmd = f"\\l {path}"
    assert run(exe, cmd)[1] == expected  # untimed warmup
    samples = []
    for _ in range(runs):
        t, result = run(exe, cmd)
        assert result == expected, (path, result, expected)
        samples.append(t * 1000)
    return statistics.median(samples)


literal = " ".join(map(str, range(1, 1025)))
workloads = [
    ("repeat", "a:10 20 30\n"+"a:a+1\n"*10000+"`0:5:a\n", "10010 10020 10030"),
    ("distinct", "a:0\n"+"".join(f"a:a+{i}\n" for i in range(1, 10001))+
     "`0:5:a\n", "50005000"),
    ("shared-array", "".join(f"v{i}:{literal}\n" for i in range(100))+
     "a:v0\n"+"a:a+v99\n"*1000+"`0:5:+/a\n", str(1001*sum(range(1, 1025)))),
    ("distinct-vectors", "".join(f"v:{i} {i+1} {i+2} {i+3}\n"
                               for i in range(1, 10001))+"`0:5:v\n",
     "10000 10001 10002 10003"),
]
with tempfile.TemporaryDirectory(prefix="kona-kr-benchmark-") as directory:
    root = Path(directory)
    print(f"Median of {runs} runs, including process startup and full load; ms.")
    print("workload          source B      V1 B      V2 B   source ms    V1 ms    V2 ms   compile V1/V2 ms")
    for name, script, expected in workloads:
        sources = [root/f"{name}-{i}.k" for i in range(2)]
        binaries = [p.with_suffix(".kr") for p in sources]
        compilation = []
        for exe, source in zip((old, new), sources):
            source.write_text(script)
            t, output = run(exe, f"\\kr {source}")
            assert not output, output
            compilation.append(1000*t)
        assert binaries[0].read_bytes()[:8] == b"KONAKR\x01\x00"
        assert binaries[1].read_bytes()[:8] == b"KONAKR\x02\x00"
        assert run(new, f"\\l {binaries[0]}")[1] == expected
        source_ms = timed(new, sources[1], expected)
        old_ms = timed(old, binaries[0], expected)
        new_ms = timed(new, binaries[1], expected)
        print(f"{name:16} {sources[1].stat().st_size:9d} {binaries[0].stat().st_size:9d} "
              f"{binaries[1].stat().st_size:9d} {source_ms:10.2f} {old_ms:8.2f} "
              f"{new_ms:8.2f} {compilation[0]:10.2f}/{compilation[1]:.2f}")
