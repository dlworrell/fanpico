# FANPICO-0400Z_K80 unified build plans (Rev B draft)

Donovan Worrell's four-card Cubix Xpander cooling project adds the RP2350-Zero
controller, four 40 mm high-static-pressure PWM fan channels, four per-card
1-Wire buses for eight temperature probes, PCBWay manufacturing files, the
ESP32-C3 bridge and parametric enclosure and J-shaped duct sources to Fanpico.

**Prototype / review only. No production, flash or powered K80 authorization.**
The PCB, ducts and enclosure have not been physically qualified. SAFE-01
requires independent fault-to-shutdown verification; an SSR can fail short.
PR #5 integrated GP26 into the 0400Z_K80 firmware target. GP26 is a recipient
of the C07 health decision, with the latest GP27 ladder state checked as well.
Host regressions cover faults and pending state; target and independent
physical safety verification remain open. See the
[GP26 review](docs/REV-B-GP26-RECONCILIATION.md).
Do not use these files as a certified safety system.

## Project files

- [KiCad project, Gerber/drill archive, assembly BOM and instructions](../../boards/fanpico-0400Z_K80/README.md)
- [PCBWay package](../../boards/fanpico-0400Z_K80/pcbway/) and [Gerbers](../../boards/fanpico-0400Z_K80/kerbers/)
- [Master BOM, Dec 27](bom/FANPICO-0400Z_K80-Master-BOM-2026-12-27.csv) and [high-reliability alternative BOM](bom/FANPICO-0400Z_K80-HiRel-MilSpec-BOM.csv); estimates/options only, not a supplier quote or military qualification. The alternatives are not blanket-approved substitutions. Reconcile the pilot quantities against the Rev B assembler instructions.
- [Board generator](../../boards/fanpico-0400Z_K80/tools/), [case generator](../../boards/fanpico-0400Z_K80/tools/gen_case_unified.py), [duct source and existing STEP/STL files](duct/README.md), and [standalone duct exporter](duct/source/duct_standalone.py).
- [Firmware sources](../../src/) (including the 0400Z_K80 profile and the GP26 heartbeat prototype), [host tests and iteration notes](README.md), [ESP32-C3 bridge](wifi_module/), [patch archive](patches/).
- [Python RFQ helper](tools/automate_us_quotes.py): stages vendor-specific ZIPs locally; see the quote automation section below. Live API integration remains experimental and is not required for package generation.

## Quote automation (offline by default)

The former `automate_us_quotes.py.txt` is now a runnable Python script.
Its paths use the repository's real board and Cubix directories, regardless
of the current working directory. Run from the repository root with Python 3.10+:

```sh
python3 contrib/cubix/tools/automate_us_quotes.py --out-dir rfq_packages
python3 -m unittest discover -s contrib/cubix/tools -p test_automate_us_quotes.py -v
```

It produces two date-stamped local archives: the US PCBA package includes the
original Rev B Gerber ZIP, complete KiCad project and libraries, PCBWay BOM,
centroid, assembly instructions and RFQ specification; the mechanical package
includes the original Rev 2 fit coupon and pilot duct STEP/STL, source,
license/credits, case generator, dependency lock and mechanical RFQ notes.
The specification requests a quote for five assembled boards with a first
article before the remaining four; for duct work, one fit coupon and pilot
set precede the other three. It excludes optional swirl rings and redundant
JLC assembly files. The sleeve design and final case exports are not included;
do not treat their requested quantities as fabrication-ready geometry.

The script checks required files and Gerber ZIP integrity before writing any
archives. Offline execution and the regression tests performed on Dec 28
returned valid ZIPs with 20 PCBA and 15 mechanical entries; required contents
were byte-checked and no network requests were made. All vendor communication,
pricing and ordering remain separate. The optional `--live-api` mode is an
unqualified prototype: it needs user-configured HTTPS endpoints plus vendor
credentials in environment variables, and it was not invoked or tested against
Mouser/MacroFab. Default mode never makes a request. No production order or
safety release is authorized by generating the archives.

## Firmware and CAD build entry points

From the Fanpico repository root, initialize the existing submodules and
install the Pico SDK and its supported ARM toolchain before attempting the
RP2350 build. For the external bridge use ESP-IDF v5.4.

```sh
bash contrib/cubix/run_tests.sh
cmake -S . -B build-k80 -DPICO_BOARD=waveshare_rp2350_zero -DFANPICO_BOARD=0400Z_K80
cmake --build build-k80
bash contrib/cubix/policy_check.sh build-k80/fanpico.elf
```

No flashing procedure is implied by a successful compile. For the bridge, run
`idf.py build` within `contrib/cubix/wifi_module` after activating ESP-IDF.

For CAD, recreate the verified Python 3.12 Linux environment from the [pinned
CAD dependencies](requirements-cad.lock.txt). In particular build123d 0.13.0
and OCP 8.0.1.2.0 are compatible with the original Open CASCADE 8.0 exports.
Do not use build123d 0.10.0 for these models. From the repo root:

