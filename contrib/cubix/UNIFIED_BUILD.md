# FANPICO-0400Z_K80 unified build plans (Rev B draft)

Donovan Worrell's four-card Cubix Xpander cooling project adds the RP2350-Zero
controller, four 40 mm high-static-pressure PWM fan channels, four per-card
1-Wire buses for eight temperature probes, PCBWay manufacturing files, the
ESP32-C3 bridge and parametric enclosure and J-shaped duct sources to Fanpico.

**Prototype / review only. No production, flash or powered K80 authorization.**
The PCB, ducts and enclosure have not been physically qualified. SAFE-01
requires independent fault-to-shutdown verification; an SSR can fail short.
The GP26 heartbeat source is staged, not integrated into the firmware build
or validated as a safety mechanism. Do not use these files as a certified
safety system.

## Project files

- [KiCad project, Gerber/drill archive, assembly BOM and instructions](../../boards/fanpico-0400Z_K80/README.md)
- [PCBWay package](../../boards/fanpico-0400Z_K80/pcbway/) and [Gerbers](../../boards/fanpico-0400Z_K80/kerbers/)
- [Master BOM, Dec 27](bom/FANPICO-0400Z_K80-Master-BOM-2026-12-27.csv) and [high-reliability alternative BOM](bom/FANPICO-0400Z_K80-HiRel-MilSpec-BOM.csv); estimates/options only, not a supplier quote or military qualification. The alternatives are not blanket-approved substitutions. Reconcile the pilot quantities against the Rev B assembler instructions.
- [Board generator](../../boards/fanpico-0400Z_K80/tools/), [case generator](../../boards/fanpico-0400Z_K80/tools/gen_case_unified.py), [duct source and existing STEP/STL files](duct/README.md), and [standalone duct exporter](duct/source/duct_standalone.py).
- [Firmware sources](../../src/) (including the 0400Z_K80 profile and the GP26 heartbeat prototype), [host tests and iteration notes](README.md), [ESP32-C3 bridge](wifi_module/), [patch archive](patches/).
- [Parked RFQ helper](tools/automate_us_quotes.py.txt): original draft, not run; its layout assumptions and vendor API placeholders must be reconciled before use. Do not run its live API mode as part of a build.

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

For CAD, install build123d in an isolated environment. From the repo root:

```sh
python boards/fanpico-0400Z_K80/tools/gen_case_unified.py --variant plastic --out-dir out_case
python boards/fanpico-0400Z_K80/tools/gen_case_unified.py --variant cnc --out-dir out_cnc
python boards/fanpico-0400Z_K80/tools/gen_case_unified.py --variant metal --out-dir out_metal
python contrib/cubix/duct/source/duct_standalone.py --out-dir out_duct
```

The standalone duct exporter eliminates the mandatory external `cad` helper,
but on build123d 0.10.0 it exports the two halves and then fails when generating
the guide vane (ShapeList/Solid intersection TypeError). Keep the existing
Rev 2 STEP/STL exports unchanged; do not substitute the partial regenerated
output. The case generator exported STEP/STL for all three variants with
build123d 0.10.0; successful export does not establish geometry tolerances,
fit, isolation, airflow or strength. A vertical ray through the center of each
exported bottom STL intersects no triangles: the intended closed floor is absent
in these exports. Keep the case design on hold for correction and geometric
verification before printing.

## Illustrations

![Controller case bottom and lid, rendered from the plastic-variant STL](duct/render/controller-case.png)

![Exploded J-shaped duct concept](duct/render/duct-exploded.jpg)

[Illustrative duct drawing](duct/render/duct-blueprint.jpg) (not a manufacturing drawing; use the actual CAD files).

![Illustrative Cubix cooling concept animation](duct/render/cubix-concept.gif)

[Silent MP4 concept preview](duct/render/cubix-concept.mp4). The supplied AI-generated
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
The supplied render stills are resized for display and the animation is
transcoded without audio for the README.

## Verification and license

The existing host suite ran successfully for available dependencies; the
netlink/TLS/MQTT/renewal/NAT and external K80 guard checks were skipped
because their prerequisites were unavailable. No RP2350 or ESP32-C3 target build,
physical tests, fresh KiCad DRC or fabrication acceptance claimed.

Preserve Fanpico's GPL-3.0 license and upstream credit. The duct folder remains
CC BY-SA 4.0: see the original [duct credits and license](duct/README.md).
Donovan's new case generator and supporting firmware are proposed contributions
under the repository's GPL terms; no change to original copyright notices.
