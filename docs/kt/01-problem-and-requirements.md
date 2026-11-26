# 1. Problem and requirements

[← Index](README.md) · Next: [Detection architecture →](02-detection-architecture.md)

Sources: `knowledge/claude/2026-09-04-ptl-solution-review-notes.md`, `2026-09-07-ptl-internal-review-mom.md`,
`2026-09-09-solution-options-and-protocol-call.md`, `illustrations/rack_front_elevation_gen.py`, project memory (client timeline), Client Discussion thread.

## 1.1 The site

- Meesho last-mile hub. Operators stand in one place and **throw** parcels into bins. They do not walk to the bin.
- Observed rate from Meesho's operation video (9 Sep): **one parcel every 2–3 s**.
- The client's "~30 destinations, ~1000 PPH" are indications only. **Do not size anything against them.** The system is sold on error and rework reduction, not speed.

### Rack geometry (from the Meesho rack GA drawing)

| Item | Value | Note |
|---|---|---|
| Clear span between uprights | 2185 mm | GA |
| Bins per row | 5, at **420 mm pitch** | GA; 42.5 mm end gap each side |
| Rows | 3 | Clear openings 437 / 430 / 413 mm, top to bottom |
| Floor to top of top shelf assembly | 1889 mm | GA. The 2 Oct decision record flagged that 759 / 1889 on the GA do not reconcile |
| Depth | 518 mm | GA side view |
| Existing PTL light channel on the shelf beam | ~60 mm tall | Scaled from the GA image, ±7 mm |

The demo wall is therefore **5 columns × 3 rows = 15 bins**. With one rail between every pair of rows plus top and bottom, that is
**4 rails per column, 20 boards, 15 ESP32s** (17 Oct wiring plan: the top board of each column, PCB-1, needs only TSOPs; the bottom board, PCB-4, needs only LEDs + ESP32.
Rev A is one PCB design, so this is done by depopulating parts. [Inferred] that the bench boards are fully populated.)

## 1.2 Why this is a design job, not procurement

1. **No confirm button.** Walking to a bin to press a button is a big regression on a 2 s cycle and would be bypassed within a week. That rules out nearly every off-the-shelf PTL module (display + button).
2. **Detection must be passive.** The bin senses the parcel; the operator does nothing new.

## 1.3 Error classes

Today none of these are detected, and there is no per-bin count, per-operator accuracy or exception log.

1. Wrong bin (the one the client asked us to remove)
2. Skipped scan: the operator recognises the destination and throws without scanning
3. Right bin, wrong parcel: scanned A, threw B

What beam verification catches: wrong bin, unscanned parcel, sorting from memory, bounce-out (second beam or count reconciliation), and where errors cluster.
What it does **not** catch: wrong parcel after a correct scan (needs weight or vision), two parcels thrown as one, a wrong label upstream, a misread decoding to a valid but wrong destination.

> **Client language rule:** never say "failproof". Say it closes the operator-error class, which is the dominant one, and makes the rest measurable.

## 1.4 Verification state machine (the actual product)

| State | Trigger | Response |
|---|---|---|
| Idle | — | All dark |
| Scanned | Scan | Target bin lit; **every other bin armed as an error detector**; timer starts |
| Correct put | Lit bin's beam breaks | Tone, green flash, log, back to idle |
| Wrong put | Another bin's beam breaks | That bin red, tone, correct bin flashes, station locks |
| Recovery | Retrieve and re-place, or supervisor override | Logged with reason |
| No put | Timer expires | Amber prompt, exception |
| Put with no scan | Beam breaks while idle | Red on that bin, unscanned-parcel alert. **A button can never do this** |
| Repeat scan | Same barcode twice | Flag |

