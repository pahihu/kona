#!/usr/bin/env python3
"""Compare the compiled and interpreted paths, optionally time repeated calls."""
import os
import random
import statistics
import subprocess
import sys
import tempfile
import time

exe = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./k")
env = dict(os.environ)
env.pop("KONA_NO_IR", None)


def run(expression, compiled):
    e = dict(env)
    if not compiled:
        e["KONA_NO_IR"] = "1"
    start = time.perf_counter()
    p = subprocess.run([exe, "-q", "-x", expression], env=e,
                       capture_output=True, timeout=30)
    assert p.returncode == 0, (expression, p)
    return (p.stdout, p.stderr), time.perf_counter() - start


def compare(expression):
    a, _ = run(expression, False)
    b, _ = run(expression, True)
    assert a == b, (expression, a, b)


def test_top():
    # Each expression is parsed as a separate source entry, not a brace
    # body. Observe binding changes and errors with an ordinary K script.
    lines = [
        "a:10 20 30", "b:a", "a+:1", "a+2", "a[0 2]",
        "r:+/a", "s:(a;b)", "g:{x+3}", "c:g[4]",
        "d:g 5", "e:g[1]+g[2]", "a:4",
        "p:a", "v:!100000", "w:+/2+v",
        "u:10 20 30;u[0]:u[1]+1;do[2;u[2]+:u[0]];u",
        "counter:0;step:{counter+:1;x+1}",
        "m:step[1];m+:step[2];n:step[m];m",
        "prefix:step 5;prefix+:step 6;primitive:+[2;3];prefix+:primitive",
        "v:10 20 30;v[1]:step[4];old:v;v[0]+:step[0]",
        "before:counter;twice:step[1]+step[2];after:counter",
        "late:{x+1};rebind:{late::{x+3};x}",
        "first:rebind[1];second:late[2]",
        "maker:{[a] {x+a}}", "closure:maker[2];closureResult:closure[4]",
        "dict:`a`b!10 20;original:dict;dict[`a]+:3;dict[`c]:7",
        "dictResult:(dict[`a];dict[`c];original[`a])",
        'chars:"abcd";chars[1]:"z";charsResult:chars',
        ".k.topns.a:8;.k.topns.b:2;qualified:.k.topns.a",
        ".k.topns.a+:2;.k.topns.b+:4",
        "qualifiedResult:(.k.topns.a;.k.topns.b)",

    ]
    # Use -x for independent expressions, including a representative
    # vector operation; use a script for actual persistent bindings.
    for expression in ["1+2*3", "(+/1 2 3)+2", "+[2;3]", "(1;2 3)",
                       "1 2+1 2 3", "+/2+!100000", "a:10 20 30",
                       "{x+1}[5]", "{x+1} 5", "3 4[0]", "(1;2)[1]"]:
        compare(expression)
    # New call-free sequence tier: compare controls, aliasing, native
    # amendment results, failure propagation and right-to-left RHSs.
    sequences = [
        "a:7;a+2", "a:1;;a+1", "a:1;a:2;", "a:0;do[5;a+:2];a",
        "a:0;do[0;a+:2];a", "a:0;while[a<5;a+:1];a",
        "a:0;while[a<0;a+:1];a", "a:0;do[3;do[2;a+:1]];a",
        "a:0;if[1;a:9];a", "a:0;if[0;a:9];a",
        "a:0;:[1;a:3;a:9];a", "a:0;:[0;a:3;a:9];a",
        "a:2;:[1;a+3;1 2+1 2 3]", "a:2;:[0;a+3;1 2+1 2 3]",
        "a:1;while[1 2;a+:1];a", "a:1;a:1 2+1 2 3;a:8",
        "a:10 20 30;a[1]:99;a", "a:10 20 30;a[0 2]+:1;a",
        "a:10 20 30;a[1]+:5", "a:10 20 30;a[]+:1;a",
        "a:(1 2;3 4);a[1;0]:9;a", "a:10 20 30;b:a;a[1]:5;b",
        "a:1;a:(1 2;3 4);a+:1;a", "a:10 20 30;a[9]:3;a",
        "a:10 20 30;a[1]+a[2]", "a:10 20 30;a[0]:a[1]+5;a",
        "a:(1 2;3 4);a[1;0]+a[0;1]", "a:1 2 3;do[2;a[0]+:a[1]];a",
        "a:1 2 3;while[a[0]<5;a[0]+:2];a", "a:1 2 3;a[9]+a[0]",
        "a:1 2 3;a[];a", "a:1 2 3;a[;];a",
        "d:`a`b!1 2;d[`a]+:10;d[`a]", "d:`a`b!1 2;d[`c]:9;d[`c]",
        "d:`a`b!1 2;e:d;d[`a]:9;e[`a]", "d:`a`b!1 2;d[]+:10;d",
        's:"abcd";s[1]:"z";s', 's:"abc";t:s;s[0]:"z";t',
        "d:1 2!3 4;#d", "a:0;do[3;a+:1;:[a=2;1 2+1 2 3;0]];a:99",
        "a:1;:a;a:2", "a:1;a:1.5;a+:2;a", "a:1;b:a;a+:2;b",
        "a:1;a:b:2;a+b", "a:0;do[3;a+:1;a*:2];a",
        "a:0;if[1;a:1;a+:2];a", "a:10 20 30;a[0 2]:7 8;a",
        "a:10 20 30;a[0 2]+:1 2;a", "a:1;a+:1 2 3;a",
    ]
    rng = random.Random(8342)
    for _ in range(60):
        x,y,n = rng.randrange(1,20),rng.randrange(1,20),rng.randrange(0,8)
        sequences.extend([f"a:{x};do[{n};a+:{y}];a",
                          f"a:{x};while[a<{x+y*n};a+:{y}];a",
                          f"a:{x} {y} {n};b:a;a[0 2]+:{x};(a;b)",
                          f"a:{x};:[a>{y};a+:{n};a-:{n}];a"])
    for expression in sequences:
        compare(expression)
    print(f"Top-level sequence/control/amendment differential tests: {len(sequences)} PASS")
    with tempfile.TemporaryDirectory() as temp:
        path = os.path.join(temp, "top.k")
        with open(path, "w") as f:
            # Loader executes source lines individually; explicit output
            # avoids relying on whether stdin is a terminal.
            f.write("\n".join(lines + ['`0:,5:(a;b;r;s;c;d;e;p;w;u;m;n;old;v;before;twice;after;first;second;closureResult;dictResult;charsResult;qualifiedResult;prefix)']) + "\n")
        outputs = []
        for compiled in (False, True):
            e = dict(env)
            if not compiled:
                e["KONA_NO_IR"] = "1"
            p = subprocess.run([exe, "-q", path], env=e, stdin=subprocess.DEVNULL,
                               capture_output=True, timeout=30)
            assert p.returncode == 0, (path, p)
            outputs.append((p.stdout, p.stderr))
        assert outputs[0] == outputs[1], outputs
        assert b"5000150000" in outputs[0][0] and b"10 20 30" in outputs[0][0] and b"21 20 72" in outputs[0][0], outputs
    print("Top-level expressions and persistent script bindings: PASS")


def test_top_callables():
    # Keep definitions in separate source entries so the top-level
    # compiler (not a synthetic brace wrapper) can handle the next lines.
    setup = [
        "c:0;step:{c+:1;x+1};pair:{x-y};tri:{x-y*z}",
        "add:{x+y};inc:{x+1};maker:{[a] {x+a}};side:{c+:1;x}",
        "orig:{x+1};reorig:{orig::{x+10};x}",
    ]
    cases = [
        ("c:0;a:0;do[3;a+:step[a]];r:(a;c)", "7 3"),
        ("c:0;a:0;while[step[a]<5;a+:1];r:(a;c)", "4 5"),
        ("c:0;a:0;if[step[0];a:step[3]];r:(a;c)", "4 2"),
        ("c:0;a:0;:[step[0];a:step[1];a:step[99]];r:(a;c)", "2 2"),
        ("c:0;a:0;do[step 2;a+:step 0];r:(a;c)", "3 4"),
        ("c:0;a:0;do[0;step[3]];r:(a;c)", "0 0"),
        ("c:0;a:0;do[3;step[a];a+:1];r:(a;c)", "3 3"),
        ("c:0;a:0;do[2;do[2;a+:step[0]]];r:(a;c)", "4 4"),
        ("p:pair[10;];r:p[3]", "7"),
        ("p:pair[;3];q:p[10];r:q", "7"),
        ("p:pair[10;];a:0;do[3;a+:p[a]];r:a", "10"),
        ("p:+[;3];r:p[4]", "7"),
        ("sum:+/;a:sum 1 2 3;a+:1;r:a", "7"),
        ("derived:inc';a:derived[1 2 3];r:a", "2 3 4"),
        ("a:inc'1 2 3;r:a", "2 3 4"),
        ("a:10 pair'1 2 3;r:a", "9 8 7"),
        ("a:pair/[1 2 3];r:a", "-4"),
        ("a:0;do[2;a+: +/[1 2 3]];r:a", "12"),
        ("dict:`a`b!1 2;do[2;dict[`a]+:1];r:dict[`a]", "3"),
        ("a:(1 2;3 4);r:a[;1]", "2 4"),
        ("a:0;do[3;held:maker[2];a+:held[3]];r:a", "15"),
        ("held::[1;maker[2];maker[3]];r:held[4]", "6"),
        ("p:pair[10;];dproj:p';r:dproj[1 2 3]", "9 8 7"),
        ("p:pair[10;];r:(p[3];p[4])", "7 6"),
        ("p:pair[10;];r:p[p[5]]", "5"),
        ("p:tri[;2;];q:p[10;];r:q[3]", "4"),
        ("p:pair[;];r:p[10;3]", "7"),
        ("c:0;p:pair[side[10];];a:p[side[3]];r:(a;c)", "7 2"),
        ("a:0;do[2;a+: +/inc'1 2 3];r:a", "18"),
        ("a:0;do[2;derived:inc';a+: +/derived[1 2 3]];r:a", "18"),
        ("r:0 add/1 2 3", "6"),
        (r"r:0 add\1 2 3", "0 1 3 6"),
        ("held:maker[2];r:held'[1 2 3]", "3 4 5"),
        ("saved:orig';reorig[0];r:saved[1 2 3]", "2 3 4"),
        ("r:orig[1]", "11"),
        ("r:maker[2][4]", "6"),
        ("a:0;do[2;if[inc[a];a+:inc[0]]];r:a", "2"),
        ("a:0;do[2;:[inc[a];a+:inc[0];0]];r:a", "2"),
        ("c:0;a:0;:[1;step[4];step[99]];r:c", "1"),
    ]
    rng = random.Random(1292026)
    for _ in range(40):
        n = rng.randrange(0,8)
        m = rng.randrange(1,9)
        cases.extend([
            (f"c:0;a:0;do[{n};a+:step[0]];r:(a;c)", f"{n} {n}"),
            (f"c:0;a:0;while[step[a]<{m};a+:1];r:(a;c)", f"{m-1} {m}"),
            (f"p:tri[;{m};];q:p[10;];r:q[{n}]", f"{10-m*n}"),
        ])
    # Check every result, not just equivalence of two potentially empty
    # output streams. The loader executes source entries individually.
    with tempfile.TemporaryDirectory() as temp:
        path = os.path.join(temp, "callables.k")
        with open(path, "w") as f:
            f.write("\n".join(setup) + "\n")
            for expression, expected in cases:
                f.write(expression + "\n" + "`0:,5:r\n")
        expected = ("\n".join(value for _, value in cases) + "\n").encode()
        for compiled in (False, True):
            e = dict(env)
            if not compiled:
                e["KONA_NO_IR"] = "1"
            p = subprocess.run([exe, "-q", path], env=e, stdin=subprocess.DEVNULL,
                               capture_output=True, timeout=30)
            assert p.returncode == 0 and not p.stderr, (p, compiled)
            actual = p.stdout
            if actual != expected:
                for i, (a, b) in enumerate(zip(actual.splitlines(), expected.splitlines())):
                    assert a == b, (compiled, i, cases[i], a, b)
                assert actual == expected, (compiled, actual, expected)
    print(f"Top-level callable controls/projections/derived differential tests: {len(cases)} PASS")


