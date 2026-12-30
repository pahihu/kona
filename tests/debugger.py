#!/usr/bin/env python3
"""K2 debugger regressions: explicit signal, trace, step and abort."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

exe = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./k")
for no_ir in (False, True):
    env = dict(os.environ)
    env.pop("KONA_NO_IR", None)
    if no_ir:
        env["KONA_NO_IR"] = "1"

    def run(source):
        p = subprocess.run([exe, "-q", "-x", source], env=env,
                           capture_output=True, text=True, timeout=20)
        assert p.returncode == 0, (source, p)
        return p.stdout.strip()

    cases = [
        (r'."\\b t";f:{\x+1};f[2]', "3\n3"),
        (r'."\\b t";f:{a:x+1; \ a;a*2};f[2]', "3\n6"),
        (r'."\\b t";f:{a:x+1;\a;a*2};f[2]', "3\n6"),
        (r'."\\b n";f:{\ x+1};f[2]', "3"),
        (r'."\\b t";f:{\ x+1};f[2];f[3]', "3\n4\n4"),
        ('@[{\"unused\";\'"oops"};();:]', '(1\n "oops")'),
        ("@[{' `oops};();:]", '(1\n "oops")'),
        ("@[{' `};();:]", '(1\n "")'),
        ('@[{"unused";\' "domain error"};();:]', '(1\n "domain error")'),
        ('@[{a:(\'"oops");a};();:]', '(1\n "oops")'),
        ("@[{a: ' `oops;a};();:]", '(1\n "oops")'),
        ("@[{' 3};();:]", '(1\n "type")'),
        ("@[{' `undescribed};();:]", '(1\n "undescribed")'),
        ("@[ {:[x; ' `oops;42]};1;:]", '(1\n "oops")'),
        ("@[ {:[x; ' `oops;42]};0;:]", "0 42"),
        ("+:'0 1 2", "0 1 2"),
        (r'+\1 2 3', "1 3 6"),
        (r'."\\s 2";."\\s"', "2"),
        (r'."\\s +3";."\\s"', "3"),
        (r'."\\s 0";."\\s"', "0"),
    ]
    for source, expected in cases:
        got = run(source)
        assert got == expected, (source, got, expected)
    print("Debugger expressions:", "word" if no_ir else "default", "PASS")

    if os.name != "posix":
        print("Debugger PTY tests: skipped (POSIX only)")
        continue

    import errno
    import pty
    import select
    import termios
    import time

    def console(lines):
        master, slave = pty.openpty()
        attrs = termios.tcgetattr(slave)
        attrs[3] &= ~termios.ECHO
        termios.tcsetattr(slave, termios.TCSANOW, attrs)
        child = subprocess.Popen([exe, "-q"], env=env, stdin=slave,
                                 stdout=slave, stderr=slave)
        os.close(slave)
        try:
            os.write(master, ("\n".join(lines + [r"\\"]) + "\n").encode())
            data = bytearray()
            until = time.monotonic() + 20
            while time.monotonic() < until:
                if select.select([master], [], [], 0.1)[0]:
                    try:
                        chunk = os.read(master, 65536)
                    except OSError as e:
                        if e.errno == errno.EIO:
                            break
                        raise
                    if not chunk:
                        break
                    data.extend(chunk)
                if child.poll() is not None:
                    break
            assert child.wait(timeout=2) == 0
            return data.decode().replace("\r\n", "\n")
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()
            os.close(master)

    def ordered(output, *parts):
        cursor = 0
        for part in parts:
            i = output.find(part, cursor)
            assert i >= 0, (part, output)
            cursor = i + len(part)

    bs = chr(92)
    with tempfile.TemporaryDirectory() as td:
        path = str(Path(td) / "step.k")
        Path(path).write_text("a:10\na+:20\na+:40\n")
        out = console([r"\e 0", r"\s 2", r"\s", r"\s " + path,
                       "", "", bs, "a", r"\s", r"\s -2", r"\s", r"\s 0"])
        ordered(out, "2\n", "a:10\nstep", "a+:20\nstep", "a+:40\nstep",
                "30\n", "2\n", "-2\n")
        out = console([r"\e 0", r"\kr " + path, r"\s " + path[:-2],
                       "", "", "", "a"])
        ordered(out, "a:10\nstep", "a+:20\nstep", "a+:40\nstep", "70\n")
        out = console([r"\e 0", "f:{a:x+1;a*:2;a+1}", "f[1]",
                       r"\s f", "f[2]", "", "", "", "f[3]",
                       r"\s f", "f[2]", bs, "f[3]"])
        ordered(out, "5\n", "step armed: f", "step function:",
                "statement 1", "statement 2", "statement 3", "7\n", "9\n",
                "step armed: f", "statement 1", "step abort", "9\n")
        out = console([r"\e 0", r"\b s", r"f:{a:x+1;\a;a*2}", "f[2]", ":",
                       "f[3]", bs, r"\b n", "f[3]"])
        ordered(out, "stop\n", ">  ", "6\n", "stop\n", ">  ",
                "stop abort", "8\n")
        out = console([r"\e 0", "f:{'\"domain error\"}", "f[]", "2+3"])
        ordered(out, "domain error\n", "5\n")
        assert "domain error error" not in out
        # Default error flag: abort does not open a second suspension.
        out = console([r"\b s", r"f:{\x+1;99}", "f[2]", bs, "2+3"])
        ordered(out, "stop\n", "stop abort", "5\n")
        out = console(["f:{'\"oops\"}", "f[]", "' `caller", "2+3"])
        ordered(out, "oops\n", ">  ", "caller\n", "5\n")
        path = str(Path(td) / "control.k")
        Path(path).write_text(r"f:{\x+1}" + "\n" + "g:{'\"oops\"}\n")
        out = console([r"\e 0", r"\kr " + path, r"\l " + path[:-2],
                       r"\b t", "f[2]", "@[g;();:]"])
        ordered(out, "3\n3\n", "oops")
    print("Debugger PTY:", "word" if no_ir else "default", "PASS")
