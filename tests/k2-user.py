#!/usr/bin/env python3
"""Language examples from the K2 User Manual (1998), printed page numbers.

Use independently specified values, not captured Kona output. Cases use
small variations and combine related examples to test the same semantics.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from compat import check, environment, run

CASES = [
    ('6 list expression', '(2+3;4-1;6*5)', '5 3 30'),
    ('12-13 arithmetic and char relations', '(5+12-4;27+5* -3;"s"<"h";"s">"h";~0)', '13 12 0 1 1'),
    ('14-16 literal vector types', '(4:1 -3e0 6 7 2;4:(1.5;2;5e1);4:(1.5;2.0;5e1);4:(`a;`bb;`ccc))', '-2 0 -2 -4'),
    ('15 nil list item', '(761;"a";`sym;;123.82)', '(761;"a";`sym;_n;123.82)'),
    ('17-18 recursive addition', '(3 4 8;4;2 7)+(10;30 20 50 40;200 300)', '(13 14 18;34 24 54 44;202 307)'),
    ('19 min max boolean', '(0 0 1 1|0 1 0 1;0 0 1 1&0 1 0 1;5 -4|2 7;5 -4&2 7)', '(0 1 1 1;0 0 0 1;5 7;2 -4)'),
    ('20 floor rounding', '(_ 2.5 7 0 -2.5 -7;_ 0.5+2 2.1 2.2 2.3 2.4 2.5 2.6 2.7 2.8 2.9)', '(2 7 0 -3 -7;2 2 2 2 2 3 3 3 3 3)'),
    ('20-22 join and enlist', '(,"abcd"),(,`s`t),,1 3 2', '("abcd";`s`t;1 3 2)'),
    ('23 nested index', '"abcdefghijk"[(0 1;10;(6 2 6 7;8 3 4))]', '("ab";"k";("gcgh";"ide"))'),
    ('23-24 heterogeneous indexing', '(1 2 3;`a`v`sde`j;"wor")[(1 0;2 2)]', '((`a`v`sde`j;1 2 3);("wor";"wor"))'),
    ('24 nested repeated replacements', 'x:"abcdefghijk";x[2]:"C";x[0 10 4]:"AKE";x[(0 1;2 0)]:("X";"YZ");x', '"ZXYdEfghijK"'),
    ('25 amend changes types', 'x:"ZXYdEfghijK";x[(1;8 3)]:("0123";(`a`bc;9 2.3 8));x', '("Z";"0123";"Y";9 2.3 8;"E";"f";"g";"h";`a`bc;"j";"K")'),
    ('26 where selection', 'nl:1 47 -34.6 67.021 0 -2;nl[&nl>10]', '47 67.021'),
    ('26-27 long right scope', 'x:3;(1-2*x+4*x^2;(1-2*x)+4*x^2)', '-77.0 31.0'),
    ('38-39 cross-section', 'o:("abcdef";"ABCDEFGH";"0123456789");(o[1;3];o[1;6 3];o[1 2;6 3];o[;3];o[2;])', '("D";"GD";("GD";"63");"dD3";"0123456789")'),
    ('39 index versus path', 'o:("abcdef";"ABCDEFGH";"0123456789");(o[(1 2;2 0)];o[1 2;2 0])', '((("ABCDEFGH";"0123456789");("0123456789";"abcdef"));("CA";"20"))'),
    ('40 repeated deep replacement', 'm:(1 4 -2;(`x`yz`q_r;"a");2.3);m[1;0;2 1 2]:("two";("one";1);"TWO");m[1;0]', '(`x;("one";1);"TWO")'),
    ('41 dictionary cross-section', 'p:.((`a;1 3 5 7);(`b;"abcdefgh");(`c;`x`y`z));p[`b`a;3 0 1]', '("dab";7 1 3)'),
    ('41 dictionary indexed replacement', 'p:.((`a;1 3 5 7);(`b;"abcdefgh"));p[`a;3 0 1]:70 10 20;p[`a]', '10 20 5 70'),
    ('42-43 whole dictionary values', 'p:.((`a;1 3 5 7);(`b;"abcdefgh");(`c;`x`y`z));q:p;q[]:("xw$3";`a`bb;1 2.4 -4 6);(!q;q[];p[])', '(`a`b`c;("xw$3";`a`bb;1 2.4 -4 6);(1 3 5 7;"abcdefgh";`x`y`z))'),
    ('43 scalar replacement dictionary', 'a:.((`x;1);(`y;2));a[]:7;(!a;a[])', '(`x`y;7 7)'),
    ('44 nested attributes', 'a:1;a..metadata:2;a..metadata..unit:`kg;a..metadata..unit', '`kg'),
    ('48 chained attributes', 'a:1;b:2;c:3;a..c:b..c:c..c:`button;(a..c;b..c;c..c)', '`button`button`button'),
    ('53-55 atom count shape', '(@ "a";@ "";@ "abc";# "a";# ,"a";# "abc";#();#!0;#0#`)', '1 0 0 1 1 3 0 0 0'),
    ('54 mixed rectangular and ragged', '(^ (1 2 3 4;"abcd";`w`x`y`z);^ (1 2 3 4;"abc";`w`x`y`z))', '(3 4;,3)'),
    ('55 typed empty where shape', '(&10<1 -12 5 6;^();^3;^`shape)', '(!0;,0;!0;!0)'),
    ('56 cyclic reshape', '3 4#1 -3 4', '(1 -3 4 1;-3 4 1 -3;4 1 -3 4)'),
    ('56 reshape characters', '3 4#"abcdefghijklmnopqrs"', '("abcd";"efgh";"ijkl")'),
    ('57 enumerate and index', '(!10)[!10]', '0 1 2 3 4 5 6 7 8 9'),
    ('57-58 match versus atomic equal', '(1 2 3~`a`b;1 2 3.0~1 2.0 3;1 2 3~1 2.0 3;1 2 3=1 2.0 3;()~!0;(!0)~0#0.0)', '(0;1;0;1 1 1;0;0)'),
    ('58 find duplicate and absent', '(`a`xx`r_q?`xx;1 -4 3 5 2 3?3;("abc";"defg";1 2.3 4)?1 2.3 4;1 3 -4 5 2 3?7)', '1 2 2 6'),
    ('59 grade characters', '(<"asedg";>"asedg")', '(0 3 2 4 1;1 4 2 3 0)'),
    ('60 reorder dictionary columns', 't:.((`name;`bob`amy`zoe);(`balance;3.5 1.0 9.0));i:>t[`balance];t[]:t[;i];(!t;t[])', '(`name`balance;(`zoe`bob`amy;9.0 3.5 1.0))'),
    ('62 format atom and vector', '($234.37;$`axyz;$ -23012;$"a";$1 2 1;$!0)', '("234.37";"axyz";"-23012";,"a";(,"1";,"2";,"1");())'),
    ('62 integer format width', '8$(234.37;`axyz;-23012;"abd_3")', '("  234.37";"    axyz";"  -23012";"   abd_3")'),
    ('62 floating format width', '8.2$92.71542', '"   92.72"'),
    ('63 form mixed', '(0;0.0;`) $("123";"123.45";"Jones, Ann")', '(123;123.45;`"Jones, Ann")'),
    ('63-64 two sorting methods', 'c:("Jones";"Thomas";"Roe";"Layne";"Irwin";"Marshall";"Blackwell";"Rowan";"Rogers";"Crosley");(c[< -9$c];c[< `$c])', '2#,("Blackwell";"Crosley";"Irwin";"Jones";"Layne";"Marshall";"Roe";"Rogers";"Rowan";"Thomas")'),
    ('65-66 each right and left', 'master:("tom";"alice";"mike";"george";"mary");x:("mary";"bill";"mike");(master?x;master?/:x;x _in master;x _in\\:master)', '(5;4 5 2;0;1 0 1)'),
    ('67 take each mixed', '3 5 4 #\' (1 2;"abcd";`a`b`c`d`e`f)', '(1 2 1;"abcda";`a`b`c`d)'),
    ('67 count each', '#:\' ("tom";"alice";"mike";"george";"mary")', '3 5 4 6 4'),
    ('68 padding zero count', 'c:("Roe";"Blackwell";"Jones");n:9-#:\'c;pad:n#\'"*";c,\'pad', '("Roe******";"Blackwell";"Jones****")'),
    ('69 explicit padding function warm', 'p:{[nl;max;fill]n:max-#:\'nl;pad:n#\'fill;nl,\'pad};c:("Roe";"Jones";"Blackwell");(p[c;9;"*"];p[c;10;"-"])', '(("Roe******";"Jones****";"Blackwell");("Roe-------";"Jones-----";"Blackwell-"))'),
    ('70 concise padding warm', 'p:{x,\'(y-#:\'x)#\'z};c:("Roe";"Jones";"Blackwell");(p[c;9;"*"];p[c;10;"-"])', '(("Roe******";"Jones****";"Blackwell");("Roe-------";"Jones-----";"Blackwell-"))'),
    ('71 each with three args', '{x,(y-#x)#z}\'[("Roe";"Jones";"Blackwell");9;"-_*"]', '("Roe------";"Jones____";"Blackwell")'),
    ('71 named derived each', 'p:{x,(y-#x)#z}\';(p[("Roe";"Jones");6;"*"];p[("Roe";"Jones");6;"-_"])', '(("Roe***";"Jones*");("Roe---";"Jones_"))'),
    ('72 trailing separator returns nil', 'p:{[nl;max;fill]n:max-#:\'nl;pad:n#\'fill;nl,\'pad;};_n~p[("Roe";"Jones");6;"*"]', '1'),
    ('72-73 delete each over scan', 'v:1 3 9 -2 3 7 4 -2 3; (v _dv 3;v _dv/:3 -2;v _dv/3 -2;v _dv\\3 -2)', '(1 9 -2 7 4 -2;(1 9 -2 7 4 -2;1 3 9 3 7 4 3);1 9 7 4;(1 3 9 -2 3 7 4 -2 3;1 9 -2 7 4 -2;1 9 7 4))'),
    ('73-74 sums seeded unseeded', '(0+/1 3 5 7;0+\\1 3 5 7;+/1 3 5 7;+\\1 3 5 7)', '(16;0 1 4 9 16;16;1 4 9 16)'),
    ('75 greatest least', '(|/1 -2.3 5 10 -5 6;&/1 -2.3 5 10 -5 6;|/#:\'("Roe";"Blackwell";"Jones"))', '(10.0;-5.0;9)'),
    ('76 some and all', '(|/10<1 -12 5 6;&/10<1 -12 5 6;|/0<1 -12 5 6;&/0<1 -12 5 6)', '0 0 1 0'),
    ('7 type error', '@[.:;"\\\"a\\\"+\\\"c\\\"";:]', '(1;"type")'),
    ('8 index error', '@[.:;"\\\"abc\\\"[3]";:]', '(1;"index")'),
]

# K2 probes that differ in both engines and in the pre-IR interpreter.
# Keep the original manual oracle for auditability; these are not silently
# rewritten expected failures and do not belong to the passing K2 gate.
K2_DIFFERENCES = [
    ('43 scalar replacement of list items', 'a:1 2 3;a[]:7;a', '7 7 7'),
    ('45 attribute assignment', 'a:1;a..note:"old";b:a;b..note:"new";b.:a.;(a..note;b..note)', '("old";"old")'),
    ('61 string grade length then lexical', 'c:("Jones";"Thomas";"Roe";"Layne";"Irwin";"Marshall";"Blackwell";"Rowan";"Rogers";"Crosley");c[<c]', '("Roe";"Irwin";"Jones";"Layne";"Rowan";"Rogers";"Thomas";"Crosley";"Marshall";"Blackwell")'),
]

# The passing gate separately pins the established Kona result, without
# replacing the historical K2 oracle in --audit-differences.
DIALECT = [
    ('43 scalar whole-list replacement', 'a:1 2 3;b:a;a[]:7;(a;b;4:a)', '(7;1 2 3;1)'),
    ('61 lexical grade', K2_DIFFERENCES[2][1], '("Blackwell";"Crosley";"Irwin";"Jones";"Layne";"Marshall";"Roe";"Rogers";"Rowan";"Thomas")'),
    ('67 take-each partial application', """r:#'(2 3);({4:x}'r;r[0]["abc"];r[1]["xyz"])""", '(7 7;"ab";"xyz")'),
]

