# 2. Detection architecture: how we got to TSOP rails

[← Problem](01-problem-and-requirements.md) · [Index](README.md) · Next: [Rev A hardware →](03-hardware-rev-a.md)

Sources: `knowledge/claude/2026-09-09-*`, `2026-10-02-detection-architecture-decision.md`, `2026-10-02-option-a-vs-b-beam-layout.md`,
`2026-10-05-option-c-tsop-architecture.md`, `2026-10-16-modular-txrx-rail-pcb-review.md`, `design/ptl-rail-esp32-pinmap.md`,
`pinouts/2026-10-13-ptl-esp32-tx-rx-pinout.md`, `fov-test*/README.md`, project memory.

Read this before changing anything optical or timing-related. Several "obvious" alternatives were already tried on paper and rejected for a stated reason.

## 2.1 Timeline of decisions

| Date | Decision | Superseded? |
|---|---|---|
| 4 Sep | Modulated IR beam across each bin mouth is the detector. Wired bus to bins | Still holds |
| 9 Sep | PIR removed (it sees warm moving bodies, not room-temperature parcels). ToF per bin not recommended (5–8× cost, weak return off dark polybags, shared I²C address 0x29) | Holds |
| 9 Sep | Grid light curtain on the frame (Architecture A) vs sensing at the bin (Architecture B). Curtain ghosts with 2 operators (~5–10 % of events ambiguous) unless zoned | Curtain dropped 2 Oct |
| 9 Sep | **RS485, not CAN**, because CAN rules out the cheapest MCUs (CH32V003, PY32F002) | **Reversed 16–17 Oct**: ESP32 has TWAI, so CAN is free |
| 2 Oct | Three tiers: passive rail modules (LEDs + photodiodes, no MCU), STM32G031 column node, ESP32-S3 wall master. Photodiode + TIA, not TSOP | **Replaced** by Option C, then by the ESP32 rail |
| 2 Oct | Option A (3 beams/bin) vs Option B (8 beams/bin, time-multiplexed) | See 2.2 |
| 5 Oct | **Option C**: A's geometry + 38 kHz modulation + TSOP receivers. No analog path | Base of rev A |
| 13 Oct | Vishay limits checked: Option C's 263/263 µs timing is illegal. Fix: **300 µs burst / 400 µs gap** | Holds |
| 13–15 Oct | FoV rig on the bench. Found **AGC see-through** (2.5) | Open risk |
| 16 Oct | Modular TX/RX rail: one board between bins, ESP32-S3 on every rail, **bin-owner wiring**, CAN SYNC for cross-bin scheduling, 5 beams per bin | Base of rev A |
| 17 Oct | CAN is the only bus (RS485 dropped). Cable between boards carries **TSOP outputs** (not gate drive). Each ESP32 owns the bin **above** it | Built as rev A |

## 2.2 Options A and B (photodiode era, 2 Oct)

Common read path: per column node, 3 analog muxes → 3 TIAs → 3 ADC channels. Only beam count and firing schedule differ.

| | A, geometry only | B, time multiplex |
|---|---|---|
| Beams per bin | 3 | 8 |
| Pitch | 150 mm | 52.5 mm |
| MDOS | **155 mm** | **57.5 mm** |
| Emitters lit at once | All 3 in a bin | 1, anywhere on the wall |
| Whole-wall scan | 0.36 ms | 0.96 ms |
| Opto pairs / wall | 45 | 120 |
| Opto cost / wall | ₹495 | ₹1,320 |

Key arguments that still apply:

- **Why distributed, not one central MCU:** a 20 mm flat item thrown at 5 m/s occludes a beam for only ~4 ms. One MCU scanning 120 beams takes 4.8 ms and sees it 0–1 times; five nodes in parallel take 0.96 ms and see it ~4 times. Scan rate forced the distributed design.
- **A vs B is a resolution decision, not a cost decision** (₹825/wall difference, ~10 % of detection BOM).
- **MDOS applies to the presented dimension.** A 200 × 150 × 40 mm box thrown edge-on presents 40 mm. Unless Meesho's parcel mix has a reliable minimum presented dimension above 155 mm, Option A is not safe. That data is still missing ([1.7](01-problem-and-requirements.md#17-inputs-still-missing-from-meesho)).
- The 2 Oct note recommended a 14-position, 30 mm grid so A/B could be chosen by population. Rev A did **not** do this: it has 5 fixed positions at 84 mm.

## 2.3 Option C: TSOP receivers (5 Oct)

Same geometry as A, with 38 kHz modulated emitters and TSOP38238 receivers.

**Gain:** the whole analog subsystem disappears (no TIA stability, no Rf choice, no ambient headroom budget, no mux settling). Sunlight is rejected by a proven 38 kHz band-pass.

**Lose:**
1. Binary output, so an object must fully block a beam. No partial-attenuation threshold.
2. A TSOP goes **deaf silently** above its DC light immunity limit. Option C added one cheap health photodiode per bin to detect a blinded receiver; **rev A has none**.
3. The TSOP's AGC decides what counts as "signal". This is now the main open risk (2.5, and the 6 Nov dropout in [10](10-current-state.md)).

Drive current: a TSOP needs roughly 0.35 mW/m². At 420 mm, 20 mA gives ~324× margin, 200 mA ~2430× [Unverified, calculated in the 5 Oct note]. **Pick drive for dirt margin, not range, and run it deliberately low**: a weaker emitter crosstalks less. Target after the AGC finding is a **10–20× margin**.

