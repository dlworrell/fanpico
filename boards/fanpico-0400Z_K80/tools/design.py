"""Parts and nets of the FANPICO-0400Z_K80 carrier (single source for the
schematic and board generators).  SPDX-License-Identifier: GPL-3.0-or-later

P(ref, kind, value, footprint, {pin: net}, lcsc, mpn, block, dnp)
Pin map: src/boards/0400Z_K80.h (C18) plus the heartbeat on GP26.
"""
PARTS = []
BLOCKS = {}

R06 = "Resistor_SMD:R_0603_1608Metric"
C06 = "Capacitor_SMD:C_0603_1608Metric"
C12 = "Capacitor_SMD:C_1206_3216Metric"
SOT23 = "Package_TO_SOT_SMD:SOT-23"
SOT235 = "Package_TO_SOT_SMD:SOT-23-5"
SOT236 = "Package_TO_SOT_SMD:SOT-23-6"
SMA = "Diode_SMD:D_SMA"
BTN = "Button_Switch_SMD:SW_Push_1P1T_XKB_TS-1187A"
XH3 = "Connector_JST:JST_XH_B3B-XH-A_1x03_P2.50mm_Vertical"
XH2 = "Connector_JST:JST_XH_B2B-XH-A_1x02_P2.50mm_Vertical"
XH4 = "Connector_JST:JST_XH_B4B-XH-A_1x04_P2.50mm_Vertical"

RES = {  # value: (LCSC, MPN)
    "33": ("C23140", "0603WAF330JT5E"), "100": ("C22775", "0603WAF1000T5E"),
    "210": ("C2998062", "FRC0603F2100TS"), "330": ("C23138", "0603WAF3300T5E"),
    "1k": ("C21190", "0603WAF1001T5E"), "1.37k": ("C2933142", "FRC0603F1371TS"),
    "2k": ("C22975", "0603WAF2001T5E"), "2.49k": ("C22908", "0603WAF2491T5E"),
    "4.7k": ("C23162", "0603WAF4701T5E"), "4.99k": ("C23046", "0603WAF4991T5E"),
    "8.2k": ("C25981", "0603WAF8201T5E"), "10k": ("C25804", "0603WAF1002T5E"),
    "13k": ("C22797", "0603WAF1302T5E"), "15k": ("C22809", "0603WAF1502T5E"),
    "20k": ("C4184", "0603WAF2002T5E"), "100k": ("C25803", "0603WAF1003T5E"),
    "130k": ("C22795", "0603WAF1303T5E"),
}
CAP = {
    "100nF": ("C14663", "CC0603KRX7R9BB104", C06),
    "10nF": ("C100042", "CC0603KRX7R9BB103", C06),
    "4.7nF": ("C106218", "CC0603KRX7R9BB472", C06),
    "47nF": ("C107093", "CC0603KRX7R9BB473", C06),
    "1uF": ("C14664", "CC0603KRX5R8BB105", C06),
    "10uF": ("C128855", "CC1206KKX5R8BB106", C12),
}
_n = {}


def _ref(p):
    _n[p] = _n.get(p, 0) + 1
    return f"{p}{_n[p]}"


def P(ref, kind, value, fp, pins, lcsc="", mpn="", block="", dnp=False, hand=False, note=""):
    if ref.isalpha():
        ref = _ref(ref)
    PARTS.append(dict(ref=ref, kind=kind, value=value, fp=fp, pins={str(k): v for k, v in pins.items()},
                      lcsc=lcsc, mpn=mpn, block=block, dnp=dnp, hand=hand, note=note))
    return ref


def R(v, a, b, blk):
    return P("R", "R", v, R06, {1: a, 2: b}, *RES[v], blk)


def C(v, a, blk, b="GND"):
    l, m, f = CAP[v]
    return P("C", "C", v, f, {1: a, 2: b}, l, m, blk)


def SS34(k, a, blk):
    return P("D", "D_Schottky", "SS34", SMA, {1: k, 2: a}, "C8678", "SS34", blk)


# ---------------------------------------------------------------- 12 V input
b = "12 V INPUT AND INPUT EFUSE (PROT-01)"
P("J1", "Screw_Terminal_01x02", "12V IN 10A", "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal",
  {1: "+12V_IN", 2: "GND"}, "C480516", "1715721", b)
P("Q1", "Q_PMOS_GDS", "IRF4905S", "Package_TO_SOT_SMD:TO-263-2",
  {1: "RPOL_G", 2: "+12V_IN", 3: "+12V_RAW"}, "C2620", "IRF4905STRLPBF", b)
