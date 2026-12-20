"""Checks the native GUI: the real executable, its real window, real keys.

    python tools/test_gui_native.py [--exe PATH]

Needs comtypes (pip install comtypes), to ask Windows for accessible names.

The program is started on a desktop of its own (CreateDesktop), so nothing
appears on the screen, the focus is not taken from whoever is working, and a
running screen reader stays quiet.  The volume is set to 0 before anything is
spoken.  Keys are posted to the control that has the focus and go through the
program's own message loop; Shift and Ctrl are set in the thread's key state,
so Shift+Tab really is Shift+Tab.

1. --selftest: the audio against the library, byte for byte, at the defaults
   and with every setting moved, numbers as words, phoneme input, and text
   with accents and curly quotes (the two ASCII mappings have to agree).
2. The window, as a screen reader finds it: every control that takes the
   focus has the right accessible name and role (through MSAA, which is what
   NVDA reads for these); no two Alt keys collide, the menu bar's included.
3. The keyboard: the focus starts in the text box; Tab leaves every control,
   the multi-line ones too, reaches all of them and comes back round;
   Shift+Tab goes the same way backwards; the arrow keys move a setting.
4. The actions, through their shortcut keys: Ctrl+P, F5, Escape, Ctrl+0,
   Ctrl+S with the real Save dialog, and Enter on the default button.  Speak
   keeps the focus and stays enabled while speaking.  Escape does not close
   the window.

The way of walking the tab order is from TechnoBeach's
native/tools/verify_gui_keyboard.py, the author's.

Exit status 0 if everything passed.
"""

import argparse
import ctypes
import ctypes.wintypes as w
import os
import re
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(REPO, "python"))

import stspeech_api as st  # noqa: E402
from stspeech_numbers import expand_numbers  # noqa: E402

u32 = ctypes.WinDLL("user32", use_last_error=True)
k32 = ctypes.WinDLL("kernel32", use_last_error=True)

LRESULT = ctypes.c_ssize_t
u32.SendMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
u32.SendMessageW.restype = LRESULT
u32.PostMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
u32.GetDlgItem.argtypes = [w.HWND, ctypes.c_int]
u32.GetDlgItem.restype = w.HWND
u32.GetMenu.argtypes = [w.HWND]
u32.GetMenu.restype = w.HMENU
u32.GetMenuStringW.argtypes = [w.HMENU, w.UINT, w.LPWSTR, ctypes.c_int, w.UINT]
u32.GetWindowLongW.argtypes = [w.HWND, ctypes.c_int]
u32.GetDlgCtrlID.argtypes = [w.HWND]
u32.IsWindow.argtypes = u32.IsWindowEnabled.argtypes = [w.HWND]
u32.IsWindowVisible.argtypes = [w.HWND]
u32.GetWindowThreadProcessId.argtypes = [w.HWND, ctypes.POINTER(w.DWORD)]
u32.GetClassNameW.argtypes = [w.HWND, w.LPWSTR, ctypes.c_int]
u32.CreateDesktopW.argtypes = [w.LPCWSTR, w.LPCWSTR, ctypes.c_void_p, w.DWORD,
                               w.DWORD, ctypes.c_void_p]
u32.CreateDesktopW.restype = w.HANDLE
u32.SetThreadDesktop.argtypes = u32.CloseDesktop.argtypes = [w.HANDLE]
ENUMPROC = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)
u32.EnumDesktopWindows.argtypes = [w.HANDLE, ENUMPROC, w.LPARAM]
u32.EnumChildWindows.argtypes = [w.HWND, ENUMPROC, w.LPARAM]

WM_SETTEXT, WM_GETTEXT, WM_GETTEXTLENGTH = 0x000C, 0x000D, 0x000E
WM_CLOSE, WM_KEYDOWN, WM_KEYUP, WM_COMMAND = 0x0010, 0x0100, 0x0101, 0x0111
BM_GETCHECK, BM_SETCHECK = 0x00F0, 0x00F1
VK_TAB, VK_RETURN, VK_SHIFT, VK_CONTROL, VK_ESCAPE = 0x09, 0x0D, 0x10, 0x11, 0x1B
VK_UP, VK_DOWN, VK_F5, VK_SPACE = 0x26, 0x28, 0x74, 0x20
WS_TABSTOP = 0x00010000
DESKTOP_ALL = 0x01FF

