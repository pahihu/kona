#!/usr/bin/env python3
"""Deterministic K3 idioms and explicit Kona adaptations.

Each case runs in a fresh process in both modes. Expected K values are
rendered by the word evaluator in a separate process, not derived from
the expression under test. Compare exact canonical output (including
whitespace within strings), with no numeric or token normalization.
The C suite additionally verifies warm compiled-cache execution.
"""
import os
import subprocess
import sys
import tempfile

# (K3 idiom ID / descriptive label, complete source, expected K value)
CASES = [
    ("575 delta", "x:0 0 1 1;y:0 1 0 1;x=y", "1 0 0 1"),
    ("571 not y", "x:0 1 0 1;y:0 0 1 1;x>y", "0 1 0 0"),
    ("570 implies", "x:0 1 0 1;y:0 0 1 1;~x>y", "1 0 1 1"),
    ("573 xor", "x:0 0 1 1;y:0 1 0 1;~x=y", "0 1 1 0"),
    ("41 where", "&0 0 1 0 1 0 0 0 1 0", "2 4 8"),
    ("566 clear", "0&0 1 0 1", "0 0 0 0"),
    ("622 mask", "3 7 15 1 292*1 0 1 1 0", "3 0 15 1 0"),
    ("357 match", '("abc";`sy;1 3 -7)~("abc";`sy;1 3 -7)', "1"),
    ("328 count", '#"abcd"', "4"),
    ("411 shape", '^2 7#" "', "2 7"),
    ("445 columns", "*|^4 3#!12", "3"),
    ("228 first matching row", '("xxx";"yyy";"zzz";"yyy")?"yyy"', "1"),
    ("232 membership", '"ooo" _in ("aaa";"bbb";"ooo";"ppp";"kkk")', "1"),
    ("559 first marker", "0 0 1 0 1 0 0 1?1", "2"),
    ("78 parse number", '."1998 51"', "1998 51"),
    ("406 amend last", "x:1 2 3 4 5;@[x;-1+#x;+;100]", "1 2 3 4 105"),
    ("495 character mask", '"abcdefgab" _lin "afc*"', "1 0 1 0 0 1 0 1 0"),
    ("556 indices", "!#2 2 2 2", "0 1 2 3"),
    ("535 length prepend", "x:1 2 3 4 5;(#x),1", "5 1"),
    ("616 atom from singleton", '""#,8', "8"),
    ("177 substring positions", '"indices of start of string x in string y" _ss "st"', "11 20 32"),
    ("45 binary digits", "2 _vs 20", "1 0 1 0 0"),
    ("84 from binary", "2 _sv 1 0 0 1 1 1 0 1", "157"),
    ("561 character codes", '_ic[" aA0"]', "32 97 65 48"),
    ("61 cyclic counter", "1+(!10)!8", "1 2 3 4 5 6 7 8 1 2"),
    ("384 shift left", "1 _ 3 4 5 6,0", "4 5 6 0"),
    ("385 shift right", "-1 _ 0,3 4 5 6", "0 3 4 5"),
    ("335 maximum", "|/5 3 7 2", "7"),
    ("339 minimum", "&/5 3 7 2", "2"),
    ("356 any", "|/&7", "0"),
    ("360 all", "&/1 1 0 1", "0"),
    ("368 product", "*/1 2 3 4 5", "120"),
    ("374 sum", "+/1 2 3 4 5", "15"),
    ("362 count matches", '+/"q"="quaquaqua"', "3"),
    ("242 sum squares", "x:1 2 3 4 5;+/x*x", "55"),
    ("243 dot product", "+/1 2 3 4 5*10 20 30 40 50", "550"),
    ("372 sum columns", "+/1+3 4#!12", "15 18 21 24"),
    ("373 sum rows", "+/'1+3 4#!12", "10 26 42"),
    ("310 scan", r"+\1 20 300 4000", "1 21 321 4321"),
    ("306 prefix mask", r"&\1 1 0 1 0 1 0", "1 1 0 0 0 0 0"),
    ("344 pairwise match", '~\':("123";"123";"45";"45")', "1 0 1"),
    ("383 pairwise difference", "--':9 3 5 2 0", "6 -2 3 2"),
    ("484 reverse scan", r"|+\|1 2 3 4 5", "15 14 12 9 5"),
    ("511 primitive over all", "+//2 3 4#1+!24", "300"),
    ("562 each-right find", '" abcdefgh"?/:"faded head"', "6 1 4 5 4 0 8 5 1 4"),
    ("615 first atom", "*:/2 2 2 2#!8", "0"),
    ("249 offset enumeration", "10+!3", "10 11 12"),
    ("351 subset", r'&/"abgk" _lin\:"abcdefghijkl"', "1"),
    ("552 not members", "~2 3 4 5 6 7 8 9 10 11 _lin 2 3 5 7 11", "0 0 1 0 1 0 1 1 1 0"),
    ("513 empty matrix", "^,!0", "1 0"),
    ("165 prefix ones", "zo:{((y-x)#1),&x};zo[5;9]", "1 1 1 1 0 0 0 0 0"),
    ("167 suffix ones", "xr:{(&y-x),x#1};xr[3;9]", "0 0 0 0 0 0 1 1 1"),
    ("407 indexed marker", "@[&12;!5;:;1]", "1 1 1 1 1 0 0 0 0 0 0 0"),
    ("250 replicate", "3#10", "10 10 10"),
    ("35 grade", "<84 63 31 42 95 58 9 37 84 39", "6 2 7 9 3 5 1 0 8 4"),
    ("5a sort", "sa:{x[<x]};sa 30 10 40 20", "10 20 30 40"),
    ("44 descending", "x:3 5 0 4 5 2 4 5;x[>x]", "5 5 5 4 4 3 2 0"),
    ("37 inverse", "<5 3 2 0 6 4 1", "3 6 2 1 5 0 4"),
    ("268 sorted", "x:2 5 7 9 6 8 3;x~x[<x]", "0"),
    ("13 rank", "<<15 16 13 18 15 12 13", "3 5 1 6 4 0 2"),
    # Compiler and call-context regressions. Repeated calls use the SAME
    # brace object, so a fresh process per case does not mask warm bugs.
    ("48/262 where flattened", "f:{&,/x};f (0 1;1 0)", "1 2"),
    ("48/262 warm", "f:{&,/x};a:f (0 1;1 0);b:f (1 0;0 1);(a;b)", "(1 2;0 3)"),
    ("73/76 trailing count", r'f:{-+/&\|" "=x};f "abc    "', "-4"),
    ("73/76 warm count", r'f:{-+/&\|" "=x};a:f "abc    ";b:f "x ";(a;b)', "-4 -1"),
    ("73 trim", r'{x@&~|&\|" "=x}"trailing blanks    "', '"trailing blanks"'),
    ("76 justify", r'{x@<~|&\|" "=x}"trailing blanks "', '" trailing blanks"'),
    ("76 nested repeated", r'''nctb:{-+/&\|" "=x};rj:{(nctb x)!x};rj'("abc  ";"de   ";"f    ")''',
     '("  abc";"   de";"    f")'),
    ("context raw verbs", "g:{+/x};f:{(g x)};a:f 1 1 0;b:f 1 0;(a;b)", "2 1"),
    ("205 trim blank rows", r'rtr:{x[&||\|~x~\:(#+x)#" "]};rtr ("abc  ";"de   ";"     ";"     ")',
     '("abc  ";"de   ")'),
    ("205 retain internal row", r'x:+5 9#"abc de   ";rtr:{x[&||\|~x~\:(#+x)#" "]};rtr[x]',
     '("aaaaa";"bbbbb";"ccccc";"     ";"ddddd";"eeeee")'),
    ("42 preserve blanks", 'x:" sign if i cant ";x[<" "=x]', '"significant     "'),
    ("7 correct segmented grade", "x:1 0 0 1 0 0 1 0;y:14 12 18 16 13 15 11 17;{,/x+'<:'x _ y}[&x;y]",
     "1 0 2 4 5 3 6 7"),
    # First-class compositions/projections, nested native adverbs and
    # multidimensional amendments. Compute expected values independently.
    ("composition primitive", "f:2*+;f[3;4]", "14"),
    ("composition captures noun", "f:{x+};p:f 3;q:f 8;(p[4];q[9])", "7 17"),
    ("projection holes repeated", "f:{x+y*z};p:f[;2;];q:p[3;];(q[4];q[5])", "11 13"),
    ("projected callable each", "g:{x+y};p:g[;4];h:p';h 1 2 3", "5 6 7"),
    ("nested row reduction warm", "f:{+/'x};a:f (1 2;3 4);b:f (5 6;7 8);(a;b)", "(3 7;11 15)"),
    ("511 primitive over all warm", "f:{+//x};(f (1 2;3 4);f ((1 2;3 4);(5 6;7 8)))", "10 36"),
    ("511 product over all", "f:{*//x};f (1 2;3 4)", "24"),
    ("592 flatten over all warm", "f:{,//x};a:f ((1 2;3 4);(5 6;7 8));b:f (9 10;11 12);(a;b)",
     "(1 2 3 4 5 6 7 8;9 10 11 12)"),
    ("nested seeded native reduction", "f:{x +/''y};(f[10;2 2 2#1+!8];f[20;2 2 2#9+!8])",
     "((3 7;11 15);(19 23;27 31))"),
    ("computed infix composition", "f:{x (2*+)'y};(f[1 2;3 4];f[2 3;4 5])", "(8 12;12 16)"),
    ("computed infix projection", "g:{x+y};f:{x (g[;])'y};(f[1 2;3 4];f[2 3;4 5])", "(4 6;6 8)"),
    ("computed infix target rebind", "g:{x+y};h:{g};f:{x (h[0])/y};a:f[10;1 2 3];g:{x*y};(a;f[2;3 4])", "16 24"),
    ("dyadic native adverb type change", 'g:{x,y};f:{x g/y};a:f[1;2 3];(a;f["a";"bc"])', '(1 2 3;"abc")'),
    ("callable left noun", "g:{x[y]};f:{x (g)'y};p:{x+1};a:f[p;2 3];p:{x*2};(a;f[p;4 5])", "(3 4;8 10)"),
    ("callable right noun", "g:{y[x]};f:{x (g)'y};p:{x+1};a:f[2;p];p:{x*2};(a;f[4;p])", "3 8"),
    ("amend multidimensional alias", "f:{a:x;a[0 1;1]+:10;a};v:(1 2;3 4);b:f[v];(v;b)",
     "((1 2;3 4);(1 12;3 14))"),
    ("amend wildcard warm", "f:{x[;1]:9;x};a:f (1 2;3 4);b:f (5 6;7 8);(a;b)",
     "((1 9;3 9);(5 9;7 9))"),
    ("98 dynamic rows and deferred symbols", 'x1:4;x2:9;x:2 5#"y1:x1y2:x2";r:.:' + "'x;(r;.`y1;.`y2)",
     "(4 9;4;9)"),
    ("98 deferred string read", 'x1:4;."y1:x1";."y1"', "4"),
    ("98 qualified binding", '.k.id98.x:4;.".k.id98.y:.k.id98.x";.`.k.id98.y', "4"),
    # Minimized third-pass observations. These are explicit Kona
    # adaptations, not changes to the archived K3 oracle.
    ("182 repeated-character groups", 'x:"aaabccccdeee";{x[&1<#:\'x]}[=x]', "(0 1 2;4 5 6 7;9 10 11)"),
    ("195 triangular mask", r"{~x>\:x}[!5]", "(1 1 1 1 1;0 1 1 1 1;0 0 1 1 1;0 0 0 1 1;0 0 0 0 1)"),
    ("256 run labels", r"y:0 0 0 1 1 1 1 1 1 0 0 1 1 1 1 1;+\(>':0,y)", "0 0 0 1 1 1 1 1 1 1 1 2 2 2 2 2"),
    ("256 first mask", r"y:0 0 0 1 1 1 1 1 1 0 0 1 1 1 1 1;x:0 0 0 1 0 0 0 0 1 0 0 1 0 0 0 1;a:+\(>':0,y);y&a=|\x*a",
     "0 0 0 1 1 1 1 1 1 0 0 1 1 1 1 1"),
    ("256 second mask repaired input", r"y:0 0 0 1 1 1 1 1 1 0 0 1 1 1 1 1;x:0 0 0 1 0 0 0 0 1 0 0 0 0 0 0 1;a:+\(>':0,y);y&a=|\x*a",
     "0 0 0 1 1 1 1 1 1 0 0 0 0 0 0 1"),
    ("256 segmented mask repaired input", r"y:0 0 0 1 1 1 1 1 1 0 0 1 1 1 1 1;x:0 0 0 1 0 0 0 0 1 0 0 0 0 0 0 1;,/&\'(0,&x)_ y",
     "0 0 0 1 1 1 1 1 1 0 0 0 0 0 0 1"),
    ("95 invalid digit conditional", 'x:"123 45a 789";d:"0123456789 ";:[&/x _lin d;1 _ . "0 ",x;0]', "0"),
    ("95 valid digit conditional", 'x:"123 438";d:"0123456789 ";:[&/x _lin d;1 _ . "0 ",x;0]', "123 438"),
    ("173 first histogram", "f:{[x;y;g;h] -1+ -1 _ #:'=(1+!y),-_-(x-g)%1.0*h};f[32 56 36 48 36 24 28 44 52 32;4;10;10]", "0 2 4 2"),
    ("173 clipped histogram", "f:{[x;y;g;h] -1+#:'y#=(1+!y),-_-(x-g)%1.0*h};f[72 32 56 36 48 36 24 28 44 52 32;4;10;10]", "0 2 4 2"),
    ("201 each-left windows", r'x:"abcdef";y:3;(!(#x)-y-1)+\:!y', "(0 1 2;1 2 3;2 3 4;3 4 5)"),
    ("126 normalized cubic least-squares", "x:64 70 77 82 92 107 125 143 165 189;y:(5*x^3)+(-1*x^2)+(4*x)+182;0.001>|/_abs(5 -1 4 182.0)-(|y _lsq (x%100.0)^/:!4)%1000000 10000 100 1", "1"),
    # Underdetermined SVD has zero-padded rows, not extra RHS elements.
    ("lsq underdetermined vector", "0.000001>|/_abs(1 2 _lsq (1 0;0 1;0 0))-1 2 0.0", "1"),
    ("lsq underdetermined multiple RHS", "0.000001>|/,/_abs((1 2;3 4) _lsq (1 0;0 1;1 1))-(0 1 1.0;0.6666666666666667 1.6666666666666667 2.3333333333333333)", "1"),
    # Explicit, deliberate Kona dialect behavior and K3 rewrites.
    ("index first axis", "x:(1 2;3 4);x@1 0", "(3 4;1 2)"),
    ("index at depth", "x:(1 2;3 4);x 1 0", "3"),
    ("index bracket depth", "x:(1 2;3 4);x[1;0]", "3"),
    ("170 bar chart", r'ad:{_ x*y%1.0*z};x:2 8 5 6 3 1 7 7 10 4;y:5;z:10;" X"@ad[x;y;z]>\:!y',
     '("X    ";"XXXX ";"XX   ";"XXX  ";"X    ";"     ";"XXX  ";"XXX  ";"XXXXX";"XX   ")'),
    ("integer division", "5%100", "0"),
    ("float division", "5%100.0", "0.05"),
    ("82 compound interest", "x:10 15 20 25;y:5;+/x*(1+y%100.0)^|!#x", "74.11375"),
    ("52 truth table", "tt:{+(x#2)_vs!_2^x};tt 3",
     "(0 0 0 0 1 1 1 1;0 0 1 1 0 0 1 1;0 1 0 1 0 1 0 1)"),
    ("51 coordinate table", "ix:{+((^x)_vs!*/^x)};ix[2 3#!6]", "(0 0 0 1 1 1;0 1 2 0 1 2)"),
    ("49 hex", 'hex:"0123456789abcdef";x:10 12 19 1 28 100;hex@(2#16)_vs x',
     '("0a";"0c";"13";"01";"1c";"64")'),
    ("389 bit-reversal permutation", "log2:{_log[x]%_log[2]};tt:{+(x#2)_vs!_2^x};i:{1+2 _sv'+|tt[-_-log2[x]]};i[6]",
     "1 5 3 7 2 6 4 8"),
    ("389 padded permutation", "log2:{_log[x]%_log[2]};tt:{+(x#2)_vs!_2^x};i:{1+2 _sv'+|tt[-_-log2[x]]};j:{@[x;&x>y;:;0]};k:{j[i[x];x]};k[6]",
     "1 5 3 0 2 6 4 0"),
    ("153 row find", "x:1+3 4#!12;y:(1 0 3 0;0 6 0 8;9 0 0 12);{x?/:y}'[x;y]",
     "(0 4 2 4;4 1 4 3;0 4 4 3)"),
    ("204 pair cells", "x:3 4#3+!12;{x,'y}'[x;-x]",
     "((3 -3;4 -4;5 -5;6 -6);(7 -7;8 -8;9 -9;10 -10);(11 -11;12 -12;13 -13;14 -14))"),
    ("511 generic over all", "ao:{[f;x]f/(,//x)};ao[+;2 3 4#1+!24]", "300"),
    ("518 transpose once", "1 {+x}/(1 2;3 4)", "(1 3;2 4)"),
    ("518 transpose zero", "0 {+x}/(1 2;3 4)", "(1 2;3 4)"),
    ("533 reverse once", "1 {|x}/1 2 3", "3 2 1"),
    ("533 reverse zero", "0 {|x}/1 2 3", "1 2 3"),
    ("608 whole replacement", "x:1 2 3 4;x[]:0;x", "0"),
    ("608 indexed zeroing", "x:1 2 3 4;x[!#x]:0;x", "0 0 0 0"),
    ("569 float replacement", "@[10 5 7 12 20.0;1 3 4;:;1.0]", "10 1 7 1 1.0"),
    ("569 integer replacement", "@[10 5 7 12 20.0;1 3 4;:;1]", "(10.0;1;7.0;1;1)"),
    ("331 null maximum", "-0i|0n", "0n"),
    ("337 null minimum", "0i&0n", "0n"),
    ("371 singleton character", '+/,"a"', '"a"'),
]


