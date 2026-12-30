#!/usr/bin/env python3
"""Deterministic checks derived from K Reference Manual, version 2.0.

Labels refer to printed manual pages. Expected values are independently
reviewed literals (or simple constructors), not recorded interpreter output.
See k2-reference.md for dialect differences and review scope.
"""
import os
import subprocess
import sys
import tempfile

# (manual page and topic, complete expression, expected K value)
CASES = [
('25 evaluation order','x:10;(x+5;x:20;x-5)','25 20 5'),
('25 return','f:{a:10;:x+a;a:20};f[5]','15'),
('27 negative literal','3.5 -1','3.5 -1.0'),
('29 recursive atom negation','-(5 2;3;-8 0 2)','(-5 -2;-3;8 0 -2)'),
('30 scalar extension','2+3 -8','5 -6'),
('30 recursive scalar extension','(2;3 4)+((5 6;7 8 9);(10;11 12))','((7 8;9 10 11);(13;15 16))'),
('38 escapes',r'_ic"\b\a\11"','8 97 9'),
('48 repeated amendment','d:9 8 7 6 5 4 3 2 1 0;@[d;2 7 1 8 2 8;+;5 3 6 2 7 4]','9 14 19 6 5 4 3 5 7 0'),
('49 repeated replacement','@[9 8 7 6 5 4 3 2 1 0;2 7 1 8 2 8;:;50 30 60 20 70 40]','9 60 70 6 5 4 3 30 40 0'),
('52 nested join amend','.[(5 2.14;"abc");1 2;,;"xyz"]','(5 2.14;("a";"b";"cxyz"))'),
('56 empty path join','.[2 3;();,;4 5 6]','2 3 4 5 6'),
('56 nil path join','.[2 3;,_n;,;4 5]','(2 4;3 5)'),
('57 monadic apply','{x^2}@3','9.0'),
('60 atom flags','(@1;@2 3;@"Z";@"";@{x+y};@(+;-);@`symbol;@.((`a;2);(`b;3));@_n)','1 0 1 0 1 0 1 1 1'),
('63 drop front and back','(1_"stares";-2_"stares")','("tares";"star")'),
('63 drop excess','9_!6','!0'),
('64 cut duplicate start','1 1 3_!6','(!0;1 2;3 4 5)'),
('65 enlist shape','^,1 2 3','1 3'),
('66 enumerate dictionary','!.((`a;2);(`b;3))','`a`b'),
('67 floating tolerance','(3.0=3.000000000001;3.0=3.0000000000001)','0 1'),
('68 find absent','9 8 7 6 5 4 3?1','7'),
('68 find first nested match','(8 1 6;"abcdef";4 9 2;`x`y`z`w;4 9 2)?4 9 2','2'),
('69 empty prototypes','(*!0;*0#0.0;*0#"";*0#`)','(0;0.0;" ";`)'),
('69 general empty first','_n~*()','1'),
('70 flip scalar extension','+(1 2 3;"C";`x`y`z)','((1;"C";`x);(2;"C";`y);(3;"C";`z))'),
('71 flip atom','+`abc','`abc'),
('72 tolerant floor','(_1.999999999999;_1.9999999999999)','1 2'),
('74 format width','7.2$2.345','"   2.35"'),
('77 form mixed','(0;(0.0;`))$("23";("23.4";"abc"))','(23;(23.4;`abc))'),
('80 descending grade','>3 1 4 2','2 0 3 1'),
('83 ascending nested grade','<(8 1 6;3 5 7;4 9 2)','1 2 0'),
('84 group',' =2 1 2 2 1 1','(0 2 3;1 4 5)'),
('86 nested item index','"abcdefg"@(5 0;(3;,4 3))','("fa";("d";,"ed"))'),
('86 dictionary indexing','d:.((`a;2 3 4);(`b;"abcdefg"));d@`b`a','("abcdefg";2 3 4)'),
('89 depth index','d:((1 2 3;4 5 6 7);(8 9;10;11 12);(13 14;15 16 17 18;19 20));d . 1 2 0','11'),
('89 Cartesian index','d:((1 2 3;4 5 6 7);(8 9;10;11 12);(13 14;15 16 17 18;19 20));d . (2 0;0 1)','((13 14;15 16 17 18);(1 2 3;4 5 6 7))'),
('90 nil selector','d:((1 2 3;4 5 6 7);(8 9;10;11 12);(13 14;15 16 17 18;19 20));d . (;0)','(1 2 3;8 9;13 14)'),
('91 mixed dictionary path','(1;.((`a;2 3 4);(`b;10 20 30 40))) . (1;`b;2)','30'),
('92 empty path scalar','10 . ()','10'),
('96 dictionary attribute','c:.((`a;1 2 3);(`b;"2+3";.,(`c;`button)));.\"c.b..c\"','`button'),
('96 dictionary roundtrip','d:.((`a;1 2 3);(`b;"text";.,(`c;`button)));d~.(. d)','1'),
('97 typed empty match','(()~!0;"a"~, "a")','0 0'),
('104 symbolic attribute','~`a','`a.'),
('107 unique chars','?"raccoon"','"racon"'),
('107 unique nested','?(9 2 3;4 5;9 2 3;6 7 8;4 5;9 2 3)','(9 2 3;4 5;6 7 8)'),
('110 negative modulus','5!-3','-1'),
('110 vector modulus','-3 4 -17!-4','-3 0 -1'),
('110 rotations','(5!"abcdefgh";21!"abcdefgh";-5!"abcdefgh")','("fghabcde";"fghabcde";"defghabc")'),
('113 irregular shape','^(("aby";"cd";"ef");("gh";"i";"kl1");("mn";"opz";"qr");("st";"uv";"w"))','4 3'),
('114 cyclic take','8#4 5 6 7 8 9','4 5 6 7 8 9 4 5'),
('114 negative cyclic take','-13#4 5 6 7 8 9','9 4 5 6 7 8 9 4 5 6 7 8 9'),
('115 inferred middle axis','2 -1 3#"abcdefghijkl"','(("abc";"def");("ghi";"jkl"))'),
('115 zero shape','^2 3 4 0 7 8#"abc"','2 3 4 0'),
('118 execute order','."2+3*4"','14'),
('120 where counts','&3 0 4','0 0 0 2 2 2 2'),
('122 each enum','!:\'6 4 5','(0 1 2 3 4 5;0 1 2 3;0 1 2 3 4)'),
('122 each reduction',"+/'!:'6 4 5",'15 6 10'),
('123 each join', '''"abc",'"def"''','("ad";"be";"cf")'),
('125 each left',r'2 3 4,\:5 6 7','(2 5 6 7;3 5 6 7;4 5 6 7)'),
('127 each pair',"-':1 4 9 14 25 36",'3 5 5 11 11'),
('128 each right',r'2 3 4,/:5 6 7','(2 3 4 5;2 3 4 6;2 3 4 7)'),
('130 seeded fold','10+/1 2 3','16'),
('131 unseeded atom fold','+/1','1'),
('133 multivalent fold','{x+y*z}/[0;1 2 3;10 20 30]','140'),
('136 convergence flatten',',//("a";(1 2;`bc;("xyz";2.35)))','("a";1;2;`bc;"x";"y";"z";2.35)'),
('137 scan',r'+\1 3 5 7','1 4 9 16'),
('139 convergence scan',r'f:{:[x!2;x;_ x%2]};f\12','12 6 3'),
('139 counted scan',r'f:{:[x!2;x;_ x%2]};4 f\640640','640640 320320 160160 80080 40040'),
('140 conditional scan',r'f:{:[x!2;x;_ x%2]};b:{x>100000};b f\640640','640640 320320 160160 80080'),
('143 monadic assignment','b:3 2#!6;r:b+:;(b;r)','((0 2 4;1 3 5);(0 2 4;1 3 5))'),
('145 indexed assignment result','a:(1 2 3;3 4 5);r:a[1 0;0 2]+:100;(a;r)','((101 2 103;103 4 105);(103 105;101 103))'),
('146 projection with hole','f:{x+y+z};g:f[1;;3];(g[2];g[4])','6 8'),
('146 partial application','f:{x+y+z};h:f[1];h[2;3]','6'),
('147 trailing omitted projection','f:{x+y+z};e:f[;2];e[1;3]','6'),
('151 item amendment result','a:1 2 3 4;r:a[0 2]+:100;(a;r)','(101 2 103 4;101 103)'),
('155 explicit args','interest:{[p;r;t]p*r*t};interest[100;0.075;1]','7.5'),
('156 nilad result','f:{a:10;b:20;a+b};g:{a:10;b:20;a+b;};(f[];_n~g[])','30 1'),
('156 projected each',"f:{[a;b;c;d]a+b+c+d};f[10;;100;]'[1 2;3 4]",'114 116'),
('157 bound noun snapshot','A:3;f:A+;A:6;(f 5;(A+)5)','8 11'),
('158 captured local snapshot','f:{b:3;g:{b};b:4;g[]};f[]','3'),
('167 lazy conditional','f:{:[x;1;0%0]};f[1]','1'),
('168 do','i:0;do[5;i+:1];i','5'),
('169 if','a:10;if[3<4;a:20];if[3>4;a:0];a','20'),
('170 while','i:0;while[5>i;i+:1];i','5'),
('209 delete indices','"abcdefghi" _di 3 1 5','"aceghi"'),
('210 delete values','3 5 1 7 _dvl 1 5','3 7'),
('213 character conversion','_ic _ci -1 0 256 257','255 0 0 1'),
('214 date roundtrip','_dj _jd 20000229','20000229'),
('215 least squares','w:1 2 3.0 _lsq (1 1 1.0;1 2 4.0);&/1e-10>_abs w-0.5 0.6428571428571429','1'),
('218 dot product','2 3 4 _dot 9 8 -2','34'),
('218 matrix product','(2 3 4;1 2 3;0 2 1) _mul (1 2;5 -2;3 4)','(29 14;20 10;13 0)'),
('219 list membership','5 9 _lin 3 5 1 7','1 0'),
('220 mixed radix','24 60 60 _sv 1 3 25','3805'),
('222 wildcard match','("a.c";"foo.h";"bc") _sm "*.[ch]"','1 1 0'),
('223 nonoverlap search','"Mississippi" _ss "issi"',',1'),
('223 word search','"Extract 15 words out of 1015." _ss `"15"',',8'),
('225 replacement substring','_ssr["Adam had a pear";"a";"the"]','"Adthem hthed the pether"'),
('225 replacement word','_ssr["Adam had a pear";`a;"the"]','"Adam had the pear"'),
('226 expand scalar','24 60 60 _vs 3805','1 3 25'),
]
CASES += [
('25 bracket right to left','f:{x,y,z};a:10;f[a+5;a:20;a-5]','25 20 5'),
('36 recursive depth',"depth:{:[@x;0;1+|/depth' x]};(depth 10;depth 10 20;depth (10 20;30))",'0 1 2'),
('45 trigger direct spec','x:0;v:0;x..t:"v:x";x:42;v','42'),
('35-36 dependency overwrite','b:10 20 30;c:100;v..d:"b+c";u:v;v[2]:1000;w:v;b[1]:25;(u;w;v)','(110 120 130;110 120 1000;110 125 130)'),
('59 trapped success float','.[%;(3.0;4);:]','(0;0.75)'),
('59 trapped length','@[.:;"1 2+3 4 5";:]','(1;"length")'),
('64 trapped cut order','@[.:;"2 1_!6";:]','(1;"domain")'),
('86 trapped out of bounds','@[.:;"(1 2)@2";:]','(1;"index")'),
('78 inverse exponential','1e-6>_abs ((_exp)?2)-_log 2','1'),
('108 reciprocal','%2 1 0','0.5 1.0 0i'),
('115 inferred unit dimension','^2 -1 3#"abcdef"','2 1 3'),
('125 each-left membership',r'4 3 _in\:1 7 2 4 6 3','1 1'),
('128 each-right find','1 7 2 4 6 10 3?/:4 3','3 6'),
('132 empty reduction identities','(+/!0;*/!0;|/!0;&/!0)','0 1 0 1'),
('135 fixed point fold','f:{:[x!2;x;_ x%2]};f/640640','5005'),
('138 multivalent scan',r'{x+y*z}\[0;1 2 3;10 20 30]','0 10 50 140'),
('145 warm nested amendment', 'f:{a:x;r:a[1 0;0 2]+:100;(a;r)};m:(1 2 3;3 4 5);p:f[m];q:f[m];(p;q;m)', '(((101 2 103;103 4 105);(103 105;101 103));((101 2 103;103 4 105);(103 105;101 103));(1 2 3;3 4 5))'),
('158 warm local snapshot','f:{b:3;g:{b};b:4;g[]};(f[];f[])','3 3'),
('167 type error conditional','@[.:;"if[1.0;1]";:]','(1;"type")'),
('168-170 warm controls','f:{i:0;do[x;i+:1];while[i<3;i+:1];if[i>4;:i*2];i};(f[0];f[5];f[2])','3 10 3'),
('177-178 text roundtrip','"k2-text.txt" 0:("abc ";" de";"");0:"k2-text.txt"','("abc ";" de";"")'),
('181 native mapped read','x:(1 2;"a";`b);`k2map 1:x;x~1:`k2map','1'),
('184 native copy read','x:(1 2;"a";`b);`k2copy 1:x;x~2:`k2copy','1'),
('190 primitive type codes',"{4:x}'(1;3.0;\"a\";`b;1 2;1 2.0;\"ab\";`a`b;(1;\"a\");.((`a;1);(`b;2));_n;{x})",'1 2 3 4 -1 -2 -3 -4 0 5 6 7'),
('193 executable form roundtrip','x:(1 2;"abc";`b);x~. 5:x','1'),
('205 self recursion','f:{:[x>1;x*_f[x-1];1]};(f[4];f[5])','24 120'),
('207 lower bound search','1 3 5 _binl 0 1 2 3 4 5 6','0 0 1 1 2 2 3'),
('214 epoch','_dj 0','20350101'),
('218 inverse matrix','a:(2 3 4;1 2 3;0 2 1);&/,//1e-10>_abs (a _mul _inv a)-3 3#1 0 0 0 1 0 0 0 1','1'),
]
CASES += [
    ('162 formula self-specification', 'a:1;a..d:"a:5;7";a', '7'),
    ('164 no trigger on dependency result', 'a:1;b..d:"a+1";b;v:0;b..t:"v+:b";a:2;b;v', '0'),
    ('164 self-trigger suppression', 'a:1;a..t:"a:3";a:2;a', '3'),
]