ROLE_TEXT, ROLE_BUTTON, ROLE_CHECK = 42, 43, 44

# gui-native/resource.h, in tab order: id, accessible name, role.
TEXT, PHONEME_INPUT, NUMBERS = 1001, 1002, 1003
RATE, PITCH, INFLECTION, VOLUME = 1010, 1012, 1014, 1016
PHONEMES, STATUS = 1030, 1031
SPEAK, STOP, CONVERT, SAVE = 2000, 2001, 2002, 2003
CONTROLS = [
    (TEXT, "Text to speak:", ROLE_TEXT),
    (PHONEME_INPUT, "Phoneme input (the text box holds phonemes)", ROLE_CHECK),
    (NUMBERS, "Read numbers as words (the original reads digits one by one)", ROLE_CHECK),
    (RATE, "Rate (%):", ROLE_TEXT),
    (PITCH, "Pitch (%):", ROLE_TEXT),
    (INFLECTION, "Inflection (%):", ROLE_TEXT),
    (VOLUME, "Volume (%):", ROLE_TEXT),
    (SPEAK, "Speak", ROLE_BUTTON),
    (STOP, "Stop", ROLE_BUTTON),
    (CONVERT, "Convert to phonemes", ROLE_BUTTON),
    (SAVE, "Save audio as WAV...", ROLE_BUTTON),
    (PHONEMES, "Phonemes spoken:", ROLE_TEXT),
]
NAMES = {cid: name for cid, name, _role in CONTROLS}

LINE = "Hello, I am the Atari S T speech synthesiser."

failures = 0


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures += 1


def until(fn, timeout=10.0):
    end = time.time() + timeout
    while True:
        got = fn()
        if got or time.time() > end:
            return got
        time.sleep(0.02)


# -- 1. the audio -----------------------------------------------------------

def check_audio(exe):
    cases = [  # rate, pitch, inflection, volume, numbers, phonemes, text
        (100, 100, 100, 100, 0, 0, LINE),
        (100, 100, 100, 100, 0, 0, "Seven ships sailed into the harbour. " * 12),
        (170, 80, 150, 60, 0, 0, LINE),
        (50, 200, 0, 100, 0, 0, "why?"),
        (100, 100, 100, 100, 0, 0, "Room 1986, 1,000 and -3.14."),
        (100, 100, 100, 100, 1, 0, "Room 1986, 1,000 and -3.14."),
        (100, 100, 100, 100, 0, 1, "/HEHLOW WERLD."),
        (100, 100, 100, 100, 1, 0,
         "Caf\u00e9 \u2018na\u00efve\u2019 \u201cquoted\u201d \u2013 caf\u00e9\u2026 "
         "\u00c5ngstr\u00f6m \U0001F600 \u6f22 end."),
    ]
    with st.Engine() as ref, tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "out.wav")
        for r, p, i, v, n, ph, text in cases:
            rc = subprocess.run([exe, "--selftest", out] + [str(x) for x in (r, p, i, v, n, ph)]
                                + [text], cwd=tmp, timeout=60).returncode
            got = b""
            if rc == 0:
                with open(out, "rb") as f:
                    got = f.read()
            ref.configure(rate=r / 100, pitch=p / 100, inflection=i / 100, volume=v / 100)
            said = expand_numbers(text) if n and not ph else text
            want = st.wav_bytes(ref.speak_to_pcm(said, phonemes=bool(ph)))
            check(got == want, f"audio is the library's at {r}/{p}/{i}/{v}"
                  f"{' numbers as words' if n else ''}{' phonemes' if ph else ''}: "
                  f"{ascii(text[:45])} ({len(got)} bytes)")


# -- the window on its own desktop ------------------------------------------

class GUITHREADINFO(ctypes.Structure):
    _fields_ = [("cbSize", w.DWORD), ("flags", w.DWORD), ("hwndActive", w.HWND),
                ("hwndFocus", w.HWND), ("hwndCapture", w.HWND), ("hwndMenuOwner", w.HWND),
                ("hwndMoveSize", w.HWND), ("hwndCaret", w.HWND), ("rcCaret", w.RECT)]


