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
    ('a:1;v:0;a..t:"v+:1";a..d:"a:5;7";a;(a;v)', "7 0"),
    ('b:0;c:0;b..t:"c+:b";a..d:"b:2;7";a;c', "2"),
    ('x:1 2;x..t:"x[0]:99";x[1]:3;x', "99 3"),
    (r'd:.,(`a;1);v:0;d..t:"d:.,(`a;2);v:.\"d.a\"";d:.,(`a;3);v', "2"),
]
# Queries must not read any dependency or create a missing symbol binding.
inspect_cases = [
    (r'a:1;b..d:"a+1";c..d:"b+1";."\\i"', '`.k.b `.k.c'),
    (r'a:1;b..d:"a+1";c..d:"b+1";."\\i a"', ',`.k.b'),
    (r'a:1;b..d:"a+1";c..d:"b+1";c;."\\i"', '0#`'),
    (r'a:1;b..d:"a+1";c..d:"b+1";c;a:2;."\\i"', '`.k.b `.k.c'),
    (r'a:1;b..d:"a+1";c..d:"b+1";c;a:2;b;."\\i"', ',`.k.c'),
    (r'a:1;b..d:"a+1";b;b..d:_n;."\\i"', '0#`'),
    (r'a:1;b..d:"a+1";b;b..d:"a+2";."\\i"', ',`.k.b'),
    (r'a:1;b..d:"a+1";b;b:9;a:1;."\\i"', '0#`'),
    (r'a:1;b..d:"a+1";b;b:9;a:2;."\\i"', ',`.k.b'),
    (r'a:1;x:5;b..d:"{[x]x+a}[2]";."\\i x"', '0#`'),
    (r'a:1;b..d:"{[x]x+a}[2]";."\\i a"', ',`.k.b'),
    (r'a:1;b..d:"{[x]a:3;x+a}[2]";."\\i a"', '0#`'),
    (r'a:1;b..d:"{[x]a :3;x+a}[2]";."\\i a"', '0#`'),
    (r'a:1;b..d:"(1+(2+a))";."\\i a"', ',`.k.b'),
    (r'a:2;b..d:"a+1";c..d:"1+0 / a";."\\i a"', ',`.k.b'),
    (r'a:2;b..d:"`a";c..d:"\"a\"";."\\i a"', '0#`'),
    (r'a:1;f:{a+x};b..d:"f 2";b;."\\i a"', '0#`'),
    (r'a:1;f:{a+x};b..d:"f 2";b;a:2;."\\i"', ',`.k.b'),
    (r'.k.n.a:1;.k.n.b..d:"a+1";."\\i .k.n.a"', ',`.k.n.b'),
    (r'.k.n.a:1;.k.n.b..d:"a+1";."\\d .k.n";."\\i a"', ',`.k.n.b'),
    (r'hits:0;b..d:"hits+:1;3";q:."\\i";hits', '0'),
    (r'b..d:"missing+1";q:."\\i missing";`missing _in !. `.k', '0'),
    (r'a:1;z..d:"a";b..d:"a";."\\i a"', '`.k.b `.k.z'),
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
    for source, expected in inspect_cases:
        got = run(source)
        assert got == expected, (source, got, expected)
    prefix = 'a:1;v..d:"a+1";v;'
    assert run(prefix + "{x+1}':!6", 3) == "1 2 3 4 5 6"
    assert "parallel reactive binding" in run(prefix + '@[.:;"{v+x}'+chr(39)+':!6";:]', 3)
    assert run(prefix + "{v+x}':!6", 0) == "2 3 4 5 6 7"
    if os.name == "posix":
        assert run(prefix + "{v+x}':!6", -3) == "2 3 4 5 6 7"
    print("Reactive CLI and parallel guard:", "word" if no_ir else "default", "PASS")

    if os.name == "posix":
        import errno
        import pty
        import select
        import termios
        import time

        master, slave = pty.openpty()
        attrs = termios.tcgetattr(slave)
        attrs[3] &= ~termios.ECHO
        termios.tcsetattr(slave, termios.TCSANOW, attrs)
        child = subprocess.Popen([exe, "-q"], env=env, stdin=slave,
                                 stdout=slave, stderr=slave)
        os.close(slave)
        try:
            os.write(master, b'a:1\nb..d:"a+1"\nc..d:"b+1"\n'
                            b'\\i\n\\i a\nc\n\\i\na:3\n\\i\n\\\\\n')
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
            assert lines == ["`.k.b `.k.c", ",`.k.b", "3", "0#`", "`.k.b `.k.c"], lines
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()
            os.close(master)
        print("Reactive console inspection:", "word" if no_ir else "default", "PASS")
