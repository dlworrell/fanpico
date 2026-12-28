"""Parametric 3D-printable / CNC / metal-AM enclosure generator for FANPICO-0400Z_K80 (rev B).

Single unified generator with CLI flags covering every variant:
  - plastic : SLS nylon PA12 / PETG / ASA (M3 heat-set inserts, recessed rubber feet, LCD lens step)
  - cnc     : CNC-milled 6061-T6 aluminum (direct M3 tapped pilot holes, internal corner fillets)
  - metal   : DMLS/SLM metal 3D printing (2.5 mm tap-ready holes, powder-safe 1.5 mm LEDs, anti-warp ribs)

Matches exact board outline, mounting holes, and connector coordinates from
`fanpico-0400Z_K80/tools/gen_pcb.py` (100.0 x 100.0 x 1.6 mm PCB, top-left origin).

Examples:
  python3 gen_case_unified.py --variant plastic
  python3 gen_case_unified.py --variant cnc
  python3 gen_case_unified.py --variant metal --lid-fan-open --out-dir out_metal
  python3 gen_case_unified.py --variant plastic --no-feet --no-lens-recess --no-lid-fan

Requires `build123d` (same CAD library used by `contrib/cubix/duct/source/duct.py`):
  pip install build123d
"""
import argparse
from pathlib import Path

from build123d import (
    Align,
    Box,
    BuildPart,
    BuildSketch,
    Cylinder,
    Locations,
    Mode,
    RectangleRounded,
    export_step,
    export_stl,
    extrude,
)

# -----------------------------------------------------------------------------
# 1. Fixed board geometry (mm), origin at PCB top-left (x=0..100, y=0..100)
# -----------------------------------------------------------------------------
PCB_W = 100.0
PCB_H = 100.0
PCB_THICK = 1.6
MOUNT_HOLES = [(4.0, 4.0), (96.0, 4.0), (4.0, 96.0), (96.0, 96.0)]

# Connector positions from gen_pcb.py
USB_Z_CENTER = 8.5        # Approx. height of RP2350-Zero / XIAO ESP32-C3 USB-C on headers
USB_CUTOUT_W = 12.0
USB_CUTOUT_H = 8.0
U4_USB_Y = 52.0           # Right edge: Waveshare RP2350-Zero
U5_USB_Y = 80.2           # Left edge: Seeed XIAO ESP32-C3
J1_Y = 16.0               # Left edge: 12 V input
FANX = [35.0, 51.3, 67.6, 83.9]
FAN_SLOTS_X = [x - 3.8 for x in FANX]
J5_X = 10.9               # Isolated Cubix 12 V sense (keep x=7.8..21.8, y=90..99.6 clear)
PROBE_SLOTS_X = [29.0, 42.0, 55.0, 68.0]
J4_X = 81.0

# LCD & LED locations
LCD_WIN_W = 58.0
LCD_WIN_H = 44.0
LENS_MARGIN = 3.0
LENS_RECESS_DEPTH = 1.6

LEDS = [
    ("5V_D4", 22.5, 40.0),
    ("TRIPPED_D23", 40.5, 57.0),
    ("ARMED_D22", 94.0, 88.0),
    ("CUBIX_ON_D24", 25.0, 84.0),
]

# Ventilation perforation defaults
PERF_PITCH = 3.6
LID_PERF_ZONES = [
    (-26.0, 26.0, 5, 5),  # 5x5 grid above U1/U2 & inside optional 40 mm fan footprint
    (20.0, 29.0, 6, 3),   # 6x3 grid over fan eFuses U11..U14
]
SIDE_INTAKES_RIGHT_Y = [22.0, 76.0]
SIDE_INTAKES_LEFT_Y = [34.0, 62.0]

# Lid fan mount defaults (40 x 40 mm fan, M3 holes on 32 mm pitch)
LID_FAN_CENTER = (-26.0, 26.0)
LID_FAN_PITCH = 32.0
LID_FAN_HOLE_D = 3.4
LID_FAN_CUTOUT_D = 38.0