R("10k", "RPOL_G", "GND", b)
P("D", "D_Zener", "BZT52C12", "Diode_SMD:D_SOD-123", {1: "+12V_RAW", 2: "RPOL_G"}, "C173429", "BZT52C12", b)
P("D", "D_TVS", "SMBJ15CA", "Diode_SMD:D_SMB", {1: "+12V_RAW", 2: "GND"}, "C78809", "SMBJ15CA", b)
C("10uF", "+12V_RAW", b); C("100nF", "+12V_RAW", b)
P("U1", "TPS259824O", "TPS259824ONRGER", "FANPICO_0400Z:Texas_RGE0024M_VQFN-24_4x4mm_P0.5mm_SplitEP",
  {**{p: "+12V_RAW" for p in (1, 2, 3, 16, 25)}, **{p: "GND" for p in (4, 5, 14, 26, 10, 11, 12)},
   **{p: "+12V_PROT" for p in range(17, 25)}, 6: "EN_IN", 7: "ITIMER", 8: "ILIM_IN", 9: "IMON", 13: "PG_IN_N", 15: "DVDT_IN"},
  "C2155766", "TPS259824ONRGER", b)
R("100k", "+12V_RAW", "EN_IN", b); R("15k", "EN_IN", "GND", b)
R("210", "ILIM_IN", "GND", b); R("1k", "IMON", "GND", b)
C("47nF", "ITIMER", b); C("10nF", "DVDT_IN", b)
P("SW1", "SW_Push", "RESET INPUT", BTN, {1: "EN_IN", 2: "GND"}, "C318884", "TS-1187A-B-A-B", b)
SS34("+12V_PROT", "GND", b)
C("10uF", "+12V_PROT", b); C("100nF", "+12V_PROT", b)

# ---------------------------------------------------------------- 5 V
b = "5 V REGULATOR (PWR-05), fed ahead of the input eFuse"
P("F1", "Fuse", "1A 63V fast", "Fuse:Fuse_1206_3216Metric", {1: "+12V_RAW", 2: "+12V_BUCK"}, "C45157", "0468001.NRHF", b)
C("10uF", "+12V_BUCK", b)
P("U2", "D36V28F5", "Pololu D36V28F5", "FANPICO_0400Z:Pololu_D36V28Fx",
  {1: None, 2: "+12V_BUCK", 3: "GND", 4: "GND", 5: "+5V", 6: None}, "", "Pololu 3782", b, hand=True)
P("U3", "R-78E", "R-78E5.0-1.0 (alt)", "Converter_DCDC:Converter_DCDC_RECOM_R-78E-0.5_THT",
  {1: "+12V_BUCK", 2: "GND", 3: "+5V"}, "C22371890", "R-78E5.0-1.0", b, dnp=True, note="Fit U2 or U3, never both")
C("10uF", "+5V", b); C("100nF", "+5V", b)
R("1k", "+5V", "LED_PWR", b)
P("D", "LED", "GREEN 5V", "LED_SMD:LED_0603_1608Metric", {2: "LED_PWR", 1: "GND"}, "C12624", "KT-0603G", b)
SS34("+5V_MCU", "+5V", b)
SS34("+5V_WIFI", "+5V", b)

# ---------------------------------------------------------------- controller
b = "CONTROLLER (RP2350-Zero) AND WI-FI MODULE (XIAO ESP32C3)"
g = {4: "FAN1_PWM_G", 5: "FAN2_PWM_G"}
P("U4", "RP2350_Zero", "Waveshare RP2350-Zero", "FANPICO_0400Z:Waveshare_RP2350-Zero_THT", {
    1: "+5V_MCU", 2: "GND", 3: "+3V3", 4: "NETLINK_RX", 5: "NETLINK_TX", 6: "FAULT_LADDER", 7: "HEARTBEAT",
    8: "OW4_G", 9: "OW3_G", 10: "OW2_G", 11: "OW1_G", 12: "TACH4_G", 13: "TACH3_G", 14: "LCD_CS",
    15: "LCD_DC", 16: "LCD_MOSI_G", 17: "LCD_SCK_G", 18: "TACH2_G", 19: "TACH1_G",
    20: "PWM4_G", 21: "PWM3_G", 22: "PWM2_G", 23: "PWM1_G"}, "", "RP2350-Zero", b, hand=True)