def test_top_values():
    # Separate entries in the persistent test exercise callable values
    # already present at preflight as well as definitions within an entry.
    cases = [
        ("f:{x+1};r:f[4]", "5"),
        ("hold:f;r:hold[5]", "6"),
        ("apply:{[h;v] h[v]};r:apply[f;5]", "6"),
        ("g:{x*2};ls:(f;g);h:ls[0];r:h[4]", "5"),
        ("ls:({x+1};{x*2});h:ls[1];r:h[4]", "8"),
        ("h::[1;f;g];r:h[4]", "5"),
        ("old:f;f:{x*3};r:(old[4];f[4])", "5 12"),
        ("r:{x+1}[5]", "6"),
        ("r:{x+1} 5", "6"),
        ("p:{x-y}[10;];r:p[3]", "7"),
        ("p:+;r:p[3;4]", "7"),
        ("p:+;q:p[;3];r:q[4]", "7"),
        ("nullary:{42};r:nullary[]", "42"),
        ("v:1 2 3;r:v[]", "1 2 3"),
        ("d:`a`b!1 2;r:d[]", "1 2"),
        ("r:(1;2)[]", "1 2"),
        ("a:1 2 3;a|:;r:a", "3 2 1"),
        ("a:1 2 3;a[0 2]-:;r:a", "-1 2 -3"),
        ("a:1 2;a,:3;r:a", "1 2 3"),
        ("d:`a`b!1 2;d[`a]-:;r:d[`a]", "-1"),
        ("r:@[1 2 3;1;+;10]", "1 12 3"),
        ("r:.[(1 2;3 4);1 0;+;10]", "(1 2\n 13 4)"),
        ("r:?[1 2 3;2]", "1"),
        ("c:0;nullary:{c+:1;42};nullary[];r:c", "1"),
        ("a:0;do[3;h:{x+2};a+:h[1]];r:a", "9"),
    ]
    rng = random.Random(29122026)
    for _ in range(40):
        a,b = rng.randrange(1,30),rng.randrange(1,30)
        cases.extend([
            (f"f:{{x+{a}}};h:f;r:h[{b}]", str(a+b)),
            (f"p:{{x-y}}[{a};];r:p[{b}]", str(a-b)),
            (f"v:{a} {b};r:v[]", f"{a} {b}"),
            (f"r:@[1 2 3;1;+;{a}]", f"1 {2+a} 3"),
        ])
    # The composition cases guard against treating raw verb operands as
    # standalone values when ex1 would instead build a composition.
    standalone = [
        "0=#:", "$(+*)", "(+/ *)[1 2 3;4 5 6]", "||;+-|",
        "+[]", "f:{x};f[]", "f:{x-y};f[]", "f:{x+1};f[;]",
        "a:1 2 3;old:a;a|:;(a;old)", "a:1 2 3;a[0 2],:9;a",
        "{[a] {x+a}}[2][4]", "f:{x+1};g:{x*2};v:(f;g);v[0][4]",
        "c:0;f:{c+:1;42};(f[];c)", "a:1 2 3;a[9]-:;a",
        "f:{x+1};f[1 2;3]", "a:1 2;@[a;9;+;3]",
        "(.((`a;99);(`b;0))) @ \"a+1\"",
    ]
    for expression in standalone:
        compare(expression)
    with tempfile.TemporaryDirectory() as temp:
        path = os.path.join(temp, "values.k")
        with open(path, "w") as f:
            for expression, _ in cases:
                f.write(expression + "\n`0:,5:r\n")
        expected = ("\n".join(value for _, value in cases) + "\n").encode()
        for compiled in (False, True):
            e = dict(env)
            if not compiled:
                e["KONA_NO_IR"] = "1"
            p = subprocess.run([exe, "-q", path], env=e, stdin=subprocess.DEVNULL,
                               capture_output=True, timeout=30)
            assert p.returncode == 0 and not p.stderr, (compiled, p)
            assert p.stdout == expected, (compiled, p.stdout, expected)
    print(f"Top-level callable values/empty brackets/native amendments: {len(cases)+len(standalone)} PASS")


def test_top_native():
    # The source entries drive the top-level compiler directly. Compare
    # every result, including late callable values and namespace aliases.
    cases = [
        (".k.qone.a:1;.k.qtwo.b:2;localval:5;.k.qone.a+:localval;r:(.k.qone.a;.k.qtwo.b)", "6 2"),
        ("f:{x+1};.k.qone.a:f[4];r:.k.qone.a", "5"),
        ("f:{.k.qone.a::6;x+1};.k.qone.a+:f[4];r:.k.qone.a", "11"),
        (".k.qone.a:1 2 3;f:{x+1};.k.qone.a[1]+:f[4];r:.k.qone.a", "1 7 3"),
        (".k.qone.a:1;.k.qtwo.b:2;do[3;.k.qone.a+: .k.qtwo.b];r:.k.qone.a", "7"),
        (".k.qone.a:1;.k.qone.a..note:2;r:(.k.qone.a;.k.qone.a..note)", "1 2"),
        ("f:{x+1};r:f@3", "4"),
        ("r:f . ,3", "4"),
        ("r:f~f", "1"),
        ("r:#f", "1"),
        ("held:f,4;r:#held", "2"),
        ("r:!5", "0 1 2 3 4"),
        ("r:?1 2 1", "1 2"),
        ("r:1 2 3?2", "1"),
        ('r:"abc"? "b"', "1"),
        ('r:0$"123"', "123"),
        ('r:."1+2"', "3"),
        ("r:(+/ *)[1 2 3;4 5 6]", "32"),
        ("p:10+;r:p[3]", "13"),
        ("x:10;p:x+;x:20;r:p[3]", "13"),
        ("p:2*+;r:p[3;4]", "14"),
        ("p:10+;q:p*;r:q[3;4]", "34"),
        ("p:10+;r:p 3", "13"),
        ("p:10+;r:p'[1 2 3]", "11 12 13"),
        ("f:{x+1};g:{x*2};h:f g +;r:h[3;4]", "7"),
        ("c:0;f:{c::10*c+x;x};p:f[1]+f[2]*;r:c", "210"),
        ("f:{x+1};a:0;do[2;a+:f@2];r:a", "6"),
        ("c:0;left:{c::10*c+1;10 20};right:{c::10*c+2;0};v:left[]@right[];r:(v;c)", "10 210"),
        ("if[0;.k.qone:9];r:.k.qone.a", "1"),
    ]
    rng = random.Random(3491026)
    for _ in range(40):
        a,b = rng.randrange(1,30),rng.randrange(1,30)
        cases.extend([
            (f".k.qone.a:{a};.k.qtwo.b:{b};.k.qone.a+: .k.qtwo.b;r:.k.qone.a", str(a+b)),
            (f"x:{a};p:x+;x:{b};r:p[{b}]", str(a+b)),
            (f"p:{a}*+;r:p[{b};2]", str(a*(b+2))),
            (f"f:{{x+{a}}};r:f@{b}", str(a+b)),
        ])
    independent = [
        "$(+*)", "(+/ *)[1 2 3;4 5 6]", "0=#:", "||;+-|",
        "f:{x+1};$f", "f:{x+1};,f", "f:{x+1};f,4",
        "f:{x+1};f?4", "f:{x+1};4?f", "f:{x+1};f=4", "4=4",
        "^1 2 3", "$123", '(.((`a;99);(`b;0))) @ "a+1"',
        "f:{x+1};g:{x*2};(f;g)~(f;g)",
        "f:{x+1};d:f';d . ,1 2 3",
        ".k.qone.a:1;if[0;.k.qone:9];.k.qone.a",
        "a:1 2 3;a@9", '0$"not a number"', "p:10+;p[1;2]",
        "p:1 2 3@;p[0]", "f:{x+1};f@1 2 3",
    ]
    for expression in independent:
        compare(expression)
    with tempfile.TemporaryDirectory() as temp:
        path = os.path.join(temp, "native.k")
        with open(path, "w") as f:
            for expression, _ in cases:
                f.write(expression + "\n`0:,5:r\n")
        expected = ("\n".join(value for _, value in cases) + "\n").encode()
        for compiled in (False, True):
            e = dict(env)
            if not compiled:
                e["KONA_NO_IR"] = "1"
            p = subprocess.run([exe, "-q", path], env=e, stdin=subprocess.DEVNULL,
                               capture_output=True, timeout=30)
            assert p.returncode == 0 and not p.stderr, (compiled, p)
            assert p.stdout == expected, (compiled, p.stdout, expected)
    # Only use compiled execution for a formerly unsafe legacy word
    # pointer: replacing an ancestor during the RHS used to leave the
    # pending destination dangling. Debug assertions also check failure
    # when the new namespace lacks the destination, without replay.
    output, _ = run(".k.qone.a:1;f:{.k.qone::`a`b!3 4;x};.k.qone.a:f[9];(.k.qone.a;.k.qone.b)", True)
    assert output == (b"9 4\n", b""), output
    print(f"Top-level qualified/native/composition differential tests: {len(cases)+len(independent)} PASS")
    print("Qualified destination re-resolution after namespace replacement: PASS")


def test_qualified_bodies():
    # Separate calls exercise the same owning bytecode with new frame
    # values and live global bindings. C tests assert CACHE_IR identity
    # after discarding the parsed-word cache, not just output equivalence.
    cases = [
        ".k.qa.a:1;f:{.k.qa.a::x;.k.qa.a};r:f[4];s:f[7];(r;s)",
        ".k.qa.a:1;f:{.k.qa.a:x;.k.qa.a};r:f[4];s:f[7];(r;s)",
        ".k.qa.v:1 2 3;f:{.k.qa.v[]+:x;.k.qa.v};r:f[4];s:f[1];(r;s)",
        ".k.qa.d:`a`b!1 2;f:{.k.qa.d[`a]+:x;.k.qa.d[`a]};r:f[4];s:f[2];(r;s)",
        ".k.qa.a:1;f:{.k.qa.a..note::x;.k.qa.a..note};r:f[4];s:f[5];(r;s)",
        "f:{.k.qfresh.a::x;.k.qfresh.a};r:f[8];s:f[9];(r;s)",
        "qa:`a`b!1 2;f:{qa.a::x;qa.a};r:f[5];qa:`a`b!10 20;s:f[8];(r;s)",
        '.k.qa.a:1;f:{.k.qa.a::x;.k.qa.a};r:f["abc"];s:f["xyz"];(r;s)',
        "f:{p:x+;p};p:f[10];q:f[20];(p[3];q[4])",
        "f:{p:x+-+-+-+-;p};p:f[2];q:f[10];(p[3;4];q[3;4])",
        "f:{p::[x;10+-+-+-+-;20+-+-+-+-];p[y;z]};r:f[1;3;4];s:f[0;3;4];(r;s)",
        "c:0;fresh:{c::10*c+x;x};p:fresh[1]+fresh[2]*+-+-+-+-;c",
        "g:{x+1};f:{g@x};r:f[4];g:10 20;s:f[0];(r;s)",
        "g:{x+1};f:{g . ,x};r:f[4];g:{x*2};s:f[5];(r;s)",
        "g:{x+1};f:{$g};r:f[];g:{x*2};s:f[];(r;s)",
        "f:{#x};r:f[{x+1}];s:f[1 2 3];(r;s)",
        "f:{@x};r:f[{x+1}];s:f[{x*2}];(r;s)",
        "f:{,x};ls:f[{x+1}];ls[0][3]",
        "f:{x,y};ls:f[{x+1};{x*2}];(ls[0][3];ls[1][3])",
        "f:{x#y};ls:f[2;{x+1}];ls[1][3]",
        "maker:{[a] {x+a}};ls:,maker[2];ls[0][4]",
        ".k.qa.a:1;f:{if[0;.k.qa::x];.k.qa.a};f[9]",
        "$(" + "+"*130 + ")",  # exceeds inline program budget
    ]
    for n in range(7, 33):
        words = ("+-"*n)[:n]
        cases += [f"p:{words};p[3;4]", f"f:{{p:x{words};p[y;z]}};f[2;3;4]"]
    rng = random.Random(529011)
    for _ in range(40):
        a,b,c = (rng.randrange(1, 50) for _ in range(3))
        cases += [
            f".k.qa.a:{a};f:{{.k.qa.a+:x;.k.qa.a}};r:f[{b}];s:f[{c}];(r;s)",
            f".k.qa.v:{a} {b} {c};f:{{.k.qa.v[x]+:y;.k.qa.v}};r:f[1;{c}];s:f[0;{b}];(r;s)",
            f"f:{{p:x+-+-+-+-;p[y;z]}};r:f[{a};{b};{c}];s:f[{c};{a};{b}];(r;s)",
            f"f:{{x@y}};r:f[{{x+{a}}};{b}];s:f[{a} {b} {c};1];(r;s)",
        ]
    for expression in cases:
        compare(expression)
    # Legacy evaluator has a dangling parser word in this case; only
    # test the compiled path. The DEBUG suite confirms real dispatch.
    output, _ = run(".k.qa.a:1;h:{.k.qa::`a`b!3 4;x};f:{.k.qa.a::h[x];.k.qa.a};"
                    "r:f[9];s:f[12];(r;s;.k.qa.b)", True)
    assert output == (b"9 12 4\n", b""), output
    print(f"Qualified body / long composition / callable operand differential tests: {len(cases)} PASS")
    print("Reusable qualified destination re-resolution: PASS")


