# 3. PTL-RAIL rev A hardware

[← Detection architecture](02-detection-architecture.md) · [Index](README.md) · Next: [Errata →](04-errata-and-rev-b.md)

Sources: repo `README.md` and `PTL-RAIL/*.kicad_sch|kicad_pcb` at `22943b4` (values and pad nets parsed directly on 26 Nov), release `ptl-rail-rev-a-v1.0`,
`knowledge/claude/2026-10-17-ptl-rail-power-budget.md`, `design/ptl-rail-esp32-pinmap.md`, `reviews/2026-10-17-*.md`, project memory (`ptl-rail-firmware`, `rail-pcb-rev-a`).

> Where the 17 Oct design notes and the as-built schematic disagree, **the schematic wins**. Known disagreements are called out below and in [4](04-errata-and-rev-b.md).

## 3.1 Board summary

| | |
|---|---|
| Size | 400 × 40 mm, 2-layer FR-4, 1.6 mm, 4 mm corner radius |
| EDA | KiCad 10. Project `PTL-RAIL`, sheets: root, `power`, `esp32`, `can`, `tx_nodes`, `rx_nodes`, `connectors` (empty; J3–J6 live on `esp32`) |
| Nodes | 5, centres at x = 32, 116, 200, 284, 368 mm from the left edge (84 mm pitch, centred on a 420 mm bin) |
| Emitters | 5 × IR333C (D7–D11), lens out of the **top** edge, firing up |
| Receivers | 5 × TSOP382xx (U6–U10), lens out of the **bottom** edge, looking down |
| MCU | ESP32-S3-WROOM-1 (U3), lock to **-N8** (no PSRAM). Antenna overhangs the top edge ~15 mm |
| Bus | CAN, SN65HVD230 (U5) |
| Power | VIN 24 V nominal → TPS54360B buck → +5 V → TLV1117-33 → +3V3. USB VBUS → SS14 → +5 V |
| User I/O | SW1 RST (EN), SW2 BOOT (IO0), SW4 ACK (IO14), D2 green power LED, D4–D6 WS2812B on IO18 |
| Assembly | Top: ESP32, power, CAN, WS2812B, switches, connectors, IR LEDs, TSOPs. Bottom: all node passives and MOSFETs (R9–R33, C22–C26, Q1–Q5). THT: LEDs, TSOPs, terminals, J1, SW3, loop TPs |

Renders: repo `PTL-RAIL/Docs/renders/` (also in project files `renders/`).

## 3.2 Schematic, block by block (as built)

### Power (`power.kicad_sch`)

| Ref | Value | Function |
|---|---|---|
| U2 | TPS54360B (BOM: TPS54360B-Q1; procured TPS54360DDAR, pin-compatible) | 24 V → 5 V buck, 60 V in / 65 V abs |
| C1, C3 | 2.2 µF 1210 (procured 50 V X7R) | Buck input |
| D1 | SS36 (SMC) | Catch diode, SW node → GND |
| L1 | 15 µH (NR8040, 2.9 A) | Buck inductor |
| C8, C9 | 22 µF 1210 | Buck output |
| R3 / R4 | 60.4 k / 11.5 k | FB divider: 0.8 V × (1 + 60.4/11.5) = **5.00 V** [Inferred, calculated] |
| R1 | 274 k | RT/CLK to GND: f_SW ≈ 101756 / 274^1.008 ≈ **355 kHz** [Inferred, datasheet formula] |
| R2 + C6 / C7 | 8.45 k + 22 nF / 100 pF | Type-2 compensation on COMP |
| C5 | 100 nF | BOOT cap (BOOT to SW node) |
| U2 EN | **Not connected** | Internal pull-up enables the part; no UVLO divider (the 17 Oct note recommended 590 k / 40.2 k) |
| U1 | TLV1117-33 (SOT-223; LD1117AS33TR procured as substitute) | 5 V → 3V3 LDO. C2 / C4 10 µF in/out |
| D2 + R5 | Green LED + 1 k | Power indicator |

Design notes:
- The 17 Oct power note recommended **22 µH**; the build uses **15 µH**. At 355 kHz the ripple is ≈ 0.74 A p-p [Inferred, calculated], peak ≈ 1.2 A at 0.8 A load, inside the 2.9 A rating. Check loop stability on the bench if the buck misbehaves.
- The schematic's "POWER - design intent" text box is **stale** (it describes LMR36015, F1, P-FET Q14, SMBJ28A, VBUS sense). None of those are on the board.
- **There is no input protection at all**: no fuse, no reverse-polarity element, no TVS, no bulk electrolytic. This destroyed a board on 6 Nov ([4](04-errata-and-rev-b.md), [10](10-current-state.md)).
- USB-only operation: +5 V ≈ VBUS − SS14 drop ≈ 4.5–4.7 V, which is at or below the TLV1117-33's 4.7 V recommended input. Fine for flashing and Wi-Fi-off bench work; expect 3V3 to sag under Wi-Fi TX bursts [Inferred].

### ESP32 and USB (`esp32.kicad_sch`)