# Explicit workarounds that obtain the K2 result using Kona's semantics.
ADAPTATIONS = [
    ('43 scalar extension via explicit indices', 'a:1 2 3;a[!#a]:7;a', '7 7 7'),
    ('45 separately parsed attribute copy', 'a:1;a..note:"old";b:a;b..note:"new";."b.:a.";. "(a..note;b..note)"', '("old";"old")'),
    ('61 emulate length then lexical grade', 'c:("Jones";"Thomas";"Roe";"Layne";"Irwin";"Marshall";"Blackwell";"Rowan";"Rogers";"Crosley");d:c[<c];d[< #:\'d]', '("Roe";"Irwin";"Jones";"Layne";"Rowan";"Rogers";"Thomas";"Crosley";"Marshall";"Blackwell")'),
    ('75 maximum string length (manual omitted Each)', '|/#:\'("Roe";"Blackwell";"Jones")', '9'),
]

# Additional warm/retained-value probes for the same operations.
CASES += [
    ('24-25 warm nested type-changing amend', 'f:{a:x;a[(0 1;2 0)]:("X";"YZ");a};v:"abcdef";(f[v];f[v];v)', '("ZXYdef";"ZXYdef";"abcdef")'),
    ('39 warm cross-section with computed target', 'f:{x[y;z]};v:("abc";"def";"ghi");(f[v;0 2;1 0];f[v;1 2;2 1])', '(("ba";"hg");("fe";"ih"))'),
    ('60 preserve column attributes on whole-directory assignment', 't:.((`name;`bob`amy`zoe);(`balance;3.5 1.0 9.0));."t.balance..unit:`USD";i:>t[`balance];t[]:t[;i];(t[`balance];."t.balance..unit")', '(9.0 3.5 1.0;`USD)'),
    ('62 repeated format and integer vector', 'f:{$x};(f[1 2 1];f[-1 20 -1];f[!0])', '((,"1";,"2";,"1");("-1";"20";"-1");())'),
    ('63 warm mixed form', 'f:{x$y};(f[(0;0.0;`);("12";"3.5";"abc")];f[(0;0.0;`);("-2";"2.25";"def")])', '((12;3.5;`abc);(-2;2.25;`def))'),
]