```sh
python3.12 -m venv .venv-cad
. .venv-cad/bin/activate
python -m pip install -r contrib/cubix/requirements-cad.lock.txt
```

Then run:

```sh
python boards/fanpico-0400Z_K80/tools/gen_case_unified.py --variant plastic --out-dir out_case
python boards/fanpico-0400Z_K80/tools/gen_case_unified.py --variant cnc --out-dir out_cnc
python boards/fanpico-0400Z_K80/tools/gen_case_unified.py --variant metal --out-dir out_metal
python contrib/cubix/duct/source/duct_standalone.py --out-dir out_duct
```

### CAD verification

The 27 shared geometry functions in the original helper-based duct and the
standalone source are identical (11,519 characters after trimming the surrounding
entry-point whitespace). The standalone source adds an optional helper import
and STEP/STL export CLI, not a geometry change.

An earlier check used build123d 0.10.0 with cadquery-ocp 7.8.1.1.post1. It
failed the guide-vane Boolean operation and produced open-center case bottoms.
Those failures are **runtime compatibility failures**, not defects in the
original geometry. The original STEP header names Open CASCADE 8.0.
[Upstream release notes](https://github.com/build123d/build123d/releases/tag/v0.12.0)
document the revised nested Locations placement behavior; [v0.13.0](https://github.com/build123d/build123d/releases/tag/v0.13.0)
moves the kernel to OCP 8.

In a separate Python 3.12 environment using build123d 0.13.0 and
cadquery-ocp-novtk/cadquery-ocp-proxy 8.0.1.2.0, both original scripts were
run **without source changes**:

- All six duct parts exported STEP and STL. All STEP files reimport as one
  valid solid. Volumes match the original exports to five decimal places
  in cubic millimetres and bounding-box dimensions to four decimal places
  in millimetres. This is dimensional/volume parity, not a full surface
  equivalence proof. Original Rev 2 export files remain unchanged.
- All three enclosure variants exported bottom, lid and assembly STEP
  plus bottom and lid STL. Each bottom has a 3.2 mm central floor
  (vertical ray intersections at z=0 and z=3.2). All STEP files reimport
  as valid; the metal lid and assembly each contain three solids, which
  require assembly/printability review. No fit, isolation, airflow or
  strength qualification follows from CAD export.
- A minimal nested-sketch placement reproducer gives 180 mm³ with
  build123d 0.10.0 and the expected 308 mm³ with 0.13.0. This confirms
  the case-floor difference is library behavior.

The enclosure and duct are still prototypes; test fit, mechanical and
electrical clearances, thermal behavior and SAFE-01 before fabricating or
powering equipment.

## Illustrations

![Controller case bottom and lid, rendered from the plastic-variant STL](duct/render/controller-case.png)

![Exploded J-shaped duct concept](duct/render/duct-exploded.jpg)

[Illustrative duct drawing](duct/render/duct-blueprint.jpg) (not a manufacturing drawing; use the actual CAD files).

![Illustrative Cubix cooling concept animation](duct/render/cubix-concept.gif)

[Open the full-resolution 720p silent MP4 (1280 × 720, 10 seconds)](duct/render/cubix-concept.mp4). The lightweight GIF above is 320 × 180; the MP4 opens on demand. The supplied AI-generated
animation/stills are illustrative only and not evidence of a completed installation.
The controller-case rendering is derived from the actual generated plastic STL.

## Publication reconciliation

The source snapshot is the existing development branch at
`20697f23edc8810d5bc6abd1484b4a029e83e912` (Rev B merged from
`f05357f8a8907c9b6e21459022acdd042d5e7170`). The unified Dropbox folder
contained 189 files. Preserve existing byte-identical PCB, firmware tests,
documentation, duct sources, manufacturing files and exports in their original
repository paths; the duplicate case generator and duplicate .old BOM are
represented by one active copy. New files are staged in their canonical paths.
The Dropbox-specific manifest, README and ignore rules are replaced by this
repository-oriented index; original Dropbox files remain unchanged.
The supplied render stills are resized for display; the README GIF is a reduced-size
silent preview. The linked 720p MP4 preserves the original encoded video stream
without audio or re-encoding.

## Verification and license

The existing host suite ran successfully for available dependencies; the
netlink/TLS/MQTT/renewal/NAT and external K80 guard checks were skipped
because their prerequisites were unavailable. No RP2350 or ESP32-C3 target build,
physical tests, fresh KiCad DRC or fabrication acceptance claimed.

Preserve Fanpico's GPL-3.0 license and upstream credit. The duct folder remains
CC BY-SA 4.0: see the original [duct credits and license](duct/README.md).
Donovan's new case generator and supporting firmware are proposed contributions
under the repository's GPL terms; no change to original copyright notices.