def pcb_xy(px: float, py: float) -> tuple[float, float]:
    """Convert PCB coordinates (top-left origin, +Y down) to centered CAD coords."""
    return (px - PCB_W / 2.0, PCB_H / 2.0 - py)


def cutout_box(w: float, h: float, d: float, corner_r: float = 0.0, rot=(0, 0, 0)):
    """Helper for rectangular cutouts with optional CNC end-mill corner fillets."""
    if corner_r > 0.0:
        with BuildSketch() as s:
            RectangleRounded(w, h, corner_r)
        return extrude(s.sketch, amount=d, both=True)
    return Box(w, h, d, rotation=rot)


def build_bottom(cfg: dict):
    inner_w = PCB_W + 2 * cfg["clearance"]
    inner_h = PCB_H + 2 * cfg["clearance"]
    outer_w = inner_w + 2 * cfg["wall"]
    outer_h = inner_h + 2 * cfg["wall"]
    floor = cfg["floor"]
    wall = cfg["wall"]
    standoff_h = cfg["standoff_h"]
    bottom_h = floor + standoff_h + PCB_THICK + cfg["internal_above_pcb"]
    pcb_top_z = floor + standoff_h + PCB_THICK
    side_intake_z = floor + 4.5
    corner_bosses = [
        (-inner_w / 2.0 + 3.0, inner_h / 2.0 - 3.0),
        (inner_w / 2.0 - 3.0, inner_h / 2.0 - 3.0),
        (-inner_w / 2.0 + 3.0, -inner_h / 2.0 + 3.0),
        (inner_w / 2.0 - 3.0, -inner_h / 2.0 + 3.0),
    ]

    with BuildPart() as p:
        # Outer shell
        with BuildSketch():
            RectangleRounded(outer_w, outer_h, cfg["corner_r"])
        extrude(amount=bottom_h)

        # Hollow interior
        with Locations((0, 0, floor)):
            with BuildSketch():
                RectangleRounded(inner_w, inner_h, max(1.0, cfg["corner_r"] - wall))
            extrude(amount=bottom_h, mode=Mode.SUBTRACT)

        # Corner PCB standoffs (H1..H4) — heat-set insert or M3 tap pilot hole
        for hx, hy in MOUNT_HOLES:
            cx, cy = pcb_xy(hx, hy)
            with Locations((cx, cy, floor)):
                Cylinder(cfg["boss_od"] / 2.0, standoff_h, align=(Align.CENTER, Align.CENTER, Align.MIN))
            with Locations((cx, cy, floor + standoff_h - cfg["hole_depth"])):
                Cylinder(
                    cfg["hole_d"] / 2.0,
                    cfg["hole_depth"] + 0.2,
                    align=(Align.CENTER, Align.CENTER, Align.MIN),
                    mode=Mode.SUBTRACT,
                )

        # Bottom-entry screw holes (hidden beneath adhesive rubber feet when enabled)
        for bx, by in corner_bosses:
            with Locations((bx, by, -0.2)):
                Cylinder(
                    cfg["bottom_screw_clear_d"] / 2.0,
                    floor + 0.4,
                    align=(Align.CENTER, Align.CENTER, Align.MIN),
                    mode=Mode.SUBTRACT,
                )
            with Locations((bx, by, -0.1)):
                Cylinder(
                    cfg["counterbore_d"] / 2.0,
                    cfg["counterbore_depth"] + 0.1,
                    align=(Align.CENTER, Align.CENTER, Align.MIN),
                    mode=Mode.SUBTRACT,
                )
            if cfg["rubber_feet"]:
                with Locations((bx, by, -0.1)):
                    Cylinder(
                        cfg["foot_pocket_d"] / 2.0,
                        cfg["foot_pocket_depth"] + 0.1,
                        align=(Align.CENTER, Align.CENTER, Align.MIN),
                        mode=Mode.SUBTRACT,
                    )

        # Lower side-wall intake micro-perforation arrays (6x2 per location)
        for side_x, ys in ((outer_w / 2.0 - wall / 2.0, SIDE_INTAKES_RIGHT_Y),
                           (-outer_w / 2.0 + wall / 2.0, SIDE_INTAKES_LEFT_Y)):
            for py in ys:
                _, cy = pcb_xy(0.0, py)
                for ix in range(6):
                    for iz in range(2):
                        dy = (ix - 2.5) * PERF_PITCH
                        dz = iz * PERF_PITCH
                        with Locations((side_x, cy + dy, side_intake_z + dz)):
                            Cylinder(
                                cfg["perf_d"] / 2.0,
                                wall + 4.0,
                                rotation=(0, 90, 0),
                                mode=Mode.SUBTRACT,
                            )

        # Edge cutouts
        _, uy4 = pcb_xy(PCB_W, U4_USB_Y)
        with Locations((outer_w / 2.0 - wall / 2.0, uy4, pcb_top_z + USB_Z_CENTER)):
            Box(wall + 4.0, USB_CUTOUT_W, USB_CUTOUT_H, mode=Mode.SUBTRACT)

        _, uy5 = pcb_xy(0.0, U5_USB_Y)
        with Locations((-outer_w / 2.0 + wall / 2.0, uy5, pcb_top_z + USB_Z_CENTER)):
            Box(wall + 4.0, USB_CUTOUT_W, USB_CUTOUT_H, mode=Mode.SUBTRACT)

        _, jy1 = pcb_xy(0.0, J1_Y)
        with Locations((-outer_w / 2.0 + wall / 2.0, jy1, pcb_top_z + 7.5)):
            Box(wall + 4.0, 12.0, 11.0, mode=Mode.SUBTRACT)

        for fx in FAN_SLOTS_X:
            cx, _ = pcb_xy(fx, 0.0)
            with Locations((cx, outer_h / 2.0 - wall / 2.0, pcb_top_z + 7.0)):
                Box(11.5, wall + 4.0, 10.0, mode=Mode.SUBTRACT)

        cx_j5, _ = pcb_xy(J5_X, PCB_H)
        with Locations((cx_j5, -outer_h / 2.0 + wall / 2.0, pcb_top_z + 6.5)):
            Box(8.5, wall + 4.0, 9.0, mode=Mode.SUBTRACT)

        for px in PROBE_SLOTS_X:
            cx, _ = pcb_xy(px, PCB_H)
            with Locations((cx, -outer_h / 2.0 + wall / 2.0, pcb_top_z + 6.5)):
                Box(9.5, wall + 4.0, 9.0, mode=Mode.SUBTRACT)

        cx_j4, _ = pcb_xy(J4_X, PCB_H)
        with Locations((cx_j4, -outer_h / 2.0 + wall / 2.0, pcb_top_z + 6.5)):
            Box(12.5, wall + 4.0, 9.0, mode=Mode.SUBTRACT)

    return p.part, bottom_h


