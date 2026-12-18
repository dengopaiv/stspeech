#!/usr/bin/env python3
"""STSPEECH desktop GUI, wxPython, over the stspeech_api library.

Type English (or phonemes), hear the 1986 Atari ST synthesiser say it, see the
phonemes it used, and save the audio.  The engine is Ben Baker's C port in
src/, reached through python/stspeech_api.py; at the default settings it
speaks every line exactly as `stspeech -W` does.

The layout and behaviour follow the wxPython GUI of the TechnoBeach project
(the author's own reimplementation of the same synthesiser), adapted to what
this engine has: rate, pitch and inflection as percentages of the original
instead of TechnoBeach's ISR periods, and a stop button, because playback
here can be interrupted.

Accessibility is the first requirement, not a finish (see docs/nvda-and-gui.md):
standard wx controls only, each with a static label directly before it in the
tab order and an Alt accelerator, a menu bar that repeats every action with a
shortcut key, and the status bar for messages rather than pop-ups where a
pop-up is not needed.

    python gui/stspeech_gui.py

Needs wxPython 4.2 or later and the library built (see the README).

Written in 2026 by dengopaiv; MIT, as LICENSE.  The synthesiser is
A.D. Beveridge and M.N. Day's (1986); the C port is Ben Baker's.
"""

import os
import sys
import tempfile
import threading

if getattr(sys, "frozen", False):
    _BASE = getattr(sys, "_MEIPASS", os.path.dirname(sys.executable))
    sys.path.insert(0, _BASE)
else:
    _BASE = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, os.path.join(os.path.dirname(_BASE), "python"))

import wx  # noqa: E402
import wx.adv  # noqa: E402

import stspeech_api as st  # noqa: E402
from stspeech_numbers import expand_numbers  # noqa: E402

TITLE = "STSPEECH - Atari ST speech synthesiser"

ABOUT = """STSPEECH V2.0 for the Atari ST
Synthesiser by A.D. Beveridge and M.N. Day, 1986.

This is Ben Baker's portable C port, which reproduces the
original's output sample for sample, with the Atari ST's own
wave table and hiss.

Windows adaption of the original by Stefan Stenzel, using
Neill Corlett's Starscream 68000 emulator. Reverse engineering
of the ST binary by Earx. C port svnSpeech by Andy Gaunt.

GUI and library interface by dengopaiv.

Engine {engine}, library {lib}."""

# Each setting: (key, label, minimum, maximum, default, setting id).  All are
# percentages of the original, so 100 everywhere is the authentic voice.
SETTINGS = (
    ("rate", "&Rate (%):", 25, 400, 100, st.SET_RATE),
    ("pitch", "P&itch (%):", 50, 200, 100, st.SET_PITCH),
    ("inflection", "I&nflection (%):", 0, 200, 100, st.SET_INFLECTION),
    ("volume", "&Volume (%):", 0, 100, 100, st.SET_VOLUME),
)

ID_SPEAK = wx.NewIdRef()
ID_STOP = wx.NewIdRef()
ID_CONVERT = wx.NewIdRef()
ID_SAVE = wx.NewIdRef()
ID_DEFAULTS = wx.NewIdRef()


