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
        os.write(master, b"\\e 0\n\\s\n{x+1 2}':(1 2;1 2 3;1 2)\n\\s -2\n\\s\n{x*x}':1 2 3\n{x+`bad}':!4\n{[x]{x}}':1 2\n{_exit x}':1 2\n\\s 0\n\\s\n1+1\n\\\\\n")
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
        assert lines == ["3", "length error", "-2", "1 4 9", "type error", "nonce error", "subtask error", "0", "2"], lines
    finally:
        if child.poll() is None:
            child.kill()
            child.wait()
        os.close(master)
    print("POSIX console count, error recovery and namespace isolation: PASS")
print("Command-line validation: PASS")
