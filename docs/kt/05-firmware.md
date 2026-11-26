# 5. Firmware

[← Errata](04-errata-and-rev-b.md) · [Index](README.md) · Next: [FoV test rigs →](06-fov-tests.md)

Sources: `firmware/*/README.md`, `platformio.ini`, `src/params.h`, `src/pins.h`, patches 0001–0005, `firmware/handoff/web-test-station-prompt.md`, self-test thread (5–13 Nov), project memory.

All rev A firmware is **test firmware**. There is no product firmware yet (no scanner integration, no bin-to-destination lookup, no station/master software).

## 5.1 Toolchain

| Item | Value |
|---|---|
| IDE | VS Code + PlatformIO IDE extension (Mayoogh's setup) |
| Platform | **pioarduino 54.03.21** = Arduino-ESP32 core 3.2.1 on ESP-IDF 5.4. URL is in each `platformio.ini` |
| Why not stock `espressif32` | It is core 2.x; the RMT / LEDC / TWAI APIs used here are core 3.x |
| Board | `esp32-s3-devkitc-1` with `board_upload.flash_size = 8MB`, `default_8MB.csv` |
| USB | `ARDUINO_USB_MODE=1`, `ARDUINO_USB_CDC_ON_BOOT=1`. The board enumerates as *USB JTAG/serial debug unit* |
| Monitor | 115200, `direct` filter |
| If upload can't connect | Hold **SW2 (BOOT)**, tap **SW1 (EN)**, release SW2, upload again, then press SW1 |

Cloud/CI build notes (from memory, for a container without the PlatformIO registry): pio needs a `tool-scons` shim, and esptool needs `click<8.2`. Not needed on a normal PC.

## 5.2 Projects at a glance

| Folder | Purpose | Envs | Hardware run? |
|---|---|---|---|
| `ptl-rail-selftest/` | Production-style board test, 10 tests, PASS/FAIL + CSV. Includes the **web test station** | `ptl-rail` | Built 5 Nov; web station screenshots exist. A recorded PASS/FAIL run on a real board: **[Not recorded]** |
| `ptl-rail-detect/` | Parcel-detection algorithm tests: P1 continuous, P2 sequential, P3A/P3B 2-bin game over CAN | 8 (4 + `_stats` twins) | **P1 run 6 Nov: TSOPs drop out after < 1 s.** P2, P3 not run |
| `ptl-rail-beam1/` | Smallest beam test: TX1 → RX1 only, blue/amber/red | `beam1` | Written 6 Nov. Result **[Not recorded]**; a scope capture ~25 min later (firmware not stated) showed the same dropout |
| `ptl-rail-tsop-check/` | Checks each TSOP with a TV remote or another board; latches PASS per TSOP | default | Written 6 Nov, watchdog bug fixed same day; result **[Not recorded]** |
| `fov-test/`, `fov-test-v2/` | FoV rig (separate hardware), see [6](06-fov-tests.md) | Arduino sketches | Ran 13–15 Oct |
| `pinouts/ptl_pins.h` | **Obsolete** Option C pin map (13 Oct). Do not use | — | — |

Shared conventions across the rev A projects:
- Pins: TX IO9–IO13, RX IO4–IO8 (via J4, internal pull-ups on), WS2812B IO18, SW4 IO14, CAN IO15/IO16.
- IR timing: 38 kHz, 50 % duty, **300 µs burst / 400 µs gap**.
- Valid TSOP pulse: low for **120–550 µs**.
- `board.h` and `leds.cpp/.h` are copied between `detect`, `beam1` and `tsop-check` (not a shared library). Changing one doesn't change the others.

## 5.3 `ptl-rail-selftest`

`src/main.cpp` (tests and console), `hw.cpp/.h` (IR, TSOP, CAN helpers), `ui.cpp/.h` (WS2812 and JSON output), `pins.h` (as-built pin map).

| # | Test | Method | Needs |
|---|---|---|---|
| 1 | Module | Chip model, flash must be 8 MB, PSRAM, MAC, die temperature | — |
| 2 | Power rails | Operator types DMM readings: TP15 VIN 20–28 V, TP16 +5 V 4.85–5.25 V, TP17 +3V3 3.20–3.40 V; 24 V idle current (WARN > 80 mA); D2 lit | DMM, 24 V |
| 3 | GPIO shorts | Drive each signal pin low/high and read back; neighbours IO17/IO21 included; finds castellation bridges | — |
| 4 | TX gate pull-downs | Charge each gate, release, read 2 ms later. Low = 100 k present (τ ≈ 60 µs) | — |
| 5 | Status LEDs | R, G, B, white, then a walking LED; operator confirms | eyes |
| 6 | Buttons | SW4 and SW2 press/release. SW1 is by hand (it resets) | finger |
| 7 | CAN | CAN_RX idles recessive; TWAI self-reception 20 frames at 500 kbit/s through U5; error counters; optional ACK from a real node | **SW3 ON**; optional USB-CAN |
| 8 | IR LEDs | Fires each node with the real beam; operator checks with a phone camera; scope on TP5–TP9 | phone |
| 9 | TSOPs | **Loopback harness**; idle level, 2 s quiet (ambient false triggers), then pulse counts while sweeping an IR remote | loopback, remote |
| 10 | Beam matrix (optional) | Second board's TSOPs face this board's LEDs; each node fires alone; 6 × 5 hit-% matrix with a dark row; diagonal ≥ 90 % | second board |

Console: `a` all, `1`–`10` one test, `f N` fire node N continuously, `x` stop, `m` live levels on IO4–IO8, `s` summary. LEDs: dim blue = running; after `a`, all green = pass, all red = fail.
Per-board log: `pio device monitor --filter log2file`.

What it does **not** test: input protection, buck under load, actual LED current (scope across R11: V_pk / 180 ≈ 20 mA), TSOP sensitivity and FoV.

### Web test station

`web/dist/ptl-rail-test-station.html` is one self-contained file (~830 KB). Open it in **Chrome or Edge** (Web Serial is Chromium-only); `file://` works.

- **Connect & flash** writes the embedded self-test firmware with esptool-js 0.5.7 (bootloader 0x0, partitions 0x8000, boot_app0 0xE000, app 0x10000; QIO, 80 MHz, 8 MB), resets, and connects. **Connect only** skips flashing.
- **Run all** drives the firmware's JSON protocol. Operator prompts are big buttons with shortcuts **Y / N / S / R / Enter**.
- Results go into a *Boards tested* table keyed by MAC, stored in the browser's **localStorage** (download the CSV regularly; clearing the browser loses it).
- A **board view** drawn from `PTL-RAIL.kicad_pcb` highlights the parts under test, animates the firing LED, draws the loopback wires, and pins DMM readings to their TPs.
- `?demo` simulates a board for training.
- "Flash a different app .bin" replaces only the app at 0x10000.

Rebuild after a firmware change:
```
cd firmware/ptl-rail-selftest
pio run
python3 web/build_web.py      # → web/dist/ptl-rail-test-station.html (also re-reads the KiCad PCB via pcb_svg.py)
```
`web/station.html` is the template; `web/vendor/` holds esptool-js (Apache-2.0).

JSON-lines protocol (host sends `@json`; `@text` returns to the human console):

| Event | Fields | Meaning |
|---|---|---|
| `hello` | `fw`, `board`, `mac`, `tests[{id,name,op}]` | Reply to `@json` |
| `start` / `result` | `id`, `res` (PASS/FAIL/WARN/SKIP), `note` | Test boundaries |
| `log` | `m` | One line of output |
| `ask` | `k` = `yn`/`enter`/`num`, `q`, `r` | Host answers `y`/`n`/`s`/`r`, a word, or a number |
| `wait` | `q`, `s` | Physical action; host may send `s` to skip |
| `rx` | `tag`, `c[5]` | TSOP pulse counts (test 9) |
| `matrix` | `rows[6][5]` | Hit % per firing node; row 0 = dark |
| `summary` | `board`, `csv` | After `a` or `s` |

Host commands: `@json`, `@text`, `@reset`, `a`, `1`..`10`, `s`.

A prompt to recreate this station for a different board (a robot controller, for a colleague) is in `firmware/handoff/web-test-station-prompt.md` (13 Nov).

## 5.4 `ptl-rail-detect`

Files: `params.h` (every tunable), `det_core.h` (portable detection engine, no IDF calls), `hw.cpp/.h` (S3 hot loop, RMT/LEDC TX), `ring.h` (lock-free SPSC event ring), `can_link.cpp/.h`, `game.cpp/.h`, `leds.cpp/.h`, `board.h`, `main.cpp`, `test/host/`.

| Env | Program | Firing | Wiring | CAN |
|---|---|---|---|---|
| `p1_continuous` | P1 | All 5 LEDs together, 300/400 µs | J3 → J4 loopback on each board | no |
| `p2_sequential` | P2 | One LED per 700 µs slot + dark slot, 4.2 ms frame | Stack cable, upper J3 → lower J4 | no |
| `p3_game_cont` | P3A | Continuous | Loopback on each board + separate 3-wire CAN harness | yes |
| `p3_game_seq` | P3B | Sequential, frames aligned by SYNC | Stack cables (CAN rides in them) | yes |

Each has a `_stats` twin (`-DPTL_STATS=1`) that prints a 1 Hz line from core 0. Build: `pio run -e p1_continuous_stats -t upload && pio device monitor`.

### Runtime architecture

- **Core 1**: only the detection loop (`hw.cpp` `hot_task`, in IRAM). No calls, locks or prints. Each pass reads the cycle counter and all 5 RX pins in one instruction (`ee.get_gpio_in` on a dedicated GPIO bundle; fallback `-DPTL_USE_DEDIC=0` uses `GPIO_IN_REG`), then steps the engine. Core-1 task watchdog is off because the task never yields.
- **TX, continuous**: one RMT channel loops {300 µs carrier, 400 µs idle} in hardware on IO9; its GPIO-matrix output is also routed to IO10–IO13. Zero CPU time.
- **TX, sequential**: LEDC runs 38 kHz / 50 % permanently; `HwS3::gate()` switches each TX pin between the LEDC signal and a plain low output with one GPIO-matrix write.
- **Core 0**: `setup()`/`loop()` (`ARDUINO_RUNNING_CORE=0`, overriding the board JSON's 1), WS2812B, SW4, CAN, game, stats. All driver interrupts are allocated here.
- Core 1 → core 0: SPSC event ring + relaxed atomic status words (`Shared` in `det_core.h`). Core 0 → core 1: one command word plus the SYNC reference.
- Gotchas found while building: engine methods must be `always_inline` into the IRAM task, because `IRAM_ATTR` on template methods fails to link (l32r literal placed after use). `loop()` on core 0 must yield (`delay(1)`/`vTaskDelay(1)`), or IDLE0 starves and the task watchdog resets the chip every ~10 s (this bit `tsop-check` on 6 Nov).

### Detection rules (defaults in `params.h`, override with `-DNAME=value`)

| Rule | Continuous | Sequential |
|---|---|---|
| Beam seen | Low pulse 120–550 µs (`C_WMIN_US`/`C_WMAX_US`) | Low for ≥ 70 % of samples between 200 and 400 µs into its slot |
| Blocked | No good burst for `C_LOST_US` = 2.25 ms | `S_MISS_N` = 1 missed frame |
| Clear again | `C_RESTORE_N` = 8 consecutive good bursts at 700 ± 150 µs start-to-start | `S_RESTORE_N` = 3 seen frames |
| Interference | — | Any TSOP low in the dark slot → frame ignored |

Both modes: blocked > 1 s (`T_FAULT_US`) → **fault**, latched until clear and excluded from events. A beam never seen clear is not armed. A bin **event** starts when any armed, non-faulted beam blocks (not within 100 ms of the last event's end) and ends after 30 ms all-clear; END carries the mask of beams hit and the duration.
`-DS_INTERLEAVED=1` fires {1,3,5} then {2,4} (2.1 ms frame).

Known limits: continuous mode misses obstructions shorter than ~2 ms (≈ 4 mm at 2 m/s); sequential only guarantees obstructions ≥ one frame (4.2 ms, 2.1 ms interleaved).

**Open fix (agreed 6 Nov, not done):** the restore check never passes if alternate bursts drop, because start-to-start then reads 1400 µs. Loosen it to accept up to 2 × period. As of 26 Nov `det_core.h` still checks one period ± 150 µs.

### Lights (P1/P2)

| D4–D6 | Meaning |
|---|---|
| Dim green | All 5 beams armed and clear |
| Blue | Parcel event in progress (held ≥ 250 ms) |
| Amber blinking | Some beams not seen yet (first second) |
| Amber | Some beams faulted |
| Red | All beams faulted (nothing reaches this board's receivers; expected on a board with no emitter facing it) |

SW4 tap: white flash, then beams 1–5 (green clear, amber blocked/unarmed, red fault), then loop health (green < 1 µs average pass).

### P3: two-bin game

Three boards make **two bins** (a bin needs an LED row below and a TSOP row above).
- Position setup: hold SW4 at power-up (or boot with none saved). D4/D5/D6 cyan = position 0 (top) / 1 / 2 (bottom). Tap to change, hold 1.5 s to save to NVS.
- Position 0 is the master. Bin A is between positions 0 and 1 and is lit on position 1's LEDs; bin B is between 1 and 2, lit on position 2's.
- A random bin turns **blue**. Parcel in it → **green** 1.5 s, next round. Parcel in the other bin → that bin **flickers red** 2 s, target stays blue. All-faulted bin → amber, skipped. SW4 on the master starts a new round.
- Who detects: P3A, position 0 detects A and position 1 detects B (own TSOPs via loopback); P3B, position 1 detects A and position 2 detects B (TSOPs of the board above). In P3B the master fires no IR and sends SYNC every 4 frames; position 2 runs half a frame after position 1.
- Termination: SW3 ON at positions 0 and 2, OFF on 1.

### CAN map (500 kbit/s, 11-bit IDs)

| ID | From | Payload |
|---|---|---|
| 0x080 SYNC | master | frame count u16, age u16 (µs since master frame start) |
| 0x100 + pos EVENT | detector | bin, type (1 start, 2 end, 3 fault, 4 fault clear), beam mask, seq, duration ms u16 |
| 0x200 LIGHT | master | bin, pattern (0 off, 1 blue, 2 green, 3 red flicker, 4 amber), hold ms u16, round |
| 0x700 + pos HB | every board, 1 Hz | pos, flags, fault mask, blocked mask, loop max (0.1 µs) u16, fw version |

Slaves timestamp SYNC in a high-priority RX task on core 0; core 1 corrects the next frame by phase error / 4, clamped to 100 µs per frame (`SYNC_LAT_US` = 190 µs fixed latency).

### Stats line

```
t=12s loop avg 210 ns max 3.4 us | blk 00 flt 00 arm 1F | events 3 drop 0 | ...
  good/bad width us b1[1428/0 250..320] ...      (continuous)
  seen/slot s0[0 0 0 0 0] s1[238 0 0 0 0] ...    (sequential: crosstalk matrix per second)
```
Masks are 5 bits, b1 = bit 0. `blk` blocked, `flt` faulted, `arm` seen clear at least once, `drop` events lost (must stay 0). With clear light `good` should be ~1428/s. Measured 6 Nov: loop avg 260–280 ns, max 4.6–5.1 µs (the max is the FreeRTOS tick on core 1).

### Host test

```
cd firmware/ptl-rail-detect
./test/host/run.sh                     # 14 cases: events, merging, faults, interference, SYNC lock
./test/host/run.sh -DS_INTERLEAVED=1
```
Needs only g++. Run it after any change to `det_core.h` or `params.h`.

## 5.5 `ptl-rail-beam1`

Flash the same build on both boards. TX1 (IO9, D7) fires 300/400 µs bursts forever from the RMT; TX2–TX5 off. RX1 (IO4 ← J4.10) is timed on core 1. Receiver board needs the loopback.

| D4–D6 | Meaning |
|---|---|
| Blue | Valid burst in the last 50 ms |
| Amber | Dropout 50 ms – 1.5 s |
| Red | Nothing valid for > 1.5 s |

Stats: `t=12s RX1 good 1428/s (expect ~1428) bad 0/s width 250..320 us longest gap 0.7 ms last valid 0 ms ago -> BLUE`. Longest gap 0.7 ms = nothing missed; 1.4 ms = one burst skipped. `-DBEAM_STATS=0` silences it.

## 5.6 `ptl-rail-tsop-check`

Loopback on the board under test. IR source: a TV remote at each TSOP in turn, or another board running the same firmware (fires 300/400 µs on all 5; `-DTX_BURSTS=0` turns its LEDs off). A valid pulse latches PASS per TSOP; SW4 clears.
LEDs: red none passed, amber some, green all 5, blue flash = pulses arriving. Console: `RX1 PASS 412/s w 230..310 us | RX2 ---- 0/s | ...`.
The remote test isolates the TSOP from our burst pattern: if all 5 pass with a remote but drop out with a board as source, the TSOPs are fine and the problem is the signal.
`tsop-check` has no patch file; copy the folder.

## 5.7 Quick throwaway sketches (6 Nov)

Two minimal sketches were written in-thread for scope work; they're not saved as projects:
- 38 kHz on IO10: `ledcAttach(10, 38000, 8); ledcWrite(10, 128);` A plain carrier; a TSOP will reject it after a moment, so use it only for camera or current checks.
- GPIO5 (RX2) pulse counter with an edge ISR, internal pull-up on.