class Gui:
    def __init__(self, exe, desktop, desktop_name):
        self.desktop = desktop
        # subprocess cannot name a desktop, so CreateProcess is called directly.

        class STARTUPINFOW(ctypes.Structure):
            _fields_ = [("cb", w.DWORD), ("r", w.LPWSTR), ("lpDesktop", w.LPWSTR),
                        ("title", w.LPWSTR), ("n", w.DWORD * 8), ("show", w.WORD),
                        ("cb2", w.WORD), ("r2", ctypes.c_void_p), ("h", w.HANDLE * 3)]

        class PROCESS_INFORMATION(ctypes.Structure):
            _fields_ = [("hProcess", w.HANDLE), ("hThread", w.HANDLE),
                        ("pid", w.DWORD), ("tid", w.DWORD)]

        info = STARTUPINFOW()
        info.cb = ctypes.sizeof(info)
        info.lpDesktop = desktop_name
        self.pi = PROCESS_INFORMATION()
        cmd = ctypes.create_unicode_buffer(f'"{exe}"')
        if not k32.CreateProcessW(exe, cmd, None, None, False, 0, None, None,
                                  ctypes.byref(info), ctypes.byref(self.pi)):
            raise ctypes.WinError(ctypes.get_last_error())
        self.tid = self.pi.tid
        self.hwnd = until(lambda: self.top("STSPEECH - Atari"))
        if self.hwnd:
            until(self.focus)
        self.attached = u32.AttachThreadInput(k32.GetCurrentThreadId(), self.tid, True)

    def tops(self):
        found = []

        def cb(h, _):
            pid = w.DWORD()
            u32.GetWindowThreadProcessId(h, ctypes.byref(pid))
            if pid.value == self.pi.pid and u32.IsWindowVisible(h):
                found.append(h)
            return True
        u32.EnumDesktopWindows(self.desktop, ENUMPROC(cb), 0)
        return found

    def top(self, title):
        for h in self.tops():
            if self.text(h).startswith(title):
                return h
        return None

    def children(self, parent=None):
        out = []

        def cb(h, _):
            out.append(h)
            return True
        u32.EnumChildWindows(parent or self.hwnd, ENUMPROC(cb), 0)
        return out

    def item(self, cid):
        return u32.GetDlgItem(self.hwnd, cid)

    @staticmethod
    def text(h):
        n = u32.SendMessageW(h, WM_GETTEXTLENGTH, 0, 0)
        buf = ctypes.create_unicode_buffer(n + 1)
        u32.SendMessageW(h, WM_GETTEXT, n + 1, ctypes.addressof(buf))
        return buf.value

    @staticmethod
    def set_text(h, s):
        buf = ctypes.create_unicode_buffer(s)
        u32.SendMessageW(h, WM_SETTEXT, 0, ctypes.addressof(buf))

    def focus(self):
        info = GUITHREADINFO()
        info.cbSize = ctypes.sizeof(info)
        if not u32.GetGUIThreadInfo(self.tid, ctypes.byref(info)) or not info.hwndFocus:
            return 0
        return u32.GetDlgCtrlID(info.hwndFocus)

    def key(self, vk, modifier=None, wait=0.15):
        """One key press at the control with the focus, through the program's
        own loop, with the modifier down in its key state."""
        info = GUITHREADINFO()
        info.cbSize = ctypes.sizeof(info)
        u32.GetGUIThreadInfo(self.tid, ctypes.byref(info))
        target = info.hwndFocus or self.hwnd
        state = (ctypes.c_ubyte * 256)()
        if modifier:
            u32.GetKeyboardState(state)
            state[modifier] |= 0x80
            u32.SetKeyboardState(state)
        u32.PostMessageW(target, WM_KEYDOWN, vk, 1)
        u32.PostMessageW(target, WM_KEYUP, vk, 0xC0000001)
        time.sleep(wait)
        if modifier:
            state[modifier] &= 0x7F
            u32.SetKeyboardState(state)

    def status(self):
        return self.text(self.item(STATUS))

    def close(self):
        if self.attached:
            u32.AttachThreadInput(k32.GetCurrentThreadId(), self.tid, False)
        if self.hwnd and u32.IsWindow(self.hwnd):
            u32.PostMessageW(self.hwnd, WM_CLOSE, 0, 0)
        gone = k32.WaitForSingleObject(self.pi.hProcess, 5000) == 0
        code = w.DWORD()
        k32.GetExitCodeProcess(self.pi.hProcess, ctypes.byref(code))
        if not gone:  # ours: we started it
            k32.TerminateProcess(self.pi.hProcess, 1)
        return gone, code.value


