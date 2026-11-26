# 4. Rev A errata and the rev B list

[← Rev A hardware](03-hardware-rev-a.md) · [Index](README.md) · Next: [Firmware →](05-firmware.md)

Sources: repo README §14, `reviews/2026-10-17-ptl-rail-sch-pcb-review.md`, project memory (`ptl-rail-firmware`, release note), PCB pad-net parse (26 Nov), self-test thread (6 Nov).

## 4.1 Errata, most severe first

| # | Issue | Effect | Bench workaround on rev A | Rev B fix |
|---|---|---|---|---|
| E1 | **No 24 V input protection** (no fuse, reverse-polarity, TVS, bulk cap) | Reversed VIN on 6 Nov burned the VIN trace; U2 and D1 likely damaged (GND → D1 → SW → U2 body diode → VIN is near-short). A hot-plug spike or reversed field terminal reaches every buck on the chain | Current-limited bench supply (100 mA for first power-up), check polarity every time, keyed/pluggable terminals | Series Schottky (60–100 V) or P-FET ideal diode, polyfuse ~0.5 A hold per board, SMBJ28A/33A TVS (clamp below U2's 65 V abs max), 33–47 µF 50 V electrolytic, 100 nF 100 V at U2. Pass-through VIN stays on the unprotected side, so also fuse each column at the 24 V source |
| E2 | **CAN_L next to VIN** on J3 (7/8), J4 (4/3), J5 (2/3), J6 (3/2); SN65HVD230 bus pins rated −4…+16 V | One stray strand puts 24 V on CAN_L and kills **every** transceiver on the bus | Pluggable terminals, check wiring with power off | Put GND between CAN and VIN (e.g. J3/J4: 6 CANH, 7 CANL, 8 GND, 9 +24V, 10 GND) **and/or** a ±58/70 V transceiver (TCAN1044AV, TCAN1042, MCP2562FD) |
| E3 | **J4 pin order reversed vs J3** | Straight cable puts 24 V on IO6, CAN on IO7/IO8 | Every cable J3.n → J4.(11 − n). Label the cables | Same pin order on J3 and J4 so a 1:1 cable works, or a keyed connector (Micro-Fit 3.0 2 × 6 was the production option) |
| E4 | **J4 inputs unprotected** (no series R, pull-up, RC, ESD) | Floating inputs with no cable; ESD and miswiring go straight into IO4–IO8 | Firmware internal pull-ups (~45 kΩ) | Per line 100 Ω–1 k series, 10 k pull-up to 3V3, 1 nF to GND; one ESD array (TPD4E05U06 + 1 or 2 × TPD3E001) |
| E5 | U3 thermal-pad vias are **0.2 mm**, below the 0.3 mm rule | Fab may reject or charge extra | Confirmed with fab at order time [Not recorded which fab] | 0.3 mm vias |
| E6 | WS2812B DIN at 3.3 V into a 5 V part (V_IH = 0.7 × VDD = 3.5 V) | May fail across units or temperature | Works on the bench so far [Not recorded as failing] | 74AHCT1G125 from 5 V, or feed the first LED's VDD through a diode (~4.3 V) |
| E7 | CAN RS via 10 k (slope control) while firmware runs 500 kbps | Possible bit errors at 500 k; review said slope mode suits ≤ ~250 kbps [Unverified] | Check TWAI error counters in self-test 7 and P3; or drop to 250 kbps (`-DCAN_KBPS=250`) | Tie RS to GND, or change transceiver (E2) |
| E8 | No capacitor voltage ratings / MPNs in the schematic | Wrong parts at assembly | Procurement sheet specified 50 V X7R for C1/C3 | Put rating and MPN in every cap's fields |
| E9 | U3 overlaps the node-3 emitter shroud and H19 | Shroud on node 3 can't fit as drawn | DRC exclusion; the enclosure fins replace printed shrouds | Move U3 or the node |
| E10 | Buck EN floating (no UVLO divider); L1 15 µH vs 22 µH recommended | Buck starts at the internal UVLO (~4.3 V [Unverified]) on a slowly rising 24 V; ripple higher than planned | None needed for bench use | 590 k / 40.2 k UVLO divider (start 18 V / stop 16 V), re-check L and compensation in WEBENCH |
| E11 | No UART0 header; native USB is the only console | A board stuck in a USB-crashing firmware needs the BOOT/EN sequence | Hold SW2, tap SW1, release SW2, flash | Add a 3-pin UART header |
| E12 | Own TSOPs reach J3 only | A single board can't test its own TSOPs without a loopback harness | 5-wire J3 → J4 loopback (reversed) | Also route own TSOPs to spare GPIOs (IO38–IO42) |
| E13 | Stale "design intent" text on every schematic sheet (LMR36015, F1, Q14, TCAN1044 "U6", IDC J2/J3, USB-C J6, SK6812 D9, 10 R source sense) | Misleads reviewers | Ignore | Delete or update |
| E14 | J3–J6 3D models are Phoenix PT stand-ins | Renders only | — | — |
| E15 | `connectors.kicad_sch` is empty | Cosmetic | — | Move J3–J6 there or delete the sheet |

## 4.2 Things that are not errata but caught people out

- **BOM substitutions**: TSOP1838 clones instead of Vishay TSOP382, LD1117AS33 instead of TLV1117-33, TPS54360DDAR (non-Q1) instead of TPS54360B-Q1, XY2500 pluggable headers instead of 4Ucon screw terminals, 6 × 6 × 6 mm switches instead of PTS645. See [9](09-procurement-and-release.md).
- **USBLC6-4SC6 is not a substitute** for USBLC6-2SC6 on this layout. The 2SC6 links pins 1–6 and 3–4 internally; the layout relies on that to pass D+/D−.
- **The FoV rig board** (13 Oct schematic, J13/J14) had its own issues: TSOP on 5 V (output above the ESP32 limit), no gate pull-down, no TSOP decoupling. Those were fixed on PTL-RAIL. See [6](06-fov-tests.md).

## 4.3 Rev B list (consolidated)

Must:
1. Input protection (E1) and CAN fault tolerance (E2).
2. J3/J4 same pin order, or a keyed connector (E3).
3. J4 input conditioning and ESD (E4).
4. Fix the U3 via size (E5) and U3/shroud overlap (E9).
5. Decide the receiver after the AGC question is answered: TSOP382 vs TSSP40xx vs a different burst scheme ([10](10-current-state.md)). Keep a footprint that takes both if the pinouts allow.

Should:
6. WS2812 level shifter (E6), CAN RS to GND (E7), UVLO divider (E10), UART header (E11), own TSOPs to spare GPIOs (E12).
7. Bin-light output (3 low-side FETs for a 24 V RGB segment, ≤ 1 kHz PWM or on/off, slowed edges) once the client confirms how the bin is lit.
8. Logic-analyser header (2 × 10: 5 gates, 10 TSOP lines, CAN TX/RX, GND).
9. Lock the module MPN to ESP32-S3-WROOM-1-**N8** on the fab drawing.

Consider:
10. Health photodiode per bin (blinded-TSOP detection).
11. Cheaper MCU or one node per column for a full wall (ESP32 per rail is ~36 per 30-bin wall).
12. Board address by DIP or resistor ladder rather than NVS.
