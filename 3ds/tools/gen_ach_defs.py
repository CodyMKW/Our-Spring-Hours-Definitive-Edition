#!/usr/bin/env python3
"""Writes a 3ds-Achievements definitions.txt for the standalone Blossom Drop.

Usage: gen_ach_defs.py BlossomDrop.elf OUT_DIR [NM]
  - reads the achievement names/descriptions/points from 3ds/bd/source/bd_ach.c
  - finds the address of bd_ach_mem in the ELF (via nm) -> slot i lives at addr + 4*(1+i), a u32 that is 1 when earned
  - writes OUT_DIR/00040000000F7A02/definitions.txt   (line: ID address size expected name | description | points)
The address/format is modelled on LiamTrader43/3ds-Achievements; check against an existing definitions.txt there.
"""
import re, subprocess, sys, os
elf, out = sys.argv[1], sys.argv[2]
nm = sys.argv[3] if len(sys.argv) > 3 else "arm-none-eabi-nm"
src = os.path.join(os.path.dirname(__file__), "..", "bd", "source", "bd_ach.c")
rows = re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)",\s*(\d+)\s*\}', open(src).read())
addr = None
for l in subprocess.check_output([nm, elf], text=True).splitlines():
    p = l.split()
    if len(p) == 3 and p[2] == "bd_ach_mem": addr = int(p[0], 16)
if addr is None: sys.exit("bd_ach_mem not found in " + elf)
d = os.path.join(out, "00040000000F7A02"); os.makedirs(d, exist_ok=True)
with open(os.path.join(d, "definitions.txt"), "w") as f:
    for i, (n, ds, pts) in enumerate(rows, 1):
        f.write("%d  %08X  4  1  %s | %s | %s\n" % (i, addr + 4 * i, n, ds, pts))
print("wrote", len(rows), "achievements, bd_ach_mem at %08X" % addr)