def accessible(hwnd):
    """(name, role) as MSAA gives them to a screen reader."""
    from comtypes.automation import VARIANT
    from comtypes.client import GetModule
    GetModule("oleacc.dll")
    from comtypes.gen.Accessibility import IAccessible
    acc = ctypes.POINTER(IAccessible)()
    OBJID_CLIENT = 0xFFFFFFFC
    hr = ctypes.oledll.oleacc.AccessibleObjectFromWindow(
        w.HWND(hwnd), w.DWORD(OBJID_CLIENT), ctypes.byref(IAccessible._iid_),
        ctypes.byref(acc))
    assert hr == 0
    me = VARIANT(0)
    return acc.accName(me), acc.accRole(me)


# -- 2. what a screen reader finds -------------------------------------------

def check_names(g):
    stops = [u32.GetDlgCtrlID(h) for h in g.children()
             if u32.GetWindowLongW(h, -16) & WS_TABSTOP and u32.IsWindowVisible(h)]
    check(stops == [c[0] for c in CONTROLS],
          f"{len(stops)} controls take the focus, the expected ones in order")

    for cid, name, role in CONTROLS:
        got = accessible(g.item(cid))
        check(got == (name, role), f"accessible name and role {got}")

    keys = {}
    for h in g.children():
        m = re.search(r"&(\w)", g.text(h))
        if m:
            keys.setdefault(m.group(1).lower(), []).append(g.text(h))
    menu = u32.GetMenu(g.hwnd)
    for i in range(u32.GetMenuItemCount(menu)):
        buf = ctypes.create_unicode_buffer(80)
        u32.GetMenuStringW(menu, i, buf, 80, 0x400)
        m = re.search(r"&(\w)", buf.value)
        if m:
            keys.setdefault(m.group(1).lower(), []).append("menu " + buf.value)
    clashes = {k: v for k, v in keys.items() if len(v) > 1}
    check(len(keys) == 15 and not clashes, f"{len(keys)} Alt keys, all different {clashes or ''}")


# -- 3. the keyboard ---------------------------------------------------------

def check_keys(g):
    ring = [c[0] for c in CONTROLS]
    check(g.focus() == TEXT, "the focus starts in the text box")

    def walk(modifier=None):
        seen = [g.focus()]
        for _ in ring:
            g.key(VK_TAB, modifier, 0.08)
            seen.append(g.focus())
        return seen

    check(walk() == ring + [TEXT], "Tab reaches every control in order and comes back round")
    check(walk(VK_SHIFT) == [TEXT] + ring[:0:-1] + [TEXT], "Shift+Tab does the same backwards")

    for _ in range(3):
        g.key(VK_TAB, None, 0.08)
    g.key(VK_UP)
    check((g.focus(), g.text(g.item(RATE))) == (RATE, "101"), "Up arrow in Rate gives 101")
    g.key(VK_DOWN)
    g.key(VK_DOWN)
    check(g.text(g.item(RATE)) == "99", "and Down twice gives 99")


# -- 4. the actions ----------------------------------------------------------

