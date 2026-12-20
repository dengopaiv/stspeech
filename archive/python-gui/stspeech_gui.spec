# -*- mode: python ; coding: utf-8 -*-
# PyInstaller spec for the STSPEECH GUI: one 64-bit executable, no console,
# with python/stspeech_api.py, python/stspeech_numbers.py and the library
# inside.  Built by tools/build_addon.py, which builds the library first:
#
#     python -m PyInstaller --distpath dist --workpath build/pyinstaller gui/stspeech_gui.spec
#
# The library goes in the bundle's top folder, which is where
# stspeech_api.find_library() looks first ("beside this file").

import os

REPO = os.path.abspath(os.path.join(SPECPATH, '..'))
LIB = os.path.join(REPO, 'build', 'x64', 'Release', 'stspeech_api.dll')
if not os.path.isfile(LIB):
    raise SystemExit(f'{LIB} is missing: build the library first')

a = Analysis(
    [os.path.join(SPECPATH, 'stspeech_gui.py')],
    pathex=[os.path.join(REPO, 'python')],
    binaries=[(LIB, '.')],
    datas=[],
    hiddenimports=['stspeech_api', 'stspeech_numbers', 'wx.adv'],
    hookspath=[],
    hooksconfig={},
    runtime_hooks=[],
    excludes=['tkinter', 'numpy'],
    noarchive=False,
)

pyz = PYZ(a.pure)

exe = EXE(
    pyz,
    a.scripts,
    a.binaries,
    a.datas,
    [],
    name='stspeech_gui',
    debug=False,
    bootloader_ignore_signals=False,
    strip=False,
    upx=False,
    runtime_tmpdir=None,
    console=False,
    disable_windowed_traceback=False,
    target_arch='x86_64',
)