def build_lid(cfg: dict):
    inner_w = PCB_W + 2 * cfg["clearance"]
    inner_h = PCB_H + 2 * cfg["clearance"]
    outer_w = inner_w + 2 * cfg["wall"]
    outer_h = inner_h + 2 * cfg["wall"]
    lid_thick = cfg["lid_thick"]
    lcd_center = pcb_xy(55.0, 52.0)
    corner_bosses = [
        (-inner_w / 2.0 + 3.0, inner_h / 2.0 - 3.0),
        (inner_w / 2.0 - 3.0, inner_h / 2.0 - 3.0),
        (-inner_w / 2.0 + 3.0, -inner_h / 2.0 + 3.0),
        (inner_w / 2.0 - 3.0, -inner_h / 2.0 + 3.0),
    ]

    with BuildPart() as p:
        # Seamless outer lid plate (no top-facing corner screw holes)
        with BuildSketch():
            RectangleRounded(outer_w, outer_h, cfg["corner_r"])
        extrude(amount=lid_thick)

        # Inner alignment lip
        lip_h = 1.6
        lip_clr = 0.25
        with Locations((0, 0, -lip_h)):
            with BuildSketch():
                RectangleRounded(
                    inner_w - 2 * lip_clr,
                    inner_h - 2 * lip_clr,
                    max(1.0, cfg["corner_r"] - cfg["wall"]),
                )
            extrude(amount=lip_h)

        with Locations((0, 0, -lip_h - 0.1)):
            with BuildSketch():
                RectangleRounded(
                    inner_w - 2 * lip_clr - 3.2,
                    inner_h - 2 * lip_clr - 3.2,
                    max(1.0, cfg["corner_r"] - cfg["wall"] - 1.0),
                )
            extrude(amount=lip_h + 0.2, mode=Mode.SUBTRACT)

        # Anti-warp stiffening ribs on underside of lid (metal 3D printing variant)
        if cfg["anti_warp_ribs"]:
            rib_h = 2.0
            rib_w = 2.0
            for ry in (36.0, -34.0):
                with Locations((0.0, ry, -rib_h / 2.0)):
                    Box(inner_w - 14.0, rib_w, rib_h)

        # Downward-hanging blind corner pillars for bottom-entry M3 screws
        pillar_drop = 8.0
        for bx, by in corner_bosses:
            with Locations((bx, by, -pillar_drop)):
                Cylinder(3.4, pillar_drop, align=(Align.CENTER, Align.CENTER, Align.MIN))
            with Locations((bx, by, -pillar_drop - 0.1)):
                Cylinder(
                    cfg["hole_d"] / 2.0,
                    cfg["hole_depth"] + 0.1,
                    align=(Align.CENTER, Align.CENTER, Align.MIN),
                    mode=Mode.SUBTRACT,
                )

        # 2.8-inch ILI9341 LCD through-window (with optional CNC corner fillets)
        with Locations((lcd_center[0], lcd_center[1], lid_thick / 2.0)):
            if cfg["internal_fillet"] > 0.0:
                with BuildSketch():
                    RectangleRounded(LCD_WIN_W, LCD_WIN_H, cfg["internal_fillet"])
                extrude(amount=lid_thick + 4.0, both=True, mode=Mode.SUBTRACT)
            else:
                Box(LCD_WIN_W, LCD_WIN_H, lid_thick + 4.0, mode=Mode.SUBTRACT)

        # Recessed step around LCD window for flush 1.5 mm acrylic/glass cover lens
        if cfg["lens_recess"]:
            recess_w = LCD_WIN_W + 2 * LENS_MARGIN
            recess_h = LCD_WIN_H + 2 * LENS_MARGIN
            with Locations((lcd_center[0], lcd_center[1], lid_thick - LENS_RECESS_DEPTH / 2.0 + 0.05)):
                if cfg["internal_fillet"] > 0.0:
                    with BuildSketch():
                        RectangleRounded(recess_w, recess_h, cfg["internal_fillet"])
                    extrude(amount=LENS_RECESS_DEPTH + 0.1, both=True, mode=Mode.SUBTRACT)
                else:
                    Box(recess_w, recess_h, LENS_RECESS_DEPTH + 0.1, mode=Mode.SUBTRACT)

        # Status LED apertures
        for _, lx, ly in LEDS:
            cx, cy = pcb_xy(lx, ly)
            with Locations((cx, cy, lid_thick / 2.0)):
                Cylinder(cfg["led_d"] / 2.0, lid_thick + 4.0, mode=Mode.SUBTRACT)

        # Micro-perforated exhaust hole arrays on lid
        for cx, cy, nx, ny in LID_PERF_ZONES:
            for ix in range(nx):
                for iy in range(ny):
                    dx = (ix - (nx - 1) / 2.0) * PERF_PITCH
                    dy = (iy - (ny - 1) / 2.0) * PERF_PITCH
                    with Locations((cx + dx, cy + dy, lid_thick / 2.0)):
                        Cylinder(cfg["perf_d"] / 2.0, lid_thick + 4.0, mode=Mode.SUBTRACT)

        # Optional 40 x 40 mm lid fan mount (M3 holes on 32 mm pitch)
        if cfg["lid_fan"]:
            fx, fy = LID_FAN_CENTER
            half = LID_FAN_PITCH / 2.0
            for dx in (-half, half):
                for dy in (-half, half):
                    with Locations((fx + dx, fy + dy, lid_thick / 2.0)):
                        Cylinder(LID_FAN_HOLE_D / 2.0, lid_thick + 4.0, mode=Mode.SUBTRACT)
            if cfg["lid_fan_open"]:
                with Locations((fx, fy, lid_thick / 2.0)):
                    Cylinder(LID_FAN_CUTOUT_D / 2.0, lid_thick + 4.0, mode=Mode.SUBTRACT)

    return p.part


