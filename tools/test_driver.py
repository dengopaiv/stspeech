"""Drives the NVDA synth driver with NVDA's own classes, outside NVDA.

    python tools/test_driver.py [--driver DIR] [--nvda DIR]

NVDA's real speech.commands (the objects NVDA hands a driver), config and
autoSettingsUtils are loaded out of the installed NVDA's library.zip.  Only
what cannot run outside NVDA is stood in for: the SynthDriver base class
(the real one imports nearly all of NVDA), the audio player (which here
keeps the PCM and finishes each chunk at once) and the log.

--driver points at a driver folder; by default the one in nvda/ with the
binding copied in beside it, as tools/build_addon.py does.  The build runs
this against the driver unpacked from the finished .nvda-addon.

What it checks:

* at NVDA's defaults the PCM is the library's default render, which
  tools/test_api.py checks against `stspeech -W`: the original voice;
* index marks reach NVDA in order and synthDoneSpeaking comes once, last;
* a capital letter's pitch command is undone by the command that closes it,
  so the text after the capital is byte-identical to text at base pitch;
* cancel stops the audio and the next utterance starts clean;
* rate, pitch, inflection, volume and numbers-as-words do what they say,
  and numbers-as-words is on by default;
* spelled letters use the original's letter names ("a" is EY, not AE);
* the declared settings default to the original voice in NVDA's terms.

Skips (exit 0) with a message if NVDA is not installed.
"""

import argparse
import atexit
import builtins
import os
import shutil
import sys
import tempfile
import threading
import types

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(REPO, "python"))

import stspeech_api as st  # noqa: E402

failures = 0


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failures += 1


def find_nvda(given):
    for d in ([given] if given else []) + [
            os.path.join(os.environ.get("PROGRAMFILES", r"C:\Program Files"), "NVDA")]:
        if d and os.path.isfile(os.path.join(d, "library.zip")):
            return d
    return None


# --- NVDA, partly real ------------------------------------------------------

class Notifier:
    def __init__(self, name):
        self.name = name
        self.events = []
        self.cond = threading.Condition()

    def notify(self, **kw):
        with self.cond:
            self.events.append(kw)
            self.cond.notify_all()


class WavePlayer:
    """Keeps the PCM; a chunk 'finishes playing' the moment it is fed."""

    instances = []

    def __init__(self, channels, samplesPerSec, bitsPerSample, outputDevice=None, **kw):
        self.format = (channels, samplesPerSec, bitsPerSample)
        self.fed = []
        self.stopped = 0
        WavePlayer.instances.append(self)

    def feed(self, data, size=None, onDone=None):
        self.fed.append(bytes(data))
        if onDone:
            onDone()

    def idle(self):
        pass

    def stop(self):
        self.stopped += 1

    def pause(self, switch):
        pass

    def close(self):
        pass


def load_nvda(nvda_dir):
    zip_path = os.path.join(nvda_dir, "library.zip")
    sys.path.insert(0, zip_path)
    builtins._ = lambda s: s
    builtins.pgettext = lambda c, s: s
    builtins.ngettext = lambda s, p, n: s if n == 1 else p
    builtins.npgettext = lambda c, s, p, n: s if n == 1 else p

    import globalVars
    globalVars.appDir = nvda_dir
    import config  # must come before autoSettingsUtils: NVDA's own order

    # The real synthDriverHandler pulls in NVDA's object model and native
    # helpers; speech.commands only needs getSynth() from it.
    sdh = types.ModuleType("synthDriverHandler")
    sdh.synth = None
    sdh.getSynth = lambda: sdh.synth
    sys.modules["synthDriverHandler"] = sdh
    pkg = types.ModuleType("speech")
    pkg.__path__ = [os.path.join(zip_path, "speech")]
    sys.modules["speech"] = pkg
    import speech.commands as commands
    from autoSettingsUtils.driverSetting import NumericDriverSetting

    class SynthDriver:
        """The settings NVDA's SynthDriver declares, as it declares them
        (read from synthDriverHandler's bytecode in NVDA 2026.3)."""

        def __init__(self):
            pass

        def terminate(self):
            pass

        @classmethod
        def VoiceSetting(cls):
            from autoSettingsUtils.driverSetting import DriverSetting
            return DriverSetting("voice", "&Voice")

        @classmethod
        def RateSetting(cls, minStep=1):
            return NumericDriverSetting("rate", "&Rate", availableInSettingsRing=True, minStep=minStep)

        @classmethod
        def PitchSetting(cls, minStep=1):
            return NumericDriverSetting("pitch", "&Pitch", availableInSettingsRing=True, minStep=minStep)

        @classmethod
        def InflectionSetting(cls, minStep=1):
            return NumericDriverSetting("inflection", "&Inflection", availableInSettingsRing=True,
                                        minStep=minStep)

        @classmethod
        def VolumeSetting(cls, minStep=1):
            return NumericDriverSetting("volume", "V&olume", availableInSettingsRing=True,
                                        minStep=minStep, normalStep=5)

        # NVDA's base turns `synth.pitch = n` into _set_pitch(n).
        def __setattr__(self, name, value):
            setter = getattr(type(self), "_set_" + name, None)
            if setter and not name.startswith("_"):
                setter(self, value)
            else:
                object.__setattr__(self, name, value)

        def __getattr__(self, name):
            getter = getattr(type(self), "_get_" + name, None)
            if getter and not name.startswith("_"):
                return getter(self)
            raise AttributeError(name)

    sdh.SynthDriver = SynthDriver
    sdh.VoiceInfo = lambda id, name, lang=None: (id, name, lang)
    sdh.synthIndexReached = Notifier("index")
    sdh.synthDoneSpeaking = Notifier("done")

    config.conf = {
        "audio": {"outputDevice": "default"},
        "speech": {"stspeechAtari": {"rate": 50, "pitch": 50, "volume": 100, "inflection": 50}},
    }

    nvwave = types.ModuleType("nvwave")
    nvwave.WavePlayer = WavePlayer
    sys.modules["nvwave"] = nvwave

    class Log:
        def __getattr__(self, name):
            def say(msg, *a, **k):
                if name in ("error", "warning"):
                    print(f"  [log.{name}] {msg}")
            return say

    lh = types.ModuleType("logHandler")
    lh.log = Log()
    sys.modules["logHandler"] = lh
    return commands, sdh, config


