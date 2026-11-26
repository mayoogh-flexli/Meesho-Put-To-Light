# 7. Build, flash and test

[← FoV tests](06-fov-tests.md) · [Index](README.md) · Next: [Enclosure →](08-enclosure.md)

Sources: firmware READMEs, "Bring up PTL-RAIL rev A PCB" and "Write PTL-RAIL hardware self-test" threads (6 Nov), [3](03-hardware-rev-a.md), [4](04-errata-and-rev-b.md).

## 7.1 Bench kit

- Bench supply, 24 V, **current limit**. 100 mA for first power-up, ~300 mA per board afterwards.
- DMM; scope (2 ch minimum) with hook probes for the loop TPs.
- JST-PH 4-way USB cable (J1: 1 GND, 2 D+, 3 D−, 4 VBUS). Mark the pinout; D+/D− swapped or open is the usual failure.
- Phone camera (front camera usually sees 940 nm) and a TV remote.
- **Pre-made, labelled cables**, all mapped **J3.n → J4.(11 − n)**:
  - Loopback: 5 wires, J3.1→J4.10, J3.2→J4.9, J3.3→J4.8, J3.4→J4.7, J3.5→J4.6 on one board.
  - Stack cable: full 10-wire reversed, upper board J3 → lower board J4. Carries TSOP lines, CAN, VIN, GND.
  - 3-wire CAN harness (CAN_H, CAN_L, GND) for P3A, plus a 24 V/GND feed per board (J5/J6).
- Optional: USB-CAN adapter (self-test 7 ACK), logic analyser.

> **Never use a straight 1:1 cable between J3 and J4.** It puts 24 V on IO6.

## 7.2 Bring-up of a new board

1. **Visual:** solder bridges on U3 castellations and 0402/0805 parts; U3 thermal pad (0.2 mm vias); TSOP and LED orientation (LED lens out of the top edge, TSOP lens out of the bottom edge); D1, D3 polarity.
2. **Unpowered resistance:** VIN–GND should be high (U2 VIN pin + C1/C3 only; a low reading means U2 is shorted). +5 V–GND and +3V3–GND: no dead short.
3. **USB only first:** plug J1. +5 V comes from VBUS through D3. D2 should light, 3V3 ≈ 3.3 V, and the port appears as *USB JTAG/serial debug unit*. If it doesn't enumerate: hold SW2, tap SW1, release SW2 (forces ROM bootloader); swap the cable; check J1.2 → IO20 and J1.3 → IO19 continuity.
4. **24 V, current-limited to 100 mA, polarity checked twice.** Measure TP15 (VIN), TP16 (+5 V 4.85–5.25), TP17 (+3V3 3.20–3.40) and the idle current (self-test WARN above 80 mA).
5. **Flash the self-test** (7.3) and run all tests.
6. Move on to beam tests (7.4).

## 7.3 Self-test

Either route works:

**Browser (recommended for multiple boards):** open `firmware/ptl-rail-selftest/web/dist/ptl-rail-test-station.html` in Chrome/Edge → fill in operator and board label → **Connect & flash** → **Run all** → answer prompts → **Download CSV**. Close any other serial monitor first.

**PlatformIO:** open `firmware/ptl-rail-selftest` in VS Code → Upload → Monitor → type `a`. Log with `pio device monitor --filter log2file`.

Preconditions per test: test 2 needs 24 V and a DMM; test 7 needs **SW3 ON**; test 9 needs the **loopback** and an IR remote; test 10 needs a second board facing this one.

## 7.4 Beam tests, in order of increasing scope

Run each step only after the previous one passes. This order came out of the 6 Nov dropout debugging.

