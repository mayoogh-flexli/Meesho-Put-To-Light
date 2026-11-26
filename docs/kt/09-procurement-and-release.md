# 9. Procurement, BOM, release and file locations

[← Enclosure](08-enclosure.md) · [Index](README.md) · Next: [Current state →](10-current-state.md)

Sources: `procurement/PTL-RAIL_revA_BOM_Sharvi.xlsx`, "Procure PTL-RAIL rev A parts" thread (24–27 Oct), `knowledge/claude/2026-10-17-ptl-rail-power-budget.md` §7, project memory (`ptl-procurement-links`, `ptl-rail-kicad-repo`), GitHub repo and release (checked 26 Nov).

## 9.1 BOM (38 lines, from release `PTL-RAIL_revA_BOM.csv`)

| Group | Parts |
|---|---|
| Power | U2 TPS54360B, L1 15 µH NR8040, D1 SS36, C1/C3 2.2 µF 1210, C8/C9 22 µF 1210, R1 274 k, R2 8.45 k, R3 60.4 k, R4 11.5 k, C6 22 nF, C7 100 pF, C5 100 nF, U1 TLV1117-33, C2/C4 10 µF, D2 + R5 1 k, D3 SS14 |
| MCU / USB | U3 ESP32-S3-WROOM-1-N8, U4 USBLC6-2SC6, J1 JST-PH 4 (B4B-PH-K), C10–C20, C27, R6/R34 10 k, SW1/SW2/SW4, D4–D6 WS2812B |
| CAN | U5 SN65HVD230DR, CR1 PESD1CAN, R7 120 R, R8 10 k, SW3 1-way slide DIP (7.62 mm), C21 |
| TX × 5 | D7–D11 IR333C-A, Q1–Q5 AO3400A, 100 R gate, 100 k pull-down, 180 R LED (0805) |
| RX × 5 | U6–U10 TSOP382xx, 100 R + 4.7 µF supply filter, 100 R output |
| Connectors | J3/J4 10-way and J5/J6 4-way 3.5 mm terminals |

All values: release BOM and schematic. Value convention in the KiCad project: `10k`, `100R`, `100nF`, `4.7uF` (always a unit, ASCII `u`).

## 9.2 Suppliers and substitutions

Mayoogh sourced from **Sharvi Electronics** (Bangalore, sharvielectronics.com) first, then **Robu** and **Evelta** for the rest (24–27 Oct).

| Sheet / tracker | Where |
|---|---|
| Sourcing sheet (Sharvi, links, status per line; set for 10 boards + 10 % spares) | project files `procurement/PTL-RAIL_revA_BOM_Sharvi.xlsx` |
| Live tracker "M33N151 \| PTL Rail Tracker" (Sharvi BOM + Robu/Evelta links in columns N–P) | Google Sheets: <https://docs.google.com/spreadsheets/d/1VXlPhkWVC6HyVOlSIdIBgC1xUvG9zkJwLdSK5CPSxCs> |

Substitutions and gotchas:

