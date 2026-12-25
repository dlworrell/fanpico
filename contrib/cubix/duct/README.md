# J-shaped fan duct for one Tesla K80 (pilot, revision 2)

The fan sits above the card end and blows down. The duct turns the air into the card.
Revision 2 sets the fan 15 mm lower than revision 1, because the Cubix has less room above the cards than
revision 1 needed. Do not mix parts from the two.

![The duct on a K80, cut through the middle](cutaway.png)

Not yet printed, airflow-tested or heat-tested. Print one, fit it and test it before making more.

## Pieces
| File | What it is | Quantity per card |
|---|---|---|
| 0-fit-check-print-first | Thin slice of the card end, to test the fit cheaply | 1, once |
| 1-half-a-plug-side | Half with the screw ear and the tongue | 1 |
| 2-half-b-cover-side | Half with the groove and two snap arms | 1 |
| 3-guide-vane | Two curved blades that slide into slots between the halves | 1 |
| optional-swirl-ring-a / -b | Fixed swirl blades, mirror images. Leave out of the first test | 0 |

For printing: SLS nylon PA12. All sizes are in millimetres. The files are in `step/` and `stl/`. STEP is the master; STL is there if a shop asks for it.
Prices and part links for the hardware below are in the [Rev 7 parts list](../bom/CUBIX-K80-BOM-Rev7-DRAFT.csv).

![The two halves and the guide vane](three-pieces.png)

## Hardware per duct
- 6 heat-set inserts, M3 x 5.7 mm long, for a 4.0 mm hole (4 for the fan, 2 for the seam)
- 4 screws M3 x 35 for the fan (M3 x 45 if a swirl ring is fitted)
- 2 screws M3 x 12 for the seam
- 3 screws M3 x 6 for the card end. Check the card's own thread and depth first
- Thin foam tape for the joint at the card face

## Putting it together
1. Melt in the inserts: two in the top of each half, two in half B's seam bosses.
2. Slide the guide vane into the slots in half A.
3. Push half B on until both snap arms click. Fit the two seam screws.
4. Put the fan on top, blowing down (check the arrow on the fan), and fit its four screws.
5. Plug in the card's power cable first, then push the duct's lip into the card end and fit the three end screws.

## Room needed, against the Cubix (estimated, not measured)
| | Duct needs | Cubix has |
|---|---|---|
| Card's top edge to the lid | 18 mm for the fan, plus 10 to 20 mm of open air | about 39 mm (35 to 43) |
| Past the card's end | about 50 mm, plus the power adapter | about 100 mm to the rear fan |
| Card spacing | 40 mm wide | about 50 mm |

- With a swirl ring the fan sits 10 mm higher, leaving about 11 mm of air. Measure before using one.
- Where the 39 mm comes from: the manual gives the box as 275.6 mm high and 215.9 mm wide. Two photos of the front,
  corrected for angle, put the shelf that the card brackets screw to 44 to 49 mm below the top. The K80's top edge
  stands about 4.5 mm above that shelf, and the lid is about 1 mm thick. The box height may include the feet, which
  would make the room a little smaller.
- Cross-check: 275.6 mm less a standard 86 mm power supply, a 13 mm gap under the card and the 111.15 mm card leaves
  66 mm at the very most, before the deck, circuit board and lid.
- The power plug comes straight out beside the duct. A channel about 25 mm wide between neighbouring ducts is free for it,
  and NVIDIA's two-plug adapter (70 mm of wire, two 8-pin housings) fits behind the ducts in the model.

## Checked on the computer model
- No pieces overlap when assembled on a stand-in card with the fan and power plug, or on two cards at 50 mm spacing with adapters and lid.
- The halves slide together; only the snap hooks touch on the way, as intended.
- The closed duct has no holes larger than 0.4 mm except the fan opening and the card opening.
- General SLS rules pass, with a few sharp edges on half A, half B and the fit-check piece that will print slightly rounded.

## Not checked
- The K80 end sizes come from a published paper template, not from a measured card.
- Airflow, cooling, noise, strength and the feel of the snaps. The snap arms bend about 1% by hand calculation.
- Rough hand estimate only, made for revision 1: the duct uses about 7 to 13 mm of water of the fan's pressure at 18 CFM.

## Source
`source/duct.py` is the parametric model, written in Python with [build123d](https://github.com/gumyr/build123d). It also
imports a small `cad` helper (`from cad import model`) that is not in this repository. `assembly.py` puts the duct on a
stand-in card, `check_leaks.py` looks for holes and `check_slide.py` checks that the halves go together.

![Two ducts on neighbouring cards under the Cubix lid](two-cards-in-cubix.png)

## Credit and licence
**This folder is licensed under [Creative Commons Attribution-ShareAlike 4.0 International](https://creativecommons.org/licenses/by-sa/4.0/)
(CC BY-SA 4.0), not under the GPL that covers the rest of the repository.** The full text is in [LICENSE](LICENSE).

The card-end sizes derive from [Thingiverse 7423592](https://www.thingiverse.com/thing:7423592) by clem_xcqp, itself based on
[Thingiverse 6897454](https://www.thingiverse.com/thing:6897454) by themayeah, both CC BY-SA 4.0.
Changed here: only the card-end outline, power-plug notch and screw positions were taken over. The J-shaped body, guide
vane, joints, fan seat and swirl rings are new.

If you share or adapt these files, keep this credit, say what you changed and use the same licence.
