from g1r_lib import *
import capstone, re
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
inst = []
cdo = None
for o in all_objs():
    n = oname(o)
    if n == "Default__Object": cdo = o
    c = cls(o)
    if c and oname(c) in ("CheatModeSubsystem", "G1RGameInstance", "GameViewportClient", "G1RGameViewportClient") or n.startswith("CheatModeSubsystem"): inst.append((hex(o), n, oname(c), full(outer(o))))
print(inst[:12])
vt = q(cdo); print("UObject vtable exe+%x" % (vt - BASE))
for slot in range(0x38, 0x60):
    f = q(vt + slot * 8); code = rd(f, 0x400); txt = []
    for ins in md.disasm(code, f):
        txt.append(ins.mnemonic + " " + ins.op_str)
        if ins.mnemonic in ("ret", "int3") and len(txt) > 3: break
    t = "\n".join(txt)
    hit = [k for k in ("+ 0xb0]", "+ 0xd8]", "0x400") if k in t]
    print("slot %x exe+%x len %d %s" % (slot, f - BASE, len(txt), hit))
