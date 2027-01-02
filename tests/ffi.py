#!/usr/bin/env python3
"""Compile an external C module against the shared interpreter, then call it in K."""
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile
from compat import check

ROOT = Path(__file__).resolve().parents[1]
exe = str(Path(sys.argv[1]).resolve())
cc = shlex.split(sys.argv[2])
suffix = sys.argv[3]
if suffix not in ('so', 'dylib'):
    print('FFI external module fixture: skipped (requires POSIX shared library toolchain)')
    sys.exit(0)
# Link against the SAME libkona instance as k_dyn; no duplicate runtime.
with tempfile.TemporaryDirectory(prefix='kona-ffi-') as td:
    src = Path(td)/'fixture.c'
    dll = Path(td)/('fixture.'+suffix)
    src.write_text('''#include "kona.h"
K plus2(K a,K b){if(a->t!=1 || b->t!=1)return kerr("type");return gi(Ki(a)+Ki(b));}
K square(K a){return ksk("{x*x}",a);}
''')
    mode = ['-dynamiclib'] if suffix == 'dylib' else ['-shared', '-fPIC']
    subprocess.run([*cc,*mode,'-I'+str(ROOT/'src'),str(src),'-L'+str(ROOT),'-lkona',
                    '-Wl,-rpath,'+str(ROOT),'-o',str(dll)],check=True)
    prefix='f:'+json.dumps(dll.as_posix())+' 2:(`plus2;2);'
    cases=[('native call',prefix+'f[20;22]','42'),
           ('native projection',prefix+'p:f[10;];(p[32];p[2])','42 12'),
           ('nested native call',prefix+'g:'+json.dumps(dll.as_posix())+' 2:(`square;1);g f[2;3]','25'),
           ('native error',prefix+'@[f[1;];`a;:]','(1;"type")')]
    sys.exit(bool(check(exe,cases,'Shared FFI')))
