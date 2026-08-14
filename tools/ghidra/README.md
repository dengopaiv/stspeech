# Ghidra scripts

Drop these in your `ghidra_scripts` folder (Window -> Script Manager -> the
refresh arrows) and they show up under the `Import` and `Export` categories.

Between them they produce `original/STSPEECH.s`, so the listing the C is
checked against can be regenerated rather than taken on trust.

## `ImportAtariGEMDOS.py`

Imports an Atari ST GEMDOS executable — `.TOS`, `.PRG`, `.TTP`, `.APP`.

This is **not** the same format as a TOS ROM, even though both tend to end up
with a `.TOS` extension, and the ROM import scripts that circulate will appear
to work on one: a ROM starts with a `BRA` and a GEMDOS program starts with the
magic word `$601A`, so a `magic == 0x60` check passes either way. It then reads
a ROM header that is not there and fails with a memory conflict.

This script parses the real 28 byte program header, creates separate TEXT /
DATA / BSS blocks, applies the relocation table, and loads the DRI symbol
table if the linker left one behind. `STSPEECH.TOS` still carries its symbols,
which is where names like `speak`, `convword`, `typetab` and `spchbuff` come
from.

`BASE` at the top sets the load address. It defaults to 0 so that symbol
values, which are text relative, match the addresses in the listing.

## `DisassembleAndExportSTSpeech.py`

Disassembles the program properly and writes the listing out.

Ghidra's own analysis finds only a fraction of the code here, for two reasons:
roughly two thirds of the binary is tables and buffers, and the replay routines
are reached through the MFP timer vector rather than by a branch, so nothing
points at them. Sweeping "select all, disassemble" is worse than useless — it
turns the tables into nonsense.

So the script clears the known data regions, disassembles from every known
entry point, repeats until a pass finds nothing new, promotes the named
symbols to functions, and reports coverage before writing the file.

The region boundaries come from the program's own symbol table, so the split
between code and data is the author's rather than a guess. If you point this at
a different build, those addresses are the thing to revisit — they are the two
`DATA_REGIONS` entries at the top.
