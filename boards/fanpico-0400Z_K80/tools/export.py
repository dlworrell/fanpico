"""Write the manufacturing files, drawings and parts lists.
SPDX-License-Identifier: GPL-3.0-or-later"""
import csv
import glob
import json
import os
import shutil
import subprocess
import zipfile

import openpyxl
from openpyxl.styles import Alignment, Font

import design
from gen_lib import KI
from gen_sch import NAME

OUT = os.path.normpath(os.path.join(KI, ".."))
PCB, SCH = f"{KI}/{NAME}.kicad_pcb", f"{KI}/{NAME}.kicad_sch"
G = f"{OUT}/kerbers"


def cli(*a):
    subprocess.run(["kicad-cli", *a], check=True, stdout=subprocess.DEVNULL)


MAKERS = [("06", "UNI-ROYAL"), ("FRC", "FOJAN"), ("CC", "YAGEO"), ("TPS", "Texas Instruments"), ("SN74LVC", "UMW or Texas Instruments"),
          ("SN74", "Texas Instruments"), ("IRF", "Infineon"), ("0468", "Littelfuse"), ("TS-", "XKB Connection"), ("1715721", "Phoenix Contact"),
          ("4705", "Molex"), ("B2B", "JST"), ("B3B", "JST"), ("B4B", "JST"), ("BAT54S", "Nexperia"), ("BAT54A", "onsemi"), ("CDSOT", "Bourns"),
          ("AO3", "Alpha & Omega"), ("TLP290", "Toshiba"), ("RP2350", "Waveshare"), ("1139", "Seeed Studio"), ("Pololu", "Pololu"), ("PPTC", "Sullins")]
HAND_MPN = {"J3": "PPTC091LFBN-RC", "U2": "3782"}
FREE = {"R": "Yes: same value, 1 %, 0603", "C": "Yes: same value, size, dielectric, and equal or higher voltage",
        "C_Polarized": "Yes: 100 uF, 25 V or more, same size", "LED": "Yes: same colour and size"}


def pcbway(pos):
    """Turnkey parts list and centroid file in PCBWay's layout.  PCBWay fits the modules too."""
    d = f"{OUT}/pcbway"
    os.makedirs(d, exist_ok=True)
    groups = {}
    for p in design.PARTS:
        if p["kind"] not in ("TestPoint", "MountingHole") and not p["dnp"]:
            groups.setdefault((p["mpn"], p["fp"].split(":")[1], p["lcsc"], p["kind"]), []).append(p)
    wb = openpyxl.Workbook()
    ws = wb.active
    ws.title = "BOM"
    ws.append(["Item #", "Designator", "Qty", "Manufacturer", "Mfg Part #", "Description / Value", "Package/Footprint",
               "Type", "Distributor Part # (LCSC)", "Substitute allowed?", "Instructions"])
    tht = set()
    for n, ((mpn, fp, lcsc, kind), ps) in enumerate(groups.items(), 1):
        refs = [p["ref"] for p in ps]
        through = kind.startswith(("Conn_", "Screw")) or ps[0]["hand"]
        if through:
            tht |= set(refs)
        part = HAND_MPN.get(refs[0], mpn)
        maker = next((m for k, m in [("3782", "Pololu")] + MAKERS if part.startswith(k)), "See distributor part")
        note = "Module. Solder on its 2.54 mm pin headers, see instructions" if refs[0] in ("U2", "U4", "U5") else \
               "Two separate thermal pads. X-ray" if refs[0] == "U1" else "X-ray" if refs[0] == "U11" else ""
        ws.append([n, ", ".join(refs), len(refs), maker, part, ps[0]["value"] if len({p["value"] for p in ps}) == 1 else kind, fp,
                   "THT" if through else "SMD", lcsc, FREE.get(kind, "NO. Ask first"), note])
    for c in ws[1]:
        c.font = Font(bold=True)
    for col, w in zip("ABCDEFGHIJK", (7, 44, 6, 26, 24, 26, 48, 7, 18, 44, 50)):
        ws.column_dimensions[col].width = w
        for c in ws[col]:
            c.alignment = Alignment(wrap_text=True, vertical="top")
    ws.freeze_panes = "A2"
    wb.save(f"{d}/{NAME}-pcbway-bom.xlsx")
    with open(f"{d}/{NAME}-pcbway-centroid.csv", "w", newline="") as o:
        w = csv.writer(o, lineterminator="\n")
        w.writerow(["Designator", "Footprint", "Mid X (mm)", "Mid Y (mm)", "Rotation", "Layer"])
        smd = [r for r in pos if r["Ref"] not in tht]
        for r in smd:
            w.writerow([r["Ref"], r["Package"], f'{float(r["PosX"]):.3f}', f'{float(r["PosY"]):.3f}', f'{float(r["Rot"]):.0f}', "Top"])
    want = {p["ref"] for ps in groups.values() for p in ps}
    assert {r["Ref"] for r in smd} | tht == want, want ^ ({r["Ref"] for r in smd} | tht)
    print(len(groups), "part types,", len(smd), "SMD,", len(tht), "through-hole")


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
        pos = list(csv.DictReader(f))
        rows = [r for r in pos if r["Ref"] in fit]
        for r in rows:
            w.writerow([r["Ref"], r["PosX"] + "mm", r["PosY"] + "mm", "Top", r["Rot"]])
    assert {r["Ref"] for r in rows} == set(fit), set(fit) ^ {r["Ref"] for r in rows}
    pcbway(pos)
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
