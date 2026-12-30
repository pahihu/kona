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


# V2 reader is independent of the C implementation. Inspect the wire
# structure, recover V1's typed test tree, and mutate individual sections
# while regenerating the checksum.
class Reader:
    def __init__(self, data):
        self.data = data
        self.off = 0

    def v(self):
        value = 0
        for i in range(10):
            b = self.raw(1)[0]
            assert i != 9 or b <= 1
            value |= (b & 127) << (7*i)
            if b < 128:
                assert not i or b
                return value
        raise AssertionError("varint overflow")

    def raw(self, n):
        assert self.off+n <= len(self.data)
        result = self.data[self.off:self.off+n]
        self.off += n
        return result

    def text(self):
        return self.raw(self.v())

    def done(self):
        assert self.off == len(self.data)


def v(value):
    out = bytearray()
    while value >= 128:
        out.append((value & 127) | 128)
        value >>= 7
    out.append(value)
    return bytes(out)


def unzig(value):
    return (value >> 1) ^ -(value & 1)


def split_v2(blob):
    assert blob[:8] == b"KONAKR\x02\x00"
    r = Reader(blob[32:])
    pools = [[r.text() for _ in range(r.v())] for _ in range(3)]
    order = [r.v() for _ in range(r.v())]
    r.done()
    return tuple(pools)+(order,)


def v2_payload(symbols, data, defs, order):
    return (b"".join(v(len(pool)) + b"".join(v(len(x))+x for x in pool)
                     for pool in (symbols, data, defs)) +
            v(len(order)) + b"".join(v(i) for i in order))


def rechecksum(header, payload, version=2):
    checksum = 14695981039346656037
    for b in payload:
        checksum = ((checksum ^ b) * 1099511628211) & ((1 << 64) - 1)
    return header[:6] + bytes([version, 0]) + header[8:16] + struct.pack(
        "<QQ", len(payload), checksum) + payload


def unpack_v2(blob):
    symbols, raw_data, defs, order = split_v2(blob)

    def data_value(r):
        tag = r.raw(1)[0]
        t = -1 if tag == 11 else tag - 4
        n = r.v() if t <= 0 else 1
        if not t:
            values = [data_value(r) for _ in range(n)]
        elif abs(t) == 1:
            values = (list(struct.unpack("<" + "q"*n, r.raw(8*n)))
                      if tag == 11 else [unzig(r.v()) for _ in range(n)])
        elif abs(t) == 2:
            values = list(struct.unpack("<" + "d"*n, r.raw(8*n)))
        elif abs(t) == 3:
            values = r.raw(n)
        elif abs(t) == 4:
            values = [symbols[r.v()] for _ in range(n)]
        else:
            assert t == 6
            values = None
        return t, values

    data = []
    for item in raw_data:
        r = Reader(item)
        data.append(data_value(r))
        r.done()

    def names(r):
        return -4, [symbols[r.v()] for _ in range(r.v())]

    def program(r):
        ops = []
        for _ in range(r.v()):
            code = r.v()
            ops += [unzig(code >> 1), r.v() if code & 1 else 0]
        pool = []
        for _ in range(r.v()):
            idx = r.v()
            if idx:
                pool.append((0, [(1, [0]), data[idx-1]]))
            else:
                body = -3, r.text()
                params, locals_ = names(r), names(r)
                pool.append((0, [(1, [1]), body, params, locals_, program(r)]))
        globals_, roles = [], []
        for _ in range(r.v()):
            globals_.append(symbols[r.v()])
            roles.append(r.v())
        roles.append(r.v())
        return 0, [(-1, ops), (0, pool), (-4, globals_), (-1, roles)]

    entries = []
    for item in defs:
        r = Reader(item)
        source = -3, r.text()
        flag = r.raw(1)[0]
        if not flag:
            entry = [source] + [(6, None)]*4
        else:
            keys, flags = [], []
            for _ in range(r.v()):
                code = r.v()
                keys.append(symbols[code >> 1])
                flags.append(code & 1)
            entry = [source, (-4, keys), (-1, flags), (1, [flag-1]), program(r)]
        r.done()
        entries.append((0, entry))
    return 0, [entries[i] for i in order]


