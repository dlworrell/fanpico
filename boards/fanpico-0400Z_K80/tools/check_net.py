"""Compare the netlist KiCad reads from the schematic with design.py."""
import re, subprocess, sys, design
from gen_sch import parse, KI, NAME
subprocess.run(["kicad-cli", "sch", "export", "netlist", "-o", "/tmp/n.net", f"{KI}/{NAME}.kicad_sch"], check=True, stdout=subprocess.DEVNULL)
t = parse(open("/tmp/n.net").read())[0]
nets = next(e for e in t if e[0] == "nets")
got = {}
for n in nets[1:]:
    name = n[2][1].strip('"').lstrip("/")
    for k in n[3:]:
        if k[0] == "node":
            got[(k[1][1].strip('"'), k[2][1].strip('"'))] = name
want = {(p["ref"], k): v for p in design.PARTS for k, v in p["pins"].items()}
bad = [(k, v, got.get(k)) for k, v in want.items() if (v != got.get(k) if v else not str(got.get(k, "unconnected")).startswith("unconnected"))]
print(len(want), "pins compared,", len(bad), "differences", bad[:10])
sys.exit(bool(bad))
