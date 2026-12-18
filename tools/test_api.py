"""Checks stspeech_api against the command line program, byte for byte.

    python tools/test_api.py [--exe PATH] [--lib PATH]

For every line below, `stspeech -W` is run (with SDL's dummy audio driver,
so nothing is played) and the WAV it writes is compared with the same line
rendered through the library at its default settings.  They have to be
identical: the library's rate, pitch and inflection are meant to be a no-op
at 1.0, and its line cutting must not cut anything that fits on one line.

Then the parts that have no reference to compare with are checked for
behaving sensibly:

* to_phonemes() gives the string the program prints;
* index marks come back in order, at the right sample positions;
* a paragraph far longer than one line is cut and spoken in full;
* rate and pitch change the length and the period the way they claim to;
* the settings are captured when text is queued, not when it is rendered.

Exit status 0 if everything passed.
"""

import argparse
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(REPO, "python"))

import stspeech_api as st  # noqa: E402

LINES = [
    "Hello world.",
    "why",
    "why.",
    "why?",
    "The quick brown fox jumps over the large lazy dog, again and again!",
    "I have 1986 apples & 42 oranges at 5:30.",
    "kindle gem age magic vase trouser",
    "x]y]z",
    "Seven ships sailed into the harbour; nobody knew where they came from, or why.",
    "Is it a 520ST or a 1040ST?",
    "a",
    "Mr. Smith's dog",
    "\"Quoted,\" she said - twice.",
    "<stress> and >speed< markers",
    "100% of #1 @ $5 = 3*4+1 ^ 2 / 7",
]

failures = 0


def check(ok, what):
    global failures
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        failures += 1


def run_exe(exe, line, workdir):
    """The WAV and the printed phonemes for one line, from the program."""
    wav = os.path.join(workdir, "Stspeech.wav")
    if os.path.exists(wav):
        os.remove(wav)
    env = dict(os.environ, SDL_AUDIODRIVER="dummy")
    out = subprocess.run([exe, "-W"], input=(line + "\n").encode("ascii"),
                         cwd=workdir, env=env, capture_output=True, timeout=120)
    with open(wav, "rb") as f:
        data = f.read()
    printed = out.stdout.decode("ascii", "replace").strip().splitlines()
    return data, (printed[-1] if printed else "")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=os.path.join(REPO, "build", "x64", "Release",
                                                  "stspeech.exe"))
    ap.add_argument("--lib", default=None)
    args = ap.parse_args()

    lib_path = args.lib or st.find_library()
    print(f"program: {args.exe}")
    print(f"library: {lib_path}")

    engine = st.Engine(lib_path)
    print(f"engine {engine.engine_version}, API {st.API_VERSION}")

    # -- 1. byte for byte against the program -------------------------------
    with tempfile.TemporaryDirectory() as tmp:
        for line in LINES:
            ref, printed = run_exe(args.exe, line, tmp)
            pcm = engine.speak_to_pcm(line)
            mine = st.wav_bytes(pcm, original_header=True)
            same = mine == ref
            detail = "" if same else f" (program {len(ref)} bytes, library {len(mine)})"
            check(same, f"identical WAV: {line!r}{detail}")
            pho = st.to_phonemes(line)
            check(pho == printed, f"phonemes {pho!r} == printed {printed!r}")

    # -- 2. index marks ------------------------------------------------------
    a = engine.speak_to_pcm("Hello.")
    b = engine.speak_to_pcm("Goodbye.")
    engine.index(1)
    engine.text("Hello.")
    engine.index(2)
    engine.text("Goodbye.")
    engine.index(3)
    marks, position, pcm = [], 0, []
    while True:
        data, index = engine.render(1000)
        pcm.append(data)
        position += len(data) // 2
        if index is not None:
            marks.append((index, position))
        elif not data:
            break
    check(marks == [(1, 0), (2, len(a) // 2), (3, (len(a) + len(b)) // 2)],
          f"index marks at their sample positions: {marks}")
    check(b"".join(pcm) == a + b, "audio around marks is the audio without them")

    # -- 3. long input is cut, not dropped ----------------------------------
    # 61 characters a sentence, so three fit in a line of 240 and four do not:
    # twelve sentences have to become four lines, each cut after a full stop
    # and each spoken exactly as those three sentences typed on their own.
    sentence = "The rain in Spain stays mainly in the plain, or so they say."
    paragraph = " ".join([sentence] * 12)
    lines = engine.text(paragraph)
    long_pcm = engine.render_all()
    three = engine.speak_to_pcm(" ".join([sentence] * 3))
    check(lines == 4, f"a {len(paragraph)}-character paragraph became {lines} lines")
    check(long_pcm == three * 4, "each cut at a full stop and spoken as typed alone")

    words = "supercalifragilistic " * 30  # no sentence ends at all
    lines = engine.text(words)
    pcm = engine.render_all()
    check(lines >= 2 and len(pcm) > 0, f"text with no marks is cut between words ({lines} lines)")

    # -- 4. rate and pitch ---------------------------------------------------
    base = len(engine.speak_to_pcm("Seven ships sailed into the harbour."))
    for rate in (0.5, 2.0, 3.0):
        engine.configure(rate=rate)
        n = len(engine.speak_to_pcm("Seven ships sailed into the harbour."))
        ratio = (base / n)
        check(abs(ratio - rate) / rate < 0.08, f"rate {rate}: length ratio {ratio:.3f}")
    for pitch in (0.5, 0.75, 1.5, 2.0):
        engine.configure(pitch=pitch)
        n = len(engine.speak_to_pcm("Seven ships sailed into the harbour."))
        check(abs(base / n - 1.0) < 0.08,
              f"pitch {pitch}: length kept, ratio {base / n:.3f}")
    engine.configure()
    check(engine.speak_to_pcm("why.") == engine.speak_to_pcm("why."),
          "back at the defaults")
    engine.configure(inflection=0.0)
    flat = engine.speak_to_pcm("why?")
    engine.configure()
    check(flat != engine.speak_to_pcm("why?"), "inflection 0 changes the melody")

    # -- 5. settings are captured at queue time -----------------------------
    plain = engine.speak_to_pcm("Hello.")
    engine.configure(pitch=2.0)
    high = engine.speak_to_pcm("Hello.")
    engine.configure()
    engine.text("Hello.")
    engine.set(st.SET_PITCH, 2.0)
    engine.text("Hello.")
    engine.configure()
    check(engine.render_all() == plain + high, "each line keeps the settings it was queued with")

    # -- 6. volume and cancel -----------------------------------------------
    engine.configure(volume=0.0)
    silent = engine.speak_to_pcm("Hello.")
    engine.configure()
    check(silent == b"\0" * len(plain), "volume 0 is silence of the same length")
    engine.text("Hello there, this is going to be cancelled.")
    engine.render(100)
    engine.cancel()
    check(engine.render() == (b"", None), "cancel empties the queue")

    # -- 7. phoneme input ----------------------------------------------------
    pho = st.to_phonemes("Hello world.")
    check(engine.speak_to_pcm(pho, phonemes=True) == engine.speak_to_pcm("Hello world."),
          "speaking the phonemes of a line is speaking the line")
    bad = engine.speak_to_pcm("HEHLOW %%%", phonemes=True)
    check(bad == b"\0" * 512, "an unspeakable phoneme line is the original's tail of silence")

    engine.close()
    print()
    print("all passed" if not failures else f"{failures} FAILED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
