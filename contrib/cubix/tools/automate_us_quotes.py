#!/usr/bin/env python3
"""
Automate RFQs & Instant-Quote Staging for FANPICO-0400Z_K80 (Rev B)
Offline mode stages files only; no quote is submitted. Run from any directory.
Experimental live mode requires explicit vendor endpoint URLs and credentials.

Usage:
  python3 contrib/cubix/tools/automate_us_quotes.py --out-dir rfq_packages
  # --live-api is optional and not qualified against live vendor services.
"""

import argparse
import json
import os
import urllib.request
import urllib.error
from datetime import datetime
from pathlib import Path
import zipfile

REPO_ROOT = Path(__file__).resolve().parents[3]
BOARD_DIR = REPO_ROOT / "boards" / "fanpico-0400Z_K80"
PCBWAY_DIR = BOARD_DIR / "pcbway"
KICAD_DIR = BOARD_DIR / "kicad"
GERBER = BOARD_DIR / "kerbers" / "fanpico-0400Z_K80-gerbers.zip"
CUBIX_DIR = REPO_ROOT / "contrib" / "cubix"
DUCT_DIR = CUBIX_DIR / "duct"
CASE_SOURCE = BOARD_DIR / "tools" / "gen_case_unified.py"

REQUIRED_PCBA = [
    GERBER,
    PCBWAY_DIR / "fanpico-0400Z_K80-pcbway-bom.xlsx",
    PCBWAY_DIR / "fanpico-0400Z_K80-pcbway-centroid.csv",
    PCBWAY_DIR / "fanpico-0400Z_K80-pcbway-instructions.pdf",
    PCBWAY_DIR / "instructions.md",
    KICAD_DIR / "fanpico-0400Z_K80.kicad_pcb",
    KICAD_DIR / "fanpico-0400Z_K80.kicad_sch",
    KICAD_DIR / "fanpico-0400Z_K80.kicad_pro",
    KICAD_DIR / "fp-lib-table",
    KICAD_DIR / "sym-lib-table",
]
DUCT_PARTS = ("0-fit-check-print-first", "1-half-a-plug-side",
              "2-half-b-cover-side", "3-guide-vane")
REQUIRED_MECH = [
    *(DUCT_DIR / ext / f"{stem}.{ext}"
      for ext in ("step", "stl") for stem in DUCT_PARTS),
    DUCT_DIR / "LICENSE",
    DUCT_DIR / "README.md",
    DUCT_DIR / "source" / "duct_standalone.py",
    CASE_SOURCE,
    CUBIX_DIR / "requirements-cad.lock.txt",
    CUBIX_DIR / "UNIFIED_BUILD.md",
]

# Set via env vars or replace locally before running --live-api
MOUSER_API_URL = os.getenv("MOUSER_API_URL", "MOUSER_SEARCH_ENDPOINT")
MACROFAB_API_URL = os.getenv("MACROFAB_API_URL", "MACROFAB_PCBS_ENDPOINT")


