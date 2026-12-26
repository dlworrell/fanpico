# FANPICO-0400Z_K80 rev B: assembly and functional test instructions

**Rev B replaces rev A. Please discard any rev A files.**

Four-fan controller, 100 x 100 mm, 4 layers, parts on the top side only.
Quantity: 5 boards, all 5 assembled and tested. This is a first prototype. Please send photos of the first finished board and
wait for approval before you assemble the rest.

## 1. Bare board

| Item | Requirement |
|---|---|
| Layers and thickness | 4 layers, 1.6 mm, FR-4 TG150 |
| Finished copper | **Outer 2 oz, inner 1 oz.** Do not reduce the outer copper |
| Surface finish | ENIG |
| Colours | Red solder mask, white silkscreen |
| Minimum hole, track, gap | 0.3 mm, 0.2 mm, 0.2 mm |
| Vias | Tented |
| Bare-board class | IPC Class 2. The design's 0.1 mm via rings are not drawn for Class 3 |

## 2. Assembly

1. Fit every line of the BOM, including the three modules U2, U4 and U5.
2. **Leave U3 empty.** U2 and U3 are alternatives and must never both be fitted.
3. **U1 (TPS259824ONRGER) has two separate thermal pads**, 12 V and ground. Use
   the supplied paste layer. Do not merge the two openings.
4. X-ray U1, U11, U12, U13 and U14: no shorts, no missing joints.
5. The U4, U5 and U2 modules mount on 2.54 mm pin headers, component side up,
   USB connector of U4 at the right board edge and of U5 at the left edge, as marked. If a module comes
   without headers, please supply standard 2.54 mm straight male headers.
   U4 also has a row of five pins on its short side. All 23 pins must be soldered.
6. Please compare pin 1, polarity and rotation of every IC, diode, LED,
   transistor and electrolytic capacitor with the silkscreen before reflow.
   Rotations in the centroid file follow KiCad. Send us any that disagree.
7. No substitutes for lines marked "NO" in the BOM. Suffixes matter: TPS2553DBVR**-1**,
   TPS2595**40**, TPS259824**O** and TPS3823**A** behave differently from similar parts.
8. **U35 (TLP290) is an isolation barrier.** Keep the area between its two rows of pins, and
   around J5, R67 and R68, clean and free of flux, solder and marks.
9. U5 is normally sold with a small Wi-Fi antenna. Pack it with the board; do not fit it.

### Workmanship and records

**Workmanship: IPC-A-610 Class 3** for the assembled boards, including the hand-soldered
modules and connectors. Please confirm in the quote, in writing, that you accept this and
which revision of the standard you inspect to. If any joint cannot reach Class 3,
tell us which one and why before you start. Do not lower the class without asking.

Send these with the boards, by serial number:

- Certificate of conformance naming IPC-A-610 Class 3 and the revision
- Inspection report, with the X-ray images from step 4
- The measured values from the functional test below

## 3. Functional test

Test every board. **Do not load firmware.** Hold the BOOT button on U4
while switching on the 12 V supply, so that U4 does not run any factory program.
Never connect mains voltage.

**Equipment:** 12 V bench supply with adjustable current limit, multimeter, electronic
load, signal generator, oscilloscope or timer, one 470 ohm resistor, jumper wires.

Test points are labelled on the board. "Short" means a wire to ground (TP5).

| # | Do this | Pass if |
|---|---|---|
| 1 | Unpowered: measure resistance to TP5 from TP1, TP2, TP3 and TP4 | None is below 20 ohm |
| 2 | 12 V **reversed** on J1, limit 0.1 A, 5 seconds | Current below 10 mA |
| 3 | 12 V correct on J1 (pin 1 positive), limit 0.5 A | Settled current below 0.3 A. Record it |
| 4 | Measure TP1 and TP2 | Both 11.5 to 12.1 V |
| 5 | Measure TP3 | 4.8 to 5.2 V, green 5 V LED on |
| 6 | Measure TP4 | 3.2 to 3.4 V |
| 7 | Measure pin 14 (5V) of U5 | 4.3 to 5.1 V |
| 8 | J11 to J14, pin 2 to pin 1 | 11.5 to 12.1 V on each |
| 9 | J11 to J14, pin 4 (PWM) | 4.5 to 5.3 V on each (full speed with no controller) |
| 10 | J11 to J14, pin 3 (tach) | 3.1 to 3.4 V on each |
| 11 | J21 to J24, pin 3, then pin 2 | 3.1 to 3.4 V on each |
| 12 | J3 pins 1 and 8 | 3.1 to 3.4 V |
| 13 | Put 12 V on J5 and keep it there up to step 23. The same bench supply may be used. Measure TP9. Then short TP6, then TP7 instead | 2.9 to 3.1 V, then 1.6 to 1.9 V, then 2.1 to 2.3 V |

**Safety cutoff.** Put the 470 ohm resistor between J4 pin 1 and J4 pin 2 and
measure across it.

| # | Do this | Pass if |
|---|---|---|
| 14 | No signal on TP10. Join J4 pin 3 to pin 4 for one second, then release | Red TRIPPED LED on before the step. Output may turn on, but turns itself off within 2.6 seconds and stays off |
| 15 | Signal generator to TP10: 0 to 3.3 V square wave, 10 Hz. Wait one second | Output still below 0.5 V |
| 16 | Join J4 pin 3 to pin 4 for one second, then release | Output 4.4 to 5.2 V, green ARMED LED on, red LED off |
| 17 | Stop the signal **low**, and time the output | Output drops below 0.5 V after 0.8 to 2.6 seconds |
| 18 | Restart the signal, wait 5 seconds | Output stays off until step 16 is repeated |
| 19 | Arm again. Short TP6 briefly. Repeat for TP7 and TP8, arming each time | Output turns off at once and stays off after the short is removed |

**Overcurrent.** Raise the 12 V supply limit to 5 A.

| # | Do this | Pass if |
|---|---|---|
| 20 | Load J11 pin 2 to pin 1 with 0.5 A for one minute. Repeat for J12, J13, J14 | Output stays above 11.3 V |
| 21 | Set the load to 2 A on J11 | Current is limited to 1.3 to 1.7 A, then the output shuts off within one minute and stays off |
| 22 | Remove the load, press that fan's RESET button | 12 V returns |
| 23 | Repeat steps 21 and 22 for J12, J13 and J14 | Same |

**Cubix power input (J5).** J5 works with either polarity. Never put more than 13 V on it.

| # | Do this | Pass if |
|---|---|---|
| 24 | Everything off and disconnected: resistance from J5 pin 1 to TP5, then J5 pin 2 to TP5 | Above 10 Mohm on both |
| 25 | 12 V on J1, nothing on J5. Measure TP15 and TP9 | TP15 3.1 to 3.4 V, TP9 2.4 to 2.7 V, red CUBIX ON LED off |
| 26 | Add 12 V on J5 (pin 1 positive) and measure its current, TP15 and TP9 | 4 to 7 mA, TP15 below 0.4 V, TP9 2.9 to 3.1 V, red CUBIX ON LED on |
| 27 | Reverse the two wires at J5 | Same as step 26 |

**Report:** please send the measured values for each board by serial number, and
photos of both sides. If a step fails, stop and send us the readings. Please do not
change part values to make a step pass.

## 4. Not covered by this test

Firmware, Wi-Fi, the LCD, real fans, temperature probes and the external relay are not
tested here. A board that passes is correctly built. Neither the test nor Class 3
workmanship certifies the design, its electrical safety, or its use with mains equipment.