# K2 malformed dimension cases and checked construction extensions.
CASES += [
    ('116 repeated inferred dimension', '@[.:;"2 -1 -1#1 2";:]', '(1;"domain")'),
    ('116 invalid negative dimension', '@[.:;"2 -2 3#1 2";:]', '(1;"domain")'),
    ('116 indivisible extent', '@[.:;"2 -1#1 2 3";:]', '(1;"length")'),
    ('116 ambiguous inferred extent', '@[.:;"0 -1#1";:]', '(1;"length")'),
    ('116 inferred empty extent', '^2 -1#!0', '2 0'),
    ('116 null dimension', '@[.:;"2 0N#1";:]', '(1;"domain")'),
    ('116 null scalar take', '@[.:;"0N#1";:]', '(1;"domain")'),
    ('116 overflow before allocation', '@[.:;"50000000 50000000 50000000#1";:]', '(1;"limit")'),
    ('116 overflow in inferred product', '@[.:;"50000000 50000000 -1#1";:]', '(1;"length")'),
    ('116 zero short-circuit shape', '^0 50000000 50000000 50000000#1', ',0'),
    ('116 depth bound', '@[.:;"(129#1)#1";:]', '(1;"limit")'),
    ('116 atom inference', '^ -1 1# .((`a;1);(`b;2))', '1 1'),
    ('116 warm reshape validation', 'f:{x#y};p:f[2 -1;!4];q:f[2 -1;!6];(^p;^q)', '(2 2;2 3)'),
]