| Step | Firmware | Setup | Pass |
|---|---|---|---|
| 1. TSOPs alive | `ptl-rail-tsop-check` | Loopback on the board; TV remote at each TSOP | All 5 latch PASS (green) |
| 2. Emitters alive | self-test `f N`, or the 38 kHz sketch | Phone camera on each LED; scope across R11 (V_pk/180 ≈ 20 mA) | All 5 glow; current as expected |
| 3. One beam | `ptl-rail-beam1` on both boards | Receiver has loopback; boards in the real geometry (below) | Blue steady; `good` ≈ 1428/s, `longest gap 0.7 ms`, stays blue for minutes |
| 4. Five beams, continuous | `ptl-rail-detect` `p1_continuous_stats` on both | As step 3 | Dim green; all `good` ≈ 1428/s; hand through the beam → blue, `events` +1 |
| 5. Five beams, sequential | `p2_sequential_stats` on both | Stack cable, upper J3 → lower J4 | Lower board dim green; diagonal in `seen/slot`, zeros off-diagonal; dark slot clean |
| 6. Two-bin game | `p3_game_cont` or `p3_game_seq` on 3 boards | P3A: loopbacks + CAN harness. P3B: stack cables. SW3 ON top and bottom only. Set positions with SW4 | Correct bin → green, wrong bin → red flicker |

Geometry: on the 6 Nov bench the boards lay flat, edge to edge, 100–150 mm apart, with IR333C LEDs bent 90° to fire across the gap at upright TSOPs. That is a valid beam, but much shorter than the real ~420 mm bin, so signal is far stronger than in the rack. Real geometry: the emitter board's top edge faces the receiver board's bottom edge across one bin opening.

## 7.5 Scope reference (TX_1 at TP5, TSOP_OUT_1 at TP10 on the receiver)

- CH1 TP5 (gate side): 0–3.3 V bursts of 38 kHz square wave, 300 µs long (~11 cycles), then 400 µs low, period 700 µs.
- CH2 TP10: idles at **3.3 V**. Goes low ~100–200 µs after each burst starts, stays low ~230–300 µs (firmware accepts 120–550), one low pulse per burst [Unverified: typical TSOP382 delays, not measured].
- Settings: 1–2 V/div, 200 µs/div, trigger CH1 rising. Common ground between both boards and the scope.
- Diagnostic patterns: CH2 pulses then goes flat-high while CH1 keeps bursting → TSOP suppression (AGC) or overload (the 6 Nov symptom). CH2 above 3.6 V → TSOP on 5 V (not possible on rev A as built). Ragged or > 550 µs pulses → overload.
- Note: TP10 is on the **receiver** board's own TSOP. On the reading board the same signal arrives at IO4 via the loopback/stack cable.

## 7.6 Troubleshooting table

| Symptom | Likely cause | Check |
|---|---|---|
| Board not detected on USB | Cable (D+/D− swapped/open), J1 joints, crash loop | BOOT/EN sequence; swap cable; continuity J1 → IO19/IO20 |
| Reboots every ~10 s with `task_wdt ... IDLE0` | `loop()` on core 0 never yields | Add `delay(1)` / `vTaskDelay(1)` |
| All TSOPs 0/s with remote | No loopback, straight cable, or TSOP supply | Loopback mapping; 3V3 at each TSOP Vs (after 100 Ω) |
| Beams valid for < 1 s, then silent; LEDs still glowing | TSOP AGC rejecting the comb, or overload at short range | Paper over LEDs (overload test); `-DC_GAP_US=1100 -DC_LOST_US=4500` (slower comb, AGC test); try P2 |
| Beam never "clears" although bursts arrive | Alternate bursts dropped; restore check needs 700 ± 150 µs | Open firmware fix: accept up to 2 × period |
| Blocked beam reads clear after seconds | AGC see-through on reflections | Shroud, lower drive, absorbing walls |
| VIN trace burnt, no 5 V | Reverse polarity (no protection on rev A) | Replace U2 (TPS54360) and D1 (SS36), bridge the trace; test USB-only first |
| CAN errors | Termination, RS slope mode at 500 kbps, wiring | SW3 at both ends only; error counters (self-test 7, HB frames); try 250 kbps |

## 7.7 Repairing a reverse-polarity board (6 Nov advice)

Path during the fault: GND → D1 (SS36) → SW node → U2 high-side body diode → VIN. Likely damage: **U2** (high), **D1** (possible), the VIN trace. The SW node was clamped ~0.5 V below GND by D1, so +5 V/+3V3 loads probably survived [Unverified].
Checks with power off: VIN–GND resistance (low = U2 shorted), +5 V/+3V3 not shorted. Then USB-only (logic side alive?), then 24 V limited to 50–100 mA. Also check any board that shared VIN via J6 at the time.
