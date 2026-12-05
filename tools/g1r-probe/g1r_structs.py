# Every script struct of the running game with its size and all properties (name, type, offset, element size): g1r_structs.txt
from g1r_lib import *
import sys
out = sys.argv[1] if len(sys.argv) > 1 else "g1r_structs.txt"
cname = {}
def cn(c):
    if c not in cname: cname[c] = oname(c) if c else "?"
    return cname[c]
n = 0
with open(out, "w", encoding="utf-8") as g:
    for o in all_objs():
        b = rd(o, 0x28)
        if not b: continue
        vt, fl, ii, c, ni, nn, ou = struct.unpack("<QIiQIiQ", b)
        if "Struct" not in cn(c): continue
        try: g.write("%s [%s] size %x: %s\n" % (name(ni), cn(c), struct.unpack("<i", rd(o + 0x58, 4))[0], "; ".join("%s %s@%x+%x" % (pc.replace("Property", ""), pn, po, pe) for pn, pc, po, pe, pf in props(o)))); n += 1
        except Exception as e: g.write("%s ERR %s\n" % (name(ni), e))
print("structs", n)
