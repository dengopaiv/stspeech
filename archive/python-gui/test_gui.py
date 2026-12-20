"""Checks the wxPython GUI without a person at the keyboard.

    python tools/test_gui.py

The window is created but never shown, so nothing appears on screen and the
screen reader is not disturbed; everything below reads the window tree or
calls the handlers the buttons and menus call.

Accessibility, from the structure Windows and NVDA read:

* every control that takes focus from the keyboard is either labelled by
  itself (a button or a check box) or comes straight after a static text in
  creation order, which is what gives a Win32 edit or spin box its name;
* the multi-line text boxes do not take the Tab key, so Tab always leaves;
* no two Alt accelerators collide, counting the menu bar's;
* the menu bar repeats Speak, Stop, Convert and Save with shortcut keys.

Behaviour:

* Speak at 100% renders exactly what the library renders at its defaults,
  which tools/test_api.py in turn checks against `stspeech -W`;
* the phonemes box shows what the command line would print;
* Convert puts the phonemes in the text box and turns phoneme input on, and
  speaking them gives the same audio as speaking the text;
* numbers as words changes the words and not the rest;
* Save writes a WAV that is the same audio;
* Reset puts every setting back to 100.

Exit status 0 if everything passed.
"""

import os
import re
import sys
import tempfile
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(REPO, "python"))
sys.path.insert(0, os.path.join(REPO, "gui"))

import wx  # noqa: E402

import stspeech_api as st  # noqa: E402
import stspeech_gui as gui  # noqa: E402

failures = 0


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failures += 1


def accel(label):
    m = re.search(r"&(\w)", label or "")
    return m.group(1).lower() if m else None


def describe(w):
    return "%s %r" % (type(w).__name__, w.GetLabel() or w.GetName())


def main():
    app = wx.App()
    frame = gui.Frame()
    panel = frame.GetChildren()[0]
    children = list(panel.GetChildren())

    # -- structure ---------------------------------------------------------
    focusable = [c for c in children if c.AcceptsFocusFromKeyboard()]
    check(len(focusable) >= 12, f"{len(focusable)} controls take keyboard focus")

    for i, c in enumerate(children):
        if not c.AcceptsFocusFromKeyboard():
            continue
        if isinstance(c, (wx.Button, wx.CheckBox)):
            check(bool(c.GetLabel().replace("&", "").strip()),
                  f"{describe(c)} is labelled by its own text")
        else:
            before = children[i - 1] if i else None
            check(isinstance(before, wx.StaticText),
                  f"{describe(c)} comes straight after its label "
                  f"{before.GetLabel() if before else None!r}")

    for c in children:
        if isinstance(c, wx.TextCtrl) and c.IsMultiLine():
            check(not c.HasFlag(wx.TE_PROCESS_TAB),
                  f"{c.GetName()!r} lets Tab move on")

    keys = {}
    for c in children:
        k = accel(c.GetLabel()) if isinstance(c, (wx.StaticText, wx.Button, wx.CheckBox)) else None
        if k:
            keys.setdefault(k, []).append(c.GetLabel())
    bar = frame.GetMenuBar()
    for i in range(bar.GetMenuCount()):
        k = accel(bar.GetMenuLabel(i))
        if k:
            keys.setdefault(k, []).append("menu " + bar.GetMenuLabel(i))
    clashes = {k: v for k, v in keys.items() if len(v) > 1}
    check(not clashes, f"Alt accelerators are unique ({len(keys)} of them)"
          + (f": clashes {clashes}" if clashes else ""))

    # The phoneme-mode label has to keep the text box's accelerator.
    frame.phoneme_cb.SetValue(True)
    frame.on_phoneme_mode(None)
    check(accel(frame.text_label.GetLabel()) == "t", "phoneme mode keeps Alt+T on the text box")
    frame.phoneme_cb.SetValue(False)
    frame.on_phoneme_mode(None)

    shortcuts = {}
    for i in range(bar.GetMenuCount()):
        for item in bar.GetMenu(i).GetMenuItems():
            if item.GetAccel():
                shortcuts[item.GetItemLabelText()] = item.GetAccel().ToString()
    for want in ("Speak", "Stop", "Convert text to phonemes", "Save audio as WAV..."):
        check(want in shortcuts, f"menu item {want!r} has a shortcut ({shortcuts.get(want)})")

    # -- behaviour ---------------------------------------------------------
    played = []
    frame._play = lambda pcm: played.append(pcm)  # no sound, keep the PCM

    def speak(text, phonemes=False, numbers=False):
        frame.text_ctrl.SetValue(text)
        frame.phoneme_cb.SetValue(phonemes)
        frame.on_phoneme_mode(None)
        frame.numbers_cb.SetValue(numbers)
        played.clear()
        frame.on_speak(None)
        # The render runs on a worker and comes back through CallAfter.
        for _ in range(500):
            wx.Yield()
            if played:
                break
            wx.MilliSleep(10)
        return played[0] if played else None

    line = "Hello, I am the Atari S T speech synthesiser."
    ref = st.Engine()
    want = ref.speak_to_pcm(line)
    got = speak(line)
    check(got == want, "Speak at 100% is the library's default render")
    check(frame.pho_ctrl.GetValue() == st.to_phonemes(line),
          f"phonemes box shows {frame.pho_ctrl.GetValue()!r}")

    frame.text_ctrl.SetValue(line)
    frame.phoneme_cb.SetValue(False)
    frame.on_convert(None)
    pho = frame.text_ctrl.GetValue()
    check(frame.phoneme_cb.GetValue() and pho == st.to_phonemes(line),
          "Convert fills in the phonemes and turns phoneme input on")
    check(speak(pho, phonemes=True) == want, "and speaking them is speaking the text")

    digits = speak("Room 1986.")
    words = speak("Room 1986.", numbers=True)
    check(words == ref.speak_to_pcm("Room one thousand nine hundred and eighty six."),
          "numbers as words reads 1986 as a number")
    check(digits == ref.speak_to_pcm("Room 1986.") and digits != words,
          "and without it the digits are read one by one, as the original does")

    frame.spins["rate"].SetValue(200)
    fast = speak(line)
    check(fast is not None and abs(len(want) / len(fast) - 2.0) < 0.1,
          "Rate 200% halves the length")
    frame.on_defaults(None)
    check(all(frame.spins[k].GetValue() == 100 for k in frame.spins),
          "Reset puts every setting back to 100")

    # Save, with the file dialog answered.
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "out")

        class Dialog:
            def __init__(self, *a, **k):
                pass

            def __enter__(self):
                return self

            def __exit__(self, *a):
                pass

            def ShowModal(self):
                return wx.ID_OK

            def GetPath(self):
                return path

        real = wx.FileDialog
        wx.FileDialog = Dialog
        try:
            frame.text_ctrl.SetValue(line)
            frame.phoneme_cb.SetValue(False)
            frame.on_save(None)
        finally:
            wx.FileDialog = real
        with wave.open(path + ".wav", "rb") as w:
            ok = (w.getframerate(), w.getsampwidth(), w.getnchannels()) == (44100, 2, 1)
            data = w.readframes(w.getnframes())
        check(ok and data == want, "Save writes the same audio as a 44100 Hz 16-bit mono WAV")

    frame.Destroy()
    ref.close()
    print()
    print("all passed" if not failures else f"{failures} FAILED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
