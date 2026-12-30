#!/usr/bin/env python3
"""Exercise reactive globals on separate optimized CLI invocations."""
import os
import subprocess
import sys

exe = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./k")
cases = [
    ('b:10 20 30;c:100;v..d:"b+c";v;v[2]:1000;b[1]:25;v', "110 125 130"),
    ('a:1;b..d:"a+1";b;b:100;a:1;b', "100"),
    ('a:1;b..d:"a+1";c..d:"b+1";c;a:2;c', "4"),
    ('a:1;f:{a+x};b..d:"f 2";b;a:4;b', "6"),
    ('x:1;y:0;x..t:"y+:x";x:4;x:4;y', "8"),
    ('a:1;b..d:"a+1";b;b..d:_n;a:2;b', "2"),
    ('x:1;x..t:"x+:1";x:4;x', "5"),
    ('a:0;b:0;a..t:"b:2";b..t:"a:3";a:1;(a;b)', "3 2"),
    ('a:1;b..d:"a+1";v:0;b..t:"v+:b";b;a:2;b;r:v;b:8;(r;v)', "0 8"),
    ('a:1;a..d:"a:5;7";a', "7"),
    ('a:1;a..d:"a+:1;7";a', "7"),
]
for no_ir in (False, True):
    env = dict(os.environ)
    env.pop("KONA_NO_IR", None)
    if no_ir:
        env["KONA_NO_IR"] = "1"

    def run(source, count=None):
        args = [exe, "-q"]
        if count is not None:
            args += ["-s", str(count)]
        p = subprocess.run(args + ["-x", source], env=env,
                           capture_output=True, text=True, timeout=30)
        assert p.returncode == 0, (source, p)
        return p.stdout.strip()

    for source, expected in cases:
        assert run(source) == expected, source
    prefix = 'a:1;v..d:"a+1";v;'
    assert run(prefix + "{x+1}':!6", 3) == "1 2 3 4 5 6"
    assert "parallel reactive binding" in run(prefix + '@[.:;"{v+x}'+chr(39)+':!6";:]', 3)
    assert run(prefix + "{v+x}':!6", 0) == "2 3 4 5 6 7"
    if os.name == "posix":
        assert run(prefix + "{v+x}':!6", -3) == "2 3 4 5 6 7"
    print("Reactive CLI and parallel guard:", "word" if no_ir else "default", "PASS")
