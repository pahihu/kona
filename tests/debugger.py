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
        # K2 example: replace only the failed +, not its caller.
        out = console(['4#3+"a"', ':100', '2+3'])
        ordered(out, "type error", "at +", ">  ", "100 100 100 100\n", "5\n")
        # Stop inspection uses active locals and the enclosing global directory.
        # Each inspection gets a fresh snapshot; assignments cannot damage the frame.
        out = console([r"\b s", "g:100", r"f:{a:x+1;\a;a*2}", "f[4]",
                       "a", "x+a+g", "a:99", "a", ":", "g", r"\b n"])
        ordered(out, "stop\n", ">  5\n", ">  109\n", ">  99\n",
                ">  5\n", ">  10\n", "100\n")
        # Warm calls and assignment RHS continue with the replacement, once.
        out = console(['f:{a:x+1;v:a+"a";a+v}', 'f[4]', 'a', ':20',
                       'f[5]', ':30'])
        ordered(out, "type error", ">  5\n", ">  25\n",
                "type error", ">  36\n")
        out = console(['counter:0', 'f:{counter+:1;2*(x+"a")}',
                       'f[4]', ':10', 'counter', 'f[5]', bs, 'counter'])
        ordered(out, "type error", ">  20\n", "1\n",
                "type error", "abort\n", "2\n")
        # Signal out of a failed primitive into each live caller in turn.
        out = console(['g:{1+"a"}', 'h:{a:x+2;3*g[]+a}', 'h[5]',
                       "' `caller", 'a', ':10', 'h[6]', "' `caller",
                       "' `top", ':100'])
        ordered(out, "type error", "at +", "caller\n", "at function",
                ">  7\n", ">  51\n", "type error", "caller\n",
                "at function", "top\n", "h[6]\n", ">  100\n")
        # Recursive frames can contain shadowed duplicate names; first visible
        # entry is the correct local, not an outer activation's parameter.
        out = console(['f:{:[x<1;1+"a";1+_f[x-1]]}', 'f[2]', 'x',
                       "' `parent", 'x', ':20'])
        ordered(out, "type error", ">  0\n", "parent\n", ">  1\n", ">  22\n")
        # Explicit function signal first suspends at the caller, not its body.
        out = console(["g:{'\"oops\"}", 'h:{a:x+2;3*g[]+a}', 'h[5]', 'a', ':10'])
        ordered(out, "oops\n", "at function", ">  7\n", ">  51\n")
        out = console(['f:{x+"a"}', '@[f;4;:]', '2+3'])
        assert ">  " not in out, out
        ordered(out, '"type"', "5\n")
        # Application errors outside primitive dispatch and each elements.
        out = console(["10+(1 2+'1 2 3)", ":5"])
        ordered(out, "length error", "at adverb/application", ">  15\n")
        out = console(["10+{x+\"a\"}'1 2", "x", ":10", "x", ":20"])
        ordered(out, "type error", ">  1\n", "type error", ">  2\n", ">  20 30\n")
        # K2 stacked error monitors: one backslash pops one level, preserving
        # the outer live primitive; a third suspended command is independent.
        out = console(['4#3+"a"', '"abc"[3]', '1+"a"', bs, bs, ':100', '2+3'])
        ordered(out, "type error", ">  index error", ">>  type error",
                ">>>  abort\n", ">>  abort\n", ">  100 100 100 100\n", "5\n")
        # Child function locals and continuation belong to the child snapshot;
        # even a failed replacement expression cannot unwind the outer frame.
        out = console(['f:{a:x+1;2*(a+"a")}', 'g:{a:x+1;3*(a+"b")}',
                       'f[4]', 'g[8]', 'a', ':10', 'a', ':a+"b"', bs, ':20'])
        ordered(out, "type error", ">  type error", ">>  9\n", ">>  30\n",
                ">  5\n", ">  type error", ">>  abort\n", ">  40\n")
        # A resumed child replacement expression can itself resume the outer
        # primitive, and an unparsed command gets a command-level replacement.
        out = console(['4#3+"a"', ':20+("abc"[3])', ':5',
                       '4#3+"a"', '(', ':3', ':100'])
        ordered(out, "type error", ">  index error", ">>  25 25 25 25\n",
                "type error", ">  parse error", ">>  3\n", ">  100 100 100 100\n")
        # No replay of either continuation, no child snapshot stores committed.
        out = console(['counter:0', 'f:{counter+:1;2*(x+"a")}', 'f[4]',
                       'counter+:100;3*(1+"b")', ':5', 'counter', ':10', 'counter'])
        ordered(out, "type error", ">  type error", ">>  15\n",
                ">  1\n", ">  20\n", "  1\n")
        # Signal unwinds within the child command, not across the snapshot boundary.
        out = console(['f:{a:x+1;2*(a+"a")}', 'g:{1+"b"}',
                       'h:{a:x+2;3*g[]+a}', 'f[4]', 'h[6]', "' `parent",
                       'a', ':10', 'a', ':20'])
        ordered(out, "type error", ">  type error", ">>  parent",
                "at function", ">>  8\n", ">>  54\n", ">  5\n", ">  40\n")
        out = console(['4#3+"a"', '1+"b"', "' `inner", ':100'])
        ordered(out, "type error", ">  type error", ">>  inner", "abort\n",
                ">  100 100 100 100\n")
        out = console(['4#3+"a"', '@[{x+"b"};5;:]', ':100'])
        assert ">>  " not in out, out
        ordered(out, "type error", '"type")', ">  100 100 100 100\n")
        # A top-level Signal in the child command has no primitive to resume.
        out = console(['4#3+"a"', "1;' \"inner\"", ':7', ':100'])
        ordered(out, "type error", ">  inner", "at prompt expression",
                ">>  7\n", ">  100 100 100 100\n")
        # A stop inside a trapped outer expression still permits independent
        # nested prompt errors; the parent's trap remains active on resume.
        out = console([r"\b s", r"f:{\x;2*x}", '@[f;4;:]', '1+"a"', bs, ':'])
        ordered(out, "stop\n", ">  type error", ">>  abort\n", ">  0 8\n")
        # Nested errors at a live stop; error mode zero retains non-suspending
        # inspection semantics, including after a prior nested suspension.
        out = console([r"\b s", r"f:{\x;2*x}", 'f[4]', '1+"a"', bs, ':',
                       r"\e 0", 'f[4]', '1+"a"', ':'])
        ordered(out, "stop\n", ">  type error", ">>  abort\n", ">  8\n",
                "stop\n", ">  type error", ">  8\n")
        # A bounded live stack prevents unbounded monitor recursion. Excess
        # failure cancels just the attempted command, and all levels pop cleanly.
        out = console(['4#3+"a"'] + ['1+"a"']*16 + [bs]*15 + [':100',
                       '4#3+"a"', ':200'])
        ordered(out, ">"*16+"  debug suspension limit", ">"*16+"  abort",
                ">>  abort", ">  100 100 100 100\n", "type error",
                ">  200 200 200 200\n")
        assert ">"*17+"  " not in out, out
        # Default bytecode remains eligible before/after live debug mode.
        out = console([r"\e 0", "f:{a:x+1;2*a}", "f[1]", r"\e 1",
                       "f[2]", r"\e 0", "f[3]"])
        ordered(out, "4\n", "6\n", "8\n")
        path = str(Path(td) / "control.k")
        Path(path).write_text(r"f:{\x+1}" + "\n" + "g:{'\"oops\"}\n")
        out = console([r"\e 0", r"\kr " + path, r"\l " + path[:-2],
                       r"\b t", "f[2]", "@[g;();:]"])
        ordered(out, "3\n3\n", "oops")
    print("Debugger PTY:", "word" if no_ir else "default", "PASS")
