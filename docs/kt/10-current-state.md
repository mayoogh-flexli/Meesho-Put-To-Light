# 10. Current state, open issues and next steps

[← Procurement and release](09-procurement-and-release.md) · [Index](README.md)

**As of: Thursday 26 Nov 2026.** Built from project files, the GitHub repo, project memory and every recorded thread.
The last recorded bench activity is **6 Nov 2026**; the last recorded project activity is 13 Nov (a test-station prompt for a colleague's robot project).
Anything that happened off-record after that is not here. **Check with Mayoogh before acting on this page.**

## 10.1 Status by workstream

| Workstream | State | Evidence |
|---|---|---|
| Requirements | Product concept agreed internally; key client inputs (smallest parcel, operators per wall, barcode spec) **still missing** | [1.7](01-problem-and-requirements.md#17-inputs-still-missing-from-meesho) |
| Detection architecture | Option C (38 kHz + TSOP) on modular ESP32 rails with bin-owner wiring. **Continuous firing is in doubt** after 6 Nov | [2](02-detection-architecture.md) |
| PCB rev A | Released 18 Oct (`ptl-rail-rev-a-v1.0`), fabricated and assembled by 5 Nov. 15 known errata | [3](03-hardware-rev-a.md), [4](04-errata-and-rev-b.md) |
| Boards on the bench | At least 2. **One board had VIN reversed on 6 Nov** (VIN trace burnt; U2/D1 likely damaged). One board did not enumerate on USB on 6 Nov (may be the same board) [Not recorded: repair outcome, board count] | Self-test thread |
| Self-test firmware + web station | Built; web station with PCB view built (screenshots in `web/`). A recorded full PASS/FAIL run per board: **[Not recorded]** | [5.3](05-firmware.md#53-ptl-rail-selftest) |
| Detection firmware P1 | Ran 6 Nov: **all 5 TSOPs go silent < 1 s** under continuous 300/400 µs firing at 100–150 mm range, LEDs still lit | 10.2 |
| Detection firmware P2, P3A, P3B | Written, host-tested (14 cases), **never run on hardware** | [5.4](05-firmware.md#54-ptl-rail-detect) |
| beam1, tsop-check | Written 6 Nov to isolate the dropout. **Results [Not recorded]** | [5.5](05-firmware.md#55-ptl-rail-beam1) |
| Enclosure | Designed 4 Nov; printing planned 5 Nov [Not recorded whether fitted]. Rack mount is a placeholder | [8](08-enclosure.md) |
| Firmware/enclosure in git | **Not committed.** Only in project files, the Mac, and patch files | [9.4](09-procurement-and-release.md#94-where-the-files-live) |
| Client | 31 Oct demo and 2 Nov test missed. Update sent 5 Nov proposing a review on Thu 12 Nov. **Outcome [Not recorded]**. Cost-per-bin and architecture reply drafted 22 Oct (sent? [Not recorded]) | [1.8](01-problem-and-requirements.md#18-client-commitments-and-history) |
| Product firmware / station software | **Not started** (no scanner integration, lookup, master, logging) | — |

## 10.2 The blocking issue: TSOP dropout under continuous firing (6 Nov)

**Observed:** P1 (`p1_continuous_stats`), IR333C at ~20 mA. Boards flat, 100–150 mm apart, LEDs bent 90° firing across the gap at upright TSOPs (valid geometry). The receiver got valid bursts (widths 150–390 µs) on all 5 beams for less than 1 s, at only 280–730 per second instead of ~1428, then **zero edges on all beams**. b1 came back for ~0.8 s at t = 7 s and dropped again. Phone camera: all 5 LEDs glowing steadily throughout. Loop timing fine (avg 260 ns, max 4.6 µs). A scope capture about an hour later (firmware not stated; [Inferred] beam1 or P1) showed TX_1 correct (300 µs bursts, 700 µs period) and TSOP_OUT_1 flat, with pulses only in the first second.

**Hypotheses, not yet separated:**
1. **AGC suppression**: the TSOP classifies a steady 1430 bursts/s comb as noise and turns its gain down. Supported by staggered start, partial reception and the brief recovery of b1.
2. **Overload**: 20 mA at 100–150 mm is far stronger than at the real ~420 mm.
3. **The fitted part is a TSOP1838 clone**, not Vishay TSOP382 ([9.2](09-procurement-and-release.md#92-suppliers-and-substitutions)). Its AGC and burst limits are unknown. [Inferred: not raised in the 6 Nov thread]
4. The product comb was possibly **never validated on the FoV rig**: the 15 Oct runs recorded were on v1 coded frames ([6.4](06-fov-tests.md#64-results)). [Inferred]

**Tests already proposed (in order), results [Not recorded]:**
1. `ptl-rail-tsop-check` with a TV remote on each TSOP: proves TSOP + loopback + input independent of our pattern.
2. `ptl-rail-beam1`: one LED, one TSOP. Stays blue → OK. Goes red within a second → same problem in its simplest form.
3. Paper over the LEDs or increase spacing. Holds → overload.
4. Slower comb: `-DC_GAP_US=1100 -DC_LOST_US=4500` (300 µs every 1.4 ms, ~710/s). Holds → AGC rate sensitivity.
5. P2 sequential: each TSOP sees one burst per 4.2 ms (~240/s).

**Additional suggestions from this review** [Inferred, not yet discussed with Mayoogh]:
- Repeat steps 2–4 with a genuine **Vishay TSOP38238** fitted to one node. If the dropout disappears, it's the clone.
- Try a **TSSP40xx** (Vishay presence-sensor family, designed for continuous burst patterns) on one node, if the footprint fits.
- Test at the **real distance** (~420 mm) with the enclosure fins in place before tuning further.
- Vary burst pattern with irregular gaps (some TSOP AGC variants treat a perfectly periodic pattern as interference). Check the fitted part's datasheet "suitable data formats" section first.

**Why this blocks everything:** P1/P3A rely on continuous firing, and the simultaneous mode is the fastest way to catch thin thrown items ([2.6](02-detection-architecture.md#firing-modes-same-hardware-firmware-choice)). If continuous firing can't work with this receiver, the choices are a receiver change, sequential/interleaved timing (slower, fewer looks per item), or a burst pattern the AGC accepts.

## 10.3 Open issues list

| # | Issue | Owner hint | Ref |
|---|---|---|---|
| 1 | TSOP dropout under continuous firing | Bench | 10.2 |
| 2 | Damaged board (reverse VIN): replace U2 TPS54360 and D1 SS36, bridge VIN trace, retest | Bench | [7.7](07-build-flash-test.md#77-repairing-a-reverse-polarity-board-6-nov-advice) |
| 3 | Restore-check fix in `det_core.h` (accept up to 2 × period) | Firmware | [5.4](05-firmware.md#detection-rules-defaults-in-paramsh-override-with--dnamevalue) |
| 4 | P2, P3A, P3B never run on hardware | Bench + firmware | [7.4](07-build-flash-test.md#74-beam-tests-in-order-of-increasing-scope) |
| 5 | AGC see-through (blocked beam reads clear after seconds) not yet re-tested on PTL-RAIL | Bench | [2.5](02-detection-architecture.md#25-the-agc-see-through-finding-15-oct-fov-rig) |
| 6 | CAN at 500 kbps with RS slope mode not verified | Bench | [4.1 E7](04-errata-and-rev-b.md#41-errata-most-severe-first) |
| 7 | Pre-fab items carried into rev B: 24 V input protection, CAN_L next to VIN, J4 reversed vs J3, J4 input protection, 0.2 mm vias in U3 pad | Hardware | [4.3](04-errata-and-rev-b.md#43-rev-b-list-consolidated) |
| 8 | No bin-lighting output on rev A; client has not said how a bin should be lit | Product | [1.8](01-problem-and-requirements.md#18-client-commitments-and-history) |
| 9 | Missing client inputs (smallest parcel, operators per wall, barcode, mounting) | Client | [1.7](01-problem-and-requirements.md#17-inputs-still-missing-from-meesho) |
| 10 | Enclosure: rack mount, black PLA IR opacity, TSOP lens height, apertures | Mechanical | [8.4](08-enclosure.md#84-open-questions) |
| 11 | Firmware, FoV code, enclosure, docs not in git | Anyone | [9.4](09-procurement-and-release.md#94-where-the-files-live) |
| 12 | ESP32 per rail does not scale cheaply to a full wall | Architecture | [2.6](02-detection-architecture.md#26-the-modular-rail-and-bin-owner-wiring-1617-oct) |
| 13 | Client follow-up after the proposed 12 Nov review, new demo date | Lead | [1.8](01-problem-and-requirements.md#18-client-commitments-and-history) |

## 10.4 Next steps, in order

1. **Get the facts from Mayoogh** that this page marks [Not recorded]: board count and condition, tsop-check/beam1/paper/slow-comb results, 12 Nov meeting outcome and new demo date, which TSOP part is fitted.
2. **Put everything in git** (firmware, FoV, enclosure, these docs) on `mayoogh-flexli/Meesho-Put-To-Light`.
3. **Repair** the reverse-polarity board, or set it aside, and make labelled reversed cables (loopback, stack, CAN) for every board.
4. **Run the self-test** on every board via the web station and keep the CSV.
5. **Resolve the dropout** (10.2), starting with tsop-check + remote, then beam1 at real distance, then the part swap (Vishay TSOP38238 / TSSP40xx).
6. Apply the restore-check fix; run **P2**, then **P3B** (stack cables, SYNC) and **P3A** on three boards. Hold-in-beam test for AGC see-through with the enclosure fitted.
7. **Demo** the 2-bin game to Meesho once P3 is reliable. Use it to push for the missing inputs (smallest parcel, operators per wall, bin lighting).
8. **Rev B** from the consolidated list ([4.3](04-errata-and-rev-b.md#43-rev-b-list-consolidated)), after step 5 decides the receiver and firing mode.
9. Start product firmware and station software (scanner, local lookup, state machine from [1.4](01-problem-and-requirements.md#14-verification-state-machine-the-actual-product), logging).

## 10.5 People and accounts

| Who / what | Notes |
|---|---|
| Mayoogh Girish | Hardware Development Lead, owner of the work to date. Works on a Windows PC (KiCad, Dropbox) and a MacBook Air (VS Code + PlatformIO, iCloud) |
| Manager | Attended the 7 Sep internal review (name not recorded in project files) |
| Meesho contact | Addressed as "[Name]" in drafts; not recorded |
| GitHub | Push as `mayoogh-flexli` |
| Sharvi / Robu / Evelta | Component suppliers ([9.2](09-procurement-and-release.md#92-suppliers-and-substitutions)) |
