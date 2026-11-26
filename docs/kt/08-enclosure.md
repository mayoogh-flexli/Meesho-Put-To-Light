# 8. Enclosure

[← Build, flash and test](07-build-flash-test.md) · [Index](README.md) · Next: [Procurement and release →](09-procurement-and-release.md)

Sources: `mechanical/ptl-rail-enclosure/README.md`, project memory (`ptl-rail-enclosure`), Client Discussion thread (5 Nov).

## 8.1 What it is

A parametric **CadQuery** model of a two-part enclosure (front cover + rear tray) for the 400 × 40 mm rev A board, generated from the board's own data:
outline and M3 holes from `PTL-RAIL.kicad_pcb`, component envelopes from the KiCad STEP (`PTL-RAIL_revA.step`, 18 Oct export).
Designed 4 Nov 2026. Printing was planned to finish on 5 Nov [Not recorded whether all parts were printed and fitted].

Location: project files `mechanical/ptl-rail-enclosure/`. Also `mechanical/ptl-rail-enclosure.zip` and `.patch` (it was committed on a cloud branch that never reached GitHub). Concept render: `illustrations/enclosure/`.

## 8.2 Files

| File | What |
|---|---|
| `ptl_rail_enclosure.py` | The model. All dimensions in the `P` dict at the top |
| `extract_envelopes.py` | Regenerates `board_envelopes.json` from a new board STEP |
| `board_envelopes.json` | Component bounding boxes from the 18 Oct STEP |
| `out/*.step` | Cover, tray, four print pieces, coloured assembly, in the board STEP's coordinates (import into Fusion 360 with the board STEP, no moves needed) |
| `out/*.stl` | Four print pieces at the origin (covers face-down, trays floor-down) |
| `assembly.py` | Assembled and exploded STEP with board, screws, inserts (`out/ptl-rail-assembly*.step`, ~118 MB each, git-ignored; zipped copies in `out/`) |
| `render_*.js/.py` | three.js renders in headless Chromium → `previews/*.png` |

```
pip install cadquery
python ptl_rail_enclosure.py                       # writes out/
python ptl_rail_enclosure.py --check board.step    # interference check against the board
python extract_envelopes.py PTL-RAIL_revA.step     # after a board change
```

## 8.3 Design

| Feature | Value / call |
|---|---|
| Outside | 406 × 46 × 22 mm, 2.5 mm walls |
| Clearances | 0.5 mm at board edge; 11.5 mm top copper → cover (TSOP is the tallest part, 11.95 mm above board bottom); 4 mm under the board (THT pins 2.9 mm) |
| Clamping | 8 plated M3 holes (corners + H25–H28): M3 × 10 SHCS from the rear, through a counterbored tray standoff, into a heat-set insert in a cover column. Columns bear on the GND pads |
| Location | The 20 node holes get **plastic pegs** on Ø6 cover columns (avoids ~560 inserts across a 20-board wall). No metal near the antenna; nearest insert H26 is 46 mm away |
| IR optics | Per LED and per TSOP: a shroud channel of two 1.2 mm fins at ±4.5 mm from node centre. LED aperture 4 × 4 mm on the LED axis (z = 4.54). TSOP aperture 5 mm wide, z 5.5–12 |
| Cables | U-slots open to the split plane, trapped by the tray lip. J3 exits the top wall, J4 the bottom wall (36 mm slots); J5/J6 the end walls (14 mm slots) next to the board's zip-tie slots |
| Front face | Ø3 poke holes over SW1, SW2, SW4; Ø3 windows over D4–D6 |
| Rack mounting | Two M4 keyholes in the tray floor at x = 63 and 337. **Placeholder** |
| Print split | Cover split at x = 228, tray at x = 170 (staggered), 10 mm half-thickness laps. Pieces 241 / 175 / 183 / 233 mm, fit a 256 mm bed |
| Printer / material | Bambu Lab A1 (256 mm bed), **PLA** for the prototype |
| Interference check | Only intended contacts (columns and standoffs on M3 pads). Every other component ≥ 0.4 mm clear |

Per rail hardware: 8 × M3 × 10 SHCS (ISO 4762), 8 × heat-set insert M3 × 5.7 OD 4.6 (Ruthex RX-M3x5.7 or equivalent, Ø4.0 hole, set at 180–190 °C in PLA), 2 × M4 × 12 pan head (rack, placeholder).

Board STEP note: the screw terminals are in the STEP as unnamed solids, so don't trust PRODUCT names. Board frame origin is KiCad (384.644, 652.996).

## 8.4 Open questions

1. **Rack mounting method** (keyholes are placeholders). Depends on Meesho's divider construction ([1.7](01-problem-and-requirements.md#17-inputs-still-missing-from-meesho)).
2. **IR opacity of black PLA at 940 nm.** Many black plastics transmit or reflect strongly in near-IR. Check with a phone camera; consider carbon-loaded filament for the fin region (also relevant to the AGC see-through finding).
3. **TSOP lens height**: aperture assumes the lens is in the top 6.5 mm of the part. Check the TSOP38238 MINICAST drawing, and the actual fitted part (TSOP1838 clones may differ).
4. **Aperture sizes vs FoV results** (`led_win`, `tsop_win_w`). No measured cone data is in project files ([6.4](06-fov-tests.md#64-results)).
5. The enclosure fins replace the PCB-mounted printed shrouds drawn on silk (28 mm outlines, H5–H24). Decide which approach rev B keeps.
