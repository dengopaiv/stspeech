"""ctypes binding for stspeech_api, the engine built as a shared library.

One file, no dependencies beyond the standard library, so that the NVDA
add-on (nvda/) can use it as it is: the add-on build copies it next to the
driver.  The checks in tools/ use it too.  The GUI does not: it is native and
has the engine compiled in (gui-native/).

The C side is described in src/stspeech_api.h.  The rules that matter here:

* Output is 44100 Hz, 16-bit signed, mono.
* The engine is one thread at a time, across all handles.  Engine.lock is a
  module-wide lock that every call here takes, so two Engine objects on two
  threads cannot meet inside the C code.
* With every setting at 1.0 the audio is byte for byte what `stspeech -W`
  writes; tools/test_api.py checks that.

Added in 2026 by dengopaiv.  MIT, as the rest
of the repository (LICENSE); the engine is Ben Baker's.
"""

import ctypes
import os
import struct
import sys
import threading

API_VERSION = 1
SAMPLE_RATE = 44100

# src/stspeech_api.h, the ST_SET_* order.
SET_RATE, SET_PITCH, SET_INFLECTION, SET_VOLUME = range(4)

if sys.platform == "win32":
    LIB_NAME = "stspeech_api.dll"
elif sys.platform == "darwin":
    LIB_NAME = "stspeech_api.dylib"
else:
    LIB_NAME = "stspeech_api.so"

_HERE = os.path.dirname(os.path.abspath(__file__))
_REPO = os.path.dirname(_HERE)


def find_library():
    """Where the library is: $STSPEECH_API_LIB, beside this file, or a build.

    Beside this file is how the add-on ships it.  The build
    directories are for the checks, straight out of a checkout; the
    x64 Release build that tools/build_addon.py makes comes first.
    """
    env = os.environ.get("STSPEECH_API_LIB")
    if env:
        return env
    candidates = [
        os.path.join(_HERE, LIB_NAME),
        os.path.join(_REPO, "build", "x64", "Release", LIB_NAME),
        os.path.join(_REPO, "build", "Release", LIB_NAME),
        os.path.join(_REPO, "build", LIB_NAME),
    ]
    for path in candidates:
        if os.path.isfile(path):
            return path
    raise FileNotFoundError(
        f"{LIB_NAME} not found; build it with "
        "'cmake -B build/x64 -A x64 && cmake --build build/x64 --config Release' "
        "or set STSPEECH_API_LIB")


class _Lib:
    """The C functions, declared once per process."""

    _instance = None
    _instance_lock = threading.Lock()

    @classmethod
    def get(cls, path=None):
        with cls._instance_lock:
            if cls._instance is None:
                cls._instance = cls(path or find_library())
            return cls._instance

    def __init__(self, path):
        lib = ctypes.CDLL(path)
        h = ctypes.c_void_p
        sig = {
            "st_api_version": (ctypes.c_int, []),
            "st_api_engine_version": (ctypes.c_char_p, []),
            "st_api_sample_rate": (ctypes.c_int, []),
            "st_api_create": (h, []),
            "st_api_destroy": (None, [h]),
            "st_api_set": (ctypes.c_int, [h, ctypes.c_int, ctypes.c_double]),
            "st_api_get": (ctypes.c_double, [h, ctypes.c_int]),
            "st_api_text": (ctypes.c_int, [h, ctypes.c_char_p]),
            "st_api_phonemes": (ctypes.c_int, [h, ctypes.c_char_p]),
            "st_api_pause": (ctypes.c_int, [h, ctypes.c_int]),
            "st_api_index": (ctypes.c_int, [h, ctypes.c_int]),
            "st_api_cancel": (None, [h]),
            "st_api_render": (ctypes.c_int, [h, ctypes.POINTER(ctypes.c_int16),
                                             ctypes.c_int,
                                             ctypes.POINTER(ctypes.c_int)]),
            "st_api_to_phonemes": (ctypes.c_int, [ctypes.c_char_p,
                                                  ctypes.c_char_p, ctypes.c_int]),
        }
        for name, (res, args) in sig.items():
            fn = getattr(lib, name)
            fn.restype = res
            fn.argtypes = args
            setattr(self, name[len("st_api_"):], fn)
        self.path = path
        version = self.version()
        if version != API_VERSION:
            raise RuntimeError(
                f"{path} has API version {version}, this binding wants {API_VERSION}")
        self.engine_version = self.engine_version().decode("ascii")


