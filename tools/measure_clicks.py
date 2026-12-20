"""Measures the clicks in the renderer's output: the numbers in docs/clicks.md.

    python tools/measure_clicks.py

Builds six variants of a COPY of src/render.c in a temporary folder (the
repository's own is not touched) and renders the same lines through each:

    st           as it is: the Atari ST wave table
    st-nofade    without the four-sample fade at the end of every frame
    st-zero      the DC blocker started at 0, as it was before 2026-12-20
    st-zero-nofade
    exe          as it is with ST_SINE_LUT=0: stspeech.exe's oscillator
    exe-nofade

The copy also logs the length and levels of every frame, so that the step
from one frame into the next ("edge") can be told from the steps inside a
frame ("inner").  All numbers are 16-bit sample units.

Needs CMake and a C compiler.  Changes nothing and has no pass or fail.
Written in 2026 by dengopaiv; MIT, as LICENSE.
"""

import array
import os
import statistics
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

VARIANTS = {
    "st": ["ST_SINE_LUT=1"],
    "st-nofade": ["ST_SINE_LUT=1", "NOFADE"],
    "st-zero": ["ST_SINE_LUT=1", "ZERO"],
    "st-zero-nofade": ["ST_SINE_LUT=1", "ZERO", "NOFADE"],
    "exe": ["ST_SINE_LUT=0"],
    "exe-nofade": ["ST_SINE_LUT=0", "NOFADE"],
}

LINES = [
    ("t", "Hello world."),
    ("t", "Seven ships sailed into the harbour."),
    ("t", "It is a hot pot, but the cat took it to the top."),
    ("p", "AA4"),
    ("p", ","),
]

HARNESS = r"""
#include "stspeech_api.h"
#include <stdio.h>
extern FILE *g_log;
int main(int argc, char **argv)
{
	short b[4096];
	int n, i;
	StApi *h = st_api_create();
	FILE *o = fopen(argv[1], "wb");
	g_log = fopen(argv[2], "w");
	if (argv[3][0] == 'p') st_api_phonemes(h, argv[4]);
	else st_api_text(h, argv[4]);
	while ((n = st_api_render(h, b, 4096, &i)) > 0) fwrite(b, 2, n, o);
	fclose(o);
	fclose(g_log);
	return argc != 5;
}
"""


def replace(s, old, new):
    if s.count(old) != 1:
        raise SystemExit(f"render.c has changed; cannot find {old!r} exactly once")
    return s.replace(old, new)


def variant_source():
    with open(os.path.join(REPO, "src", "render.c"), encoding="utf-8") as f:
        s = f.read()
    s = replace(s, '#include "render.h"\n', '#include "render.h"\n#include <stdio.h>\nFILE *g_log;\n')
    s = replace(s, "\tr->bufLen = (unsigned int)samples;\n",
                '\tfprintf(g_log, "%d %d\\n", samples,\n'
                "\t        (r->rec[1] & 15) | r->rec[4] | r->rec[6] | r->rec[8]);\n"
                "\tr->bufLen = (unsigned int)samples;\n")
    s = replace(s, "\tout[-4] = ToSample(", "#ifndef NOFADE\n\tout[-4] = ToSample(")
    last = "\tout[-1] = ToSample((double)out[-1] * kFade[3]);\n"
    s = replace(s, last, last + "#endif\n")
    cut = "\tr->maxSamples = (unsigned long)ST_MAX_SAMPLES;\n"
    return replace(s, cut, cut + "#ifdef ZERO\n\tr->dcIn = 0.0;\n#endif\n")


def build(folder):
    src = os.path.join(REPO, "src").replace("\\", "/")
    with open(os.path.join(folder, "render_copy.c"), "w", encoding="utf-8") as f:
        f.write(variant_source())
    with open(os.path.join(folder, "harness.c"), "w") as f:
        f.write(HARNESS)
    with open(os.path.join(folder, "CMakeLists.txt"), "w") as f:
        f.write("cmake_minimum_required(VERSION 3.16)\nproject(clicks C)\n"
                "set(CMAKE_C_STANDARD 17)\n"
                f'set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "{folder.replace(chr(92), "/")}/$<1:bin>")\n')
        for name, defs in VARIANTS.items():
            f.write(f'add_executable({name} harness.c render_copy.c "{src}/stspeech_api.c" '
                    f'"{src}/textrules.c" "{src}/phonemes.c" "{src}/speechlist.c")\n'
                    f'target_include_directories({name} PRIVATE "{src}")\n'
                    f"target_compile_definitions({name} PRIVATE _CRT_SECURE_NO_WARNINGS {' '.join(defs)})\n"
                    f"if(NOT MSVC)\n target_compile_options({name} PRIVATE -fsigned-char)\n"
                    f" target_link_libraries({name} PRIVATE m)\nendif()\n")
    out = os.path.join(folder, "b")
    for cmd in (["cmake", "-S", folder, "-B", out, "-DCMAKE_BUILD_TYPE=Release"],
                ["cmake", "--build", out, "--config", "Release"]):
        p = subprocess.run(cmd, capture_output=True, text=True)
        if p.returncode:
            raise SystemExit(p.stdout + p.stderr)
    return os.path.join(folder, "bin")


def measure(exe, folder, kind, text):
    raw, log = os.path.join(folder, "o.raw"), os.path.join(folder, "o.log")
    subprocess.run([exe, raw, log, kind, text], check=True)
    with open(raw, "rb") as f:
        a = array.array("h", f.read())
    with open(log) as f:
        frames = [tuple(map(int, line.split())) for line in f]
    pos, edge, inner, silent = 0, [], [], []
    for n, level in frames:
        step = abs(a[pos + n] - a[pos + n - 1])
        if level:
            edge.append(step)
            # The last four samples are the fade, so they are left out.
            inner.append(max(abs(a[i + 1] - a[i]) for i in range(pos, pos + n - 5)))
        else:
            silent.append(step)
        pos += n

    def mm(x):
        return f"{round(statistics.median(x)):6} {max(x):6}" if x else "     -      -"
    worse = sum(e > i for e, i in zip(edge, inner))
    return (f"{a[0]:7} {a[441]:7} {a[2205]:7} {a[pos - 1]:6} | {mm(edge)} | {mm(inner)} | "
            f"{worse:3}/{len(edge):<3} | {mm(silent)} | {max(map(abs, a)):6}")


def main():
    with tempfile.TemporaryDirectory() as folder:
        bindir = build(folder)
        suffix = ".exe" if sys.platform == "win32" else ""
        for kind, text in LINES:
            print(f"\n{'phonemes' if kind == 'p' else 'text'}: {text}")
            print(f"{'':15}  sample at 0, 10, 50 ms  last | edge med    max | inner med   max |"
                  " edge>in | pause med   max |   peak")
            for name in VARIANTS:
                print(f"{name:15} " + measure(os.path.join(bindir, name + suffix), folder, kind, text))
    return 0


if __name__ == "__main__":
    sys.exit(main())
