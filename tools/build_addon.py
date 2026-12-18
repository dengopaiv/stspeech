"""Builds the NVDA add-on, and the GUI as one executable, from a clean build.

    python tools/build_addon.py [--no-gui] [--keep-build]

Steps, each of which stops the build if it fails:

1. Configures and builds build/x64 (Visual Studio, x64, Release) from scratch,
   so the library cannot be a stale one from another branch.  64-bit only:
   NVDA 2026.1 and later is 64-bit, and nothing here is built for 32-bit.
2. tools/test_api.py: the library against the program, byte for byte.
3. tools/test_gui.py: the GUI's structure and actions.
4. Assembles dist/stspeechAtari-<version>.nvda-addon:

       manifest.ini                  from nvda/manifest.ini
       LICENSE.txt                   the repository's MIT licence
       doc/en/readme.html            from nvda/doc/en/readme.md
       synthDrivers/stspeechAtari/   the driver, python/stspeech_api.py,
                                     python/stspeech_numbers.py and
                                     stspeech_api.dll

5. Unpacks that archive into an empty folder and runs tools/test_driver.py
   against the unpacked driver, so what is tested is what ships.
6. Unless --no-gui: PyInstaller builds dist/stspeech_gui.exe (one file, the
   library inside), which is then started from an empty folder with
   --self-test to show it runs with nothing of the build tree around it.

The add-on version is nvda/manifest.ini's; it is printed with the SHA-256.
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
BUILD = os.path.join(REPO, "build", "x64")
DIST = os.path.join(REPO, "dist")
LIB = os.path.join(BUILD, "Release", "stspeech_api.dll")


def run(*cmd, **kw):
    print("+ " + " ".join(cmd), flush=True)
    subprocess.run(cmd, check=True, **kw)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 16), b""):
            h.update(block)
    return h.hexdigest()


def manifest_version():
    with open(os.path.join(REPO, "nvda", "manifest.ini"), encoding="utf-8") as f:
        for line in f:
            key, _, value = line.partition("=")
            if key.strip() == "version":
                return value.strip()
    raise SystemExit("nvda/manifest.ini has no version")


def readme_html():
    import markdown
    with open(os.path.join(REPO, "nvda", "doc", "en", "readme.md"), encoding="utf-8") as f:
        body = markdown.markdown(f.read(), extensions=["tables"])
    return ("<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
            "<title>STSPEECH Atari ST (Ben Baker's port)</title>\n</head>\n<body>\n"
            + body + "\n</body>\n</html>\n")


def build_library(keep):
    if not keep and os.path.isdir(BUILD):
        shutil.rmtree(BUILD)
    run("cmake", "-S", REPO, "-B", BUILD, "-A", "x64")
    run("cmake", "--build", BUILD, "--config", "Release", "--parallel")
    if not os.path.isfile(LIB):
        raise SystemExit(f"{LIB} was not built")


def build_addon(version):
    os.makedirs(DIST, exist_ok=True)
    out = os.path.join(DIST, f"stspeechAtari-{version}.nvda-addon")
    files = {
        "manifest.ini": os.path.join(REPO, "nvda", "manifest.ini"),
        "LICENSE.txt": os.path.join(REPO, "LICENSE"),
        "synthDrivers/stspeechAtari/__init__.py":
            os.path.join(REPO, "nvda", "synthDrivers", "stspeechAtari", "__init__.py"),
        "synthDrivers/stspeechAtari/stspeech_api.py": os.path.join(REPO, "python", "stspeech_api.py"),
        "synthDrivers/stspeechAtari/stspeech_numbers.py":
            os.path.join(REPO, "python", "stspeech_numbers.py"),
        "synthDrivers/stspeechAtari/stspeech_api.dll": LIB,
    }
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for arc, src in files.items():
            z.write(src, arc)
        z.writestr("doc/en/readme.html", readme_html())
    return out


def test_addon(addon):
    """Unpack the archive and drive the driver in it."""
    with tempfile.TemporaryDirectory() as tmp:
        with zipfile.ZipFile(addon) as z:
            names = z.namelist()
            z.extractall(tmp)
        print("archive:", ", ".join(names))
        must = {"manifest.ini", "LICENSE.txt", "doc/en/readme.html",
                "synthDrivers/stspeechAtari/__init__.py",
                "synthDrivers/stspeechAtari/stspeech_api.dll"}
        missing = must - set(names)
        if missing:
            raise SystemExit(f"archive is missing {sorted(missing)}")
        # The driver test loads the DLL from the temporary folder; copy it so
        # the folder can still be deleted afterwards.
        work = tempfile.mkdtemp(prefix="stspeechAtari_check_")
        driver = os.path.join(work, "stspeechAtari")
        shutil.copytree(os.path.join(tmp, "synthDrivers", "stspeechAtari"), driver)
    run(sys.executable, "-I", os.path.join(HERE, "test_driver.py"), "--driver", driver)


def build_gui():
    spec = os.path.join(REPO, "gui", "stspeech_gui.spec")
    work = os.path.join(REPO, "build", "pyinstaller")
    run(sys.executable, "-m", "PyInstaller", "--noconfirm", "--clean",
        "--distpath", DIST, "--workpath", work, spec)
    exe = os.path.join(DIST, "stspeech_gui.exe")
    with tempfile.TemporaryDirectory() as tmp:
        copy = os.path.join(tmp, "stspeech_gui.exe")
        shutil.copy(exe, copy)
        run(copy, "--self-test", cwd=tmp)
    return exe


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--no-gui", action="store_true", help="skip the PyInstaller executable")
    ap.add_argument("--keep-build", action="store_true",
                    help="reuse build/x64 instead of starting clean (not for a release)")
    args = ap.parse_args()

    version = manifest_version()
    build_library(args.keep_build)
    run(sys.executable, os.path.join(HERE, "test_api.py"))
    run(sys.executable, os.path.join(HERE, "test_gui.py"))
    addon = build_addon(version)
    test_addon(addon)
    outputs = [addon]
    if not args.no_gui:
        outputs.append(build_gui())

    print()
    for path in outputs:
        print(f"{sha256(path)}  {os.path.relpath(path, REPO)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
