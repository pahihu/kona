#!/usr/bin/env python3
"""Validate all staging and archive layouts without claiming foreign binaries."""
import importlib.util
import os
import pathlib
import plistlib
import stat
import tarfile
import tempfile
import zipfile

root = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("package_gui", root / "misc/package-gui.py")
pkg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pkg)

with tempfile.TemporaryDirectory() as td:
    tmp = pathlib.Path(td)
    binary = tmp / "fixture"
    binary.write_bytes(b"fixture binary")
    license_file = tmp / "COPYING"
    license_file.write_text("fixture license")
    for system in ("linux", "macos", "windows"):
        parent = tmp / system
        parent.mkdir()
        stage = pkg.stage(parent, system, "x86_64", binary, license_file)
        if system == "macos":
            base = stage / "Contents"
            plist = plistlib.loads((base / "Info.plist").read_bytes())
            assert plist["CFBundleExecutable"] == "kgui"
            assert plist["CFBundlePackageType"] == "APPL"
            executable = base / "MacOS/kgui"
            examples = base / "Resources/examples"
            docs = base / "Resources"
        elif system == "windows":
            executable = stage / "kgui.exe"
            examples = stage / "examples"
            docs = stage / "doc"
        else:
            executable = stage / "bin/kgui"
            examples = stage / "share/kona/examples"
            docs = stage / "share/doc/kona"
            assert "Exec=kgui" in (stage / "share/applications/org.kona.kgui.desktop").read_text()
        assert executable.read_bytes() == binary.read_bytes()
        if os.name!="nt":
            assert executable.stat().st_mode & stat.S_IXUSR
        assert (docs / "GUI.md").read_bytes() == (root / "doc/GUI.md").read_bytes()
        assert (docs / "LICENSE").is_file() and (docs / "FLTK-COPYING.txt").is_file()
        assert (examples / "gui-plot-demo.k").read_bytes() == (root / "misc/gui-plot-demo.k").read_bytes()
        archive = tmp / (system + (".tar.gz" if system == "linux" else ".zip"))
        pkg.archive(stage, archive, system)
        name = executable.relative_to(parent).as_posix()
        if system == "linux":
            with tarfile.open(archive, "r:gz") as f:
                assert f.extractfile(name).read() == binary.read_bytes()
                if os.name!="nt":
                    assert f.getmember(name).mode & stat.S_IXUSR
        else:
            with zipfile.ZipFile(archive) as f:
                assert f.read(name) == binary.read_bytes()
                if system == "macos" and os.name!="nt":
                    assert (f.getinfo(name).external_attr >> 16) & stat.S_IXUSR
        print(f"{system} packaging layout: PASS (fixture)")
    try:
        pkg.stage(tmp, "macos", "arm64", binary)
    except ValueError:
        pass
    else:
        raise AssertionError("static package must require FLTK license")
