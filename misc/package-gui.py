#!/usr/bin/env python3
"""Stage and archive a native kgui build; no effect on the headless k target."""
import argparse
import os
from pathlib import Path
import platform
import plistlib
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
APP = "Kona.app"


def host_platform():
    name = platform.system().lower()
    if name == "darwin":
        return "macos"
    if name == "linux":
        return "linux"
    if name == "windows" or name.startswith(("mingw", "msys", "cygwin")):
        return "windows"
    raise ValueError(f"Unsupported packaging host: {name}")


def architecture():
    name = platform.machine().lower()
    name = {"amd64": "x86_64", "aarch64": "arm64", "i686": "x86"}.get(name, name)
    if not re.fullmatch(r"[a-z0-9_]+", name):
        raise ValueError(f"Unsupported architecture name: {name}")
    return name


def native_check(binary, system):
    """Reject unresolved/native-external dependencies before archiving.
    Windows/macOS packages deliberately use static FLTK, no DLL/dylib copying.
    Linux relies on the target distribution's installed FLTK and X11 libraries.
    """
    if system == "linux":
        with binary.open("rb") as f:
            if f.read(4) != b"\x7fELF":
                raise ValueError("Expected a native Linux ELF binary")
        result = subprocess.run(["ldd", str(binary)], capture_output=True, text=True)
        diagnostics = result.stdout + result.stderr
        if "not found" in diagnostics or (result.returncode and
                "not a dynamic executable" not in diagnostics):
            raise ValueError("Unresolved Linux dependencies: " + diagnostics)
        return "libfltk" not in result.stdout
    elif system == "macos":
        linked = subprocess.check_output(["otool", "-L", str(binary)], text=True)
        dependencies = [line.strip().split(" (", 1)[0] for line in linked.splitlines()
                        if line.startswith("\t")]
        external = [p for p in dependencies
                    if not p.startswith(("/usr/lib/", "/System/Library/"))]
        if external:
            raise ValueError("Use the static FLTK target; external dylibs: " + ", ".join(external))
        return True
    else:
        with binary.open("rb") as f:
            if f.read(2) != b"MZ":
                raise ValueError("Expected a native Windows PE binary")
        linked = subprocess.check_output(["objdump", "-p", str(binary)], text=True)
        root = os.environ.get("SYSTEMROOT") or os.environ.get("SystemRoot")
        if not root:
            raise ValueError("SYSTEMROOT is required to validate Windows imports")
        if not Path(root).is_dir() and shutil.which("cygpath"):
            root = subprocess.check_output(["cygpath", "-u", root], text=True).strip()
        paths = [Path(root) / "System32", Path(root) / "SysWOW64"]
        if not paths[0].is_dir():
            raise ValueError("Cannot locate Windows system DLL directory")
        system_dlls = {p.name.lower() for d in paths if d.is_dir() for p in d.iterdir()}
        external = []
        for dll in re.findall(r"DLL Name:\s*(\S+)", linked, re.I):
            name = dll.lower()
            if name in ("msys-2.0.dll", "cygwin1.dll") or not (
                    name in system_dlls or name.startswith(("api-ms-win-", "ext-ms-win-"))):
                external.append(dll)
        if external:
            raise ValueError("Link FLTK/MinGW runtimes statically; external DLLs: " + ", ".join(external))
        return True


def examples(directory):
    directory.mkdir(parents=True, exist_ok=True)
    for p in sorted((ROOT / "misc").glob("gui-*.k")):
        shutil.copy2(p, directory / p.name)


def docs(directory, fltk_license):
    directory.mkdir(parents=True, exist_ok=True)
    for source in (ROOT / "doc/GUI.md", ROOT / "LICENSE"):
        shutil.copy2(source, directory / source.name)
    if fltk_license:
        shutil.copy2(fltk_license, directory / "FLTK-COPYING.txt")
    (directory / "README-package.txt").write_text(
        "Kona desktop uses FLTK (https://www.fltk.org/).\n"
        "See GUI.md and the bundled examples for use.\n"
        "IPC is disabled by default; enable -i only on a trusted network.\n"
        "This is a native build, not a cross-platform binary.\n", encoding="utf-8")


def stage(parent, system, arch, binary, fltk_license=None):
    """Return the directory to archive. Layout creation is separately testable."""
    if system not in ("linux", "macos", "windows"):
        raise ValueError("Unsupported package platform")
    if system != "linux" and not fltk_license:
        raise ValueError("Set FLTK_LICENSE to FLTK's COPYING file for a redistributed static build")
    if system == "macos":
        root = parent / APP
        contents = root / "Contents"
        executables = contents / "MacOS"
        resources = contents / "Resources"
        executables.mkdir(parents=True)
        dest = executables / "kgui"
        docs(resources, fltk_license)
        examples(resources / "examples")
        with (contents / "Info.plist").open("wb") as f:
            plistlib.dump({
                "CFBundleExecutable": "kgui",
                "CFBundleIdentifier": "org.kona.kgui",
                "CFBundleName": "Kona",
                "CFBundleDisplayName": "Kona",
                "CFBundlePackageType": "APPL",
                "CFBundleVersion": "1",
                "NSHighResolutionCapable": True,
            }, f)
    else:
        root = parent / f"kona-gui-{system}-{arch}"
        if system == "windows":
            root.mkdir()
            dest = root / "kgui.exe"
            docs(root / "doc", fltk_license)
            examples(root / "examples")
        else:
            (root / "bin").mkdir(parents=True)
            dest = root / "bin" / "kgui"
            desktop = root / "share" / "applications"
            desktop.mkdir(parents=True)
            shutil.copy2(ROOT / "misc" / "org.kona.kgui.desktop", desktop)
            docs(root / "share" / "doc" / "kona", fltk_license)
            examples(root / "share" / "kona" / "examples")
    shutil.copy2(binary, dest)
    dest.chmod(dest.stat().st_mode | 0o111)
    return root


def archive(root, destination, system):
    if system == "linux":
        with tarfile.open(destination, "w:gz") as out:
            out.add(root, arcname=root.name)
    else:
        with zipfile.ZipFile(destination, "w", zipfile.ZIP_DEFLATED) as out:
            for p in sorted(root.rglob("*")):
                if p.is_file():
                    out.write(p, p.relative_to(root.parent))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", required=True, type=Path)
    parser.add_argument("--output", default=Path("dist"), type=Path)
    parser.add_argument("--fltk-license", type=Path)
    args = parser.parse_args()
    system, arch = host_platform(), architecture()
    binary = args.binary.resolve(strict=True)
    license_path = args.fltk_license
    if license_path:
        license_path = license_path.resolve(strict=True)
    if system != "linux" and not license_path:
        parser.error("Set FLTK_LICENSE to the FLTK COPYING file (required for static redistribution)")
    if native_check(binary, system) and not license_path:
        parser.error("Set FLTK_LICENSE to the FLTK COPYING file for a static FLTK package")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    suffix = ".tar.gz" if system == "linux" else ".zip"
    name = f"kona-gui-{system}-{arch}{suffix}"
    with tempfile.TemporaryDirectory(prefix=".kona-gui-", dir=output) as temp:
        temp = Path(temp)
        root = stage(temp, system, arch, binary, license_path)
        if system == "macos":
            # Local ad-hoc signature, not notarization or distribution signing.
            subprocess.run(["codesign", "--force", "--sign", "-", str(root)], check=True)
            subprocess.run(["codesign", "--verify", "--strict", str(root)], check=True)
        packaged = temp / name
        archive(root, packaged, system)
        os.replace(packaged, output / name)
    print(output / name)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as err:
        sys.exit(f"package-gui: {err}")