The P3 "2-bin game" firmware ([5](05-firmware.md#p3-two-bin-game)) is a reduced version of this: light a bin, detect correct or wrong put.

## 1.5 Latency budgets

| Path | Target | Why |
|---|---|---|
| Scan → light | **≤ 300 ms**, 500 ms hard ceiling | The light must appear before the operator commits to the throw. At 300–1000 ms they start sorting from memory |
| Put → verification | 1–2 s is fine | It only has to catch the error before the next scan |

Scan → light only closes with a **local lookup** (decode 30–100 ms + scanner link 10–50 ms + lookup < 5 ms + bus < 10 ms = 60–170 ms).
Any hop to Meesho's WMS/cloud adds 100–500 ms each way. Rule: **resolve locally, always; degrade, never stop.**

## 1.6 Other product rules (from the 4 Sep review)

- Scanner: our own scanner with a local lookup is recommended (fixed presentation scanner if a chokepoint exists, else a BLE ring scanner).
- Controller → bins is **wired**. Wired does not mean a cable per bin: one board per column (or per rail), daisy-chained.
- **Light the bin opening, not a dot beside it.** A single LED is missable from a step back in bright ambient.
- **Never colour alone**: about 4–8 % of male operators have red/green colour deficiency. Use flash pattern and tone too.
- Modulated IR is mandatory: DC IR is defeated by high-bay lighting and sunlight through open shutters.
- Mechanical: a **modular frame that fits the client's existing bins** without modifying them (7 Sep MoM).

## 1.7 Inputs still missing from Meesho

These were raised in Sep–Oct. None are recorded as answered.

| # | Input | What it decides |
|---|---|---|
| 1 | **Smallest parcel, all 3 axes, plus thinnest flat item** | Beam pitch, therefore MDOS. Orientation is uncontrolled when thrown, so the *presented* dimension matters |
| 2 | Operators per wall at once | Whether zoning is needed |
| 3 | Barcode symbology, data format, label placement | Scanner choice, fixed vs ring scanner |
| 4 | Will their WMS expose a scan event feed / can we issue our own scanner | Link 1 architecture |
| 5 | Who empties bins, and how the system knows | Count reconciliation, "bin cleared" event |
| 6 | Divider construction (can a rail mount on a vertical member?) | Mechanical mounting |
| 7 | Ambient light at the wall (direct sun?) and parcel mix (shiny, dark, IR-transparent polybags) | Optical margin, TSOP DC immunity |
| 8 | Wired Ethernet or Wi-Fi at the station | Uplink |

## 1.8 Client commitments and history

| Date | Event |
|---|---|
| 4 Sep | Solution review deck (17 slides) |
| 7 Sep | Internal design review with manager (MoM) |
| 9 Sep | Customer options deck; Meesho shared the operation video |
| Committed | Experiments by 10 Oct; PCB design and release by 16 Oct (moved to 17 Oct, released 18 Oct); **2-bin demo at Flexli on 31 Oct** |
| 22 Oct | Meesho asked for: cost per bin (15-bin wall + incremental), misroute detection accuracy, a "Smart PTL" test on 2 Nov, the Flexli process flow, and a standalone (no-server) architecture. Draft reply: Claude Doc <https://claude.ai/artifact/3fczgk4BzATKuNH3hoNC9C>. Indicative ≈ ₹3,700/bin at 15 bins, ≈ ₹2,550 per added bin (**unquoted estimates**; excludes frame, bin light, install). Accuracy written as a **target ≥ 99.5 %** with a test method, not a measured result |
| 31 Oct / 2 Nov | Demo and test **did not happen** |
| 5 Nov | Status update sent (draft): PCBs fabricated, enclosure designed, printing that day; proposed a review meeting **Thu 12 Nov** |
| 12 Nov | Review meeting outcome: **[Not recorded]** |

Client comms rule (Mayoogh, 5 Nov): don't name other Flexli projects (e.g. J30) as the reason for a slip. State moved dates neutrally.

Open product question (22 Oct): **what lights the bin?** Rev A only has 3 WS2812B status LEDs on the rail. The 16 Oct review planned a 24 V RGB segment outlining each bin on low-side FETs; it was dropped from rev A. The cost reply used ₹400/bin as a placeholder.