def make_config(args) -> dict:
    # Base defaults matching plastic v4
    cfg = {
        "clearance": 1.2,
        "wall": 2.6,
        "floor": 3.2,
        "lid_thick": 2.8,
        "standoff_h": 6.0,
        "internal_above_pcb": 26.0,
        "corner_r": 5.0,
        "boss_od": 8.4,
        "hole_d": 4.0,             # ruthex M3 x 5.7 mm heat-set insert pocket
        "hole_depth": 6.2,
        "bottom_screw_clear_d": 3.4,
        "counterbore_d": 6.2,
        "counterbore_depth": 2.2,
        "foot_pocket_d": 12.6,
        "foot_pocket_depth": 0.8,
        "perf_d": 1.8,
        "led_d": 1.8,
        "internal_fillet": 0.0,
        "anti_warp_ribs": False,
        "rubber_feet": not args.no_feet,
        "lens_recess": not args.no_lens_recess,
        "lid_fan": not args.no_lid_fan,
        "lid_fan_open": args.lid_fan_open,
    }

    if args.variant == "cnc":
        cfg.update({
            "hole_d": 2.5,         # Direct M3 x 0.5 tapped pilot hole
            "hole_depth": 6.5,
            "internal_fillet": 1.5, # End-mill friendly internal pocket radius
        })
    elif args.variant == "metal":
        cfg.update({
            "hole_d": 2.5,         # Tap-ready pilot hole (no heat-set inserts in sintered metal)
            "hole_depth": 6.5,
            "led_d": 1.5,          # Slightly larger for reliable DMLS powder evacuation
            "perf_d": 2.0,         # Slightly larger for reliable DMLS powder evacuation
            "anti_warp_ribs": True,
        })

    return cfg