class Frame(wx.Frame):
    def __init__(self):
        super().__init__(None, title=TITLE, size=(560, 620))

        self.engine = st.Engine()
        self.sound = None
        self.sound_file = None
        self.spins = {}

        self._build_menu()
        self._build_controls()
        self.CreateStatusBar()
        self.SetStatusText("Ready. Engine %s." % self.engine.engine_version)

        self.Bind(wx.EVT_CLOSE, self.on_close)
        self.Centre()
        self.text_ctrl.SetFocus()

    # -- layout ------------------------------------------------------------

    def _build_menu(self):
        bar = wx.MenuBar()

        file_menu = wx.Menu()
        file_menu.Append(ID_SAVE, "Save audio as &WAV...\tCtrl+S")
        file_menu.AppendSeparator()
        file_menu.Append(wx.ID_EXIT, "E&xit\tAlt+F4")
        bar.Append(file_menu, "&File")

        speech_menu = wx.Menu()
        speech_menu.Append(ID_SPEAK, "&Speak\tF5")
        speech_menu.Append(ID_STOP, "S&top\tEscape")
        speech_menu.Append(ID_CONVERT, "&Convert text to phonemes\tCtrl+P")
        speech_menu.AppendSeparator()
        speech_menu.Append(ID_DEFAULTS, "Reset settings to the &original\tCtrl+0")
        bar.Append(speech_menu, "Sp&eech")

        help_menu = wx.Menu()
        help_menu.Append(wx.ID_ABOUT, "&About STSPEECH")
        bar.Append(help_menu, "&Help")

        self.SetMenuBar(bar)

        self.Bind(wx.EVT_MENU, self.on_save, id=ID_SAVE)
        self.Bind(wx.EVT_MENU, lambda e: self.Close(), id=wx.ID_EXIT)
        self.Bind(wx.EVT_MENU, self.on_speak, id=ID_SPEAK)
        self.Bind(wx.EVT_MENU, self.on_stop, id=ID_STOP)
        self.Bind(wx.EVT_MENU, self.on_convert, id=ID_CONVERT)
        self.Bind(wx.EVT_MENU, self.on_defaults, id=ID_DEFAULTS)
        self.Bind(wx.EVT_MENU, self.on_about, id=wx.ID_ABOUT)

    def _build_controls(self):
        panel = wx.Panel(self)
        main = wx.BoxSizer(wx.VERTICAL)

        # Text.  Multi-line, but without wx.TE_PROCESS_TAB, so Tab moves on
        # out of it instead of typing a tab: a keyboard user must never be
        # trapped in a control.
        self.text_label = wx.StaticText(panel, label="&Text to speak:")
        main.Add(self.text_label, flag=wx.LEFT | wx.TOP, border=10)
        self.text_ctrl = wx.TextCtrl(panel, style=wx.TE_MULTILINE, size=(-1, 120))
        self.text_ctrl.SetName("Text to speak")
        self.text_ctrl.SetValue("Hello, I am the Atari S T speech synthesiser.")
        main.Add(self.text_ctrl, proportion=1,
                 flag=wx.EXPAND | wx.LEFT | wx.RIGHT | wx.BOTTOM, border=10)

        self.phoneme_cb = wx.CheckBox(panel, label="&Phoneme input (the text box holds phonemes)")
        self.phoneme_cb.Bind(wx.EVT_CHECKBOX, self.on_phoneme_mode)
        main.Add(self.phoneme_cb, flag=wx.LEFT | wx.BOTTOM, border=10)

        self.numbers_cb = wx.CheckBox(
            panel, label="Read numbers as &words (the original reads digits one by one)")
        main.Add(self.numbers_cb, flag=wx.LEFT | wx.BOTTOM, border=10)

        # Settings.  SpinCtrl is a standard edit with arrows: the screen
        # reader announces its label and value, and it takes typed numbers.
        grid = wx.FlexGridSizer(cols=2, hgap=10, vgap=8)
        grid.AddGrowableCol(1)
        for key, label, lo, hi, default, _sid in SETTINGS:
            text = wx.StaticText(panel, label=label)
            spin = wx.SpinCtrl(panel, value=str(default), min=lo, max=hi)
            spin.SetName(label.replace("&", "").rstrip(":"))
            grid.Add(text, flag=wx.ALIGN_CENTER_VERTICAL | wx.ALIGN_RIGHT)
            grid.Add(spin, flag=wx.EXPAND)
            self.spins[key] = spin
        main.Add(grid, flag=wx.EXPAND | wx.LEFT | wx.RIGHT, border=10)

        note = wx.StaticText(
            panel, label="100% everywhere is the original voice, sample for sample.")
        main.Add(note, flag=wx.LEFT | wx.TOP, border=10)

        buttons = wx.BoxSizer(wx.HORIZONTAL)
        for label, handler, default in (
                ("&Speak", self.on_speak, True),
                ("St&op", self.on_stop, False),
                ("&Convert to phonemes", self.on_convert, False),
                ("Save &audio as WAV...", self.on_save, False)):
            b = wx.Button(panel, label=label)
            b.Bind(wx.EVT_BUTTON, handler)
            if default:
                b.SetDefault()
                self.speak_btn = b
            buttons.Add(b, flag=wx.RIGHT, border=8)
        main.Add(buttons, flag=wx.ALL | wx.ALIGN_CENTER, border=12)

        # What the engine made of the text, as the command line prints it.
        # Read only, but still a tab stop, so it can be reviewed character
        # by character.
        main.Add(wx.StaticText(panel, label="Phonemes spo&ken:"),
                 flag=wx.LEFT, border=10)
        self.pho_ctrl = wx.TextCtrl(panel, style=wx.TE_MULTILINE | wx.TE_READONLY,
                                    size=(-1, 70))
        self.pho_ctrl.SetName("Phonemes spoken")
        main.Add(self.pho_ctrl, flag=wx.EXPAND | wx.LEFT | wx.RIGHT | wx.BOTTOM, border=10)

        panel.SetSizer(main)

    # -- the engine --------------------------------------------------------

    def _input(self):
        """(text, phonemes?) as the engine should get it, or None if empty."""
        text = self.text_ctrl.GetValue().strip()
        if not text:
            self.SetStatusText("There is nothing to speak: the text box is empty.")
            wx.Bell()
            return None
        phonemes = self.phoneme_cb.GetValue()
        if not phonemes and self.numbers_cb.GetValue():
            text = expand_numbers(text)
        return text, phonemes

    def _render(self, text, phonemes):
        """All the PCM for `text` at the current settings."""
        engine = self.engine
        with st.lock:
            for key, _l, _lo, _hi, _d, sid in SETTINGS:
                engine.set(sid, self.spins[key].GetValue() / 100.0)
            return engine.speak_to_pcm(text, phonemes)

    # -- actions -----------------------------------------------------------

    def on_phoneme_mode(self, event):
        if self.phoneme_cb.GetValue():
            self.text_label.SetLabel("&Text to speak, as phonemes:")
            self.text_ctrl.SetName("Text to speak, as phonemes")
        else:
            self.text_label.SetLabel("&Text to speak:")
            self.text_ctrl.SetName("Text to speak")

    def on_speak(self, event):
        got = self._input()
        if not got:
            return
        text, phonemes = got
        self.on_stop(None)
        self.SetStatusText("Speaking...")

        pho = text if phonemes else st.to_phonemes(text)
        self.pho_ctrl.SetValue(pho)

        # Rendering is quick, but a long text still takes a moment; keep
        # the window responsive while it happens.
        def work():
            try:
                pcm = self._render(text, phonemes)
                wx.CallAfter(self._play, pcm)
            except Exception as e:  # shown, not swallowed
                wx.CallAfter(self.SetStatusText, "Could not speak: %s" % e)

        threading.Thread(target=work, daemon=True).start()

    def _play(self, pcm):
        if not pcm:
            self.SetStatusText("The engine produced no audio.")
            return
        # wx.adv.Sound plays a file asynchronously and can be stopped, which
        # winsound cannot do for audio held in memory.
        fd, path = tempfile.mkstemp(prefix="stspeech_", suffix=".wav")
        with os.fdopen(fd, "wb") as f:
            f.write(st.wav_bytes(pcm))
        self._forget_sound()
        self.sound_file = path
        self.sound = wx.adv.Sound(path)
        if not self.sound.IsOk() or not self.sound.Play(wx.adv.SOUND_ASYNC):
            self.SetStatusText("Could not play the audio.")
            return
        seconds = len(pcm) / 2 / st.SAMPLE_RATE
        self.SetStatusText("Spoke %.1f seconds." % seconds)

    def _forget_sound(self):
        if self.sound is not None:
            wx.adv.Sound.Stop()
            self.sound = None
        if self.sound_file:
            try:
                os.remove(self.sound_file)
            except OSError:
                pass  # still held by the player; the next run tidies it
            self.sound_file = None

    def on_stop(self, event):
        was = self.sound is not None
        self._forget_sound()
        if event is not None:
            self.SetStatusText("Stopped." if was else "Nothing is playing.")

    def on_convert(self, event):
        if self.phoneme_cb.GetValue():
            self.SetStatusText("The text box already holds phonemes.")
            return
        got = self._input()
        if not got:
            return
        pho = st.to_phonemes(got[0])
        if not pho:
            self.SetStatusText("The engine could not convert this text.")
            return
        self.text_ctrl.SetValue(pho)
        self.phoneme_cb.SetValue(True)
        self.on_phoneme_mode(None)
        self.pho_ctrl.SetValue(pho)
        self.SetStatusText("Converted. Phoneme input is on.")
        self.text_ctrl.SetFocus()

    def on_save(self, event):
        got = self._input()
        if not got:
            return
        with wx.FileDialog(self, "Save audio as WAV",
                           wildcard="WAV files (*.wav)|*.wav",
                           style=wx.FD_SAVE | wx.FD_OVERWRITE_PROMPT) as dlg:
            if dlg.ShowModal() == wx.ID_CANCEL:
                return
            path = dlg.GetPath()
        if not path.lower().endswith(".wav"):
            path += ".wav"
        try:
            pcm = self._render(*got)
            with open(path, "wb") as f:
                f.write(st.wav_bytes(pcm))
        except Exception as e:
            wx.MessageBox("Could not save the file:\n%s" % e, "Error",
                          wx.OK | wx.ICON_ERROR, self)
            return
        self.SetStatusText("Saved %s (44100 Hz, 16 bit, mono)." % os.path.basename(path))

    def on_defaults(self, event):
        for key, _l, _lo, _hi, default, _sid in SETTINGS:
            self.spins[key].SetValue(default)
        self.SetStatusText("Rate, pitch, inflection and volume are back at 100%.")

    def on_about(self, event):
        wx.MessageBox(ABOUT.format(engine=self.engine.engine_version,
                                   lib=self.engine.library_path),
                      "About STSPEECH", wx.OK | wx.ICON_INFORMATION, self)

    def on_close(self, event):
        self._forget_sound()
        self.engine.close()
        event.Skip()


def self_test():
    """--self-test: load the library, render a line, never show a window.

    tools/build_addon.py runs the packaged executable this way from an empty
    folder, to show it carries everything it needs.  Exit status 0 if the
    line rendered to the same audio as the library's own default render.
    """
    app = wx.App()  # noqa: F841 -- wx needs one before any window exists
    frame = Frame()
    try:
        pcm = frame._render("Hello world.", False)
        with st.Engine() as ref:
            same = pcm == ref.speak_to_pcm("Hello world.")
    finally:
        frame.Destroy()
    return 0 if pcm and same else 1


def main():
    if "--self-test" in sys.argv[1:]:
        return self_test()
    app = wx.App()
    try:
        frame = Frame()
    except (FileNotFoundError, OSError, RuntimeError) as e:
        wx.MessageBox(str(e), TITLE, wx.OK | wx.ICON_ERROR)
        return 1
    frame.Show()
    app.MainLoop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
