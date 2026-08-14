# Disassembles STSPEECH.TOS properly and writes out a listing.
#
# Roughly two thirds of this program is tables and buffers, and most of the
# code is reached only through the MFP timer vector rather than by a branch,
# so Ghidra's own analysis finds neither.  This script:
#
#   1. clears anything Ghidra turned into code inside the known data regions,
#   2. disassembles from every known entry point, repeating until nothing new
#      turns up (disassembling one region reveals branches into the next),
#   3. names the code symbols as functions,
#   4. writes a plain listing.
#
# Region boundaries come from the program's own symbol table, which the
# original linker left in the binary.
#
#@author
#@category Export
#@runtime Jython

from ghidra.program.model.listing import Instruction, Data
from ghidra.program.model.symbol import SourceType

# --- what is data, and must never be disassembled -------------------------
# start, end (exclusive), description
DATA_REGIONS = [
    (0x0043E, 0x017EE, "typetab + rule table"),
    (0x03AEA, 0x06CEC, "phoneme table, BUFFER, SPCHBUFF, rate/pitch bytes"),
]

# --- known code entry points ----------------------------------------------
# The symbol table gives most of these; the rest are the starts of runs that
# nothing branches to (interrupt handlers and the like).
CODE_SEEDS = [
    0x00000, 0x0000E, 0x0013A, 0x00196, 0x001AE, 0x001C0, 0x001DA,
    0x001F2, 0x00214, 0x00236, 0x0023E,
    0x017EE, 0x017FC, 0x020CA, 0x030E0, 0x03140, 0x03288,
]

# Symbols worth promoting to functions once their code exists.
CODE_SYMBOLS = ["start", "inlup", "textin", "convword", "moretodo", "nomatch",
                "chkprefi", "chksuffi", "gotmatch", "bpadb", "speak",
                "opwaves", "ophiss"]

MAX_PASSES = 16
WITH_ADDRESSES = True   # leading address column; strip with `cut -c11-`
UPPERCASE = True        # match the case of the existing STSPEECH.s
BYTES_PER_DC = 8


def case(s):
    return s.upper() if UPPERCASE else s


flat = ghidra.program.flatapi.FlatProgramAPI(currentProgram)
listing = currentProgram.getListing()
symtab = currentProgram.getSymbolTable()
mem = currentProgram.getMemory()
monitor_ = monitor

text = None
for b in mem.getBlocks():
    if b.getName() == "TEXT":
        text = b
if text is None:
    text = mem.getBlocks()[0]

TEXT_START = text.getStart().getOffset()
TEXT_END = text.getEnd().getOffset() + 1


def addr(off):
    return flat.toAddr(off)


def in_data(off):
    for lo, hi, _ in DATA_REGIONS:
        if lo <= off < hi:
            return True
    return False


def is_code(off):
    return listing.getInstructionContaining(addr(off)) is not None


# -- 1. take the tables back off Ghidra ------------------------------------
for lo, hi, name in DATA_REGIONS:
    flat.clearListing(addr(lo), addr(hi - 1))
    print("cleared %-46s 0x%05X..0x%05X" % (name, lo, hi - 1))

# -- 2. disassemble, repeatedly --------------------------------------------
for off in CODE_SEEDS:
    if not in_data(off):
        flat.disassemble(addr(off))

for p in range(MAX_PASSES):
    before = sum(1 for o in range(TEXT_START, TEXT_END, 2)
                 if not in_data(o) and is_code(o))
    seeded = 0
    off = TEXT_START
    while off < TEXT_END:
        if monitor_.isCancelled():
            break
        if in_data(off) or is_code(off):
            off += 2
            continue
        # start of an undefined run outside the data regions
        if flat.disassemble(addr(off)):
            seeded += 1
        off += 2
    after = sum(1 for o in range(TEXT_START, TEXT_END, 2)
                if not in_data(o) and is_code(o))
    print("pass %2d: seeded %4d, code words %d -> %d" % (p + 1, seeded,
                                                         before, after))
    if after == before:
        break

# -- 3. functions for the named entry points --------------------------------
made = 0
for name in CODE_SYMBOLS:
    for sym in symtab.getGlobalSymbols(name):
        a = sym.getAddress()
        if listing.getInstructionAt(a) is not None and \
                flat.getFunctionAt(a) is None:
            try:
                flat.createFunction(a, name)
                made += 1
            except:
                pass
print("created %d functions" % made)

# -- 4. coverage report -----------------------------------------------------
code_bytes = 0
undef_bytes = 0
off = TEXT_START
while off < TEXT_END:
    if in_data(off):
        off += 1
        continue
    ins = listing.getInstructionAt(addr(off))
    if ins is not None:
        code_bytes += ins.getLength()
        off += ins.getLength()
    else:
        undef_bytes += 1
        off += 1
data_bytes = sum(hi - lo for lo, hi, _ in DATA_REGIONS)
print("\ncoverage: %d bytes code, %d bytes data, %d bytes still undefined"
      % (code_bytes, data_bytes, undef_bytes))

# -- 5. write the listing ---------------------------------------------------
out_file = askFile("Save assembly listing as", "Save")


def fmt_dc(row):
    parts = []
    run = ""
    for v in row:
        if 0x20 <= v < 0x7F and v != ord("'"):
            run += chr(v)
        else:
            if run:
                parts.append("'%s'" % run)
                run = ""
            parts.append("$%02X" % v)
    if run:
        parts.append("'%s'" % run)
    return "%-10s%s" % (case("dc.b"), ",".join(parts))


fh = open(out_file.getAbsolutePath(), "w")
written = 0
try:
    off = TEXT_START
    while off < TEXT_END:
        if monitor_.isCancelled():
            break
        a = addr(off)

        sym = symtab.getPrimarySymbol(a)
        if sym is not None:
            fh.write("%s%s:\n" % ("          " if WITH_ADDRESSES else "",
                                  sym.getName()))

        prefix = ("%08X  " % off) if WITH_ADDRESSES else "  "

        ins = listing.getInstructionAt(a)
        if ins is not None:
            ops = []
            for i in range(ins.getNumOperands()):
                ops.append(ins.getDefaultOperandRepresentation(i))
            fh.write("%s%-10s%s\n" % (prefix, case(ins.getMnemonicString()),
                                      ",".join(ops)))
            off += ins.getLength()
        else:
            row = []
            base = off
            n = 0
            while n < BYTES_PER_DC and off < TEXT_END and \
                    listing.getInstructionAt(addr(off)) is None:
                if n and symtab.getPrimarySymbol(addr(off)) is not None:
                    break
                row.append(mem.getByte(addr(off)) & 0xFF)
                off += 1
                n += 1
            fh.write("%s%s\n" % (("%08X  " % base) if WITH_ADDRESSES else "  ",
                                 fmt_dc(row)))
        written += 1
finally:
    fh.close()

print("wrote %d lines to %s" % (written, out_file.getAbsolutePath()))
