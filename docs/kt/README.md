# Meesho Put-to-Light (PTL-RAIL): knowledge transfer

**Written:** 26 Nov 2026. **Audience:** an engineer taking over the hardware, firmware and bench work.
**Project owner so far:** Mayoogh Girish (Hardware Development Lead, Flexli Technologies).

This set of documents explains what the system is for, why it is built the way it is, what was built,
where every file lives, how to build, flash and test it, and where the work stopped.
Read them in order the first time. After that, use them as reference.

## Contents

| # | Document | What it covers |
|---|---|---|
| 1 | [Problem and requirements](01-problem-and-requirements.md) | The site, the operator, the error classes, latency budgets, client inputs still missing |
| 2 | [Detection architecture](02-detection-architecture.md) | How the design moved from photodiodes (Options A/B) to TSOPs (Option C) to the modular rail; TSOP timing limits; sync scheme |
| 3 | [PTL-RAIL rev A hardware](03-hardware-rev-a.md) | Board, schematic blocks with values, ESP32 pin map, connectors, CAN, power budget, test points |
| 4 | [Rev A errata and rev B list](04-errata-and-rev-b.md) | Every known as-built defect, its bench workaround, and the fix for the next revision |
| 5 | [Firmware](05-firmware.md) | Toolchain, the four firmware projects, detection engine, CAN map, web test station protocol |
| 6 | [FoV test rigs](06-fov-tests.md) | The 13–15 Oct emitter/receiver rig, its firmware, and what it found |
| 7 | [Build, flash and test](07-build-flash-test.md) | Bring-up procedure, cables, self-test, beam tests, troubleshooting |
| 8 | [Enclosure](08-enclosure.md) | CadQuery model, print split, hardware, open questions |
| 9 | [Procurement, BOM and release](09-procurement-and-release.md) | BOM, suppliers, substitutions, the GitHub release, where files live, how to push |
| 10 | [Current state, open issues, next steps](10-current-state.md) | **Dated status as of 26 Nov 2026.** Read this before touching the bench |

## The system in one paragraph

Operators at a Meesho last-mile hub throw parcels into a wall of bins, about one every 2–3 s.
The product lights the correct bin after a scan and **verifies passively** which bin the parcel
actually entered, by breaking modulated IR beams across each bin mouth. The current prototype hardware is
**PTL-RAIL rev A**: a 400 × 40 mm board that sits horizontally between two rows of bins. Its top edge
carries 5 IR LEDs firing up across the bin above. Its bottom edge carries 5 TSOP 38 kHz receivers looking
down into the bin below. Each board has an ESP32-S3 and talks over CAN. Boards are stacked in a column, and
a cable between neighbours carries 24 V, CAN, and the upper board's TSOP outputs down to the lower board's
ESP32. So the ESP32 that fires a bin's beams also reads them.

## How to read the source tags

Every fact here comes from a project file, the GitHub repo, project memory, or a recorded thread, unless it is tagged:

- **[Inferred]**: worked out by the author of these docs (for example a value calculated from a schematic) and not stated in any source. Verify before you rely on it.
- **[Unverified]**: stated in a source, but the source itself flagged it as a typical or remembered value, or it was never measured.
- **[Not recorded]**: the outcome happened off-record. Ask Mayoogh.

## Where things live

| What | Where |
|---|---|
| KiCad project, README, renders, datasheets | GitHub [`mayoogh-flexli/Meesho-Put-To-Light`](https://github.com/mayoogh-flexli/Meesho-Put-To-Light), folder `PTL-RAIL/` (`main` at `22943b4`, 26 Nov) |
| Production files | GitHub release [`ptl-rail-rev-a-v1.0`](https://github.com/mayoogh-flexli/Meesho-Put-To-Light/releases/tag/ptl-rail-rev-a-v1.0) (tag at `33c0b24`, 18 Oct) |
| Firmware (all four projects) | Project files `firmware/`, and Mayoogh's Mac (iCloud `Documents/Flexli/Meesho-Put-To-Light-main/firmware/`). **Not in GitHub yet**; see [9](09-procurement-and-release.md#94-where-the-files-live) |
| Firmware as git commits | `firmware/0001…0005-*.patch` in project files (`git am` them) |
| FoV rig firmware | Project files `fov-test/` (v1) and `fov-test-v2/` (v2); also on Mayoogh's PC under `Meesho-PTL\Firmware\` |
| Design notes and decision records | Project files `knowledge/claude/`, `design/`, `pinouts/`, `reviews/` |
| Enclosure CAD | Project files `mechanical/ptl-rail-enclosure/` |
| BOM sourcing sheet | Project files `procurement/PTL-RAIL_revA_BOM_Sharvi.xlsx`; live tracker in Google Sheets ([9](09-procurement-and-release.md)) |
| Board STEP | Project files `PTL-RAIL_revA.step` (18 Oct export, complete) |
| KiCad working copy | Mayoogh's PC: `C:\Users\AMD\Dropbox\PC (6)\Documents\Projects\Meesho-Put-To-Light\PTL-RAIL`; Mac: iCloud `.../Flexli/Meesho-Put-To-Light-main/PTL-RAIL` (neither is a git checkout) |

## Glossary

| Term | Meaning |
|---|---|
| PTL | Put-to-light: a light tells the operator which bin to put the item in |
| Bin event / "packet" | A parcel breaking the beams of a bin. In this project "packet" means a parcel, not a data frame |
| TSOP | Vishay TSOP382xx 38 kHz IR receiver module: band-pass, AGC and demodulator in one part. Output idles high and goes low while it receives a valid burst |
| AGC | The TSOP's automatic gain control. It mutes steady or repetitive signals it classifies as noise, and raises gain when nothing is received |
| Burst / gap | 38 kHz carrier on (burst) and off (gap). The product timing is 300 µs burst + 400 µs gap = 700 µs period, about 1430 bursts/s |
| MDOS | Minimum detectable object size: the smallest presented dimension guaranteed to break at least one beam (≈ beam pitch + beam width) |
| Option A / B / C | The three detection architectures compared in Oct. See [2](02-detection-architecture.md) |
| Bin-owner wiring | The ESP32 that fires a bin's LEDs also reads that bin's TSOPs, through the cable from the board above. Removes beam-level sync |
| Dark slot | A time slot with no emitter on. Any TSOP that reads low in it is seeing interference |
| P1 / P2 / P3A / P3B | The four detection test programs in `ptl-rail-detect` (continuous, sequential, 2-bin game continuous, 2-bin game sequential) |
| Loopback | 5 wires J3.n → J4.(11−n) on one board, so its own TSOPs reach its own ESP32 |
| Stack cable | Upper board J3 → lower board J4, same reversed mapping |
| J30 | Another Flexli project that took team time in late Oct. **Do not mention it to the client** |
