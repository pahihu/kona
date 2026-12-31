#!/usr/bin/env python3
"""Exercise the notebook without a display and use isolated temporary files."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe = str(Path(sys.argv[1]).resolve())
for word in (False, True):
    env = os.environ.copy()
    if word:
        env["KONA_NO_IR"] = "1"
    else:
        env.pop("KONA_NO_IR", None)
    subprocess.run([exe, "--gui-self-test"], env=env, check=True)
    with tempfile.TemporaryDirectory() as temp:
        path = str(Path(temp) / "notebook")
        subprocess.run([exe, "--gui-notebook-file-test", path], env=env, check=True)
    print("Notebook:", "word" if word else "default", "PASS")
