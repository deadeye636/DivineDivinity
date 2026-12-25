"""Disassemble parts of a 32-bit PE file and look up references. Read-only.

pe_inspect.py <pe> func <address> [max]   function from address to its last ret
pe_inspect.py <pe> xref <address>         places holding the address as a 32-bit value
pe_inspect.py <pe> callers <address>      direct callers (call/jmp rel32)
pe_inspect.py <pe> string <text>          find a string
pe_inspect.py <pe> exports                list exports
"""
import struct
import sys

import capstone
import pefile

pe = pefile.PE(sys.argv[1])
base = pe.OPTIONAL_HEADER.ImageBase
image = pe.get_memory_mapped_image()
mode = sys.argv[2]
arg = sys.argv[3] if len(sys.argv) > 3 else ''
text = next(s for s in pe.sections if s.Characteristics & 0x20000000)
text_start, text_end = text.VirtualAddress, text.VirtualAddress + text.Misc_VirtualSize
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
imports = {i.address: (i.name or b'?').decode()
           for e in getattr(pe, 'DIRECTORY_ENTRY_IMPORT', []) for i in e.imports}


def find_all(needle):
    pos = -1
    while (pos := image.find(needle, pos + 1)) >= 0:
        yield pos


if mode == 'func':
    start = int(arg, 16)
    limit = int(sys.argv[4]) if len(sys.argv) > 4 else 400
    furthest = start
    for n, ins in enumerate(md.disasm(bytes(image[start - base:start - base + 20000]), start)):
        note = next((f' ; {name}' for addr, name in imports.items() if hex(addr) in ins.op_str), '')
        print(f'{ins.address:08x} {ins.mnemonic} {ins.op_str}{note}')
        if ins.mnemonic.startswith('j') and ins.op_str.startswith('0x'):
            furthest = max(furthest, int(ins.op_str, 16))
        if (ins.mnemonic.startswith('ret') and ins.address >= furthest) or n + 1 >= limit:
            break
elif mode == 'xref':
    for pos in find_all(struct.pack('<I', int(arg, 16))):
        print(hex(base + pos))
elif mode == 'callers':
    target = int(arg, 16)
    for pos in range(text_start, text_end - 5):
        if image[pos] in (0xE8, 0xE9) and base + pos + 5 + struct.unpack_from('<i', image, pos + 1)[0] == target:
            print(hex(base + pos))
elif mode == 'string':
    for pos in find_all(arg.encode()):
        print(hex(base + pos), image[pos:pos + 60].split(b'\0')[0])
elif mode == 'exports':
    for symbol in pe.DIRECTORY_ENTRY_EXPORT.symbols:
        print(hex(base + symbol.address), symbol.name.decode())
else:
    sys.exit(__doc__)