def parse_args():
    parser = argparse.ArgumentParser(
        description="Unified parametric case generator for FANPICO-0400Z_K80 (rev B)."
    )
    parser.add_argument(
        "--variant",
        choices=["plastic", "cnc", "metal"],
        default="plastic",
        help="Manufacturing preset: plastic (heat-set inserts), cnc (6061 tapped + fillets), metal (DMLS/SLM + anti-warp ribs).",
    )
    parser.add_argument("--no-feet", action="store_true", help="Omit rubber-foot locating pockets on bottom floor.")
    parser.add_argument("--no-lens-recess", action="store_true", help="Omit recessed step around LCD window.")
    parser.add_argument("--no-lid-fan", action="store_true", help="Omit 40 x 40 mm lid fan mounting holes.")
    parser.add_argument("--lid-fan-open", action="store_true", help="Cut open the 38 mm circular center for the lid fan.")
    parser.add_argument("--out-dir", default="out", help="Output directory for STEP/STL files.")
    return parser.parse_args()


def main():
    args = parse_args()
    cfg = make_config(args)
    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)

    bottom, bottom_h = build_bottom(cfg)
    lid = build_lid(cfg)

    prefix = f"case-{args.variant}"
    export_step(bottom, str(out / f"{prefix}-bottom.step"))
    export_stl(bottom, str(out / f"{prefix}-bottom.stl"))
    export_step(lid, str(out / f"{prefix}-lid.step"))
    export_stl(lid, str(out / f"{prefix}-lid.stl"))
    export_step(bottom + lid.translate((0, 0, bottom_h)), str(out / f"{prefix}-assembly.step"))
    print(f"Exported {args.variant} STEP and STL files to {out.resolve()}")


if __name__ == "__main__":
    main()
