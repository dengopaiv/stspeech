# Imports an Atari ST GEMDOS executable (.TOS / .PRG / .TTP / .APP) into Ghidra.
#
# This is NOT the same format as a TOS ROM, even though both end up with a .TOS
# extension.  A ROM image starts with a BRA and carries an OS header; a GEMDOS
# program starts with the magic word $601A and carries a 28 byte program header
# followed by text, data, a DRI symbol table and a relocation table.
#
# The script creates separate TEXT / DATA / BSS blocks, applies the relocation
# table, and - if the linker left one behind - loads the symbol table so the
# original author's names show up in the listing.
#
#@author
#@category Import
#@runtime Jython

import jarray
import ghidra
from ghidra.program.model.symbol import SourceType

# Where to map the program.  GEMDOS decides this at run time, so anything is
# legal; 0 is convenient because symbol values are text relative and therefore
# match the addresses you see in the listing.
BASE = 0x00000000

HEADER_LEN = 28
SYMBOL_LEN = 14


def be(data, off, size):
    """Big-endian unsigned integer out of a Jython signed byte array."""
    v = 0
    for i in range(size):
        v = (v << 8) | (data[off + i] & 0xFF)
    return v


file = askFile("Select an Atari GEMDOS executable", "Import")

lang = getDefaultLanguage(
    ghidra.program.model.lang.Processor.findOrPossiblyCreateProcessor("68000"))
program = importFileAsBinary(file, lang, lang.getDefaultCompilerSpec())

txn = program.startTransaction("Import GEMDOS executable")
try:
    mem = program.getMemory()
    flat = ghidra.program.flatapi.FlatProgramAPI(program)
    monitor = ghidra.util.task.TaskMonitor.DUMMY

    # Pull the whole file out of the block the binary importer made.
    raw = mem.getBlocks()[0]
    size = int(raw.getSize())
    data = jarray.zeros(size, 'b')
    mem.getBytes(raw.getStart(), data)

    magic = be(data, 0, 2)
    if magic != 0x601A:
        raise Exception(
            "Not a GEMDOS executable (magic is $%04X, expected $601A). "
            "If this is a TOS ROM image, use the ROM import script instead."
            % magic)

    tlen = be(data, 2, 4)
    dlen = be(data, 6, 4)
    blen = be(data, 10, 4)
    slen = be(data, 14, 4)
    absflag = be(data, 26, 2)

    print("GEMDOS: text=%d data=%d bss=%d symbols=%d absflag=%d"
          % (tlen, dlen, blen, slen, absflag))

    if HEADER_LEN + tlen + dlen > size:
        raise Exception("Header describes more text/data than the file holds.")

    # Drop the flat import; the real blocks replace it.
    mem.removeBlock(raw, monitor)

    text_addr = flat.toAddr(BASE)
    data_addr = flat.toAddr(BASE + tlen)
    bss_addr = flat.toAddr(BASE + tlen + dlen)

    def initialised(name, addr, length, src_off, write):
        blk = mem.createInitializedBlock(name, addr, length, 0, monitor, False)
        mem.setBytes(addr, data[src_off:src_off + length])
        blk.setRead(True)
        blk.setWrite(write)
        blk.setExecute(name == "TEXT")
        return blk

    initialised("TEXT", text_addr, tlen, HEADER_LEN, False)
    if dlen > 0:
        initialised("DATA", data_addr, dlen, HEADER_LEN + tlen, True)
    if blen > 0:
        bss = mem.createUninitializedBlock("BSS", bss_addr, blen, False)
        bss.setRead(True)
        bss.setWrite(True)

    # Relocation table: a long giving the first fixup, then bytes - 0 ends the
    # table, 1 skips 254 bytes, anything else advances that far and fixes up.
    # Each fixup adds the load address to the long stored there.
    if absflag == 0:
        roff = HEADER_LEN + tlen + dlen + slen
        fixups = 0
        if roff + 4 <= size:
            pos = be(data, roff, 4)
            if pos != 0:
                todo = [pos]
                i = roff + 4
                while i < size:
                    b = data[i] & 0xFF
                    i += 1
                    if b == 0:
                        break
                    if b == 1:
                        pos += 254
                        continue
                    pos += b
                    todo.append(pos)
                if BASE != 0:
                    for off in todo:
                        a = text_addr.add(off)
                        mem.setInt(a, mem.getInt(a) + BASE)
                fixups = len(todo)
        print("relocations: %d fixups%s"
              % (fixups, "" if BASE else " (base 0, nothing to patch)"))

    # DRI symbol table: 8 byte name, 2 byte type, 4 byte value.
    if slen > 0:
        soff = HEADER_LEN + tlen + dlen
        added = 0
        for i in range(slen // SYMBOL_LEN):
            e = soff + i * SYMBOL_LEN
            name = "".join(chr(data[e + k] & 0xFF) for k in range(8))
            name = name.replace("\x00", " ").strip()
            typ = be(data, e + 8, 2)
            val = be(data, e + 10, 4)
            if not name or (typ & 0x8000) == 0:
                continue
            # 0x0200 text, 0x0400 data, 0x0100 bss - all relative to the load
            # address; anything else (an equate, say) is left alone.
            if typ & (0x0200 | 0x0400 | 0x0100):
                try:
                    flat.createLabel(flat.toAddr(BASE + val), name, True,
                                     SourceType.IMPORTED)
                    added += 1
                except:
                    print("  could not place symbol %s at 0x%X" % (name, val))
        print("symbols: %d labels created" % added)

    # Entry point is the first byte of text.
    flat.createLabel(text_addr, "_start", True, SourceType.IMPORTED)
    flat.addEntryPoint(text_addr)
    flat.disassemble(text_addr)

finally:
    program.endTransaction(txn, True)

openProgram(program)
