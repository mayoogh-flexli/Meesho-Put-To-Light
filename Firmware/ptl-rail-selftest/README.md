# PTL-RAIL rev A: hardware self-test

This firmware tests one assembled PTL-RAIL rev A board (ESP32-S3-WROOM-1-N8). Run it over USB from VS Code + PlatformIO. Automatic tests need no operator. The rest prompt the operator for a y/n or a DMM reading. A PASS/FAIL summary and one CSV line come out at the end.

Pins come from the KiCad schematic (`PTL-RAIL/*.kicad_sch`, 5 Nov 2026), not from the older `pinouts/ptl_pins.h` (Option C).

## Build and flash (VS Code)

1. Install the **PlatformIO IDE** extension.
2. *File → Open Folder…* `firmware/ptl-rail-selftest`. The first build downloads the pioarduino platform (Arduino-ESP32 core 3.2.1, ESP-IDF 5.4). The stock `espressif32` platform is core 2.x and will not build this.
3. Connect USB to **J1** (JST-PH 4: 1 GND, 2 D+, 3 D−, 4 VBUS). The board enumerates as *USB JTAG/serial debug unit*.
4. Click **Upload** (→), then **Serial Monitor** (plug icon). The `platformio.ini` sets local echo and LF line endings.
   If the upload cannot connect, hold **SW2 (BOOT)**, tap **SW1 (EN)**, release SW2, and upload again.
5. Type `a` + Enter to run every test, or a test number to run that one.

To keep a log per board: `pio device monitor --filter log2file`.

## Tests

| # | Test | How | Needs |
|---|---|---|---|
| 1 | Module | Chip model, physical flash size (must be 8 MB), PSRAM, MAC, die temperature | – |
| 2 | Power rails | Operator types DMM readings: TP15 VIN 20–28 V, TP16 +5V 4.85–5.25 V, TP17 +3V3 3.20–3.40 V; 24 V idle current (WARN > 80 mA); D2 on | 24 V on J5/J6, DMM |
| 3 | GPIO shorts | Each signal pin (IO4–15, IO18, plus neighbours IO17/IO21, which are not connected) is driven low, then high, and read back. All the other pins are read with whichever internal pull their circuit allows. Finds solder bridges on the module castellations and 0402s, and pins stuck to GND or 3V3 | – |
| 4 | TX gate pull-downs | Charges each AO3400A gate, releases it, and reads it 2 ms later. With the 100k pull-down present (τ ≈ 60 µs) it reads low. If it still reads high, R10/13/16/19/22 is missing or the 100R series resistor is open | – |
| 5 | Status LEDs D4–D6 | R, G, B and white on all three, then one LED walking along the chain. Operator confirms | eyes |
| 6 | Buttons | Press/release SW4 (IO14) and SW2 (IO0). SW1 (EN) is checked by hand: it resets the board | finger |
| 7 | CAN | 1) CAN_RX idles recessive. 2) TWAI self-reception, 20 frames at 500 kbit/s: IO15 → U5 → bus → U5 → IO16, with error counters. 3) Optional: an ACK from a real node proves the connector pins | **SW3 ON**; optional USB-CAN adapter |
| 8 | IR LEDs D7–D11 | Fires each node with the real beam (38 kHz, 300/400 µs bursts, ~20 mA peak). Operator checks it through a phone camera. A scope on TP5–TP9 shows the gate drive | phone camera |
| 9 | TSOPs U6–U10 | Loopback harness (below). Checks the idle level and 2 s of quiet (ambient false triggers), then counts pulses per TSOP while the operator sweeps an IR remote along the row | loopback, any IR remote |
| 10 | Beam matrix (optional) | A second board's TSOPs face this board's LEDs, as in the rack. Each node fires alone and the 6×5 hit-% matrix is printed, with a dark row. Diagonal must be ≥ 90 % | second board |

Extra commands: `f N` fires node N continuously (for a scope or camera), `x` stops it, `m` shows live levels and pulse counts on IO4–IO8, `s` prints the summary.

Status LEDs: dim blue = self-test firmware running. After `a`, all green = pass, all red = a test failed.

## Loopback harness for test 9: J4 is reversed on rev A

The board's own TSOPs go **only** to J3 OUT. The ESP32 reads **J4 IN**. To test a single board, fit 5 jumper wires on the screw terminals:

```
J3.1 -> J4.10    (TSOP_OUT_1 -> IO4)
J3.2 -> J4.9     (TSOP_OUT_2 -> IO5)
J3.3 -> J4.8     (TSOP_OUT_3 -> IO6)
J3.4 -> J4.7     (TSOP_OUT_4 -> IO7)
J3.5 -> J4.6     (TSOP_OUT_5 -> IO8)
```