# Explicit Kona adaptations (not claims that the K2 expressions agree).
ADAPTATIONS = [
('62 floating division','1e-12>_abs (5%3.0)-1.6666666666666667','1'),
('74 suffix of formatted atom','-2# $2.345','"45"'),
('226 column layout','+(10 _vs 1995 1996 1997)','(1 1 1;9 9 9;9 9 9;5 6 7)'),
]


def run(exe, source, legacy):
    env = dict(os.environ)
    env.pop("KONA_NO_IR", None)
    if legacy:
        env["KONA_NO_IR"] = "1"
    # Each invocation gets its own namespace AND files. In particular a
    # successful modern file-writing case cannot mask a failed legacy write.
    with tempfile.TemporaryDirectory(prefix="kona-k2-") as cwd:
        p = subprocess.run([exe, "-q", "-x", source], env=env, cwd=cwd,
                           stdin=subprocess.DEVNULL, capture_output=True,
                           timeout=15)
    if p.returncode or p.stderr:
        raise ValueError(f"status {p.returncode}; stdout={p.stdout!r}; stderr={p.stderr!r}")
    if not p.stdout.strip():
        raise ValueError("unexpected empty output (possible evaluation error)")
    return p.stdout


def check(exe, cases, name):
    failed = 0
    for label, source, expected in cases:
        try:
            want = run(exe, expected, True)
        except (ValueError, subprocess.TimeoutExpired) as e:
            failed += 1
            print(f"FAIL {label}: invalid expected value {expected!r}: {e}", file=sys.stderr)
            continue
        errors = []
        for legacy in (False, True):
            mode = "words" if legacy else "default"
            try:
                actual = run(exe, source, legacy)
                if actual != want:
                    errors.append(f"{mode}: got {actual!r}, expected {want!r}")
            except (ValueError, subprocess.TimeoutExpired) as e:
                errors.append(f"{mode}: {e}")
        if errors:
            failed += 1
            print(f"FAIL {label}: {source}\n  " + "\n  ".join(errors), file=sys.stderr)
    print(f"K2 {name}: {len(cases)-failed}/{len(cases)} passed in both default and KONA_NO_IR=1 modes")
    return failed


def main():
    exe = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "./k")
    failures = check(exe, CASES, "reference semantics")
    failures += check(exe, ADAPTATIONS, "explicit Kona adaptations")
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