## 2.4 TSOP382 timing limits (Vishay datasheet, checked 13 Oct)

| Limit | Value |
|---|---|
| Burst length | ≥ 10 carrier cycles |
| Gap after a 10–70-cycle burst | ≥ 12 cycles |
| Bursts > 70 cycles | gap > 5 × burst |
| Short bursts per second | ≤ 1700 |
| Output pulse width | input burst ± 5/f₀ (±132 µs at 38 kHz), delayed |
| Supply | 2.0–5.5 V; output has a ~30 kΩ internal pull-up **to Vs** |

Option C's 263 µs / 263 µs = 10-cycle gap and 1900 bursts/s: **fails both**.
Working point used everywhere since: **300 µs burst (11 cycles) + 400 µs gap (15 cycles) = 700 µs, ≈ 1430 bursts/s.**
A continuous unbroken carrier is rejected by the AGC within milliseconds; it is only useful for a phone-camera or current check.

If 700 µs slots are too slow, TSOP38256 (56 kHz) allows roughly a 400 µs slot [Unverified: check its datasheet and footprint].

## 2.5 The AGC see-through finding (15 Oct, FoV rig)

On the FoV rig at 47 Ω / ~77 mA peak drive, a parcel held in the beam blocked it for a few seconds, then the receiver reported "beam present" again.
Cause: once the direct beam is lost, the TSOP's AGC slowly raises gain until bounce paths (parcel underside, bin walls) cross threshold.

Consequences that became requirements:
- Low drive margin (10–20×), not >1000×. Rev A: 180 Ω from 5 V ≈ 20 mA.
- A shroud around each LED and TSOP (~±5°). Rev A: printed shrouds, and fins in the enclosure.
- IR-absorbing (carbon-loaded) walls.
- A firmware restore check: a beam is only "clear" again after a run of correctly spaced bursts (`ptl-rail-detect` uses 8 bursts at 700 ± 150 µs).
- Candidate receiver swap: TSSP40xx (presence-sensor family, AGC tuned for continuous bursts). The 16 Oct review asked for a shared footprint "if the pinout checks out"; **[Unverified]** whether rev A's footprint accepts it.

## 2.6 The modular rail and bin-owner wiring (16–17 Oct)

```
          bin (row r)                        Rail K (above bin)
   ┌─────────────────────────┐   ← TSOPs on rail K's bottom edge look DOWN
   │                         │
   │   5 beams, 84 mm pitch  │
   │                         │
   └─────────────────────────┘   ← LEDs on rail K+1's top edge fire UP
                                     Rail K+1 (below bin): its ESP32 fires these LEDs
                                     and reads rail K's TSOPs via cable K.J3 → K+1.J4
```

- Every interior rail is both an emitter (for the bin above) and a receiver (for the bin below).
- A beam's LED and TSOP are on **different boards**. If each board read its own TSOPs, every beam would need inter-MCU timing (a glitched sync can make a blocked beam sample a neighbour's burst and read **clear**, the dangerous failure).
- **Bin-owner wiring** fixes it: the lower board's ESP32 fires the LEDs and reads the upper board's TSOPs, which come down the cable. Same timer fires and samples, so phase error is zero.
- A wall-wide time base is still wanted so adjacent bins use different slots (the TSOPs of bin K−1 sit a few cm from bin K's LEDs on the same board). That only needs ±50 µs, so a **periodic CAN SYNC frame** (ID 0x080) is enough. No dedicated sync wire.
- Cost of this design: a board swap affects two bins, and there is an ESP32 per rail (~36 per 30-bin wall). The 16 Oct review flagged this as a **prototype-only** choice; a production wall should revisit a cheaper MCU or one node per column.

### Firing modes (same hardware, firmware choice)

Slot = 700 µs. A thrown item of presented depth *d* at speed *v* blocks a beam for about (*d* + 5 mm)/*v*.

| Mode | Frame | Looks at 40 mm @ 5 m/s | Looks at 20 mm @ 5 m/s |
|---|---|---|---|
| Simultaneous (all 5 LEDs) | 0.7 ms | ~12 | ~7 |
| Interleaved {1,3,5} / {2,4} + dark | 2.1 ms | ~4 | ~2 |
| Full sequential (5 + dark) | 4.2 ms | ~2 | 0–1 |

Full sequential is too slow for thin thrown items with TSOP382 timing. Its value is as a **crosstalk measurement mode**: read all 5 TSOPs in every slot and log a 5 × 5 matrix. Interleaved is the likely product mode if simultaneous crosstalk is too high.
Keep a **dark slot** in every mode: any TSOP low in it is seeing interference or see-through.

Note that sequential mode also gives each TSOP far fewer bursts per second (~240/s), which may avoid the AGC behaviour seen on 6 Nov. That has not been tested.

## 2.7 Things that are easy to get wrong

- "Geometry only" (Option A) still needs modulation; it means no *time* separation between beams.
- FR-4 is partly transparent at 940 nm. LED-to-TSOP leakage through the board is possible; check with the dark slot.
- The LED's 38 kHz current is in the TSOP passband. LED return currents should not run under the TSOP row.
- Avoid any PWM whose harmonics land near 38 kHz (e.g. 12.7 kHz PWM has its 3rd harmonic at 38 kHz). Avoid 52 kHz LM2576 bucks.
- A stuck-high gate fails safe (DC light has no 38 kHz, so the TSOP reads blocked). See-through and crosstalk are the unsafe faults.
