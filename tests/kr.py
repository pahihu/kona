#!/usr/bin/env python3
"""Persistent script round trips, actual IR records, relocation and rejection."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

exe = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./k")
env = dict(os.environ)
env.pop("KONA_NO_IR", None)
env.pop("KINIT", None)


def run(script, *, no_ir=False, success=True, **extra):
    e = dict(env, **extra)
    if no_ir:
        e["KONA_NO_IR"] = "1"
    p = subprocess.run([exe, "-q"], input="\\e 2\n" + script + "\n",
                       text=True, capture_output=True, env=e, timeout=30)
    assert (p.returncode == 0) == success, (script, p)
    return p.stdout


# Independent reader/writer of the wire types for tests (never uses the
# runtime's internal object pointers).
def unpack(blob):
    off = 32

    def value():
        nonlocal off
        tag, n = struct.unpack_from("<BQ", blob, off)
        off += 9
        t = tag - 4
        if t == 0:
            ret = [value() for _ in range(n)]
        elif abs(t) in (1, 2):
            ret = list(struct.unpack_from("<" + ("q" if abs(t) == 1 else "d") * n,
                                          blob, off))
            off += 8 * n
        elif abs(t) == 3:
            ret = blob[off:off+n]
            off += n
        elif abs(t) == 4:
            ret = []
            for _ in range(n):
                ln, = struct.unpack_from("<Q", blob, off)
                off += 8
                ret.append(blob[off:off+ln])
                off += ln
        else:
            assert t == 6 and n == 1
            ret = None
        return t, ret

    result = value()
    assert off == len(blob)
    return result


def pack(node):
    t, v = node
    n = 1 if t == 6 else len(v)
    header = struct.pack("<BQ", t + 4, n)
    if t == 0:
        body = b"".join(pack(x) for x in v)
    elif abs(t) in (1, 2):
        body = struct.pack("<" + ("q" if abs(t) == 1 else "d") * n, *v)
    elif abs(t) == 3:
        body = v
    elif abs(t) == 4:
        body = b"".join(struct.pack("<Q", len(x)) + x for x in v)
    else:
        body = b""
    return header + body


def artifact(header, node):
    payload = pack(node)
    checksum = 14695981039346656037
    for b in payload:
        checksum = ((checksum ^ b) * 1099511628211) & ((1 << 64) - 1)
    return header[:16] + struct.pack("<QQ", len(payload), checksum) + payload


with tempfile.TemporaryDirectory(prefix="kona-kr-") as tmp:
    root = Path(tmp)
    script = root / "example.k"
    binary = root / "example.kr"
    # Compile should not modify a live binding, print, evaluate formulas,
    # trigger callbacks, load other files or execute any system command.
    script.write_text('''#!/usr/bin/env k
a:10 20 30
b:100
v:a+b
f:{x+1}
r:f[5]
a[1]:25
total:+/a
scan:+\\a
loop:0;do[3;loop+:1]
mult:(
  2;
  3)
x:1
y:0
x..t:"y+:x"
x:4
dep..d:"x+y"
`0:5:v
`0:"|"
`0:5:r
`0:"|"
`0:5:total
`0:"|"
`0:5:scan
`0:"|"
`0:5:loop
`0:"|"
`0:5:dep
''')
    assert run(f'a:77\n\\kr {script}\n`0:5:a') == "77"
    initial = binary.read_bytes()
    assert initial[:8] == b"KONAKR\x01\x00"
    records = unpack(initial)[1]
    by_source = {r[1][0][1]: r[1] for r in records}
    for line in (b"a:10 20 30", b"v:a+b", b"f:{x+1}", b"r:f[5]",
                 b"a[1]:25", b"total:+/a", b"scan:+\\a", b"loop:0;do[3;loop+:1]"):
        assert by_source[line][4][0] == 0, (line, by_source[line])
    pool = by_source[b"f:{x+1}"][4][1][1][1]
    assert any(c[1][0][1] == [1] and c[1][4][0] == 0 for c in pool), pool
    assert by_source[b'x..t:"y+:x"'][4][0] == 6
    expected = "110 120 130|6|65|10 35 65|3|8"
    source_result = run(f"\\l {script}")
    assert source_result == expected, source_result
    for word in (False, True):
        assert run(f"\\l {binary}", no_ir=word) == expected
        assert run(f"\\l {binary.with_suffix('')}", no_ir=word) == expected
    # Prefer the existing compiled artifact even when the source has changed.
    script.write_text('`0:"source"\n')
    assert run(f"\\l {binary.with_suffix('')}") == expected
    assert run(f"\\l {script}") == "source"
    script.unlink()
    assert run(f"\\l {binary.with_suffix('')}") == expected
    assert run("\\l example", KHOME=tmp) == expected
    startup = subprocess.run([exe, "-q", str(binary.with_suffix(""))], input="",
                             text=True, capture_output=True, env=env, timeout=30)
    assert startup.returncode == 0 and startup.stdout == expected, startup
    print("KR: typed IR, independent brace, native array operations, do, reactive fallback, precedence, KHOME PASS")

    # Namespace is resolved in the loader's directory, never in the
    # compiler's scratch directory. Nested loads restore the caller.
    relative = root / "relative.k"
    relative.write_text('value:base+2\nf:{x*2}\nresult:f[value]\n')
    assert run(f"\\kr {relative}") == ""
    relative.unlink()
    assert run(f"\\d test\nbase:10\n\\l {relative.with_suffix('')}\n`0:5:result") == "24"
    outer = root / "outer.k"
    outer.write_text(f"\\d child\nbase:20\n\\l {relative.with_suffix('')}\n`0:5:result\n")
    assert run(f"\\kr {outer}") == ""
    outer.unlink()
    assert run(f"\\l {outer.with_suffix('')}\n`0:5:child.result") == "4444"
    print("KR: late-bound directory and nested compiled loads PASS")

    # Source compilation failure must preserve a previously published file.
    script.write_text("a:(1;\n")
    assert "kr compile error" in run(f"\\kr {script}", success=False)
    assert binary.read_bytes() == initial
    # Reject all corrupt artifacts before executing even the first record.
    marker = root / "marker.k"
    marker.write_text('`0:"EXECUTED"\na:1\n')
    assert run(f"\\kr {marker}") == ""
    compiled = marker.with_suffix(".kr")
    good = compiled.read_bytes()
    mutated = unpack(good)
    last = mutated[1][-1][1][4][1][0][1]
    last[0] = -9999
    errors = [good[:-1], good + b"x", b"invalid!" + good[8:],
              good[:8] + bytes(8) + good[16:],
              good[:24] + bytes(8) + good[32:],
              artifact(good, mutated)]
    for bad in errors:
        compiled.write_bytes(bad)
        output = run(f"\\l {marker.with_suffix('')}", success=False)
        assert "kr format error" in output and "EXECUTED" not in output, output
    startup = subprocess.run([exe, "-q", str(compiled)], input="",
                             text=True, capture_output=True, env=env, timeout=30)
    assert startup.returncode != 0 and "kr format error" in startup.stdout
    print("KR: atomic replacement, incompatible/corrupt/truncated/invalid-opcode rejection before execution PASS")

    # Preserve the script reader's end-of-load marker and CRLF behavior.
    stop = root / "stop.k"
    stop.write_bytes(b'`0:"first"\r\n\\\r\n`0:"second"\r\n')
    assert run(f"\\kr {stop}") == ""
    assert run(f"\\l {stop.with_suffix('')}") == "first"
    # Explicit extensionless legacy source files remain loadable.
    bare = root / "bare"
    bare.write_text('`0:"bare"')
    assert run(f"\\l {bare}") == "bare"
    assert run(f"\\kr {bare}") == ""
    bare.unlink()
    assert run(f"\\l {bare}") == "bare"
    print("KR: CRLF, early load terminator and legacy extensionless source PASS")
