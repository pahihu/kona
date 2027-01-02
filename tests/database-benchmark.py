#!/usr/bin/env python3
"""Measure validated grouped sums; include load, construction and query time."""
import argparse
import json
from pathlib import Path
import subprocess
import time
from compat import environment

p = argparse.ArgumentParser()
p.add_argument('exe', nargs='?', default='./k')
p.add_argument('--rows', type=int, nargs='+', default=[1000000])
a = p.parse_args()
exe = str(Path(a.exe).resolve())
module = Path(__file__).resolve().parents[1] / 'lib/db.k'
load = '.' + json.dumps('\\l ' + module.as_posix()) + ';'
for n in a.rows:
    if n < 100 or n % 100:
        p.error('row counts must be positive multiples of 100')
    source = (f'n:{n};t:.db.make[`grp`v;((!n)!100;n#1);'
              '(.,(`T;`int);.,(`T;`int))];'
              'r:.db.agg[t;,`grp;`v;{+/x}];'
              f'((#*r[0]);+/r[1];&/r[1]={n//100})')
    for legacy in (False, True):
        start = time.perf_counter()
        result = subprocess.run([exe, '-q', '-x', load + '.' + json.dumps(source)],
                                env=environment(legacy), capture_output=True, timeout=120)
        seconds = time.perf_counter() - start
        expected = f'100 {n} 1'.encode()
        if result.returncode or result.stderr or result.stdout.strip() != expected:
            raise RuntimeError(f'Bad grouped result: {result!r}')
        print(f'{n:>10} rows {"words" if legacy else "default":7s}: '
              f'{seconds:.3f}s including construction; 100 groups, verified sum {n}')