def test_primitive_over_all():
    # Keep native convergence semantics, including empty/singleton
    # arrays and native errors. Repeat on the same brace object.
    cases = [
        "f:{+//x};(f 1 2 3;f (1 2;3 4))",
        "f:{+//x};f !0",
        "f:{*//x};f ,2",
        'f:{,//x};f ("ab";"cd")',
        'f:{+//x};@[f;(1;"a");:]',
        "+//2 3 4#1+!24",
        ",//((1 2;3 4);(5 6;7 8))",
        "*//2 2#1+!4",
    ]
    rng = random.Random(511)
    for _ in range(25):
        shape = " ".join(str(rng.randrange(1, 4)) for _ in range(3))
        data = " ".join(str(rng.randrange(1, 4)) for _ in range(9))
        for verb in ("+", "*", ","):
            cases.append(f"f:{{{verb}//x}};a:{shape}#{data};(f[a];f[a])")
    for expression in cases:
        compare(expression)
    print(f"Primitive over-all differential tests: {len(cases)} PASS")


def test_extended_adverbs():
    cases = [
        "g:+;f:{g/x};a:f 1 2 3;g:*;b:f 2 3 4;(a;b)",
        "g:+;f:{x g/y};f[10;1 2 3];g:*;f[2;3 4]",
        "g:+/;f:{g'x};a:f (1 2;3 4);g:*/;b:f (2 3;4 5);(a;b)",
        "g:2*+;f:{x g'y};a:f[1 2;3 4];g:3*+;b:f[2 3;4 5];(a;b)",
        "g:+;g/1 2 3",
        "g:+/;g'(1 2;3 4)",
        "10 +/'(1 2;3 4)",
        "f:{x +/'y};f[10 20;(1 2;3 4)]",
        r"f:{x +\'y};f[10;(1 2;3 4)]",
        "f:{x +/'y};@[f[10;];(1 2;\"ab\");:]",
        "g:0;f:{g+:1;x +/'y};r:@[f[10;];(1 2;\"ab\");:];(g;r)",
        "c:0;l:{c::(10*c)+1;x};r:{c::(10*c)+2;x};f:{(l x) +/'r y};z:f[10;(1 2;3 4)];(z;c)",
        "f:{x +/'y};f[10;!0]",
        r"f:{x +\'y};f[10;!0]",
        "f:{x */'y};f[2;(1 2;3 4)]",
        "f:{x ,/'y};f[10;(1 2;3 4)]",
        "g:+;f:{g/x};f 1 2 3;g:{x+y};f 4 5",
        "f:{x +/''y};(f[10;2 2 2#1+!8];f[20;2 2 2#9+!8])",
        "f:{x +/''''y};(f[2;2 2 2 2 2#1 2];f[5;2 2 2 2 2#3 4])",
        "f:{x */'''y};f[2;2 2 2 2#1 2 3 4 5 6 7 8]",
        "f:{x +/''y};f[10;!0]",
        r"f:{x +\''y};.[f;(10;2 2 2#1+!8);:]",
        "f:{x +/''y};.[f;(10;((1 2;3 4);(5 6;\"ab\")));:]",
        "g:{x+y};f:{x (g)'y};a:f[1 2;3 4];g:{x*y};(a;f[2 3;4 5])",
        "g:{x+y};h:{g};f:{x (h[0])/y};a:f[10;1 2 3];g:{x*y};(a;f[2;3 4])",
        "f:{x (2*+)'y};(f[1 2;3 4];f[2 3;4 5])",
        "g:{x+y};f:{x (g[;])'y};(f[1 2;3 4];f[2 3;4 5])",
        'g:{x,y};f:{[y]"a" g/y};(f["bc"];f["de"])',
        'g:{x,y};f:{x g/y};(f[1;2 3];f["a";"bc"])',
        "g:{x[y]};f:{x (g)'y};p:{x+1};a:f[p;2 3];p:{x*2};(a;f[p;4 5])",
        "g:{y[x]};f:{x (g)'y};p:{x+1};a:f[2;p];p:{x*2};(a;f[4;p])",
        "c:0;g:{x+y};h:{c::(10*c)+3;g};l:{c::(10*c)+1;x[0]};r:{c::(10*c)+2;x};f:{(l x) (h[0])/r y};a:f[10 11;1 2 3];b:.[f;(!0;1 2 3);:];(a;b;c;f[20 21;4 5])",
    ]
    rng = random.Random(256)
    for _ in range(25):
        a,b = (rng.randrange(1,10) for _ in range(2))
        data = " ".join(str(rng.randrange(1,10)) for _ in range(6))
        for chain in ("+/'", r"+\'", "*/'"):
            cases.append(f"f:{{x {chain}y}};v:2 3#{data};(f[{a};v];f[{b};v])")
    for _ in range(25):
        a,b = (rng.randrange(1,10) for _ in range(2))
        data = " ".join(str(rng.randrange(1,5)) for _ in range(8))
        for chain in ("+/''", "*/''"):
            cases.append(f"f:{{x {chain}y}};v:2 2 2#{data};(f[{a};v];f[{b};v])")
        cases.append(f"g:{{x+y}};h:{{g}};f:{{x (h[0])/y}};(f[{a};{data}];f[{b};{data}])")
    for expression in cases:
        compare(expression)
    print(f"Extended native adverb differential tests: {len(cases)} PASS")