def run(exe, source, legacy, cwd):
    env = dict(os.environ)
    env.pop("KONA_NO_IR", None)
    if legacy:
        env["KONA_NO_IR"] = "1"
    p = subprocess.run([exe, "-q", "-x", source], env=env, cwd=cwd,
                       capture_output=True, timeout=10)
    if p.returncode or p.stderr:
        raise ValueError(f"status {p.returncode}, stdout={p.stdout!r}, stderr={p.stderr!r}")
    return p.stdout


def main():
    exe = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./k")
    failures = 0
    with tempfile.TemporaryDirectory(prefix="kona-idioms-") as cwd:
        for label, source, expected in CASES:
            try:
                want = run(exe, expected, True, cwd)
                if not want.strip() or b"error" in want or b"\n^" in want:
                    raise ValueError(f"invalid expected value: {want!r}")
                errors = []
                for legacy in (False, True):
                    mode = "words" if legacy else "default"
                    try:
                        actual = run(exe, source, legacy, cwd)
                        if actual != want:
                            errors.append(f"{mode}: got {actual!r}, expected {want!r}")
                    except (ValueError, subprocess.TimeoutExpired) as e:
                        errors.append(f"{mode}: {e}")
                if errors:
                    raise ValueError("; ".join(errors))
            except (ValueError, subprocess.TimeoutExpired) as e:
                failures += 1
                print(f"FAIL {label}: {source}\n  {e}", file=sys.stderr)
        # The outer source is parsed before any statement runs. A
        # bare reference to a name created only by nested evaluation
        # therefore fails; deferred lookup above is the supported form.
        diagnostic_failures = 0
        for legacy in (False, True):
            try:
                actual = run(exe, 'x1:4;."y1:x1";y1', legacy, cwd)
                if actual.strip().splitlines() != [b"value error", b"y1", b"^"]:
                    raise ValueError(f"unexpected diagnostic: {actual!r}")
            except (ValueError, subprocess.TimeoutExpired) as e:
                diagnostic_failures += 1
                print(f"FAIL 98 eager name lookup (legacy={legacy}): {e}", file=sys.stderr)
        # Loader parses each line separately, so a bare read succeeds
        # after the dynamic assignment has already executed.
        path = os.path.join(cwd, "dynamic98.k")
        with open(path, "w", encoding="ascii") as script:
            script.write('x1:4;x2:9\nx:2 5#"y1:x1y2:x2"\n.:'+ "'x\n`0:,5:(y1;y2)\n")
        script_failures = 0
        for legacy in (False, True):
            env = dict(os.environ)
            env.pop("KONA_NO_IR", None)
            if legacy:
                env["KONA_NO_IR"] = "1"
            try:
                p = subprocess.run([exe, "-q", path], env=env, cwd=cwd,
                                   stdin=subprocess.DEVNULL, capture_output=True, timeout=10)
                if p.returncode or p.stderr or p.stdout.strip() != b"4 9":
                    raise ValueError(f"status {p.returncode}, stdout={p.stdout!r}, stderr={p.stderr!r}")
            except (ValueError, subprocess.TimeoutExpired) as e:
                script_failures += 1
                print(f"FAIL 98 separate source entries (legacy={legacy}): {e}", file=sys.stderr)
    print(f"Idioms: {len(CASES)-failures}/{len(CASES)} passed in both default and KONA_NO_IR=1 modes")
    print(f"Idioms eager-name diagnostic: {2-diagnostic_failures}/2 modes passed")
    print(f"Idioms separate-source visibility: {2-script_failures}/2 modes passed")
    return bool(failures or diagnostic_failures or script_failures)


if __name__ == "__main__":
    sys.exit(main())