| BOM part | Bought / status | Note |
|---|---|---|
| TSOP382xx (Vishay) | **TSOP1838 clone** (Sharvi; they don't stock Vishay TSOP382) | Timing and AGC behaviour of the clone are unknown. Prime suspect alongside AGC for the 6 Nov dropout. Get genuine Vishay TSOP38238 for comparison |
| TPS54360B-Q1 | **TPS54360DDAR** (Robu/Evelta, ~₹124) | Non-automotive, pin-compatible. Datasheet SLVSBB4 (the repo has the -Q1 one) |
| TLV1117-33 | LD1117AS33TR (substitute) | Same SOT-223 pinout. Do **not** order TLV1117-**50** (5 V output; a link to it was saved by mistake on 17 Oct) |
| USBLC6-2SC6 | ST part from Robu | **Not USBLC6-4SC6** (Sharvi only lists 4SC6; it opens D+/D− on this layout) |
| R1 274 k, R2 8.45 k, R3 60.4 k, R4 11.5 k (E96) | Not stocked at Sharvi, Robu or Evelta | Buy from LCSC or similar. Option, **not approved**: E24 R3/R4 = 68 k / 13 k gives 4.98 V |
| 180 R 0805 | Robu (Royal Ohm 0805W8F1800T5E) | Sharvi only had THT |
| SW3 1-way DIP 7.62 mm | Robu | Confirm the pin spacing; the listing title said 2.54 mm |
| J3–J6 4Ucon screw terminals | XY2500 3.5 mm pluggable headers + female plugs (10P and 4P, 11 each) | Pluggable is better for the bench; pinout unchanged |
| PTS645 switches | 6 × 6 × 6 mm 4-pin SMD | Height differs; check the enclosure poke holes |
| C8/C9 22 µF 1210, C14 22 µF 0805 | Marked "Check" | Confirm MPN and DC-bias derating |

Sharvi's site blocks automated reads (403), so its product URLs only came from extended web search; prices were not captured.
Production regulator picks (LMR36015 FPWM, AP7361C-33E) were not available at Indian online stores; rev A uses the PoC parts above.

How many rev A boards were fabricated and assembled: **[Not recorded]**. Quotes were sized for 5 boards (Robu Part B: 7 × TPS54360, 20 of each resistor) and the Sharvi sheet for 10. At least 2 were on the bench on 6 Nov, and 3 are needed for P3.

## 9.3 The release

- GitHub repo: <https://github.com/mayoogh-flexli/Meesho-Put-To-Light> (replaced `Flexli-Technologies/Meesho-PTL` on 17 Oct). Branch `main` only.
- Tag **`ptl-rail-rev-a-v1.0`** at `33c0b24` (18 Oct). `main` has since moved to `22943b4` with 3D models, renders and README edits; no electrical change [Inferred from commit titles].
- Release assets: `PTL-RAIL_revA_BOM.csv`, `PTL-RAIL_revA_gerbers_drill_panel-2up.zip` (KiKit 2-up panel, panel pick-and-place in `assembly/`), `PTL-RAIL_revA_ibom.html`, `PTL-RAIL_revA_netlist.ipc` (IPC-D-356), `PTL-RAIL_revA_pick-and-place.csv`, `PTL-RAIL_revA_refdes.csv`, `PTL-RAIL_revA_schematic.pdf`, `PTL-RAIL_revA_kicad-source.zip`, `PTL-RAIL_revA_step.zip`.
- Production files also live in the KiCad working copy at `PTL-RAIL/production/ptl-rail-rev-a-v1.0/` (not committed to `main`).
- Commit history (oldest first): `e012ba2` skeleton → `1190b83` placement + terminals → `ace587e`/`f829c21`/`ecf4e1f` node parts, CAN block → `49464a9` shrouds, bottom-side parts, TPs, SW4 → `acedcd2` SW4 to IO14 → `33c0b24` v1.0 → `14867f5` 3D models → `aa8d820` renders → `ea11d1d`/`22943b4` README.

## 9.4 Where the files live

| Item | Canonical copy | Other copies |
|---|---|---|
| KiCad source | GitHub `PTL-RAIL/` | PC Dropbox `...\Projects\Meesho-Put-To-Light\PTL-RAIL` (KiCad 10, device "MG"); Mac iCloud `.../Flexli/Meesho-Put-To-Light-main/PTL-RAIL`. Neither is a git checkout |
| Firmware | **Not in git.** Project files `firmware/` | Mac iCloud `.../Meesho-Put-To-Light-main/firmware/`. Patches `0001`–`0005` in project files reproduce the commits (selftest, web station, PCB view, detect, beam1). `tsop-check` has no patch |
| FoV rig firmware | Project files `fov-test/`, `fov-test-v2/` | PC Dropbox `...\Meesho-PTL\Firmware\` |
| Enclosure | Project files `mechanical/ptl-rail-enclosure/` (+ `.zip`, `.patch`) | — |
| Design notes | Project files `knowledge/claude/`, `design/`, `pinouts/`, `reviews/`, `illustrations/` | Originally in a claude.ai project (migrated 12 Oct) |
| Decks and calculator (`2026-09-04-meesho-ptl-solution-review.pptx`, `2026-09-09-ptl-solution-options-customer.pptx`, `2026-09-09-ptl-costing-calculator.xlsx`, 2 Oct SVGs and column-node spec) | **Not in project files.** Only the notes about them are | Ask Mayoogh |

**Recommended first job for the new owner:** commit `firmware/`, `fov-test*/`, `mechanical/ptl-rail-enclosure/` (without the 118 MB STEPs) and these docs to the repo, so there is one source of truth.

## 9.5 How to push to the repo

- Push as GitHub user **`mayoogh-flexli`**. The personal "Mayoogh" account is read-only on this repo (403).
- On the Mac: `gh auth switch` to `mayoogh-flexli` first.
- The KiCad working folders are not git checkouts by choice (no `.git` in Dropbox/iCloud). Workflow used so far: clone to a temp dir, copy `PTL-RAIL/` in (skip `.bak-*`, lock files, `.kicad_prl`), commit, push. Don't overwrite local files while KiCad lock files exist.
- Commit messages: no `Co-Authored-By: Claude` trailer (project rule).
- Cloud Claude sessions got 403 on push in Oct–early Nov. On 26 Nov a cloud session pushed branch `claude/project-thread-b0zbkz` successfully, so that path now works.
