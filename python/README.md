# The Python side

Two files that the NVDA add-on ships beside its driver, and that the checks in
`tools/` use. Standard library only.

| File | What it is |
|---|---|
| `stspeech_api.py` | ctypes binding for the library `stspeech_api` (`src/stspeech_api.h`) |
| `stspeech_numbers.py` | Numbers as words. `src/stspeech_numbers.c` is the same thing in C, for the GUI; `tools/test_api.py` compares them, so change both or neither |

It can be used from a script, after building the library:

```python
import sys
sys.path.insert(0, "python")            # from the top of the repository
import stspeech_api as st

print(st.to_phonemes("Hello world."))   # /HEHLOW WERLD.

engine = st.Engine()
engine.configure(rate=1.5, pitch=0.9)   # 1.0 is the original; set before queueing
pcm = engine.speak_to_pcm("Hello world.")
with open("hello.wav", "wb") as f:
    f.write(st.wav_bytes(pcm))          # 44100 Hz, 16 bit, mono
engine.close()
```

The library is looked for in `$STSPEECH_API_LIB`, then beside the file, then in
`build/x64/Release`, `build/Release` and `build`. For index marks, pauses and
audio in blocks, see `Engine.index`, `Engine.pause` and `Engine.render`.

There is no Python GUI any more; see `archive/python-gui/`.