def test():
    # Cover right-to-left arithmetic, explicit parameters, projection,
    # vector inputs, conditionals, errors and unsupported code fallback.
    expressions = [
        "f:{x-y*z};(f[10;2;3];f[20;3;4])",
        "f:{[a;b] (a+b)*2};(f[2;3];f[4;5])",
        "f:{x-y*z};f[10;2;3];g:f[20;;];g[3;4]",
        "f:{x+0.5};(f 1 2 3;f 4 5 6)",
        "f:{:[x<0;11;x=0;22;33]};(f -1;f 0;f 1)",
        "f:{:[x;x+3;1 2+1 2 3]};f 1",
        "f:{:[x;7]};(f 0;f 1;f 0)",
        'f:{x+y};f[1;2];@[{f[x;y]}[1 2;];1 2 3;:]',
        'f:{x~y};f[1;2];(f["abc";"abc"];f["a";"b"])',
        "a:3;f:{x+a};f 2;a:8;f 2",
        "a:3;f:{x+(.k.a*2)};f 2;a:8;f 2",
        "a:1 2 3;f:{x+a};f 2;a:4 5 6;f 2",
        'a:3;f:{x~a};f 3;a:"ab";f 3;a:3;f 3',
        "a:8;f:{a:x+1;a};f 2;a",
        "a:3;f:{x+a};g:f[;];a:9;f 2",
        "a:3;f:{:[x>0;a;2*a]};(f 1;f -1)",
        "a:3;f:{[x;y] x+y+a};f[1;2];g:f[3;];a:8;g 5",

        "f:{a:x+1;a*2};(f 4;f 9)",
        "f:{a:x+1;b:a*2;a+b};(f 2;f 5)",
        "f:{a:b:x+1;a+b};(f 2;f 5)",
        "f:{x:x+2;x};(f 2;f 5)",
        "f:{a:x;b:a;a:a+1;b+a};(f 1 2;f 3 4)",
        "f:{a:x+1;a+:2;a};(f 2;f 5)",
        "f:{a:x+1;a-:2;a};(f 2;f 5)",
        "f:{:[x>0;a:9;a:8];a};(f 1;f -1)",
        "f:{:[x>0;a:9;0];a};(f 1;f -1)",
        "f:{a:x+1;:[x>0;a+:2;a-:2];a};(f 1;f -1)",
        "f:{;a:x+1;;a};f 2",
        "f:{a:x+1;};f 2",
        "f:{a:x+1 2 3;a};@[f;1 2;:]",
        "f:{a:x;a+:1 2 3;a};@[f;1 2;:]",
        "f:{a:x+1;a+1 2 3};@[f;1 2;:]",
        "f:{a:x+1 2 3;a};f 1 2 3;@[f;1 2;:];f 4 5 6",
        'f:{a:x;a};f 2;f "ab";f 5',
        "g:9;f:{g::x;g};(f 4;g)",
        "g:9;f:{g::x;g};f 4;f 5;g",
        "g:9;f:{g+:x;g};f 4;f 5;g",
        "g:9;f:{a:g;g::x;a+g};(f 4;f 5)",
        "g:9;f:{g::g+x;g};f 4;f 5;g",
        "g:9;f:{g+:g::x;g};f 4;f 5;g",
        "g:9;f:{:[x>0;g::x;g-:x];g};(f 4;f -5)",
        "g:9;f:{g::x;g+1 2 3};@[f;1 2;:];g",
        "g:9;f:{g+:x;g};@[f;1 2;:];g",
        "g:9;f:{g::x;g};f 4;f \"abc\";f 5;g",
        "f:{newglobal::x;newglobal};f 4;f 5;newglobal",

        "f:{a:x+1;:a;a:0};f 2",
        "f:{[a;b] c:a+b;c*:2;c};f[1;2];g:f[5;];g 3",
        "f:{a:x;b:a+:1;b+a};(f 2;f 5)",
        "f:{a:x;b:a+:1 2 3;b};@[f;1 2;:]",
        "f:{a:x;a+:a:2;a};(f 2;f 5)",
        "f:{a:x;b:a:2;b+a};(f 2;f 5)",
        "f:{a:x;b:a;a+:a;a+b};(f 1 2;f 3 4)",
        "f:{a:x;a+:1 2 3;b:0;a};@[f;1 2;:]",
        "f:{a:x;:[a:x+1;b:a;b:a+2];b+a};(f 2;f -1)",
        "f:{a:x;:[x>0;a+:2];a};(f 2;f -5)",
        "f:{a:x;:[x>0;b:a];b};(f 2;f -5)",
        "f:{a:x;b:3;:[x>0;a:b;b:a];a+b};(f 2;f -5)",
        'f:{a:x;a+:1;a};f 2;@[f;"ab";:];f 5',
        "f:{a:x;a+:x+1 2 3;a};@[f;1 2;:]",
        "f:{a:x;a+:[x>0;1;2];a};(f 2;f -5)",
        "f:{x;x+1};(f 2;f 5)",
        "f:{x+y};f[1;2];f[3;4]",
        # General operand stack: native projection binding, lists,
        # computed and first-class callable targets, nested amendment.
        "g:{[a;b;c]a+b*c};f:{p:g[x;;3];p[y]};(f[2;4];f[5;6])",
        "g:{x-y};f:{p:g[;x];p[y]};(f[2;7];f[4;10])",
        "g:{[a;b;c]a+b*c};f:{p:g[;;x];q:p[y;];q[z]};(f[3;2;4];f[2;5;6])",
        "g:{x+y};f:{g[x;]};p:f 2;g:{x*y};p 4",
        'f:{x[y]};(f["abc";1];f["def";2])',
        "f:{x[y]};(f[.((`a;1);(`b;2));`b];f[+/;1 2 3];f[{x+4};3])",
        "f:{(x+1;y*2)[z]};(f[2;3;1];f[4;5;0])",
        "f:{(x;y;x+y)};(f[2;3];f[4;5])",
        "f:{x[y;z]};(f[(1 2;3 4);1;0];f[(5 6;7 8);0;1])",
        "f:{x[;y]};(f[(1 2;3 4);1];f[(5 6;7 8);0])",
        "f:{a:x;a[y;z]+:7;a};(f[(1 2;3 4);1;0];f[(5 6;7 8);0;1])",
        "f:{a:x;a[;y]:z;a};(f[(1 2;3 4);1;9];f[(5 6;7 8);0;3])",
        "f:{a:x;b:a;a[y;z]+:7;b};f[(1 2;3 4);1;0]",
        "f:{+[x;y]};(f[2;3];f[5;6])",
        "f:{@[x;y;:;z]};(f[1 2;0;7];f[3 4;1;8])",
        "f:{.[x;y;+;z]};(f[(1 2;3 4);1 0;7];f[(5 6;7 8);0 1;3])",
        "f:{p:+[x;];p[y]};(f[2;3];f[4;5])",
        "f:{p:+/;p[x]};(f 1 2 3;f 4 5 6)",
        "f:{p:+/';p[x]};(f (1 2;3 4);f (5 6;7 8))",
        "g:{x+1};f:{g x};(f 2;f 4)",
        "f:{x y};(f[{x+4};3];f[10 20 30;1])",
        "g:{x+1};f:{g'x+1};(f 1 2;f 3 4)",
        "f:{x'y};(f[{x+1};1 2];f[{x*2};3 4])",
        "g:{x+y};f:{g/'x};(f (1 2;3 4);f (5 6;7 8))",

        "f:{x[y;z]};@[f[(1 2;3 4);;];(1;5);:]",
        "f:{a:x;a[y;z]:7;a};@[f[(1 2;3 4);;];(1;5);:]",
        "a:0;g:{a+:1;x};h:{a+:10;x};f:{(g[x];h[y])[0]};f[2;3];a",
        "a:0;g:{a+:1;x};h:{a+:10;x};f:{b:(1 2;3 4);b[g[x];h[y]]:a;b};f[1;0];a",
        # Staged dyadic adverbs and cached independent nested code.
        "g:{x+y};f:{(x+1) g/y};(f[2;3 4];f[4;5 6])",
        "g:{x*y};f:{(x+1) g'y};(f[2;3 4];f[4;5 6])",
        r"g:{x+y};f:{(x+1) g\y};(f[2;3 4];f[4;5 6])",
        "g:{x-y};f:{(x+1) g/:y};(f[2;3 4];f[4;5 6])",
        r"g:{x-y};f:{(x+1) g\:y};(f[2 3;4 5];f[4 5;6 7])",
        "g:{x+y};f:{(x+1) g/y+2};(f[2;3 4];f[4;5 6])",
        "g:{x+y};f:{(x;y) g/z};(f[2;3;4 5];f[4;5;6 7])",
        "g:{x+y};f:{(x+1) y/z};(f[2;g;3 4];f[4;g;5 6])",
        "f:{(x+1) {x+y}/y};(f[2;3 4];f[4;5 6])",
        "g:{x+1};f:{g'(x+2)};(f 1 2;f 3 4)",
        "g:{x+y};f:{x g/(y+1)};(f[2;3 4];f[4;5 6])",
        "g:{x+y+a};f:{a:x;(a+1) g/y};(f[2;3 4];f[4;5 6])",
        "g:{x+y};f:{(x+1 2 3) g/y};f[1 2 3;4 5];@[f[1 2;];3 4;:]",
        "g:{x+y};f:{(x+1) g/y};f[2;3 4];g:{x*y};f[4;5 6]",
        "g:{x+y};h:{x+1};f:{(h[x]) g/y};f[2;3 4];f[4;5 6]",
        "g:{x+y};h:{x+1};f:{(h x) g/y};(f[2;3 4];f[4;5 6])",
        "g:{x+y};h:{x+1};f:{(h[x]+1) g/y};(f[2;3 4];f[4;5 6])",
        "g:{x+y};h:{x+1};f:{(h'x) g/y};(f[2 3;3 4];f[4 5;5 6])",
        "g:{x+y};h:{x*y};f:{(x h'y+1) g/z};(f[2;3 4;5 6];f[4;5 6;7 8])",
        "g:{x+y};h:{x*y};f:{((x+1) h/y) g/z};(f[2;3 4;5 6];f[4;5 6;7 8])",
        "g:{x+y};h:{x*y};f:{(:[x>0;(x+1) h/y;0-x]) g/z};(f[2;3 4;5 6];f[-3;5 6;7 8])",
        "g:{x+y};f:{(:[x>0;x+1;0-x]) g/y};(f[2;3 4];f[-3;5 6])",
        "g:{x+y};c:0;h:{c+:1;x+1};f:{(:[x>0;h[x];0-x]) g/y};f[2;3 4];f[-3;5 6];c",
        "g:{x+y};h:{x*y};f:{((x+1 2 3) h/y) g/z};f[1 2 3;4 5;6 7];@[f[;4 5;6 7];1 2;:]",
        "g:{x+y};h:{x*y};f:{(((x+1) h/y+1) g/z) h/z};(f[2;3 4;5 6];f[4;5 6;7 8])",
        "g:{x+y};c:0;h:{c+:1;g::{x*y};x+1};f:{(h[x]) g/y};f[2;3 4];f[4;5 6];c",
        "g:{x+y};h:{g::{x*y};x+1};f:{(h[x]) g/y};(f[2;3 4];f[4;5 6])",
        "g:{x+y+a};h:{x+1};f:{a:x;(h[x]) g/y};(f[2;3 4];f[4;5 6])",
        "g:{x+y};h:{x+1 2 3};f:{(h[x]) g/y};f[1 2 3;4 5];@[f[1 2;];3 4;:]",
        "f:{[a]{[b]a+b}};p:f 3;q:f 5;(p[10];q[10])",
        "f:{a:x;{[b]a+b}};p:f 3;q:f 5;(p[10];q[10])",
        "f:{[a]{[b]a+b}};p:f[3];q:f[5];(p[10];q[10])",
        "f:{[a]{[b;c]a+b*c}};p:f 3;q:p[2;];q[5]",
        "f:{[a]{[b]a+b}};p:f 3;f:{x};p[10]",
        "f:{[a]{[b]a+b}};p:f 1 2;q:f 3 4;(p[10];q[10])",
        "f:{[a]{[b]a+b}};p:f 3;q:f 5;p[10];q[10];p[10]",
        "f:{[a]{[b]a+b}};p:f 3;p[10];q:f 5;q[20];p[30]",
        "f:{[a;c]{[b]a+b*c}};p:f[3;4];p[10];q:f[5;6];(p[20];q[20])",
        "f:{a:x*2;{[b]a+b}};p:f 3;p[10];q:f 5;q[20];p[30]",
        "f:{[a]{[b]a+b}};p:f 1 2;p[10];q:f 5;q[20];p[30]",
        "f:{[a]{[b]a+b}};p:f 1 2;p[10];@[p;1 2 3;:];p[20]",
        "a:999;f:{[a]{[b]a+b}};p:f 3;p[10];a:888;p[20]",
        "f:{[a]{[b;c]a+b*c}};p:f 3;p[2;5];q:p[2;];q[5]",
        'f:{[a]{[b]a+b}};p:f 3;@[p;"a";:];p[10]',

        "f:{{[a;b]a+b}[x;]};p:f 3;q:f 5;(p[10];q[10])",
        "f:{{[a]a+1}[x]};f 2;f 3;f 4",
        'f:{{[a]a+1}[x]};f 1;@[f;"ab";:];f 2',
        # Inline independent callable templates, computed prefix targets,
        # and singleton native vector indexing (scalar, vector and list).
        "f:{{x+1}[x]};(f 2;f 4)",
        "f:{{x+1} x};(f 2;f 4)",
        "f:{{x+1}'x};(f 1 2;f 3 4)",
        "f:{x {x+y}/y};(f[10;1 2];f[20;3 4])",
        "f:{p:{x+1}';p[x]};(f 1 2;f 3 4)",
        "f:{(+/) x};(f 1 2;f 3 4)",
        "g:{x+y};f:{(g[x;]) y};(f[2;3];f[4;5])",
        "g:{x+y};f:{(g[x;])'y};(f[2;3 4];f[4;5 6])",
        "f:{{[a;b]a+b}[x;y]};(f[2;3];f[4;5])",
        "f:{{x+y}[x;]};p:f 3;q:f 5;(p 10;q 10)",
        "f:{a:x;{x+a}[2]};(f 3;f 5)",
        "f:{a:x;{x+a}'1 2};(f 3;f 5)",
        "{m:{x,y}[5]; {m[x]}[3]}[]",
        "{[m] {}[]; {x;m}'1 2}5",
        "f:{x[y]};f[10 20 30;1];f[1.5 2.5 3.5;,2]",
        "f:{x[y]};f[10 20 30;(0;1 2)];f[4 5 6;(2;0 1)]",
        "f:{x[y]};f[10 20 30;0 2];f[4 5 6;!0]",
        "f:{x[y]};f[10 20 30;0];@[f[10 20 30;];3;:]",
        "f:{x[y]};f[10 20 30;0];@[f[10 20 30;];2.5;:]",
        # General empty brackets, binding amendment, and dynamic derived functions.
        'f:{x[]};f 1 2 3;f 4 5',
        'g:{[]42};f:{g[]};f[];f[]',
        'f:{@+[]};f[];f[]',
        'f:{a:x;a[]:y;a};f[1 2 3;7];f[4 5;8]',
        'f:{a:x;a[]+:y;a};f[1 2 3;7];f[4 5;8]',
        'f:{a:x;a[]:y;a[`b]};f[.((`a;1);(`b;2));7];f[.((`a;3);(`b;4));9]',
        'f:{a:x;a-:;a};f 1 2 3;f 4 5',
        'f:{a:x;a[1]-:;a};f 1 2 3;f 4 5',
        'f:{a:x;a[]-:;a};f 1 2 3;f 4 5',
        'f:{a:x;a,:y;a};f[1 2;3 4];f[5 6;7 8]',
        'f:{a:x;a[0],:y;a};f[(1 2;3 4);5 6];f[(7 8;9 10);11 12]',
        "g:{x+1};f:{p:g';p[x]};f 1 2 3;g:{x*2};f 4 5",
        "f:{p:x';p[y]};f[{x*2};1 2 3];f[{x+4};3 4]",
        "g:{x+y};f:{p:g/';p[x]};f (1 2;3 4);f (5 6;7 8)",
        "g:{x-y};f:{p:g[x;]';p[y]};f[9;1 2 3];f[10;3 4]",
        'f:{+/[x]};f 1 2 3;f 4 5',
        'f:{+/[x;y]};f[10;1 2 3];f[20;4 5]',
        "f:{+/'[x]};f (1 2;3 4);f (5 6;7 8)",
        'g:{x+y};f:{g/[x]};f 1 2 3;f 4 5',
        "f:{x'[y]};f[{x+1};1 2 3];f[{x*2};3 4]",
        'f:{x?y};f[1 2 3;2];f[3 4 5;5]',
        'f:{!x};f 3;f 4',
        'f:{?x};f 1 1 2 3;f 4 4 5',
        'f:{x@y};f[1 2 3;1];f[{x+1};3]',
        'f:{x . y};f[{x+y};(2;3)];f[(1 2;3 4);1 0]',
        "f:{x y'z};f[1 2;{x+y};3 4];f[3;{x*y};4 5]",
        'g:{x+y};f:{x g/y+1};f[10;1 2];f[20;3 4]',
        "f:{a:x;a[0]-:;a};@[f;!0;:]",
        "f:{a:x;b:a;a[],:y;b};f[1 2;3 4]",
        "g:0;h:{g+:1;x};f:{a:x;a[]:h[y];a};f[1 2;7];g",
        "g:{x+1};f:{g'};p:f[];g:{x*2};p[1 2 3]",
        "f:{p:x';p[y]};@[f[{x+1};];1 2;:]",
        'f:{. x};f "1+2";f "3+4"',
        "g:{x+1};f:{g[x]*2};(f 4;f 5)",
        "g:{x-y};f:{g[x+1;y*2]};(f[4;2];f[6;3])",
        "g:{x+1};f:{g[x]};f 4;g:{x*2};f 4",
        "g:{x+1};f:{g[x]};f 4;g:2 3 4;f 1",
        "g:{[a;b]a+b};h:g[5;];f:{h[x]};(f 2;f 3)",
        "f:{:[x<2;1;x*_f[x-1]]};(f 5;f 6)",
        "f:{a:x;:[x<2;1;a*_f[x-1]]};(f 5;f 6)",
        "f:{[x;y]:[x<1;y;_f[x-1;y+1]]};f[4;2]",
        "f:{[x;y]:[x<1;y;_f[x-1;y+1]]};g:f[;2];g 4",
        "e:{:[x=0;1;o[x-1]]};o:{:[x=0;0;e[x-1]]};(e 4;e 5;o 5)",
        "a:50;g:{x+a};f:{a:5;g[x]};f 2",
        "a:50;g:{x+a};f:{a:5;g[x]};g 1;f 2",
        "g:{x+a};f:{a:5;g[x]};f 2",
        "a:1;g:{a::x;x};f:{a+g[x]};f 4",
        "a:0;g:{a+:1;x+1 2 3};f:{g[x]+1};@[f;1 2;:];a",
        "g:{x+1 2 3};f:{g[x]};@[f;1 2;:]",
        "g:{x+1 2 3};f:{a:g[x];a};@[f;1 2;:]",
        "g:{x+1};f:{:[x;g[x];0]};(f 1;f 0)",
        "g:0;inc:{g+:x;g};h:{x-y};f:{h[inc[x];inc[y]]};f[2;3]",
        "g:0;inc:{g+:x;g};h:{x-y};f:{h[inc[x];inc[y]]};f[2;3];g",
        "g:{x+1};h:{g::{x*2};x};f:{g[h[x]]};f 3",
        "g:{x+a};f:{a:x;g[x]+a};(f 2;f 4)",
        "g:{x+a};f:{[a]g[a]};(f 2;f 4)",
        "g:{x+1};f:{g[x]};f 2;g:{x+y};(f 2)3",
        "g:{x+1};f:{g[x;2]};@[f;1;:]",
        "g:{x+y};f:{g[x;]};f 2",
        "a:0;g:{a+:1;x+1 2 3};f:{a+:1;b:g[x];a+:1;a};@[f;1 2;:];a",
        "a:0;f:{a+:1;:[x<1;0;_f[x-1]]};f 10;a",
        "f:{:[x<1;0;1+_f[x-1]]};f 500",
        "f:{:[x<1;0;1+_f[x-1]]};f 501",
        "f:{:[x<1;0;1+_f[x-1]]};f 1000",
        "f:{a:0;do[x;a+:1];a};(f 0;f -3;f 5)",
        "f:{a:0;while[a<x;a+:1];a};(f 0;f -3;f 5)",
        "f:{a:0;if[x;a:7];a};(f 0;f -3;f 5)",
        "f:{a:0;do[x;do[3;a+:1]];a};(f 0;f 5)",
        "f:{a:0;do[x;a+:1;x:0];a};(f 0;f 5)",
        "f:{a:0;do[x;while[a<3;a+:1]];a};(f 0;f 5)",
        "f:{a:0;do[x;do[3;a+:1;if[a=4;:a]]];a+9};(f 0;f 1;f 5)",
        "f:{a:0;while[1;if[a=x;:a];a+:1];0};(f 0;f 5)",
        "f:{:[x>0;:7;a:9];a};(f 1;f -1)",
        "f:{:[x>0;:7;:9];100};(f 1;f -1)",
        "f:{if[x<1;:1];x*_f[x-1]};(f 5;f 6)",
        "g:{if[x<1;:5];x+1};f:{g[x]+3};(f 0;f 4)",
        "f:{if[x;a:9];a};(f 1;f 0)",
        "f:{do[x;a:9];a};(f 1;f 0)",
        "f:{a:0;while[(a+:1)<x;0];a};(f 3;f 5)",
        "f:{do[x;0]};(f 0;f 1;f -2)",
        "f:{if[x;1;];};(f 0;f 1)",
        "f:{do[x;0];9};(f ,2;@[f;2 3;:];@[f;1.5;:])",
        "f:{a:0;while[x;a+:1;x:0];a};(f ,2;@[f;2 3;:];@[f;1.5;:])",
        "g:0;f:{do[x;g+:1];g};f 3;f 2;g",
        "g:0;f:{do[x;g+:1;1 2+1 2 3];g};@[f;3;:];g",
        "g:0;f:{do[x;g+:1;g+:1 2;g+:1 2 3];g};@[f;3;:];g",
        "f:{a:0;do[x;a+:1;if[a=2;:a]];9};(f 0;f 5)",
        "f:{a:x;do[2;a+:1 2 3];a};@[f;1 2;:]",
        "f:{a:do[x;1];a};f 2",
        "f:{a:0;do[x;:a];a};(f 0;f 1)",
        "f:{a:0;do[x;:[a=0;:7;:8]];a};(f 0;f 1)",
        "f:{a:0;do[x;a:1 2+1 2 3];a};@[f;1;:]",
        "f:{do[x;:1];2};(f 0;f 3)",
        "f:{do[x;a:9];:9};(f 0;f 2)",
        "f:{do[a:x;0];a};(f 0;f -2;f 3)",
        "f:{a:0;if[a:x;a+:2];a};(f 0;f 2)",
        "f:{while[x;a:9;x:0];a};(f 1;f 0)",
        "f:{a:x;do[2;a+:1 2 3]};@[f;1 2;:]",
        "f:{a:x;if[1;a+:1 2 3];a};@[f;1 2;:]",
        "f:{a:x;:[1;a+:1 2 3;0];a};@[f;1 2;:]",
        "f:{a:x;do[2;if[1;a+:1 2 3];0]};@[f;1 2;:]",
        "f:{a:x;do[2;if[1;a:1 2+1 2 3];0]};@[f;1 2;:]",
        "f:{a:x;b:do[2;if[1;a+:1 2 3];0];a};@[f;1 2;:]",
        "f:{a:x;:a+:1};f 2",
        "f:{a:x;:a+:1 2 3};@[f;1 2;:]",
        "f:{:x+1 2 3};@[f;1 2;:]",
        "f:{a:0;do[x;;a+:1;];a};f 3",
        "f:{a:0;do[x;:[x;:a;0];a+:1];a};f 5",

        # Indexed reads and amendments (including alias and error cases).
        "f:{x[y]};(f[10 20 30;1];f[10 20 30;2 0])",
        "f:{x[y+1]};(f[10 20 30;0];f[10 20 30;0 1])",
        "f:{x[y]};(f[1.2 2.4 3.6;1];f[1.2 2.4 3.6;2 0])",
        "f:{a:x+1;a[y]};(f[10 20 30;1];f[10 20 30;0 2])",
        "f:{x[y]};f[1 2;0];f[\"abc\";1];f[4 5;1]",
        "f:{x[y]};f[1 2;0];@[f[1 2;];2;:]",
        "f:{x[y]};f[1 2;0];@[f[1 2;];-1;:]",
        "f:{x[y]};f[1 2;0];@[f[1 2;];0.5;:]",
        "f:{x[y]};f[1 2;!0]",
        "f:{x[y;z]};@[f[1 2;0;];1;:]",
        "g:{x+1};h:{g};f:{a:h[x];a[y]};f[1;3];f[2;4]",
        "g:{[x]{[y]x+y}};f:{a:g[x];a[y]};f[1;3]",
        "g:10 20 30;f:{g[x]};f 1;g:40 50 60;f 0 2",
        "g:10 20 30;f:{g[x]};f 1;g:{x+1};f 2;g:40 50 60;f 2",
        "g:{x+1};f:{g[x]};f 1;g:40 50 60;f 2",
        "g:10 20 30;h:{g::30 40 50;x};f:{g[h[x]]};f 1",
        "g:10 20 30;f:{g[x]};f 1;g:\"abc\";f 1;g:40 50;f 0",
        "f:{x[y]:z;x};(f[10 20 30;1;7];f[10 20 30;1 2;7 8])",
        "f:{x[y]:z};(f[10 20 30;1;7];f[10 20 30;1 2;7 8])",
        "f:{x[y]+:z};(f[10 20 30;1;7];f[10 20 30;1 2;7 8])",
        "f:{x[y]:z;x};f[10 20 30;1 1;7 8]",
        "f:{x[y]+:z;x};f[10 20 30;1 1;7 8]",
        "f:{x[y]:z;x};f[10 20 30;1;7.5]",
        "f:{x[y]:z;x};f[10 20 30;!0;7]",
        "f:{x[y]:z;x};@[f[10 20 30;;7];3;:]",
        "f:{x[y]+:z;x};@[f[10 20 30;;7];-1;:]",
        "f:{x[y]:z;x};@[f[10 20 30;;7];0.5;:]",
        "f:{x[y]:z;x};@[f[10 20 30;1 2;];1 2 3;:]",
        "f:{a:x;b:a;a[y]+:z;b+a};f[10 20 30;1;7]",
        "f:{a:x;a[y]:a;a};f[10 20 30;1]",
        "f:{x[y]:z;x};a:10 20 30;(f[a;1;7];a)",
        "f:{x[y]:z;x};f[1 2;0;9];f[\"ab\";0;\"z\"];f[1 2;1;9]",
        "g:0;i:{g+:1;0};r:{g+:10;g};f:{a:x;a[i[0]]:r[0];a};f 1 2;f 3 4;g",
        "g:0;f:{g+:1;a:x;a[y]:7;a};@[f[10 20 30;];3;:];g",
        "f:{a:x;do[y;a[0]+:1];a};(f[10 20;0];f[10 20;4])",
        "f:{a:x;:[y;a[0]:7;a[1]:8];a};(f[10 20;0];f[10 20;1])",
        "f:{a:x;:a[y]+:z};f[10 20;1;7]",
        "f:{a:x;b:a[y]:z;b+a[y]};f[10 20;1;7]",
        "f:{if[x;a:1 2];a[y]};f[1;0]",
        "f:{x[y]:z;x};f[10 20 30;0;7];g:f[;1;8];g 10 20 30",

        "g:10 20 30;f:{g[x]:y;g};f[1;7];f[0 2;8 9];g",
        "g:10 20 30;f:{g[x]+:y;g[x]};f[1;7];f[0 2;8 9];g",
        "g:10 20 30;f:{g[x]::y;g};f[1;7];g",
        "g:10 20 30;f:{g[x]:y;g};h:g;f[1;7];(g;h)",
        "g:10 20 30;f:{g[x]:y;g};f[1;7];g:40 50 60;f[0;8];g",
        "g:10 20 30;f:{g[x]:y;g};f[1;7];g:\"abc\";f[1;\"z\"];g:40 50;f[0;8];g",
        "g:10 20 30;f:{g[x]+:y;g};@[f[;7];3;:];g",
        "g:10 20 30;h:{g::30 40 50;x};f:{g[x]:h[y];g};f[1;7];g",
        "f:{x[y+1 2 3]:z;x};@[f[10 20;1 2;];7;:]",
        "f:{x[y]:z+1 2 3;x};@[f[10 20;1;];1 2;:]",
        "g:0;r:{g+:1;7};f:{a:x;a[1 2+1 2 3]:r[0];a};@[f;1 2;:];g",
        "g:0;i:{a:x;a+:1 2 3};r:{g+:1;7};f:{a:x;a[i[1 2]]:r[0];a};@[f;1 2;:];g",
        "f:{x[y]:z;x};@[f[1;0;];7;:]",
        "f:{x[y]+:z;x};@[f[10 20;0;];1 2;:]",
        "f:{x[y]:z;x};f[10 20;0;,7]",
        "f:{x[y]:z;x};f[10 20;0 1;7.5 8.5]",
        "f:{x[y]:x[y];x};f[10 20;1]",




        # Primitive adverbs, including seeds, empty vectors and dynamic fallback.
        "f:{+/x};(f 1 2 3;f 5 6 7;f[!0])",
        r"f:{+\x};(f 1 2 3;f 5 6 7;f[!0])",
        "f:{*/x};(f 2 3 4;f[!0])",
        "f:{-/x};(f 1 2 3;@[f;!0;:];f 4 5 6)",
        "f:{x+/y};(f[10;1 2 3];f[2;4 5])",
        r"f:{x+\y};(f[10;1 2 3];f[2;4 5];f[1;2])",
        "f:{-:'x};(f 1 2 3;f 5)",
        "f:{x+'y};(f[1 2;3 4];f[1;3 4];f[1 2;3])",
        "f:{x*/:y};(f[1 2;3 4];f[2;3])",
        r"f:{x*\:y};(f[1 2;3 4];f[2;3])",
        "f:{-':x};(f 1 2 3;f 5 6 7)",
        "f:{x-':y};(f[10;1 2 3];f[2;4 5])",
        r"f:{x!\:y};@[f[;3 4];1.5 2.5;:]",
        'f:{#:\'x};(f 1 2;f "ab";f 3 4)',
        "g:0;f:{g+:1;x+'y};r:@[f[1 2;];3 4 5;:];(r;g)",
        "f:{+/'x};f 1 2 3",
        "f:{x-:/y};f[2;5]",
        "f:{a:0;do[x;a+: +/1 2 3];a};f 2",
        "f:{(+/x)+y};(f[1 2;3];f[4 5;6])",
        "g:10;f:{g+/x};f 1 2;g:20;f 3 4",
        "g:0;l:{g+:1;g};r:{g+:10;g};f:{l[x]+/r[x]};f 0;g",
        # Named function adverbs use the native adverb and context dispatcher.
        "g:{x+1};f:{g'x};(f 1 2 3;f 4 5)",
        "g:{x+y};f:{g/x};(f 1 2 3;f 4 5)",
        r"g:{x+y};f:{g\x};(f 1 2 3;f 4 5)",
        "g:{x-y};f:{x g/y};(f[10;1 2 3];f[20;4 5])",
        r"g:{x+y};f:{x g\y};(f[10;1 2 3];f[20;4 5])",
        "g:{x+y};f:{x g'y};(f[1 2;3 4];f[3;4 5])",
        "g:{x+y};f:{x g/:y};(f[1 2;3 4];f[3;4 5])",
        r"g:{x+y};f:{x g\:y};(f[1 2;3 4];f[3;4 5])",
        "g:{x+y};f:{g':x};(f 1 2 3;f 4 5)",
        "g:{x+y};f:{x g':y};(f[10;1 2 3];f[20;4 5])",
        "g:{x+a};f:{a:x;g'1 2};(f 3;f 5)",
        "a:50;g:{x+a};f:{a:x;g'1 2};(f 3;f 5)",
        "g:{x+1};f:{g'x};f 1 2;g:{x*2};f 3 4",
        "g:{x+1};f:{g'x};f 1 2;g:{x+y};f 3 4",
        "g:{x+1};f:{g'x};f 1 2;g:2;f 3 4",
        "g:{[a;b]a+b};h:g[5;];f:{h'x};(f 1 2;f 3 4)",
        "a:0;g:{a+:1;x+1};f:{g'x};f 1 2 3;a",
        "a:0;g:{a+:1;x+1};f:{g'x;g'x};f 1 2 3;a",
        "g:{x+1};h:{x*2};f:{a:g'x;h'a};(f 1 2;f 3 4)",
        "g:{x+a};h:{x+a};f:{a:3;b:g'x;h'b};(f 1 2;f 3 4)",
        "g:{x+y};f:{x g'y};r:@[f[1 2;];3 4 5;:];(r;f[1 2;4 5])",
        'g:{#x};f:{g\'x};f 1 2;f "ab";f 3 4',
        "g:{x+y};f:{g/x};f !0",
        "g:{x+1};f:{g'x};h:{f'x};h 1 2",
        "g:{x+1};f:{g'x};h:{a:4;f[x]};(h 1 2;h 3 4)",
        "g:{x+1};f:{x g/y};(f[2;3];f[3;4])",
        "a:0;g:{a+:1;:[x=2;1 2+1 2 3;x]};f:{g'x};r:@[f;1 2 3;:];(r;a)",
        "g:{x+1};f:{g'x};f 1 2;g:2;r:@[f;3 4;:];g:{x*2};(r;f 5 6)",
        # Compound array expressions; keep reduction and scan kernels native.
        "f:{+/'x};(f (1 2;3 4 5);f (7;8 9);f 4 5)",
        r"f:{+\'x};(f (1 2;3 4 5);f (4 5;6 7))",
        "f:{+/''x};f ((1 2;3 4);(5 6;7 8))",
        "f:{+/'x};(f[()];f (1 2;!0);f (1.5 2.5;3.5 4.5))",
        "f:{+/'(2 3#x)};(f 1 2 3 4 5 6;f 2 3 4 5 6 7)",
        "f:{+/'(+:2 3#x)};(f 1 2 3 4 5 6;f 2 3 4 5 6 7)",
        "f:{+/'(x*/:y)};(f[1 2;3 4];f[2 3;4 5])",
        "f:{,/'(2 2 2#x)};f 1 2 3 4 5 6 7 8",
        "f:{_ x};(f 2.5 3.7 -1.2;f 0.5 -0.5)",
        "f:{x _ y};(f[2;1 2 3 4];f[-2;1 2 3 4];f[0 2;1 2 3 4])",
        "f:{+/'(x _ y)};(f[0 2;1 2 3 4];f[0 2 4;1 2 3 4 5 6])",
        "f:{+/'(x _ y)};@[f[;1 2 3];0 4;:]",
        "g:10;f:{g+ +/'x};f (1 2;3 4);g:20;f (5 6;7 8)",
        "f:{x#y};(f[3;1 2];f[-3;1 2];f[2 3;1 2 3])",
        "f:{x,y};(f[1 2;3 4];f[1;2.5 3.5])",
        "f:{<:x};(f 3 1 2;f 3 3 2 1)",
        "f:{>:x};(f 3 1 2;f 3 3 2 1)",
        "f:{=:x};(f 3 1 3;f 5 5 5;f 1.5 2.5 1.5)",
        'f:{+/\'x};r:@[f;(1 2;(1;"a"));:];(r;f (4 5;6 7))',
        "g:0;f:{g+:1;+/'x};f (1 2;3 4);g",
        "f:{+/'x};f (1 2;3 4);f \"ab\";f (5 6;7 8)",
        "f:{+/'x};f (1 2;3 4);g:f[;];g (5 6;7 8)",
        "f:{[x;y] +/'(x#y)};f[2 3;1 2 3 4 5 6]",
    ]
    expressions += [
        "f:{[a;h]{[b]h[a+b]}};p:f[3;{x*2}];p[10];q:f[5;{x+1}];(p[20];q[20])",
        "f:{[a;h]{[b]h[a+b]}};p:f[3;{[x;y]x+y}];p[10]",
        "f:{[a;h]{[b]h[a+b]}};p:f[3;10 20 30];p[-2]",
        "f:{[a]{[b]a[b]}};p:f 10 20 30;p[1];p[2 0]",
        "f:{[a]{[b]a[b]}};p:f 10 20 30;p[1];r:@[p;9;:];(r;p[2])",
        "f:{[a]{[b]a+:b;a}};p:f 3;p[10];q:f 5;q[20];(p[1];q[1])",
        "f:{[a]{[b]b+:a;b}};p:f 3;p[10];p[20]",
        "f:{[a]{[b]a+:b;a}};p:f 1 2;p[10];r:@[p;1 2 3;:];(r;p[2])",
        'f:{[a]{[b]a+:b;a}};p:f 3;p[10];r:@[p;"a";:];(r;p[2])',
        "f:{[a]{[b]a+:b;a}};p:f 3;q:f 5;p[10];q[20];p[1]",
        "f:{[a;h]{[b]h[a+b]}};p:f[3;{x+a}];p[10];p[20]",
        "c:0;f:{[a;h]{[b]h[a+b]}};p:f[3;{c+:1;x*2}];p[10];p[20];c",
    ]
    rng = random.Random(4711)

    def gen(depth):
        if not depth or rng.randrange(3) == 0:
            return rng.choice(["x", "y", "2", "3", "7", "1.25"])
        a, b = gen(depth-1), gen(depth-1)
        op = rng.choice(["+", "-", "*", "<", ">", "=", "&", "|"])
        return "(" + a + op + b + ")"

    for _ in range(60):
        # Even if the expression omits x or y, explicit params retain arity.
        body = gen(4)
        expressions.append("f:{[x;y]" + body + "};(f[2;3];f[5;7];f[1 2;3 4])")
    for _ in range(30):
        # Both conditional paths assign to c before the final load. Use
        # only scalar conditions, with different argument values per call.
        body = "a:x+" + str(rng.randrange(1,8)) + ";b:a*y;:[x>0;c:a+b;c:a-b];c"
        expressions.append("f:{[x;y]" + body + "};(f[2;3];f[-5;7];f[3;4])")
    for _ in range(20):
        count, stop = rng.randrange(1, 7), rng.randrange(1, 20)
        body = f"a:0;do[x;i:0;while[i<{count};i+:1;a+:1;if[a={stop};:a]]];a"
        expressions.append("f:{" + body + "};(f -1;f 0;f 2;f 7)")
    for _ in range(60):
        # Randomize index shape (scalar, singleton vector, repeated indices),
        # replacement/augmentation, scalar extension and out-of-range errors.
        values = " ".join(str(rng.randrange(1, 100)) for _ in range(5))
        n = rng.randrange(1, 6)
        indexes = [rng.randrange(0, 5) for _ in range(n)]
        if rng.randrange(5) == 0:
            indexes[-1] = rng.choice([-1, 5])
        scalar = n == 1 and rng.randrange(2) == 0
        idx = " ".join(map(str, indexes))
        if n == 1 and not scalar:
            idx = "," + idx
        rhs = " ".join(str(rng.randrange(1, 10)) for _ in range(n if rng.randrange(2) else 1))
        op = rng.choice([":", "+:", "-:", "*:"])
        # Warm call after an error and an alias retained by another slot.
        # Use an arithmetic result that depends on both vectors (a final
        # list would keep the function on the legacy path).
        body = f"a:x;b:a;a[y]{op}z;a+b"
        expressions.append(f"f:{{{body}}};r:@[f[{values};{idx};];{rhs};:];(r;f[{values};0;1])")
    for _ in range(60):
        # Small numbers keep products in range; vary operand shapes and
        # seeds, including singleton vectors rather than just atoms.
        def vector(n):
            values = " ".join(str(rng.randrange(1, 8)) for _ in range(n))
            return "," + values if n == 1 else values
        op = rng.choice(["+", "-", "*"])
        adv = rng.choice(["/", "\\", "':", "'", "/:", "\\:"])
        n = rng.randrange(1, 6)
        a, b = vector(n), vector(n)
        if adv in ("/", "\\", "':") and rng.randrange(2):
            expressions.append(f"f:{{{op}{adv}x}};(f[{a}];f[{b}])")
        else:
            if adv in ("/", "\\", "':") or rng.randrange(2):
                a = str(rng.randrange(1, 8))
            expressions.append(f"f:{{x{op}{adv}y}};(f[{a};{b}];f[2;3 4])")
    for _ in range(60):
        # Array-oriented expressions with varying matrix shape and data.
        rows, cols = rng.randrange(1, 6), rng.randrange(1, 8)
        a = " ".join(str(rng.randrange(1, 9)) for _ in range(rows*cols))
        a = "," + a if rows*cols == 1 else a
        b = " ".join(str(rng.randrange(1, 9)) for _ in range(rows*cols))
        b = "," + b if rows*cols == 1 else b
        op = rng.choice(["+", "*", "|", "&", "-"])
        adv = rng.choice(["/'", "\\'"])
        shape = f"{rows} {cols}#x"
        if rng.randrange(2):
            shape = "+:" + shape
        expressions.append(f"f:{{{op}{adv}({shape})}};(f[{a}];f[{b}])")
    for _ in range(60):
        # Staged left expressions with seeded native callable adverbs.
        op = rng.choice(["+", "-", "*"])
        adv = rng.choice(["/", "\\", "'", "/:", "\\:"])
        n = rng.randrange(2, 6)
        a = rng.randrange(1, 8)
        b = " ".join(str(rng.randrange(1, 8)) for _ in range(n))
        offset = rng.randrange(1, 4)
        expressions.append(f"g:{{x{op}y}};f:{{(x+{offset}) g{adv}y}};"
                           f"(f[{a};{b}];f[{a+1};{b}])")
        expressions.append(f"g:{{x{op}y}};h:{{x+{offset}}};f:{{(h[x]) g{adv}y}};"
                           f"(f[{a};{b}];f[{a+1};{b}])")
    # Nested staged reductions and conditionals with independently
    # selected arms; vary arity, vector sizes and scalar seeds.
    for _ in range(60):
        inner = rng.choice(["+", "-", "*"])
        outer = rng.choice(["+", "-", "*"])
        a = rng.randrange(1, 5)
        b = " ".join(str(rng.randrange(1, 5)) for _ in range(rng.randrange(2, 5)))
        c = " ".join(str(rng.randrange(1, 5)) for _ in range(rng.randrange(2, 5)))
        expressions.append(f"g:{{x{outer}y}};h:{{x{inner}y}};"
                           f"f:{{(:[x>0;(x+1) h/y;0-x]) g/z}};"
                           f"(f[{a};{b};{c}];f[{-a};{b};{c}])")
        expressions.append(f"f:{{[a;c]{{[b]a+b*c}}}};"
                           f"p:f[{a};2];p[3];q:f[{a+1};4];(p[5];q[5])")
    for _ in range(40):
        a,b,c = (rng.randrange(1, 50) for _ in range(3))
        expressions.append(f"f:{{[a]{{[b]a+:b;a}}}};p:f {a};p[{b}];"
                           f"q:f {c};q[{b+1}];(p[2];q[3])")
        expressions.append(f"f:{{[a;h]{{[b]h[a+b]}}}};p:f[{a};{{x*2}}];"
                           f"p[{b}];q:f[{c};{{x-1}}];(p[3];q[4])")
    # Nonterminal capture (including the separator-specific native
    # context), escaped local assignments and direct raw applications.
    expressions.extend([
        "f:{[a]c:{[b]a+b};c};p:f 3;q:f 5;(p[2];q[4])",
        "f:{[a]c:{[b]a+b}};p:f 3;q:f 5;(p[2];q[4])",
        "f:{[a]c:0;{[b]a+b};a+1};(f 3;f 5)",
        "f:{[a]c:{[b]a+b};d:{[b]a*b};c[2]+d[3]};(f 3;f 5)",
        "f:{[a]{[b]a+b}[2];{[b]a*b} 3};(f 3;f 5)",
        "f:{[a]c:{[b]a+b};{[b]a*b} 3};(f 3;f 5)",
        "f:{[a;h]{[b]a+:h[b];a}};p:f[3;10 20 30];p[1];@[p;9;:]",
        "f:{[a;h]{[b]a+:h[b];a}};p:f[3;10 20 30];p[1];@[p;9;:];p[0]",
        "cnt:0;f:{[a;h]{[b]a+:h[b];a}};p:f[3;{cnt+:1;x*2}];p[2];p[4];(cnt;p[3];cnt)",
        "f:{[a;h]{[b]a+:1;h[a+b]}};p:f[3;{x*2}];(p[10];p[20])",
        "f:{[a;h]{[b]a:h[a+b];a}};p:f[3;{x*2}];(p[10];p[20])",
    ])
    for _ in range(50):
        a,b,c = (rng.randrange(1, 50) for _ in range(3))
        expressions.append(f"f:{{[a]c:{{[b]a+b}};a+:1;c[{b}]}};(f {a};f {c})")
        expressions.append(f"f:{{[a]{{[b]a+b}}[{b}]}};(f {a};f {c})")
        expressions.append(f"f:{{[a]{{[b]a+b}} {b}}};(f {a};f {c})")
        expressions.append(f"f:{{[a;h]{{[b]a+:h[b];a}}}};p:f[{a};{{x*2}}];"
                           f"q:f[{c};{{x+1}}];p[{b}];(p[2];q[3])")
    # Raw capture publication and broadened native captured-body forms.
    expressions.extend([
        "a:100;f:{[a]{[b;c]a+b+c}[;2]};p:f 3;p[4]",
        "a:100;f:{[a]{[b;c]a+b+c}[2]};p:f 3;p[4]",
        "a:100;f:{[a]{[b;c]a+b+c} 2};p:f 3;p[4]",
        "f:{[a]{[b]a[b]}[2]};f 10 20 30;@[f;1 2;:];f 30 40 50",
        'f:{[a]{[b]a[b]}[2]};f 10 20 30;f "abcd";f 30 40 50',
        "f:{[a]{[b]:[b>0;a+b;a-b]}};p:f 3;(p[2];p[-4])",
        "f:{[a]{[b]:[b>0;a+:b;a-:b];a}};p:f 3;p[2];p[-3]",
        "f:{[a]{[b]+/a+b}};p:f 1 2 3;(p[1];p[2])",
        r"f:{[a]{[b]+\a+b}};p:f 1 2 3;(p[1];p[2])",
        "f:{[a]{[b]b+ +/'a}};p:f(1 2;3 4 5);(p[1];p[2])",
        "f:{[a;h]{[b]h[a+b;]}};p:f[3;{x+y}];q:p[2];q[4]",
        'f:{[a]{[b]a[b]}};p:f "abcd";(p[2];p[1])',
        'f:{[a]{[b]a[b]}};p:f (10;"ab";30);(p[1];p[2])',
        "f:{[a]{[h]h[a]}};p:f 3;(p[{x*2}];p[10 20 30 40])",
        "d:.((`a;10);(`b;20));f:{[a]{[b]a[b]}};p:f[d];(p[`b];p[`a])",
    ])
    for _ in range(50):
        a,b,c = (rng.randrange(1, 50) for _ in range(3))
        v = " ".join(str(rng.randrange(1, 50)) for _ in range(rng.randrange(2, 8)))
        expressions.append(f"f:{{[a]{{[b]:[b>0;a+b;a-b]}}[{b}]}};(f {a};f {c})")
        expressions.append(f"f:{{[a]{{[b]a+:b;a}} {b}}};(f {a};f {c})")
        expressions.append(f"f:{{[a]{{[b]+/a+b}}[{b}]}};f {v};f {v}")
        expressions.append(f"f:{{[a;h]{{[b]a+:h[b];a}}[{b}]}};"
                           f"(f[{a};{{x*2}}];f[{c};{{x+1}}])")
    # Captured paths and native callable bridges, including warm projections.
    expressions.extend([
        'f:{[a]{[b]a[1;0]+:b;a}};p:f(1 2;3 4);p[2];p[4]',
        'f:{[a]{[b]a[;1]+:b;a}};p:f(1 2;3 4);p[2];p[4]',
        'f:{[a]{[b]a[0;1]:b;a}};p:f(1 2;3 4);p[8];p[9]',
        'f:{[a]{[b]a[1;0]+:b;a}};p:f(1 2;3 4);q:f(5 6;7 8);p[2];(p[1];q[4])',
        'f:{[a]{[b]a[;1]+:b;a}};p:f(1 2;3 4);p[2];@[p;1 2 3;:];p[4]',
        'f:{[a;h]{[b]h a+b}};p:f[3;{x*2}];(p[2];p[4])',
        "f:{[a;h]{[b]h' a+b}};p:f[1 2 3;{x*2}];(p[2];p[4])",
        'f:{[a;h]{[b]a h/b}};p:f[3;{x+y}];(p[1 2];p[4 5])',
        'f:{[a]{[b]+[a;b]}};p:f 3;(p[2];p[4])',
        'f:{[a]{[b]a+/:b}};p:f 3;(p[1 2];p[4 5])',
        "f:{[a;h]{[b]h'[a+b]}};p:f[1 2 3;{x*2}];(p[2];p[4])",
        "f:{[a]{[b]a +/'b}};p:f 3;(p[(1 2;3 4)];p[(4 5;6 7)])",
        'f:{[a]{[b]a[]+:b;a}};p:f(1 2;3 4);p[2];p[4]',
        'f:{[a;h]{[b]h (a+b)}};p:f[3;{x*2}];(p[2];p[4])',
        'f:{[a;h]{[b]a[1;0]+:h[b];a}};p:f[(1 2;3 4);{x*2}];p[2];p[3]',
        'f:{[a]{[b]a[1;0]+:b;a}};p:f(1 2;3 4);q:f(5 6;7 8);old:p[2];p[1];(old;q[4])',
        'f:{[a]{[b]a[1;0]+:b;a}};p:f(1 2;3 4);p[2];@[p;1 2 3;:];p[4]',
        'd:.((`row;10 20);(`other;30 40));f:{[a]{[b]a[`row;1]+:b;a}};p:f[d];p[2];p[4]',
        'p:+[10;];f:{p[x]};(f[2];f[1 2 3];f[5])',
        'p:-[;10];f:{p[x]};(f[20];f[1 2 3];f[5])',
        'p:2*3+;f:{p[x]};(f[2];f[1 2 3];f[5])',
        "p:+[10;];f:{p[x]};+/f'!1000",
        "p:2*3+;f:{p[x]};+/f'!1000",
    ])
    # Nested explicit capture and numeric word dispatch (both engines).
    expressions.extend([
        'a:100;f:{[a]{[b]d:a+b;d}};p:f 3;p[2]',
        'a:100;f:{[a]c:{[b]d:a+b;d};c};p:f 3;p[2]',
        'a:100;f:{[a]c:{[b]d:a+b;d};c[2]};f 3',
        'a:100;f:{[a]{[b]d:a+b;d}[2]};f 3',
        'a:100;f:{[a]{[b]d:a+b;d} 2};f 3',
        'f:{[a]{[b]{[c]a+b+c}}};p:f 3;q:p[2];q[4]',
        'f:{[a]{[b]{[c]a+b+c}[4]}};p:f 3;p[2]',
        'f:{[a]{[b]{[c]a+b+c} 4}};p:f 3;p[2]',
        'f:{[a]{[b]a+b+}};p:f 3;q:p[2];q[4]',
        'f:{[a]{[b]a*b+}};p:f 3;q:p[2];q[4]',
        'f:{[a]{[b]a+b+}};p:f 3;q:p[2];q[4 5]',
        'f:{[a]{[b]a+b+}};p:f 3;q:p[2];r:p[4];(q[5];r[5])',
        'f:{[a]{[b]{[c]a+b+c}}};p:f 3;q:p[2];r:p[5];(q[6];r[4])',
        'f:{[a]{[b]{[c]a+b+c}}};p:f 3;s:f 10;q:p[2];r:s[5];(q[6];r[4])',
        'f:{[a]{[b]{[c]a+b+c}[4]}};p:f 3;(p[2];p[4])',
        'f:{[a]{[b]{[c]a+b+c} 4}};p:f 3;(p[2];p[4])',
        'f:{[a]{[b]a*b+}};p:f 3;q:p[2];r:p[4];(q[5];r[5])',
        'f:{[a]{[b]a*b+a*b+}};p:f 3;q:p[2];q[4]',
        'p:+[10;];f:{p[x]};(f[1 2 3];f[1.5 2.5];f[!0])',
        'p:-[;10];f:{p[x]};(f[1 2 3];f[1.5 2.5];f[!0])',
        'p:2*3+;f:{p[x]};(f[1 2 3];f[1.5 2.5];f[!0])',
        'p:2*3+4-;f:{p[x]};(f[1 2 3];f[1.5 2.5];f[!0])',
        'p:1 2+;f:{p[x]};@[f;1 2 3;:];f[3 4]',
        'p:+[1 2;];f:{p[x]};@[f;1 2 3;:];f[3 4]',
        'p:2*3+;f:{p[x]};p:+/;f[1 2 3]',
        'p:+[10;];f:{p[x]};p:{x*2};f[1 2 3]',
        'p:2*3+;f:{p[x]};f[1 2 3];f[(1 2;3 4)]',
    ])
    # Independent declared locals, mixed numeric words and exact-arity brackets.
    expressions.extend([
        'f:{[a]{[b]d:b+1;d*2}[a]};(f 3;f 7)',
        'f:{[a]{[b]d:b+1;d*2} a};(f 3;f 7)',
        'f:{[a]{[b]d:b+1;d*2}};p:f 3;q:f 4;(p[5];q[9];p[7])',
        'f:{[a]{[b;c]d:b+c;d*2}[a;]};p:f 3;q:f 4;(p[5];q[9])',
        'f:{[a]{[b]d:b+1;d+:2;d}[a]};(f 3;f 7)',
        'f:{[a]{[b]d:b+1;d[0]+:2;d}[a]};(f[1 2];f[3 4])',
        'g:-:-:;f:{g[x]};(f[1 2 3];f[1.5 2.5];f[!0])',
        'g:2*-:;f:{g[x]};(f[1 2 3];f[1.5 2.5];f[!0])',
        'g:-:2*;f:{g[x]};(f[1 2 3];f[1.5 2.5];f[!0])',
        'g:#:-:;f:{g[x]};(f[1 2 3];f[1.5 2.5];f[!0])',
        'g:10<;f:{g[x]};(f[1 20];f[1.5 20.5];f[!0])',
        'g:|[10;];f:{g[x]};(f[1 20];f[1.5 20.5];f[!0])',
        'g:-;f:{g[x;y]};(f[10 20;1 2];f[5;1.5])',
        'f:{-[x;y]};(f[10 20;1 2];f[5;1.5])',
        'f:{-:[x]};(f[1 2 3];f[1.5 2.5];f[!0])',
        'g:-;f:{g[x;y]};@[f[1 2;];1 2 3;:];f[10 20;1 2]',
        'g:-:2*;f:{g[x]};f[(1 2;3 4)]',
        'g:2*-:;f:{g[x]};g:{x+3};f[1 2 3]',
        'f:{[a]{[b]a[;0]+:b;a}};p:f[(1 2;3 4)];q:f[(5 6;7 8)];(p[2];q[3];p[4])',
    ])
    # Captured globals/control flow and warm brace applications.
    expressions.extend([
        'g:10;f:{[a]{[b]g+a+b}};p:f 3;q:f 5;p[2];g:20;(p[2];q[2])',
        '.k.ns:.,(`g;10);f:{[a]{[b].k.ns.g+a+b}};p:f 3;p[2];.k.ns:.,(`g;20);p[2]',
        'g:{x*2};f:{[a]{[b]a+g[b]}};p:f 3;p[2];g:{x+10};p[2]',
        'g:10;f:{[a]{[b]g+a+b}[2]};f 3;g:20;f 5',
        'g:10;f:{[a]{[b]g+a+b} 2};f 3;g:20;f 5',
        'g:10;f:{[a]{[b]{[c]g+a+b+c}}};p:f 3;q:p[2];q[4];g:20;q[4]',
        'g:10;f:{[a]{[b]g+a+b}};p:f 3;p[2];g:"s";@[p;2;:];g:20;p[2]',
        'g:100;f:{[a]{[b]g+:b;a+g}};p:f 3;p[2];p[4]',
        'g:100;f:{[a]{[b]g+:b;a+g}};p:f 3;q:f 5;p[2];q[4];g:200;p[1]',
        '.k.ns.g:100;f:{[a]{[b].k.ns.g+:b;a+.k.ns.g}};p:f 3;p[2];.k.ns:.,(`g;200);p[1]',
        'f:{[a]{[b]do[b;a+:1];a}};p:f 3;q:f 5;(p[2];q[4];p[0];p[-2];p[4])',
        'f:{[a]{[b]while[a<b;a+:1];a}};p:f 3;p[5];p[9]',
        'f:{[a]{[b]if[b>0;a+:b];a}};p:f 3;p[2];p[-2]',
        'f:{[a]{[b]do[b;if[a>4;:a];a+:1];a}};p:f 3;p[5];p[2]',
        'g:2;f:{[a]{[b]do[b;a+:g];a}};p:f 3;p[2];g:3;p[2]',
        'f:{[a]{[b]do[b;do[2;a+:1]];a}};p:f 3;p[2];p[4]',
        'f:{[a]{[b]do[b;a+:1];a}};p:f 3;@[p;1 2;:];p[2]',
        'g:{[a;b]a-b};p:g[10;];f:{p[x]};(f[2];f[1 2 3];f[4])',
        'g:{[a;b]a-b};p:g[;10];f:{p[x]};(f[2];f[1 2 3];f[4])',
        'g:{[a;b;c]a-b*c};p:g[10;;];f:{p[x;y]};(f[2;3];f[1 2;3 4];f[4;5])',
        'g:{[a;b]a+b};p:g[1 2;];f:{p[x]};f[3 4];@[f;1 2 3;:];f[4 5]',
        'g:{[a;b]a-b};p:g[10;];f:{p[x]};f[2];p:{x*2};f[3]',
        "g:{[a;b]a-b};p:g[10;];f:{p[x]};+/f'!1000",
    ])
    for expression in expressions:
        compare(expression)
    print(f"Compiled/interpreted differential tests: {len(expressions)} PASS")