def corrupt_opcode(record):
    r = Reader(record)
    r.text()
    assert r.raw(1)[0]
    for _ in range(r.v()):
        r.v()
    assert r.v()
    start = r.off
    code = r.v()
    return record[:start] + v((19997 << 1) | (code & 1)) + record[r.off:]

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
    assert initial[:8] == b"KONAKR\x02\x00"
    records = unpack_v2(initial)[1]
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
    legacy = root / "legacy.kr"
    legacy.write_bytes(rechecksum(initial, pack(unpack_v2(initial)), version=1))
    # Exercise the original on-disk format, both execution modes and
    # without a source sibling.
    assert unpack(legacy.read_bytes()) == unpack_v2(initial)
    for word in (False, True):
        assert run(f"\\l {legacy}", no_ir=word) == expected
    print("KR: version-1 artifact backward compatibility PASS")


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
    symbols, values, defs, order = split_v2(good)
    bad_defs = list(defs)
    bad_defs[order[-1]] = corrupt_opcode(bad_defs[order[-1]])
    mutated = unpack_v2(good)
    mutated[1][-1][1][4][1][0][1][0] = -9999
    errors = [good[:-1], good + b"x", b"invalid!" + good[8:],
              good[:8] + bytes(8) + good[16:],
              good[:24] + bytes(8) + good[32:],
              rechecksum(good, v2_payload(symbols, values, bad_defs, order)),
              rechecksum(good, v2_payload(symbols, values, defs, order+[len(defs)])),
              rechecksum(good, v2_payload(symbols, [b"\xff"]+values[1:], defs, order)),
              rechecksum(good, b"\x80\x00"+good[33:]),
              rechecksum(good, b"\x80"*10+good[32:]),
              rechecksum(good, pack(mutated), version=1)]
    for bad in errors:
        compiled.write_bytes(bad)
        output = run(f"\\l {marker.with_suffix('')}", success=False)
        assert "kr format error" in output and "EXECUTED" not in output, output
    startup = subprocess.run([exe, "-q", str(compiled)], input="",
                             text=True, capture_output=True, env=env, timeout=30)
    assert startup.returncode != 0 and "kr format error" in startup.stdout
    print("KR: atomic replacement, incompatible/corrupt/truncated/invalid-opcode rejection before execution PASS")

    # Shared typed values are retained by several native programs. Mutating
    # one assigned array must not mutate another or the saved constant,
    # including when the same record is executed again.
    shared = root / "shared.k"
    shared.write_text("""a:10 20 30
b:10 20 30
a[0]:99
a:10 20 30
c:10 20 30
c[1]:77
f:{x+1}
f:{x+1}
f:1
i:1
j:1.0
u:1234567890123456789 -1234567890123456789
v:1234567890123456789 -1234567890123456789
s:`alpha`beta
t:`alpha`beta
`0:5:a
`0:"|"
`0:5:b
`0:"|"
`0:5:c
`0:"|"
`0:5:i
`0:"|"
`0:5:j
`0:"|"
`0:5:u
`0:"|"
`0:5:v
`0:"|"
`0:5:s
`0:"|"
`0:5:t
""")
    assert run(f"\\kr {shared}") == ""
    shared_bin = shared.with_suffix(".kr")
    blob = shared_bin.read_bytes()
    syms, values, defs, order = split_v2(blob)
    assert order[0] == order[3] and order[6] != order[7]
    assert len(syms) == len(set(syms))
    assert len(values) == len(set(values))
    assert any(value[0] == 11 for value in values)  # fixed-width large integer vector
    entries = unpack_v2(blob)[1]
    pool = lambda i: entries[i][1][4][1][1][1]
    assert pool(0) == pool(1) == pool(4)
    assert pool(9) != pool(10)  # integer and floating scalars
    shared_expected = run(f"\\l {shared}")
    for word in (False, True):
        assert run(f"\\l {shared_bin}", no_ir=word) == shared_expected
    assert shared_expected.startswith("10 20 30|10 20 30|10 77 30|"), shared_expected
    # An artifact must not refer to a mutable brace record twice even if
    # its encoded instructions and constants would otherwise be identical.
    order[7] = order[6]
    shared_bin.write_bytes(rechecksum(blob, v2_payload(syms, values, defs, order)))
    assert "kr format error" in run(f"\\l {shared_bin}", success=False)
    print("KR: shared symbols/data/records, typed equality, COW and private brace templates PASS")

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