P("U5", "XIAO_C3", "Seeed XIAO ESP32C3", "FANPICO_0400Z:Seeed_XIAO_THT", {
    1: None, 2: None, 3: None, 4: None, 5: None, 6: None, 7: "NETLINK_RX", 8: "NETLINK_TX",
    9: None, 10: None, 11: None, 12: None, 13: "GND", 14: "+5V_WIFI"}, "", "113991054", b, hand=True)
C("10uF", "+3V3", b); C("100nF", "+3V3", b); C("10uF", "+5V_WIFI", b); C("10uF", "+5V_MCU", b)

# ---------------------------------------------------------------- fan drive
b = "FAN PWM BUFFER: full speed when the controller is dead (C11)"
P("U6", "AHCT126", "SN74AHCT126PW", "Package_SO:TSSOP-14_4.4x5mm_P0.65mm", {
    1: "+5V", 2: "PWM1_G", 3: "PWM1_B", 4: "+5V", 5: "PWM2_G", 6: "PWM2_B", 7: "GND",
    8: "PWM3_B", 9: "PWM3_G", 10: "+5V", 11: "PWM4_B", 12: "PWM4_G", 13: "+5V", 14: "+5V"},
  "C155177", "SN74AHCT126PWR", b)
C("100nF", "+5V", b)
for i in range(1, 5):
    R("4.7k", "+5V", f"PWM{i}_G", b); R("10k", f"PWM{i}_G", "GND", b)

for i in range(1, 5):
    b = f"FAN {i} (K80-{i}): branch eFuse, tach and PWM protection"
    o = f"+12V_FAN{i}"
    P(f"U1{i}", "TPS259540", "TPS259540DSGR", "Package_SON:Texas_DSG0008A_WSON-8-1EP_2x2mm_P0.5mm_EP0.9x1.6mm",
      {1: f"DVDT{i}", 2: f"EN{i}", 3: "+12V_PROT", 4: "+12V_PROT", 5: o, 6: "FLT_FAN_N", 7: f"ILM{i}", 8: "GND", 9: "GND"},
      "C2155771", "TPS259540DSGR", b)
    C("100nF", "+12V_PROT", b)
    R("100k", "+12V_PROT", f"EN{i}", b); R("13k", f"EN{i}", "GND", b)
    R("1.37k", f"ILM{i}", "GND", b); C("4.7nF", f"DVDT{i}", b)
    P(f"SW1{i}", "SW_Push", f"RESET FAN {i}", BTN, {1: f"EN{i}", 2: "GND"}, "C318884", "TS-1187A-B-A-B", b)
    P("C", "C_Polarized", "100uF 25V", "Capacitor_SMD:CP_Elec_6.3x7.7", {1: o, 2: "GND"}, "C970685", "RVT1E101M0607", b)
    C("100nF", o, b); SS34(o, "GND", b)
    P(f"J1{i}", "Conn_01x04", f"FAN {i}", "Connector:FanPinHeader_1x04_P2.54mm_Vertical",
      {1: "GND", 2: o, 3: f"TACH{i}", 4: f"PWM{i}"}, "C240840", "470531000", b)
    R("8.2k", "+3V3", f"TACH{i}", b); R("4.7k", f"TACH{i}", f"TACH{i}_G", b)
    P("D", "BAT54S", "BAT54S", SOT23, {1: "GND", 2: "+3V3", 3: f"TACH{i}_G"}, "C47546", "BAT54S,215", b)
    R("330", f"PWM{i}_B", f"PWM{i}", b)
    P("D", "BAT54S", "BAT54S", SOT23, {1: "GND", 2: "+5V", 3: f"PWM{i}_B"}, "C47546", "BAT54S,215", b)

# ---------------------------------------------------------------- probes
b = "1-WIRE PROBES: one bus and one 75 mA latching switch per card (C16, PROT-03)"
R("10k", "+3V3", "OW_EN", b); R("10k", "+3V3", "FLT_OW_N", b)
P("SW2", "SW_Push", "RESET PROBES", BTN, {1: "OW_EN", 2: "GND"}, "C318884", "TS-1187A-B-A-B", b)
P("U25", "SRV05-4", "CDSOT23-SRV05-4", SOT236, {1: "OW1", 3: "OW2", 4: "OW3", 6: "OW4", 2: "GND", 5: "+3V3"},
  "C118757", "CDSOT23-SRV05-4", b)
