"""Write the manufacturing files, drawings and parts lists.
SPDX-License-Identifier: GPL-3.0-or-later"""
import csv
import glob
import json
import os
import shutil
import subprocess
import zipfile

import design
from gen_lib import KI
from gen_sch import NAME

OUT = os.path.normpath(os.path.join(KI, ".."))
PCB, SCH = f"{KI}/{NAME}.kicad_pcb", f"{KI}/{NAME}.kicad_sch"
G = f"{OUT}/kerbers"


def cli(*a):
    subprocess.run(["kicad-cli", *a], check=True, stdout=subprocess.DEVNULL)


def main():
    shutil.rmtree(G, ignore_errors=True)
    os.makedirs(G)
    cli("pcb", "export", "gerbers", "--subtract-soldermask", "-l",
        "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.Silkscreen,B.Silkscreen,F.Mask,B.Mask,Edge.Cuts", "-o", G + "/", PCB)
    cli("pcb", "export", "drill", "--excellon-separate-th", "-o", G + "/", PCB)
    files = sorted(glob.glob(G + "/*"))
    job = json.load(open(next(f for f in files if f.endswith(".gbrjob"))))
    outer = {m["Name"]: m["Thickness"] for m in job["MaterialStackup"] if m["Type"] == "Copper"}
    assert outer["F.Cu"] >= .07 and outer["B.Cu"] >= .07, f"the job file must ask for 2 oz outer copper: {outer}"
    with zipfile.ZipFile(f"{G}/{NAME}-gerbers.zip", "w", zipfile.ZIP_DEFLATED) as z:
        for f in files:
            z.write(f, os.path.basename(f))
    for f in files:
        os.remove(f)
    cli("sch", "export", "pdf", "-o", f"{OUT}/schematic.pdf", SCH)
    cli("pcb", "export", "pos", "--format", "csv", "--units", "mm", "--side", "front", "--exclude-dnp", "-o", "/tmp/k80/pos.csv", PCB)
    fit = {p["ref"]: p for p in design.PARTS if p["lcsc"] and not p["dnp"]}
    with open("/tmp/k80/pos.csv") as f, open(f"{G}/{NAME}-cpl.csv", "w", newline="") as o:
        w = csv.writer(o, lineterminator="\n")
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        rows = [r for r in csv.DictReader(f) if r["Ref"] in fit]
        for r in rows:
            w.writerow([r["Ref"], r["PosX"] + "mm", r["PosY"] + "mm", "Top", r["Rot"]])
    assert {r["Ref"] for r in rows} == set(fit), set(fit) ^ {r["Ref"] for r in rows}
    groups = {}
    for p in design.PARTS:
        if p["kind"] not in ("TestPoint", "MountingHole"):
            groups.setdefault((p["value"] if p["kind"] not in ("SW_Push",) and not p["kind"].startswith("Conn") else p["mpn"],
                               p["fp"], p["mpn"], p["lcsc"], p["dnp"], p["note"]), []).append(p["ref"])
    with open(f"{OUT}/bom.csv", "w", newline="") as a, open(f"{G}/{NAME}-bom-jlcpcb.csv", "w", newline="") as j:
        a, j = csv.writer(a, lineterminator="\n"), csv.writer(j, lineterminator="\n")
        a.writerow(["Qty", "References", "Value", "Footprint", "MPN", "LCSC", "Fitted by", "Note"])
        j.writerow(["Comment", "Designator", "Footprint", "JLCPCB Part #"])
        for (v, fp, m, l, dnp, note), refs in groups.items():
            a.writerow([len(refs), " ".join(refs), v, fp.split(":")[1], m, l, "nobody (alternate)" if dnp else "assembler" if l else "hand", note])
            if l and not dnp:
                j.writerow([v, ",".join(refs), fp.split(":")[1], l])
    cli("pcb", "render", "--side", "top", "--quality", "high", "-w", "2000", "-h", "2000", "--zoom", "1", "-o", f"{OUT}/board.png", PCB)
    cli("pcb", "render", "--side", "bottom", "--quality", "high", "-w", "2000", "-h", "2000", "--zoom", "1", "-o", "/tmp/k80/bottom.png", PCB)


if __name__ == "__main__":
    main()