def script_checks(exe):
    """Use actual source files to check directory restoration and native I/O."""
    for legacy in (False, True):
        with tempfile.TemporaryDirectory(prefix="kona-k2-user-") as td:
            script = Path(td) / "database.k"
            script.write_text(
                "\\d .server\n\\d customers\n"
                'name:("bob";"amy";"zoe")\nnumber:12 17 42\n'
                'balance:3.5 1.0 9.0\n\\d ^\n"customerDb" 1: customers\n',
                encoding="ascii")
            source = r'."\\l database";d:1:"customerDb";(d[;1];. ".server.customers[;1]")'
            proc = subprocess.run([exe, "-q", "-x", source], cwd=td,
                                  env=environment(legacy), capture_output=True,
                                  text=True, timeout=15)
            if proc.returncode or proc.stderr:
                raise AssertionError(proc)
            want = run(exe, '2#,("amy";17;1.0)', True).decode()
            if proc.stdout.replace("\r\n", "\n") != want.replace("\r\n", "\n"):
                raise AssertionError(proc)
            # Verify caller directory restoration separately: the command
            # prints the current name rather than returning a K value.
            proc = subprocess.run([exe, "-q", "-x", r'."\\d .caller";."\\l database";."\\d"'],
                                  cwd=td, env=environment(legacy),
                                  capture_output=True, text=True, timeout=15)
            if proc.returncode or proc.stderr or proc.stdout.splitlines() != [".caller", ""]:
                raise AssertionError(proc)
    print("K2 user manual script, directory and native database roundtrip: PASS")