def encode(text):
    """The engine reads 7-bit ASCII; map the rest as harmlessly as possible.

    convstring already drops anything it has no class for, so this only has
    to stop a multi-byte UTF-8 sequence turning into several dropped bytes
    in the middle of a word.  Accented letters lose their accent; anything
    else becomes a space, which separates words the way a symbol would.
    """
    import unicodedata
    out = []
    for ch in text:
        if ord(ch) < 128:
            out.append(ch)
            continue
        base = unicodedata.normalize("NFKD", ch).encode("ascii", "ignore")
        if base:
            out.append(base.decode("ascii"))
        elif ch in "‘’‛′":
            out.append("'")
        elif ch in "“”‟″":
            out.append('"')
        elif ch in "–—−":
            out.append("-")
        elif ch == "…":
            out.append("...")
        else:
            out.append(" ")
    return "".join(out).encode("ascii", "replace")


# The one lock for the C code; see the module docstring.
lock = threading.RLock()


class Engine:
    """One queue of speech.  Settings apply to what is queued after them."""

    def __init__(self, path=None):
        self._lib = _Lib.get(path)
        self._h = self._lib.create()
        if not self._h:
            raise MemoryError("st_api_create failed")

    # -- identity ----------------------------------------------------------

    @property
    def library_path(self):
        return self._lib.path

    @property
    def engine_version(self):
        return self._lib.engine_version

    # -- lifetime ----------------------------------------------------------

    def close(self):
        with lock:
            if self._h:
                self._lib.destroy(self._h)
                self._h = None

    def __del__(self):
        try:
            self.close()
        except Exception:
            pass

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    # -- settings ----------------------------------------------------------

    def set(self, setting, value):
        with lock:
            self._lib.set(self._h, setting, float(value))

    def get(self, setting):
        with lock:
            return self._lib.get(self._h, setting)

    def configure(self, rate=1.0, pitch=1.0, inflection=1.0, volume=1.0):
        with lock:
            self._lib.set(self._h, SET_RATE, float(rate))
            self._lib.set(self._h, SET_PITCH, float(pitch))
            self._lib.set(self._h, SET_INFLECTION, float(inflection))
            self._lib.set(self._h, SET_VOLUME, float(volume))

    # -- queueing ----------------------------------------------------------

    def text(self, text):
        with lock:
            return self._lib.text(self._h, encode(text))

    def phonemes(self, phonemes):
        with lock:
            return self._lib.phonemes(self._h, encode(phonemes))

    def pause(self, ms):
        with lock:
            return self._lib.pause(self._h, int(ms))

    def index(self, index):
        with lock:
            return self._lib.index(self._h, int(index))

    def cancel(self):
        with lock:
            self._lib.cancel(self._h)

    # -- rendering ---------------------------------------------------------

    def render(self, max_samples=2048):
        """(pcm bytes, index or None).  (b'', None) once the queue is empty."""
        buf = (ctypes.c_int16 * max_samples)()
        idx = ctypes.c_int(-1)
        with lock:
            n = self._lib.render(self._h, buf, max_samples, ctypes.byref(idx))
        data = ctypes.string_at(buf, n * 2) if n > 0 else b""
        return data, (idx.value if idx.value >= 0 else None)

    def render_all(self):
        """Everything queued, as one block of PCM; index marks are dropped."""
        parts = []
        while True:
            data, index = self.render(16384)
            if not data and index is None:
                break
            parts.append(data)
        return b"".join(parts)

    def speak_to_pcm(self, text, phonemes=False):
        """Queue `text` (or phoneme text) and return all of its PCM."""
        if phonemes:
            self.phonemes(text)
        else:
            self.text(text)
        return self.render_all()


def to_phonemes(text, path=None):
    """English text to the engine's phoneme text, as the command line prints it."""
    lib = _Lib.get(path)
    data = encode(text)
    with lock:
        n = lib.to_phonemes(data, None, 0)
        if n <= 0:
            return ""
        buf = ctypes.create_string_buffer(n + 1)
        lib.to_phonemes(data, buf, n + 1)
    return buf.value.decode("ascii", "replace")


def wav_bytes(pcm, original_header=False):
    """A RIFF WAVE image of 44100 Hz 16-bit mono PCM.

    The RIFF size is the usual data + 36.  STSPEECH.EXE, and render.c after
    it, store data + 44 there instead; original_header=True does the same, so
    that a file can be compared byte for byte with what `stspeech -W` writes.
    """
    return struct.pack(
        "<4sI4s4sIHHIIHH4sI",
        b"RIFF", (44 if original_header else 36) + len(pcm), b"WAVE",
        b"fmt ", 16, 1, 1, SAMPLE_RATE, SAMPLE_RATE * 2, 2, 16,
        b"data", len(pcm)) + pcm
