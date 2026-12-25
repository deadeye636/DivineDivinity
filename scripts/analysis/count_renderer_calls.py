"""Group div.exe's uses of the renderer objects by the vtable offset they call. Read-only.
Usage: count_renderer_calls.py game/original/div.exe
Follows registers linearly from each load; sites it cannot follow are listed as 'unresolved'."""
import collections
import re
import struct
import sys

import capstone
import pefile

pe = pefile.PE(sys.argv[1])
base = pe.OPTIONAL_HEADER.ImageBase
image = bytes(pe.get_memory_mapped_image())
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
MEMORY = re.compile(r'dword ptr \[(e..)(?: \+ (\w+))?\]')


def resolve(start):
    """Return the called vtable offset for the object loaded at file position start."""
    regs = {}  # register -> 'obj' | 'vtable' | offset of a method pointer
    for n, ins in enumerate(md.disasm(image[start:start + 160], base + start)):
        op = ins.op_str
        dest = re.fullmatch(r'(e[a-ds][xpi]), (.+)', op)
        if n == 0:
            regs[dest[1]] = 'obj'
            continue
        if ins.mnemonic == 'call':
            mem = MEMORY.fullmatch(op)
            if mem and regs.get(mem[1]) == 'vtable':
                return hex(int(mem[2] or '0', 0))
            if isinstance(regs.get(op), int):
                return hex(regs[op])
            if op.startswith('0x') and regs.get('ecx') == 'obj':
                return 'to ' + op
            for reg in ('eax', 'ecx', 'edx'):
                regs.pop(reg, None)
            continue
        if ins.mnemonic == 'mov' and dest:
            mem, value = MEMORY.fullmatch(dest[2]), None
            if mem:
                offset = int(mem[2] or '0', 0)
                if regs.get(mem[1]) == 'obj' and offset == 0:
                    value = 'vtable'
                elif regs.get(mem[1]) == 'vtable':
                    value = offset
            else:
                value = regs.get(dest[2])
            regs.pop(dest[1], None)
            if value is not None:
                regs[dest[1]] = value
        elif dest and ins.mnemonic not in ('cmp', 'test'):
            regs.pop(dest[1], None)
        if ins.mnemonic.startswith('ret') or ins.mnemonic == 'jmp':
            break
    return 'unresolved'


for address in (0x746a50, 0x746a54, 0x746a58, 0x746a5c, 0x746a60):
    needle, pos, groups = struct.pack('<I', address), -1, collections.defaultdict(list)
    while (pos := image.find(needle, pos + 1)) >= 0:
        # Start of the load: a1 imm32 (mov eax) or 8b /r disp32
        if image[pos - 1] == 0xA1:
            start = pos - 1
        elif image[pos - 2] == 0x8B and image[pos - 1] & 0xC7 == 5:
            start = pos - 2
        else:
            groups['not a load'].append(base + pos)
            continue
        groups[resolve(start)].append(base + start)
    print('==', hex(address))
    for key, sites in sorted(groups.items(), key=lambda g: -len(g[1])):
        print(f'{key:14} {len(sites):4}', ' '.join(map(hex, sites[:12])))