def staged_driver():
    """nvda/'s driver with its companions beside it, as the add-on has them."""
    top = tempfile.mkdtemp(prefix="stspeechAtari_")
    # The library stays loaded until exit, so Windows may refuse to delete it.
    atexit.register(shutil.rmtree, top, True)
    d = os.path.join(top, "stspeechAtari")
    shutil.copytree(os.path.join(REPO, "nvda", "synthDrivers", "stspeechAtari"), d)
    for f in ("stspeech_api.py", "stspeech_numbers.py"):
        shutil.copy(os.path.join(REPO, "python", f), d)
    shutil.copy(st.find_library(), d)
    return d


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--driver", help="a stspeechAtari driver folder")
    ap.add_argument("--nvda", help="an NVDA installation folder")
    args = ap.parse_args()

    nvda = find_nvda(args.nvda)
    if not nvda:
        print("skipped: NVDA is not installed here")
        return 0
    driver_dir = args.driver or staged_driver()
    print(f"NVDA:   {nvda}")
    print(f"driver: {driver_dir}")

    commands, sdh, config = load_nvda(nvda)

    import importlib.util
    spec = importlib.util.spec_from_file_location(
        "stspeechAtari", os.path.join(driver_dir, "__init__.py"),
        submodule_search_locations=[driver_dir])
    mod = importlib.util.module_from_spec(spec)
    sys.modules["stspeechAtari"] = mod
    spec.loader.exec_module(mod)

    check(mod.SynthDriver.check(), "check() finds the library and a 64-bit Python")
    synth = mod.SynthDriver()
    sdh.synth = synth
    player = WavePlayer.instances[-1]
    check(player.format == (1, 44100, 16), f"player is {player.format}")

    # The driver's library, used directly for the references.
    ref = mod._st.Engine(mod._LIB_PATH)

    def render(text, rate=1.0, pitch=1.0, inflection=1.0, volume=1.0):
        ref.configure(rate, pitch, inflection, volume)
        return ref.speak_to_pcm(text)

    def say(seq, timeout=30):
        done = sdh.synthDoneSpeaking
        indexes = sdh.synthIndexReached
        with done.cond:
            n = len(done.events)
        i0 = len(indexes.events)
        f0 = len(player.fed)
        synth.speak(seq)
        with done.cond:
            done.cond.wait_for(lambda: len(done.events) > n, timeout)
            finished = len(done.events) - n
        return (b"".join(player.fed[f0:]), [e["index"] for e in indexes.events[i0:]], finished)

    # -- settings declared --------------------------------------------------
    defaults = {s.id: s.defaultVal for s in mod.SynthDriver.supportedSettings
                if hasattr(s, "defaultVal")}
    check(defaults.get("rate") == 50 and defaults.get("pitch") == 50
          and defaults.get("inflection") == 50 and defaults.get("volume") == 100
          and defaults.get("numbersAsWords") is True,
          f"setting defaults {defaults}")
    check(mod.rate_factor(50) == mod.pitch_factor(50) == mod.inflection_factor(50)
          == mod.volume_factor(100) == 1.0, "and they are exactly 1.0 in the library")

    # -- the original voice ---------------------------------------------------
    pcm, idx, done = say(["Hello world."])
    check(pcm == render("Hello world."), "NVDA defaults speak the original, byte for byte")
    check(done == 1, "synthDoneSpeaking once")

    pcm, idx, done = say([commands.IndexCommand(1), "Hello.", commands.IndexCommand(2),
                          "Goodbye.", commands.IndexCommand(3)])
    check(idx == [1, 2, 3], f"index marks in order: {idx}")
    check(pcm == render("Hello.") + render("Goodbye."), "marks do not change the audio")

    # -- a capital: NVDA raises the pitch, then puts it back -------------------
    cap = commands.PitchCommand(offset=30)
    back = commands.PitchCommand()
    check(cap.newValue == 80 and back.newValue == 50,
          f"NVDA's commands ask for {cap.newValue} then {back.newValue}")
    pcm, idx, done = say(["the", cap, "Atari", back, "is here."])
    want = render("the") + render("Atari", pitch=mod.pitch_factor(80)) + render("is here.")
    check(pcm == want, "the capital is raised and the text after it is at base pitch again")
    pcm, idx, done = say(["is here."])
    check(pcm == render("is here."), "and the next utterance starts at base pitch")

    # -- settings -------------------------------------------------------------
    base = len(render("Seven ships sailed into the harbour."))
    synth.rate = 100
    fast = len(say(["Seven ships sailed into the harbour."])[0])
    synth.rate = 0
    slow = len(say(["Seven ships sailed into the harbour."])[0])
    synth.rate = 50
    check(abs(base / fast - 3.0) < 0.2 and abs(base / slow - 0.5) < 0.05,
          f"rate 100 is {base / fast:.2f}x, rate 0 is {base / slow:.2f}x")

    synth.pitch = 75
    pcm = say(["Hello world."])[0]
    synth.pitch = 50
    check(pcm == render("Hello world.", pitch=mod.pitch_factor(75)) and
          abs(len(pcm) / len(render("Hello world.")) - 1) < 0.05,
          "pitch 75 is the library's pitch, at the same length")

    synth.inflection = 0
    pcm = say(["why?"])[0]
    synth.inflection = 50
    check(pcm == render("why?", inflection=0.0), "inflection 0 is a monotone")

    synth.volume = 50
    pcm = say(["Hello."])[0]
    synth.volume = 100
    check(pcm == render("Hello.", volume=0.5), "volume 50 is half")

    pcm = say(["Room 1986."])[0]
    check(pcm == render("Room one thousand nine hundred and eighty six."),
          "numbers are read as words by default")
    synth.numbersAsWords = False
    pcm = say(["Room 1986."])[0]
    synth.numbersAsWords = True
    check(pcm == render("Room 1986."), "and digit by digit, as the original, when switched off")

    # -- spelling ---------------------------------------------------------------
    pcm = say([commands.CharacterModeCommand(True), "a", commands.CharacterModeCommand(False)])[0]
    check(pcm == render("A.") and pcm != render("a"), "a spelled 'a' is the letter EY, not AE")
    pcm = say([commands.CharacterModeCommand(True), "b", commands.CharacterModeCommand(False)])[0]
    check(pcm == render("b"), "other letters already have their names")

    # -- breaks -----------------------------------------------------------------
    pcm = say(["Hello.", commands.BreakCommand(100), "Hello."])[0]
    check(pcm == render("Hello.") + b"\0" * (4410 * 2) + render("Hello."),
          "a 100 ms break is 4410 samples of silence")

    # -- cancel -------------------------------------------------------------------
    # A player that blocks the worker, so cancel lands mid-utterance.
    gate = threading.Event()
    real_feed = player.feed

    def slow_feed(data, size=None, onDone=None):
        gate.wait(5)
        real_feed(data, size, onDone)

    player.feed = slow_feed
    f0 = len(player.fed)
    synth.speak(["This sentence will be cut off long before it ends."] * 4)
    threading.Event().wait(0.2)
    synth.cancel()
    gate.set()
    threading.Event().wait(0.5)
    player.feed = real_feed
    cut = sum(len(b) for b in player.fed[f0:])
    whole = len(render(" ".join(["This sentence will be cut off long before it ends."] * 4)))
    check(cut < whole // 4, f"cancel stops the audio ({cut} of {whole} bytes)")
    pcm, idx, done = say(["Hello world."])
    check(pcm == render("Hello world.") and done >= 1, "and the next utterance is clean")

    synth.terminate()
    ref.close()
    print()
    print("all passed" if not failures else f"{failures} FAILED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