def console_checks(exe):
    if os.name != "posix":
        print("K2 user manual console checks: skipped (POSIX only)")
        return
    import errno
    import pty
    import select
    import termios
    import time

    def console(lines, legacy):
        master, slave = pty.openpty()
        try:
            attrs = termios.tcgetattr(slave)
            attrs[3] &= ~termios.ECHO
            termios.tcsetattr(slave, termios.TCSANOW, attrs)
            with tempfile.TemporaryDirectory(prefix="kona-k2-console-") as cwd:
                child = subprocess.Popen([exe,"-q"], env=environment(legacy),
                                         cwd=cwd, stdin=slave, stdout=slave, stderr=slave)
                os.close(slave)
                slave = None
                try:
                    os.write(master, ("\n".join(lines + [chr(92)*2])+"\n").encode())
                    data = bytearray()
                    end = time.monotonic()+15
                    while time.monotonic()<end:
                        if select.select([master], [], [], 0.1)[0]:
                            try:
                                chunk=os.read(master,65536)
                            except OSError as e:
                                if e.errno==errno.EIO: break
                                raise
                            if not chunk: break
                            data.extend(chunk)
                        elif child.poll() is not None:
                            break
                    if child.wait(timeout=2) != 0:
                        raise AssertionError(data)
                    return data.decode().replace("\r\n","\n")
                finally:
                    if child.poll() is None:
                        child.kill()
                        child.wait()
        finally:
            if slave is not None: os.close(slave)
            os.close(master)

    def ordered(out, *parts):
        cursor=0
        for part in parts:
            i=out.find(part,cursor)
            if i < 0:
                raise AssertionError((part, out))
            cursor=i+len(part)

    def diagnostics(out, expected=()):
        actual = re.findall(r"\b[a-z]+ error\n", out)
        if actual != list(expected):
            raise AssertionError((actual, expected, out))

    for legacy in (False,True):
        out=console(['(1 2 3','"abcd")','"abcd','"', '(1 2 3','"ab','cd")',
                     'p:{[x]a:x+1','a*2}','p[3]','p:{[x]a:x+1','a*2','}','_n~p[3]'],
                    legacy)
        ordered(out,'>  (1 2 3\n "abcd")', '>  "abcd\\n"', '>  >>  (1 2 3\n "ab\\ncd")',
                '8\n','1\n')
        diagnostics(out)
        out=console(['a:1','a..note:"old"','b:a','b..note:"new"','b.:a.','(a..note;b..note)'],legacy)
        ordered(out,'("old"\n "old")')
        diagnostics(out)
        bs=chr(92)
        out=console([bs+'d .server',bs+'d customers','name:("bob";"amy";"zoe")',
                     'number:12 17 42','balance:3.5 1.0 9.0',bs+'v',
                     bs+'d ^',bs+'d',bs+'d .k','.server.customers[;1]'],legacy)
        ordered(out,'`name `number `balance', '.server\n', '("amy"\n 17\n 1.0)')
        diagnostics(out)
        out=console(['(1 2 3',bs,'2+3'],legacy)
        diagnostics(out)
        ordered(out,'>  ','5\n')
        # Historical p. 8 nested suspension, with the live outer continuation.
        out=console([bs+'e 1','4#3+"a"','"abc"[3]',bs,':100','2+3'],legacy)
        ordered(out,'type error','>  index error','>>  abort',
                '>  100 100 100 100\n','5\n')
        diagnostics(out, ('type error\n', 'index error\n'))
    print("K2 user manual multiline, attributes and live continuation: PASS")


if __name__ == "__main__":
    exe=os.path.abspath(sys.argv[1] if len(sys.argv)>1 else "./k")
    os.environ.pop("KINIT", None)
    if "--audit-differences" in sys.argv[2:]:
        sys.exit(bool(check(exe,K2_DIFFERENCES,"K2 user manual historical differences")))
    failures=check(exe,CASES,"K2 user manual value semantics")
    failures+=check(exe,ADAPTATIONS,"K2 user manual explicit adaptations")
    failures+=check(exe,DIALECT,"K2 user manual deliberate Kona behavior")
    script_checks(exe)
    console_checks(exe)
    sys.exit(bool(failures))