for i in range(1, 5):
    v = f"+3V3_OW{i}"
    P(f"U2{i}" if i < 5 else "", "TPS2553", "TPS2553DBVR-1", SOT236,
      {1: "+3V3", 2: "GND", 3: "OW_EN", 4: "FLT_OW_N", 5: "+3V3", 6: v}, "C111738", "TPS2553DBVR-1", b)
    C("1uF", "+3V3", b); C("1uF", v, b)
    R("4.7k", v, f"OW{i}", b); R("100", f"OW{i}", f"OW{i}_G", b)
    P(f"J2{i}", "Conn_01x03", f"K80-{i} PROBES", XH3, {1: "GND", 2: f"OW{i}", 3: v}, "C144394", "B3B-XH-A(LF)(SN)", b)

# ---------------------------------------------------------------- LCD
b = "LCD (MSP2807, ILI9341)"
P("U26", "TPS2553", "TPS2553DBVR-1", SOT236, {1: "+3V3", 2: "GND", 3: "OW_EN", 4: "FLT_LCD_N", 5: "ILIM_LCD", 6: "+3V3_LCD"},
  "C111738", "TPS2553DBVR-1", b)
R("130k", "ILIM_LCD", "GND", b); R("10k", "+3V3", "FLT_LCD_N", b)
C("1uF", "+3V3", b); C("10uF", "+3V3_LCD", b)
R("33", "LCD_SCK_G", "LCD_SCK", b); R("33", "LCD_MOSI_G", "LCD_MOSI", b)
R("10k", "+3V3_LCD", "LCD_RST", b); C("100nF", "LCD_RST", b)
P("J3", "Conn_01x09", "LCD", "Connector_PinSocket_2.54mm:PinSocket_1x09_P2.54mm_Vertical",
  {1: "+3V3_LCD", 2: "GND", 3: "LCD_CS", 4: "LCD_RST", 5: "LCD_DC", 6: "LCD_MOSI", 7: "LCD_SCK", 8: "+3V3_LCD", 9: None},
  "", "1x9 2.54 mm socket", b, hand=True)

# ---------------------------------------------------------------- ladder
b = "FAULT LADDER ON GP27 (C13)"
R("2k", "+3V3", "FAULT_LADDER", b); R("20k", "FAULT_LADDER", "GND", b)
R("2.49k", "FAULT_LADDER", "FLT_FAN_N", b); R("4.99k", "FAULT_LADDER", "PG_IN_N", b)
C("10nF", "FAULT_LADDER", b)

# ---------------------------------------------------------------- SAFE-01
b = "SAFE-01 DRIVE: watchdog, rearm latch and SSR output"
P("U31", "TPS3823", "TPS3823A-33DBVR", SOT235, {1: "WD_RESET_N", 2: "GND", 3: "WD_MR_N", 4: "HEARTBEAT", 5: "+3V3"},
  "C702191", "TPS3823A-33DBVR", b)
C("100nF", "+3V3", b)
R("1k", "HEARTBEAT", "GND", b); R("10k", "WD_RESET_N", "GND", b)
P("D", "BAT54A", "BAT54A", SOT23, {1: "FLT_FAN_N", 2: "PG_IN_N", 3: "WD_MR_N"}, "C92068", "BAT54ALT1G", b)
P("D", "BAT54A", "BAT54A", SOT23, {1: "FLT_OW_N", 2: "FLT_SSR_N", 3: "WD_MR_N"}, "C92068", "BAT54ALT1G", b)
P("U32", "HC74", "SN74HC74DR", "Package_SO:SOIC-14_3.9x8.7mm_P1.27mm", {
    1: "WD_RESET_N", 2: "+3V3", 3: "REARM_CLK", 4: "+3V3", 5: "ARMED", 6: "TRIPPED", 7: "GND",
    8: None, 9: None, 10: "+3V3", 11: "GND", 12: "GND", 13: "GND", 14: "+3V3"}, "C6762", "SN74HC74DR", b)
C("100nF", "+3V3", b)
P("U33", "LVC1G17", "SN74LVC1G17DBVR", SOT235, {1: None, 2: "REARM_RC", 3: "GND", 4: "REARM_CLK", 5: "+3V3"},
  "C7394021", "SN74LVC1G17DBVR(UMW)", b)
C("100nF", "+3V3", b)
R("10k", "+3V3", "REARM_SW_N", b); R("1k", "REARM_SW_N", "REARM_RC", b); C("100nF", "REARM_RC", b)
P("U34", "TPS2553", "TPS2553DBVR-1", SOT236, {1: "+5V", 2: "GND", 3: "OW_EN", 4: "FLT_SSR_N", 5: "+5V", 6: "SSR_P"},
  "C111738", "TPS2553DBVR-1", b)