> **Do not join J3 and J4 pin-to-pin, on one board or between boards.** On rev A, J4's pin order is the mirror of J3's. A straight cable puts **VIN (24 V) on IO6**, CAN_H/CAN_L on IO8/IO7 and GND on IO4/IO5. The stack cable between boards has to be fully reversed (J3 pin n → J4 pin 11−n). That one also gets CAN, VIN and GND right.

## What this does not cover

- 24 V input protection, buck behaviour under load, and the actual LED current. Measure those on the bench: scope across R11 (180R) on a fired node, V_pk / 180 ≈ 20 mA expected.
- USB D+/D−. These pass implicitly: you are talking to the board over them.
- TSOP optical sensitivity and FoV. Use the FoV rig (`fov-test-v2`).

## Web test station (browser, no install)

`web/dist/ptl-rail-test-station.html` is a single file. Open it in **Chrome or Edge** on the test PC (double-click works, no server needed). It contains the self-test firmware and Espressif's esptool-js.

1. Plug the board into USB (J1). Fill in the operator and board label.
2. Press **Connect & flash** and pick the port (*USB JTAG/serial debug unit*). The page flashes the built-in self-test firmware, resets the board and connects. **Connect only** skips flashing when the board already runs the self-test.
3. Press **Run all**. Prompts appear as big buttons, with keyboard shortcuts **Y / N / S / R / Enter**. Live panels show TSOP pulse bars (test 9) and the beam matrix (test 10).
4. At the end the page shows PASS / FAIL and adds the board to the *Boards tested* table, keyed by MAC. **Download CSV** exports the log. The log is stored in this browser's localStorage, so download it regularly.
5. Press **Disconnect**, plug in the next board, repeat.

A **board view** at the top is drawn from `PTL-RAIL/PTL-RAIL.kicad_pcb` (footprint outlines, pads, refs; dashed = bottom side). It follows the running test:
- Parts in the current test are outlined amber. The part being asked about (e.g. D8, TP16, SW4) pulses.
- The firing IR LED glows magenta with its beam above the board edge (test 8, and node by node in test 10).
- D4–D6 replay the colour sequence the firmware drives (test 5). The loopback wires J3.n → J4.(11−n) are drawn for test 9, with live pulse bars beside U6–U10.
- Typed DMM readings are pinned next to their test point. After each test the parts turn green or red; for test 8 each LED gets its own result.

Add `?demo` to the URL to get a simulated board, for operator training or for trying the page without hardware.

Notes:
- Close VS Code's / Arduino's serial monitor first: only one program can hold the port.
- If flashing cannot connect: hold SW2 (BOOT), tap SW1 (EN), release SW2, press Connect & flash again.
- Web Serial is Chromium-only (Chrome, Edge, Opera; not Firefox/Safari). The page must be a local file, on localhost, or on HTTPS.
- "Flash a different app .bin" replaces only the application at 0x10000. Bootloader and partition table stay as built.

### Updating the page after a firmware change

```
pio run
python3 web/build_web.py      # -> web/dist/ptl-rail-test-station.html (re-reads the KiCad PCB too)
```

`web/station.html` is the page template. `build_web.py` inlines `web/vendor/esptool-js-0.5.7.bundle.js` (Apache-2.0) and base64 copies of bootloader, partitions, boot_app0 and firmware at 0x0 / 0x8000 / 0xE000 / 0x10000. Flash mode, frequency and size are kept as built (QIO, 80 MHz, 8 MB).

### Serial protocol (JSON lines)

The host sends `@json`. From then on the firmware prints one JSON object per line. `@text` switches back to the human console.

| Event | Fields | Meaning |
|---|---|---|
| `hello` | `fw`, `board`, `mac`, `tests[{id,name,op}]` | Reply to `@json` |
| `start` / `result` | `id`, `res` (PASS/FAIL/WARN/SKIP), `note` | Test boundaries |
| `log` | `m` | One line of test output |
| `ask` | `k` = `yn` / `enter` / `num`, `q`, `r` (repeat allowed) | Host answers `y`/`n`/`s`/`r`, any word (`go`), or a number |
| `wait` | `q`, `s` (seconds) | Physical action (button press). Host may send `s` to skip |
| `rx` | `tag`, `c[5]` | TSOP pulse counts (test 9) |
| `matrix` | `rows[6][5]` | Hit % per firing node; row 0 = dark |
| `summary` | `board`, `csv` | After `a` or `s` |

Host commands: `@json`, `@text`, `@reset`, `a` (all), `1`..`10`, `s` (summary).
