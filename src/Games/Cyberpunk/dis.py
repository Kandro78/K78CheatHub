# Disassembles functions of Cyberpunk2077.exe by address hash: py -3 cp_dis.py <hash|0xRVA>[:bytes] ...
import re
import sys
import pefile
import capstone

BIN = r"G:\SteamLibrary\steamapps\common\Cyberpunk 2077\bin\x64"
pe = pefile.PE(BIN + r"\Cyberpunk2077.exe", fast_load=True)
base = pe.OPTIONAL_HEADER.ImageBase
want = {}
for a in sys.argv[1:]:
    h, _, n = a.partition(":")
    want[h] = int(n or 400)
hashes = {str(int(h, 0)) for h in want if not h.lower().startswith("0xrva")}
found = {}
if hashes:
    with open(BIN + r"\cyberpunk2077_addresses.json", encoding="utf-8") as f:
        txt = f.read()
    for m in re.finditer(r'\{[^{}]*?"hash":\s*"(\d+)"[^{}]*?\}', txt):
        if m.group(1) in hashes:
            found[m.group(1)] = m.group(0)
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
for h, n in want.items():
    if h.lower().startswith("0xrva"):
        rva = int(h[5:], 16)
        print(f"== rva {rva:#x}")
    else:
        e = found.get(str(int(h, 0)))
        print("==", h, e)
        if not e:
            continue
        sec, off = re.search(r'"offset":\s*"(\d+):([0-9A-Fa-f]+)"', e).groups()
        rva = pe.sections[int(sec) - 1].VirtualAddress + int(off, 16)
    data = pe.get_data(rva, n)
    for i in md.disasm(data, base + rva):
        print(f"{i.address - base:#x}: {i.mnemonic} {i.op_str}")