R("10k", "+3V3", "FLT_SSR_N", b); C("1uF", "+5V", b); C("1uF", "SSR_P", b)
R("100", "ARMED", "SSR_G", b); R("10k", "SSR_G", "GND", b)
P("Q2", "Q_NMOS_GSD", "AO3400A", SOT23, {1: "SSR_G", 2: "GND", 3: "SSR_N"}, "C20917", "AO3400A", b)
P("D", "D", "1N4148W", "Diode_SMD:D_SOD-123", {1: "SSR_P", 2: "SSR_N"}, "C81598", "1N4148W", b)
R("1k", "SSR_P", "LED_ARM", b)
P("D", "LED", "GREEN ARMED", "LED_SMD:LED_0603_1608Metric", {2: "LED_ARM", 1: "SSR_N"}, "C12624", "KT-0603G", b)
R("1k", "TRIPPED", "LED_TRIP", b)
P("D", "LED", "RED TRIPPED", "LED_SMD:LED_0603_1608Metric", {2: "LED_TRIP", 1: "GND"}, "C2286", "KT-0603R", b)
P("J4", "Conn_01x04", "PANEL: SSR+ SSR- REARM GND", XH4, {1: "SSR_P", 2: "SSR_N", 3: "REARM_SW_N", 4: "GND"},
  "C144395", "B4B-XH-A(LF)(SN)", b)

# ---------------------------------------------------------------- Cubix power sense
b = "CUBIX 12 V SENSE: isolated input, no copper joins J5 to this board"
# 12 V from the Cubix, either way round, lights U35: about 5 mA through 2 k.
P("J5", "Conn_01x02", "CUBIX 12V SENSE", XH2, {1: "CUBIX_IN_P", 2: "CUBIX_IN_N"}, "C158012", "B2B-XH-A(LF)(SN)", b)
R("1k", "CUBIX_IN_P", "CUBIX_IN_A", b); R("1k", "CUBIX_IN_K", "CUBIX_IN_N", b)
P("U35", "TLP290", "TLP290(GB-TP,SE", "Package_SO:SOP-4_4.4x2.6mm_P1.27mm",
  {1: "CUBIX_IN_A", 2: "CUBIX_IN_K", 3: "GND", 4: "CUBIX_ON_N"}, "C73839", "TLP290(GB-TP,SE", b)
R("10k", "+3V3", "CUBIX_ON_N", b); C("100nF", "CUBIX_ON_N", b)
R("2k", "+3V3", "LED_CUBIX", b)
P("D", "LED", "RED CUBIX ON", "LED_SMD:LED_0603_1608Metric", {2: "LED_CUBIX", 1: "CUBIX_ON_N"}, "C2286", "KT-0603R", b)
# With the Cubix off, Q3 adds a 10 k branch to the ladder on GP27.
R("10k", "FAULT_LADDER", "CUBIX_OFF_D", b)
P("Q3", "Q_NMOS_GSD", "AO3400A", SOT23, {1: "CUBIX_ON_N", 2: "GND", 3: "CUBIX_OFF_D"}, "C20917", "AO3400A", b)

# ---------------------------------------------------------------- misc
b = "TEST POINTS AND MOUNTING"
for n in ("+12V_RAW", "+12V_PROT", "+5V", "+3V3", "GND", "FLT_FAN_N", "PG_IN_N", "FLT_OW_N", "FAULT_LADDER",
          "HEARTBEAT", "WD_RESET_N", "WD_MR_N", "FLT_LCD_N", "IMON", "CUBIX_ON_N"):
    P("TP", "TestPoint", n, "TestPoint:TestPoint_Pad_D1.5mm", {1: n}, block=b)
for i in range(4):
    P("H", "MountingHole", "M3", "MountingHole:MountingHole_3.2mm_M3", {}, block=b)

NETS = sorted({n for p in PARTS for n in p["pins"].values() if n})
if __name__ == "__main__":
    print(len(PARTS), "parts", len(NETS), "nets")
    cnt = {}
    for p in PARTS:
        for n in p["pins"].values():
            if n: cnt[n] = cnt.get(n, 0) + 1
    print("single-pin nets:", [n for n, c in cnt.items() if c < 2])
    refs = [p["ref"] for p in PARTS]; print("dupes:", {r for r in refs if refs.count(r) > 1})
