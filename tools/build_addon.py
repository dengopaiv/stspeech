"""Builds the NVDA add-on and the GUI from a clean build, and checks both.

    python tools/build_addon.py [--keep-build]

Steps, each of which stops the build if it fails:

1. Configures and builds build/x64 (Visual Studio, x64, Release) from scratch,
   so nothing can be a stale one from another branch.  64-bit only:
   NVDA 2026.1 and later is 64-bit, and nothing here is built for 32-bit.
2. tools/test_api.py: the library against the program, byte for byte.
3. Assembles dist/stspeechAtari-<version>.nvda-addon:

       manifest.ini                  from nvda/manifest.ini
       LICENSE.txt                   the repository's MIT licence
       doc/en/readme.html            from nvda/doc/en/readme.md
       synthDrivers/stspeechAtari/   the driver, python/stspeech_api.py,
                                     python/stspeech_numbers.py and
                                     stspeech_api.dll

4. Unpacks that archive into an empty folder and runs tools/test_driver.py
   against the unpacked driver, so what is tested is what ships.
5. Runs tools/test_gui_native.py on a copy of the native GUI in an empty
   folder, to show it runs with nothing of the build tree around it, and then
   copies stspeech_gui.exe to dist/, with its guide
   (stspeech_gui_guide.html, from docs/gui-guide.md) and LICENSE.txt, which
   has to go with it.

Needs the Python packages markdown and comtypes; see tools/README.md.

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
GUI = os.path.join(BUILD, "Release", "stspeech_gui.exe")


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


def html_page(title, *source):
    """One of the repository's Markdown files as a whole HTML page."""
    import markdown
    with open(os.path.join(REPO, *source), encoding="utf-8") as f:
        body = markdown.markdown(f.read(), extensions=["tables", "fenced_code"])
    return ("<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
            f"<title>{title}</title>\n</head>\n<body>\n{body}\n</body>\n</html>\n")


def build_all(keep):
    if not keep and os.path.isdir(BUILD):
        shutil.rmtree(BUILD)
    run("cmake", "-S", REPO, "-B", BUILD, "-A", "x64")
    run("cmake", "--build", BUILD, "--config", "Release", "--parallel")
    for path in (LIB, GUI):
        if not os.path.isfile(path):
            raise SystemExit(f"{path} was not built")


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
        z.writestr("doc/en/readme.html", html_page(
            "STSPEECH Atari ST (Ben Baker's port)", "nvda", "doc", "en", "readme.md"))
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


def package_gui():
    with tempfile.TemporaryDirectory() as tmp:
        copy = os.path.join(tmp, "stspeech_gui.exe")
        shutil.copy(GUI, copy)
        run(sys.executable, os.path.join(HERE, "test_gui_native.py"), "--exe", copy)
    guide = os.path.join(DIST, "stspeech_gui_guide.html")
    with open(guide, "w", encoding="utf-8", newline="\n") as f:
        f.write(html_page("STSPEECH for Windows: user guide", "docs", "gui-guide.md"))
    return [shutil.copy(GUI, os.path.join(DIST, "stspeech_gui.exe")), guide,
            shutil.copy(os.path.join(REPO, "LICENSE"), os.path.join(DIST, "LICENSE.txt"))]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--keep-build", action="store_true",
                    help="reuse build/x64 instead of starting clean (not for a release)")
    args = ap.parse_args()

    version = manifest_version()
    build_all(args.keep_build)
    run(sys.executable, os.path.join(HERE, "test_api.py"))
    addon = build_addon(version)
    test_addon(addon)
    outputs = [addon] + package_gui()

    print()
    for path in outputs:
        print(f"{sha256(path)}  {os.path.relpath(path, REPO)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
