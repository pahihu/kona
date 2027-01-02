"""Common process and exact-value checks for the K2/K3 compatibility gates."""
import os
import re
import subprocess
import sys
import tempfile


def environment(legacy):
    env = dict(os.environ)
    env.pop("KINIT", None)
    env.pop("KONA_NO_IR", None)
    if legacy:
        env["KONA_NO_IR"] = "1"
    return env


def run_process(exe, args, legacy, cwd):
    p = subprocess.run([exe, "-q", *args], env=environment(legacy),
                       cwd=cwd, stdin=subprocess.DEVNULL,
                       capture_output=True, timeout=15)
    if p.returncode or p.stderr:
        raise ValueError(f"status {p.returncode}; stdout={p.stdout!r}; stderr={p.stderr!r}")
    return p.stdout


def run_raw(exe, source, legacy):
    # Isolate all three executions (oracle, IR-enabled, words), including
    # their files. A write in one mode must not mask a missing write in another.
    with tempfile.TemporaryDirectory(prefix="kona-compat-") as cwd:
        return run_process(exe, ["-x", source], legacy, cwd)


def require_value(output):
    # -x may print nothing or a parser diagnostic and still exit zero.
    # Do NOT reject the word "error" inside a legitimate K string/symbol,
    # including a trapped diagnostic returned as ordinary data.
    if not output.strip() or re.search(rb"(?m)^[a-z][a-z ]* error\r?$", output):
        raise ValueError(f"missing value or untrapped diagnostic: {output!r}")
    return output


def run(exe, source, legacy):
    return require_value(run_raw(exe, source, legacy))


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
    print(f"{name}: {len(cases)-failed}/{len(cases)} passed in both default and KONA_NO_IR=1 modes")
    return failed
