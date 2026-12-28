#!/usr/bin/env python3
"""Compare the compiled and interpreted paths, optionally time repeated calls."""
import os
import random
import statistics
import subprocess
import sys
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
        ("Conditional locals", "f:{:[x<50000;a:x+1;a:x-1];a};+/f'!100000"),
    ]
    print("case,interpreted_s,compiled_s,speedup,result")
    for name, expression in cases:
        measurements = {False: [], True: []}
        result = None
        for _ in range(5):
            for compiled in (False, True):
                output, elapsed = run(expression, compiled)
                if result is None:
                    result = output
                assert output == result, (expression, output, result)
                measurements[compiled].append(elapsed)
        a, b = (statistics.median(measurements[mode]) for mode in (False, True))
        print(f"{name},{a:.6f},{b:.6f},{a/b:.2f},{result[0].decode().strip()}")


if __name__ == "__main__":
    test()
    if "--bench" in sys.argv[2:]:
        bench()