def build_vendor_packages(out_dir: Path) -> dict:
    """Create local RFQ ZIPs; fail before writing if a required file is absent."""
    missing = [str(p.relative_to(REPO_ROOT)) for p in REQUIRED_PCBA + REQUIRED_MECH
               if not p.is_file()]
    if missing:
        raise FileNotFoundError("Missing RFQ source files: " + ", ".join(missing))
    with zipfile.ZipFile(GERBER) as gerbers:
        if not gerbers.namelist() or gerbers.testzip() is not None:
            raise ValueError("Gerber archive empty or damaged")
    out_dir.mkdir(parents=True, exist_ok=True)
    ts = datetime.now().strftime("%Y%m%d")

    pcba_zip = out_dir / f"FANPICO-0400Z_K80-RevB-US-PCBA-{ts}.zip"
    with zipfile.ZipFile(pcba_zip, "w", zipfile.ZIP_DEFLATED) as zf:
        # Include complete PCBWay inputs, Gerber ZIP and all KiCad project
        # libraries. Do not mix alternative JLC assembly files into the RFQ.
        for folder in (PCBWAY_DIR, KICAD_DIR):
            for p in sorted(folder.rglob("*")):
                if p.is_file():
                    zf.write(p, arcname=p.relative_to(BOARD_DIR).as_posix())
        zf.write(GERBER, arcname=GERBER.relative_to(BOARD_DIR).as_posix())
        for name in ("README.md", "bom.csv", "schematic.pdf"):
            p = BOARD_DIR / name
            if p.is_file():
                zf.write(p, arcname=name)

        rfq_note = f"""RFQ: FANPICO-0400Z_K80 Rev B — Turnkey US PCBA Quote (5 assembled, first article approval before 4 follow-on)
Date: {datetime.now().strftime("%Y-%m-%d")}
Board Size: 100.0 mm x 100.0 mm, 4-Layer FR-4 TG150, 1.6 mm thickness
Copper Weight: OUTER LAYERS 2 OZ FINISHED, INNER LAYERS 1 OZ (MANDATORY — DO NOT REDUCE)
Surface Finish: ENIG | Solder Mask: Red | Silkscreen: White
Quote only; no production authorization. Bare PCB IPC Class 2.
Workmanship Standard: IPC-A-610 Class 3 (include Certificate of Conformance + X-Ray report for U1 VQFN-24 & U11-U14 WSON-8)
Critical Assembly Notes:
  - Leave U3 unpopulated (DNP). U2 (Pololu 3782) and U3 are mutually exclusive.
  - U1 (TPS259824ONRGER) has two split thermal pads (12V & GND): use exact paste apertures, do not bridge.
  - U35 (TLP290) is an isolation barrier: keep creepage zone around J5/U35 spotless and flux-free.
  - No substitutions on 'NO' BOM lines (exact TI eFuse/watchdog suffixes required).
  - Do NOT flash firmware; execute the 27-step unpowered/bench functional test in instructions.md.
"""
        zf.writestr("US_PCBA_RFQ_SPEC.txt", rfq_note)

    mech_zip = out_dir / f"FANPICO-0400Z_K80-RevB-US-MECH-CAD-{ts}.zip"
    with zipfile.ZipFile(mech_zip, "w", zipfile.ZIP_DEFLATED) as zf:
        # Preserve the existing Rev 2 quote geometry, with source and attribution.
        # Optional swirl rings are deliberately excluded from the initial quote.
        for p in REQUIRED_MECH:
            zf.write(p, arcname=p.relative_to(REPO_ROOT).as_posix())

        mech_spec = """RFQ: FANPICO-0400Z_K80 Mechanical Parts (Xometry / Protolabs Instant Quote)
1. K80 J-Shaped Intake Ducts (duct_standalone.py):
   - Quote 1 fit coupon + 1 pilot set (Half A + Half B + Two-Blade Guide Vane),
     then 3 further sets only after fit/thermal verification; use original Rev 2 files.
   - STEP is master; STL is an alternate representation, not a second part.
   - Process: SLS Nylon PA12 (or MJF PA12), dyed black, bead-blasted, heat deflection >= 150C
2. K80 Long Air-Guide Sleeves:
   - Qty 4 Full-Length Sleeves (SLS Nylon PA12 / MJF PA12)
   - DESIGN NOT INCLUDED; hold pricing until dimensions/geometry are available.
3. Controller Enclosure (gen_case_unified.py):
   - Generator and pinned dependencies included; physical fit and manufacturing
     qualification pending, no enclosure STEP/STL attached in this RFQ.
   - Quote only after approved exports are supplied.
   - Option A (Plastic): Qty 1 Bottom + Qty 1 Lid in SLS Nylon PA12 (--variant plastic)
   - Option B (Metal): Qty 1 Bottom + Qty 1 Lid in CNC 6061-T6 Aluminum, bead-blast + black anodize, M3x0.5 tapped holes (--variant cnc)
   - Plus Qty 1 Laser-Cut 1.5 mm Clear Cast Acrylic LCD Lens (64.0 x 50.0 mm)
"""
        zf.writestr("US_MECH_RFQ_SPEC.txt", mech_spec)

    return {"pcba_zip": str(pcba_zip), "mech_zip": str(mech_zip)}