- U3 ESP32-S3-WROOM-1. Decoupling C10–C20 (100 nF ×6, 1 µF ×2, 10 µF ×2, 22 µF C14).
- J1 JST-PH 4 (B4B-PH-K): 1 GND, 2 D+, 3 D−, 4 VBUS. U4 USBLC6-**2**SC6 inline ESD (D+/D− pass through pins 1–6 and 3–4; a USBLC6-**4**SC6 will open both lines). TP1–TP4 on both sides of U4.
- **No UART0 header**: RXD0/TXD0 are not connected. The console is native USB only.
- SW1 to EN (R6 10 k pull-up, C11 1 µF to GND), SW2 to IO0, SW4 to IO14 (R34 10 k pull-up, C27 100 nF).
- D4 → D5 → D6 WS2812B on +5 V, DIN from IO18 at 3.3 V (marginal, see errata).

### TX nodes (`tx_nodes.kicad_sch`), per node n = 1..5

```
IO(8+n) ── 100R (R9/12/15/18/21) ──┬── AO3400A gate (Q1..Q5)
                                    └── 100k to GND (R10/13/16/19/22)
+5V ── 180R (R11/14/17/20/23) ── IR333C (D7..D11) ── drain;  source ── GND
```
LED current ≈ (5 − 1.3) / 180 ≈ **20 mA peak**, ~4 mA average at 50 % carrier × 300/700 duty. TP5–TP9 on TX_1..5 (gate side).

### RX nodes (`rx_nodes.kicad_sch`), per node