def check_actions(g):
    g.key(ord("0"), VK_CONTROL)
    check([g.text(g.item(i)) for i in (RATE, PITCH, INFLECTION, VOLUME)] == ["100"] * 4,
          f"Ctrl+0 puts every setting at 100; status {g.status()!r}")

    g.set_text(g.item(VOLUME), "0")  # nothing below may be heard
    pho = st.to_phonemes(LINE)

    g.key(VK_F5)
    check(g.text(g.item(PHONEMES)) == pho, f"F5 speaks; the phonemes box shows {pho!r}")
    check(g.status().startswith("Speaking, "), f"status {g.status()!r}")
    g.key(VK_ESCAPE)
    check(bool(u32.IsWindow(g.hwnd)) and g.status() == "Stopped.",
          "Escape stops the speech and does not close the window")
    g.key(VK_ESCAPE)
    check(g.status() == "Nothing is playing.", "and says so when there is nothing to stop")

    while g.focus() != SPEAK:
        g.key(VK_TAB, None, 0.08)
    g.key(VK_RETURN)
    check(g.status().startswith("Speaking, ") and g.focus() == SPEAK
          and bool(u32.IsWindowEnabled(g.item(SPEAK))),
          "Enter on Speak speaks, and Speak keeps the focus and stays enabled")
    check(until(lambda: g.status() == "Finished speaking.", 8),
          "the status bar says when it has finished")

    g.set_text(g.item(RATE), "999")
    g.key(VK_F5)
    check(g.text(g.item(RATE)) == "400" and "Rate was set to 400%" in g.status(),
          f"a rate out of range is corrected aloud: {g.status()!r}")
    g.key(VK_ESCAPE)
    g.set_text(g.item(RATE), "100")

    g.key(ord("P"), VK_CONTROL)
    check(g.text(g.item(TEXT)) == pho and g.focus() == TEXT
          and u32.SendMessageW(g.item(PHONEME_INPUT), BM_GETCHECK, 0, 0) == 1,
          "Ctrl+P puts the phonemes in the text box, checks phoneme input, focuses the text")
    check(accessible(g.item(TEXT))[0] == "Text to speak, as phonemes:",
          "and the text box is now named 'Text to speak, as phonemes:'")

    g.key(VK_RETURN)
    check(g.text(g.item(TEXT)).count("\r\n") == 1, "Enter in the text box is a new line")
    g.key(ord("A"), VK_CONTROL)
    # EM_GETSEL packs the range in its return value.
    sel = u32.SendMessageW(g.item(TEXT), 0xB0, 0, 0)
    check((sel & 0xFFFF, sel >> 16 & 0xFFFF) == (0, len(g.text(g.item(TEXT)))),
          "Ctrl+A selects all the text")

    g.set_text(g.item(TEXT), "")
    g.key(VK_F5)
    check("empty" in g.status(), f"nothing to speak: {g.status()!r}")

    # Save, through the real dialog.
    g.set_text(g.item(TEXT), pho)
    g.set_text(g.item(VOLUME), "100")
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "saved.wav")
        g.key(ord("S"), VK_CONTROL)
        dlg = until(lambda: g.top("Save audio as WAV"))
        check(bool(dlg), "Ctrl+S opens the Save dialog")
        if dlg:
            def name_box():
                for h in g.children(dlg):
                    cls = ctypes.create_unicode_buffer(32)
                    u32.GetClassNameW(h, cls, 32)
                    if cls.value == "Edit" and g.text(h) == "speech.wav":
                        return h
                return None
            box = until(name_box)
            if box:
                g.set_text(box, path)
            u32.PostMessageW(dlg, WM_COMMAND, 1 if box else 2, 0)
            until(lambda: not u32.IsWindow(dlg))
            until(lambda: g.status().startswith("Saved"), 5)
            data = b""
            if os.path.exists(path):
                with open(path, "rb") as f:
                    data = f.read()
            with st.Engine() as ref:
                want = st.wav_bytes(ref.speak_to_pcm(LINE))
            check(g.focus() == TEXT, "closing the dialog puts the focus back in the text box")
            check(data == want, f"and the file saved is the library's audio; status {g.status()!r}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=os.path.join(REPO, "build", "x64", "Release",
                                                  "stspeech_gui.exe"))
    args = ap.parse_args()
    exe = os.path.abspath(args.exe)

    with open(exe, "rb") as f:
        head = f.read(4096)
    pe = int.from_bytes(head[0x3C:0x40], "little")
    check(head[pe + 4:pe + 6] == b"\x64\x86", "the executable is x64")
    check_audio(exe)

    # A window made on this thread would pin it to the visible desktop, so
    # the switch comes before COM is first used.
    name = f"stspeech_test_{os.getpid()}"
    desktop = u32.CreateDesktopW(name, None, None, 0, DESKTOP_ALL, None)
    if not desktop or not u32.SetThreadDesktop(desktop):
        raise ctypes.WinError(ctypes.get_last_error())
    g = Gui(exe, desktop, name)
    try:
        check(bool(g.hwnd), "the window opened")
        if g.hwnd:
            check_names(g)
            check_keys(g)
            check_actions(g)
    finally:
        gone, code = g.close()
    check(gone and code == 0, "closing the window ends the program")

    print()
    print("all passed" if not failures else f"{failures} FAILED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
