# 6. FoV test rigs (13–15 Oct 2026)

[← Firmware](05-firmware.md) · [Index](README.md) · Next: [Build, flash and test →](07-build-flash-test.md)

Sources: `fov-test/README.md`, `fov-test-v2/README.md`, `UPGRADE-NOTES.md` (rig schematic notes), "IR emitter FoV test firmware" thread (13–15 Oct), project memory (`tsop-agc-reflection-risk`, `tsop38238-timing-limits`).

## 6.1 Purpose

Before committing the rail PCB, measure on a bench: (1) the IR emitter's real cone at production-like current and distance, which sets crosstalk to the neighbouring beam/bin; (2) whether the TSOP accepts the product burst timing; (3) ambient false triggers.

## 6.2 Rig hardware

A separate test board (not PTL-RAIL), driven by ESP32 dev boards. From Mayoogh's uploaded schematic (13 Oct; the image itself is not in project files):

- Receiver: TSOP382xx U2 (1 OUT, 2 GND, 3 Vs) on J13 (1 = Vs via R64 100 Ω, 2 = OUT, 3 = GND). No decoupling cap.
- Emitter: IR LED D31 + R65 **47 Ω** from +5 V (≈ 77 mA peak), low-side AO3400A Q1, gate via R66 100 Ω from J14-2. No gate pull-down.
- Geometry: emitter under a bin, TSOP above it looking down.

Review findings on the rig (all fixed on PTL-RAIL): power the TSOP from 3V3, not 5 V (its OUT pull-up goes to Vs, so 5 V lands on the GPIO); add 100 nF (+4.7 µF) at the TSOP; add a 100 kΩ gate pull-down; use 180 Ω (≈ 20 mA) for production-representative runs.

## 6.3 Firmware

Arduino-ESP32 core ≥ 3.0 sketches; ESP32 or ESP32-S3. `fov_protocol.h` must be identical in the TX and RX folders and `static_assert`s the TSOP timing limits. New versions go in **new folders**; never overwrite an old one (Mayoogh's rule).

| | v1 `fov-test/` | v2 `fov-test-v2/` |
|---|---|---|
| TX signal | Coded frames: leader 1000/2000 µs, 400 µs data bursts, 400/1200 µs gaps for 0/1, 24-bit payload (seq, drive level, check), every 60 ms | Endless 300 µs burst / 400 µs gap comb, 1429/s, looped in RMT hardware |
| RX LEDs | SIGNAL, PACKET | BEAM (8 good bursts to arm, off after 2.25 ms with none), BREAK (beam was seen and is now blocked; held ≥ 200 ms) |
| Angle metric | frames ok / sent | good bursts / expected (1429 samples/s) |
| TX commands | `d` duty, `w` auto sweep, `x` off, `s` status | `d <1..50>` duty, `x` toggle, `s` |
| RX commands | `a <angle>` label, `m` measure 5 s | `a`, `m [s]`, `l` toggle live rows |
| Serial rows | `L`, `M`, `S`/`T` | `L`, `M`, `B,t_s,angle,duration_ms` |

Pins (default): TX gate GPIO4 → J14-2; RX TSOP GPIO4 ← J13-2 (internal pull-up). LEDs: v1 GPIO18/21; v2 and Mayoogh's bench GPIO26 (BEAM) / GPIO27 (BREAK) on a classic ESP32 (switch back to 18/21 on an S3, which has no 26/27).

**Drive attenuator trick:** carrier duty D scales the 38 kHz fundamental as sin(πD), so `d` is a firmware attenuator (~24–30 dB). The LED's relative intensity pattern is I(θ)/I(0) = sin(πD₀) / sin(πD_θ), where D_θ is the lowest duty that still gives ≥ 90 % hits at angle θ. This is independent of the TSOP's absolute sensitivity.

**Measure both:** slide the TSOP sideways at a fixed height to get the *system* response (the right number for crosstalk), and rotate the emitter about its tip with the TSOP on-axis for the *LED* pattern.

Host tests: `g++ -std=gnu++17 -Istub test.cpp && ./a.out` in each `host_test/`.

Copies: project files and Mayoogh's PC (`...\Meesho-PTL\Firmware\fov-test*`).

## 6.4 Results

| Date | Result | Source |
|---|---|---|
| 13–15 Oct | Rig ran; scope showed every TX burst matched by a TSOP pulse (link working) | FoV thread, 15 Oct |
| 15 Oct | **AGC see-through**: a parcel held in the beam blocked it for a few seconds, then the RX reported the beam present again. Cause: AGC raising gain onto bounce paths. At 77 mA margin was > 1000× [Inferred from the 5 Oct margin estimate] | FoV thread, memory |
| 15 Oct | That run was on **v1** (coded frames), not v2 | FoV thread |
| — | Measured cone angles, hit-% tables, drive sweep data: **[Not recorded]** in project files | — |
| — | Whether **v2** (the continuous 1430/s comb, i.e. the product timing) was ever run on the rig: **[Not recorded]** | — |

The last two gaps matter. The 6 Nov PTL-RAIL bench showed TSOPs going silent under the continuous 300/400 µs comb ([10](10-current-state.md)). If v2 was never run on the rig, the product timing was never validated on a TSOP before rev A, and the rig is the quickest place to separate "our burst pattern" from "PTL-RAIL hardware" (different board, different TSOP lot, adjustable drive).

## 6.5 Follow-ups proposed and not built

- **Rig v3**: AGC-aware restore check (≥ 95 % hits over 50 ms with stable widths before BEAM is restored). `ptl-rail-detect` implemented a simpler version (8 consecutive good bursts).
- Confirm cause with: black tube over the TSOP, black felt walls, `d 5`; record recovery time at each drive level.