- TSOP382xx Vs from **+3V3** via 100 Ω + 4.7 µF (C22–C26). fc ≈ 340 Hz, ~41 dB at 38 kHz.
- 100 Ω series on OUT. OUT goes **only to J3** pins 1–5 (`TSOP_OUT_1..5`) for the board below. It is **not** read by this board's ESP32.
- TP10–TP14 on TSOP_OUT_1..5.
- Procurement substituted **TSOP1838 clones** (Sharvi) for Vishay TSOP382. **[Not recorded]** which part is fitted on the bench boards. The Vishay timing limits in [2.4](02-detection-architecture.md#24-tsop382-timing-limits-vishay-datasheet-checked-13-oct) may not apply to a clone; this matters for the 6 Nov dropout.

### CAN (`can.kicad_sch`)

| Ref | Value | Note |
|---|---|---|
| U5 | SN65HVD230DR, VCC 3V3 | Pin 1 D ← IO15 (CAN_TX), pin 4 R → IO16 (CAN_RX), pin 5 VREF NC |
| R8 | 10 k, RS → GND | **Slope-control mode.** The 17 Oct review says this is fine to about 250 kbps; firmware runs **500 kbps** [Unverified: check edges and errors on the bench, or tie RS to GND] |
| CR1 | PESD1CAN | Bus ESD |
| R7 + SW3 | 120 Ω + 1-way slide DIP | Termination; ON at the two physical ends of the chain |
| C21 | 100 nF | Decoupling |

Bus pins are rated −4…+16 V. CAN_L sits next to VIN on every connector. See errata.

## 3.3 ESP32-S3 pin map (as built)

| GPIO | Module pin | Net | Notes |
|---|---:|---|---|
| IO4 | 4 | TSOP_OUT_1_ESP | from **J4.10** |
| IO5 | 5 | TSOP_OUT_2_ESP | J4.9 |
| IO6 | 6 | TSOP_OUT_3_ESP | J4.8 |
| IO7 | 7 | TSOP_OUT_4_ESP | J4.7 |
| IO8 | 12 | TSOP_OUT_5_ESP | J4.6 |
| IO9–IO13 | 17–21 | TX_1..TX_5 | AO3400A gates |
| IO14 | 22 | ACK_BUTTON (SW4) | moved from IO45 (strapping) on 18 Oct |
| IO15 | 8 | CAN_TX | |
| IO16 | 9 | CAN_RX | |
| IO17 | 10 | not connected | was CAN_STB for a TCAN1044 |
| IO18 | 11 | STATUS_LED | WS2812B DIN |
| IO19 / IO20 | 13 / 14 | USB D− / D+ | |
| IO0 | 27 | BOOT (SW2) | |
| IO1, IO2, IO21, IO35–IO42, IO47, IO48 | | free | Keep IO35–37 free so a PSRAM module substitution still boots |
| IO3, IO45, IO46 | | free, **do not use** | strapping pins; IO45 high at reset selects 1.8 V flash |
| RXD0 / TXD0 | 36 / 37 | not connected | no UART console |

**The J4 inputs have no external pull-up, series resistor, RC or ESD.** Firmware must enable the internal pull-ups (all four firmware projects do).

`design/ptl-rail-esp32-pinmap.md` (17 Oct) and `pinouts/ptl_pins.h` (13 Oct, Option C) are **older than the board**. Use `firmware/ptl-rail-selftest/src/pins.h` or the table above.

## 3.4 Connectors

| Ref | Type | Pinout 1 → N |
|---|---|---|
| J3 "TSOP OUT" (to board below) | 10-way 3.5 mm terminal (procured as XY2500 pluggable) | 1–5 RX1..RX5 (own TSOP_OUT_1..5) · 6 CAN_H · 7 CAN_L · 8 VIN · 9 GND · 10 GND |
| J4 "TSOP IN" (from board above) | same | 1 GND · 2 GND · 3 VIN · 4 CAN_L · 5 CAN_H · 6–10 RX5..RX1 (to IO8..IO4) |
| J5 (left end) | 4-way 3.5 mm | 1 CAN_H · 2 CAN_L · 3 VIN · 4 GND |
| J6 (right end) | 4-way 3.5 mm | 1 GND · 2 VIN · 3 CAN_L · 4 CAN_H |
| J1 | JST-PH 4 | 1 GND · 2 D+ · 3 D− · 4 VBUS |

> ### ⚠ J4 is the mirror of J3
> **Every cable, loopback or board-to-board, must map J3.n → J4.(11 − n).** A straight 1:1 cable puts **VIN (24 V) on IO6**, CAN on IO7/IO8 and GND on IO4/IO5. The reversed cable also gets CAN, VIN and GND right.

All of VIN, GND, CAN_H and CAN_L pass straight through J3 ↔ J4 ↔ J5 ↔ J6 on every board, so the 24 V and CAN bus is one continuous net down a column and along a row.

## 3.5 Test points

| TP | Net |
|---|---|
| TP1 / TP2 | USB D+ / D− (connector side) |
| TP3 / TP4 | USB D+ / D− (ESP32 side) |
| TP5–TP9 | TX_1..TX_5 |
| TP10–TP14 | TSOP_OUT_1..5 (this board's own TSOPs) |
| TP15 / TP16 / TP17 | VIN / +5 V / +3V3 |
| TP18 / TP19 | GND |

TP5–TP19 are Ø1.8 mm loops (1.0 mm drill), good for scope hooks.

## 3.6 Mechanical features of the PCB

- Rail fixing: H1–H4 (corners) and H25–H28 (mid-board), M3 plated.
- Shroud fixing: H5–H24, NPTH Ø3.2 mm at node centre ±10 mm, 5.0 mm (LED side) and 35.0 mm (TSOP side) from the top edge. 28 mm silk outlines show each printed shroud. U3 overlaps the node-3 emitter shroud and H19 (DRC exclusion).
- Design rules: 0.2 mm track/clearance, 0.6/0.3 mm via, 0.5 mm copper-to-edge. **U3's thermal-pad vias are 0.2 mm**, below the 0.3 mm rule.
- Panel: 2-up, 400 × 127 mm, board 2 rotated 180° so both antenna overhangs land on the rails. Mouse bites, 3 fiducials, 3 tooling holes.

## 3.7 Power budget (17 Oct note, per board)

The note assumed a TCAN1044 on 5 V and an SK6812 status LED; the build has an SN65HVD230 on 3V3 and three WS2812B. So 5 V load is a little lower for CAN and higher for status LEDs.

| Rail | Typical | Design peak | Note |
|---|---:|---:|---|
| 3V3 | ~105 mA | ~500 mA | ESP32 Wi-Fi TX burst (~340 mA); Espressif asks for a ≥ 500 mA supply |
| 5 V | ~170 mA (incl. 3V3) | ~0.8 A | IR LEDs ~21 mA average total in simultaneous mode, 100 mA instantaneous; all 5 stuck on ~100 mA DC with 180 Ω |
| 24 V | ~40 mA (~0.95 W) | ~200 mA (~4.7 W) | at ~85 % buck efficiency |
| WS2812B ×3 | — | ~180 mA full white | cap brightness in firmware (`UI_BRIGHT` = 40/255) |

Self-test flags 24 V idle current above **80 mA** as WARN.

Column current: 3.5 mm terminals are ~8 A per pin [Unverified], so 24 V pass-through is not a limit for a 4-board column. The 15-bin wall was estimated at ~0.7 A total at 24 V.
A 24 V bin-light segment (if added) would add ~0.1–0.3 A per bin [Unverified estimate] and needs its own fuse.

## 3.8 Rev A vs the 16–17 Oct review recommendations

Useful when planning rev B: these were recommended and **not** built.

| Recommended | Built |
|---|---|
| ±58 V CAN transceiver (TCAN1044AV) with STB on IO17 | SN65HVD230, IO17 NC |
| Reverse-polarity Schottky, polyfuse, SMBJ28A TVS, bulk cap | Nothing |
| 100 Ω + 10 k pull-up + 1 nF + ESD array on J4 inputs | Nothing |
| WS2812 data level shifter (74AHCT1G125) | Direct 3.3 V drive |
| 2 × 10 logic-analyser header | Loop TPs only |
| Each board's own TSOPs also to its own GPIOs (diagnostics, scheme cross-check) | J3 only |
| 3 low-side FETs for a 24 V RGB bin-light segment (IO47/48/21) | Not built |
| GND between power and CAN on the connector (6 CANH, 7 CANL, 8 GND, 9 +24V, 10 GND) | CAN_L next to VIN |
| Health photodiode per bin (Option C) | Not built |
| Address DIP / ADC ladder | Not built; P3 firmware stores position in NVS via SW4 |