def query_mouser_api(mpns: list[str], api_key: str) -> list[dict]:
    url = f"{MOUSER_API_URL}?apiKey={api_key}"
    results = []
    for mpn in mpns:
        payload = json.dumps({"SearchByPartRequest": {"mouserPartNumber": mpn}}).encode("utf-8")
        req = urllib.request.Request(url, data=payload, headers={"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(req, timeout=15) as resp:
                data = json.loads(resp.read().decode("utf-8"))
                parts = data.get("SearchResults", {}).get("Parts", [])
                if parts:
                    p = parts[0]
                    breaks = p.get("PriceBreaks", [])
                    unit_price = breaks[0]["Price"] if breaks else "N/A"
                    results.append({
                        "mpn": mpn,
                        "mouser_pn": p.get("MouserPartNumber"),
                        "stock": p.get("Availability"),
                        "unit_price": unit_price,
                        "lead_time": p.get("LeadTime"),
                    })
                else:
                    results.append({"mpn": mpn, "mouser_pn": "NOT_FOUND", "stock": "0", "unit_price": "N/A"})
        except Exception as exc:
            results.append({"mpn": mpn, "error": str(exc)})
    return results


def submit_macrofab_rfq(api_token: str) -> dict:
    payload = json.dumps({
        "name": "FANPICO-0400Z_K80-RevB",
        "description": "4-fan Tesla K80 controller, 4L 2oz outer Cu, IPC-A-610 Class 3",
        "layers": 4,
        "copper_weight_outer_oz": 2,
        "copper_weight_inner_oz": 1,
        "finish": "ENIG",
        "solder_mask": "RED",
        "silkscreen": "WHITE",
    }).encode("utf-8")
    req = urllib.request.Request(
        MACROFAB_API_URL,
        data=payload,
        headers={
            "Authorization": f"Bearer {api_token}",
            "Content-Type": "application/json",
        },
        method="POST",
    )
    try:
        with urllib.request.urlopen(req, timeout=20) as resp:
            return json.loads(resp.read().decode("utf-8"))
    except urllib.error.HTTPError as e:
        return {"status": "http_error", "code": e.code, "body": e.read().decode("utf-8", errors="ignore")}
    except Exception as exc:
        return {"status": "error", "detail": str(exc)}


def main():
    parser = argparse.ArgumentParser(description="Bundle & automate US manufacturer quotes for FANPICO-0400Z_K80.")
    parser.add_argument("--out-dir", default="rfq_packages", help="Directory to write vendor upload ZIPs & reports")
    parser.add_argument("--live-api", action="store_true", help="Call Mouser / MacroFab APIs using env tokens")
    args = parser.parse_args()

    out_dir = Path(args.out_dir)
    try:
        bundles = build_vendor_packages(out_dir)
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        parser.error(str(exc))
    print(f"[OK] Built US PCBA upload bundle: {bundles['pcba_zip']}")
    print(f"[OK] Built US Mech/CAD upload bundle: {bundles['mech_zip']}")

    critical_mpns = [
        "TPS259824ONRGER", "TPS259540DSGR", "TPS2553DBVR-1", "TPS3823A-33DBVR",
        "SN74AHCT126PWR", "SN74HC74DR", "IRF4905STRLPBF", "TLP290(GB-TP,SE",
        "FFB0412VN-00", "DS18B20+",
    ]

    if args.live_api:
        mouser_key = os.getenv("MOUSER_API_KEY")
        if mouser_key and MOUSER_API_URL.startswith("https://"):
            m_res = query_mouser_api(critical_mpns, mouser_key)
            (out_dir / "mouser_live_quote.json").write_text(json.dumps(m_res, indent=2))
            print(f"[OK] Saved {out_dir / 'mouser_live_quote.json'}")
        else:
            print("[SKIP] Set MOUSER_API_KEY and a verified HTTPS MOUSER_API_URL to fetch live US component pricing.")

        macrofab_token = os.getenv("MACROFAB_API_TOKEN")
        if macrofab_token and MACROFAB_API_URL.startswith("https://"):
            mf_res = submit_macrofab_rfq(macrofab_token)
            (out_dir / "macrofab_quote_response.json").write_text(json.dumps(mf_res, indent=2))
            print(f"[OK] Saved {out_dir / 'macrofab_quote_response.json'}")
        else:
            print("[SKIP] Set MACROFAB_API_TOKEN and a verified HTTPS MACROFAB_API_URL to push PCBA RFQ to MacroFab.")


if __name__ == "__main__":
    main()