def bench():
    cases = [
        ("Increment", "f:{x+1};+/f'!100000"),
        ("Parentheses", "f:{(x+2)*3};+/f'!100000"),
        ("Projection", "f:{x-y*z};g:f[100;2;];+/g'!100000"),
        ("Conditional", "f:{:[x<50000;x+1;x-1]};+/f'!100000"),
        ("Local sequence", "f:{a:x+1;b:a*2;a+b};+/f'!100000"),
        ("Augmented local", "f:{a:x+1;a+:2;a*:3;a};+/f'!100000"),
        ("Global load", "g:2;f:{x+g};+/f'!100000"),
        ("Global modify", "g:0;f:{g+:x;g};+/f'!100000"),
        ("Named call", "g:{x+1};g 1;f:{g[x]*2};+/f'!100000"),
        ("Self recursion", "f:{:[x<2;1;x*_f[x-1]]};+/f'100#10"),
        ("Counted loop", "f:{a:0;do[x;a+:1];a};+/f'1000#20"),
        ("While loop", "f:{a:0;while[a<x;a+:1];a};+/f'1000#20"),
        ("Vector indexing", "g:!100000;f:{g[x]};+/f'!100000"),
        ("Indexed amendment", "f:{a:1 2 3;a[1]+:x;a[1]};+/f'!100000"),
        ("Primitive reduction", "f:{+/x+1 2 3 4};+/f'!100000"),
        ("Primitive scan", r"f:{a:+\x+1 2 3 4;a[3]};+/f'!100000"),
        ("Primitive each", "f:{+/(-:'x+1 2 3 4)};+/f'!100000"),
        # Array-sized workloads (repeat calls only for timing resolution).
        ("Row reductions 10x100 / 10000 calls", "f:{+/'(10 100#x)};d:!1000;f[d];r:f'10000#,d;+/ ,/r"),
        ("Row reductions 100x1000 / 1000 calls", "f:{+/'(100 1000#x)};d:!100000;f[d];r:f'1000#,d;+/ ,/r"),
        ("Column reductions 10x100 / 5000 calls", "f:{+/'(+:10 100#x)};d:!1000;f[d];r:f'5000#,d;+/ ,/r"),
        ("Callable each-left 30x1000 / 20 calls",
         r"g:{x+y};f:{x g\:y};d:!30;e:!1000;f[d;e];h:f[;e];r:h'20#,d;+/ ,/,/r"),
        ("Assigned capture 1000-element vectors / 1000 calls",
         "f:{[a]c:{[b]a+b};+/c[2]};d:!1000;f[d];+/f'1000#,d"),
        ("Direct capture 10000-element vector",
         "f:{[a]{[b]a+b}[2]};d:!10000;+/f[d]"),
        ("Direct bracket capture 1000-element vectors / 10000 calls",
         "f:{[a]+/{[b]a+b}[2]};d:!1000;f[d];+/f'10000#,d"),
        ("Direct prefix capture 1000-element vectors / 10000 calls",
         "f:{[a]+/({[b]a+b} 2)};d:!1000;f[d];+/f'10000#,d"),
        ("Conditional locals", "f:{:[x<50000;a:x+1;a:x-1];a};+/f'!100000"),
    ]
    print("case,interpreted_s,compiled_s,speedup,result")
    for name, expression in cases:
        measurements = {False: [], True: []}
        result = None
        for i in range(5):
            for compiled in ((False, True) if i % 2 == 0 else (True, False)):
                output, elapsed = run(expression, compiled)
                assert output[0].strip() and not output[1], (expression, output)
                if result is None:
                    result = output
                assert output == result, (expression, output, result)
                measurements[compiled].append(elapsed)
        a, b = (statistics.median(measurements[mode]) for mode in (False, True))
        print(f"{name},{a:.6f},{b:.6f},{a/b:.2f},{result[0].decode().strip()}")


if __name__ == "__main__":
    test()
    test_top()
    test_top_callables()
    test_top_values()
    test_top_native()
    test_qualified_bodies()
    test_primitive_over_all()
    test_extended_adverbs()
    if "--bench" in sys.argv[2:]:
        bench()
