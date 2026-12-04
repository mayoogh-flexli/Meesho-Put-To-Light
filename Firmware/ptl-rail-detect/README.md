# PTL-RAIL parcel-detection test firmware

Test firmware for the PTL-RAIL rev A detection algorithm: continuous vs sequential IR firing, and a
two-bin put-to-light game over CAN. PlatformIO + Arduino core 3.2.1 (pioarduino 54.03.21, IDF 5.4),
same toolchain as `ptl-rail-selftest`.

| Env | Program | Firing | Wiring | CAN |
|---|---|---|---|---|
| `p1_continuous` | P1 | all 5 LEDs together, 300 us burst / 400 us gap | J3 -> J4 loopback on each board | no |
| `p2_sequential` | P2 | one LED per 700 us slot + dark slot, 4.2 ms frame | stack cable, upper J3 -> lower J4 | no |
| `p3_game_cont` | P3A | continuous | loopback on each board + separate CAN harness | yes |
| `p3_game_seq` | P3B | sequential, frames aligned by SYNC | stack cables (CAN rides in them) | yes |

Each env has a `_stats` twin (`-DPTL_STATS=1`) that prints a 1 Hz line on the USB console from core 0.
The default builds print nothing.

```
pio run -e p1_continuous -t upload
pio run -e p2_sequential_stats -t upload && pio device monitor
```

## Cables (rev A)

J4 is pin-reversed against J3. **Every cable, loopback or stack, must map J3.n -> J4.(11-n).**
A straight 1:1 cable puts VIN (24 V) on IO6. The same cable works for both uses.

Geometry: LEDs on a board's top edge fire up into the bin above it; TSOPs on the bottom edge look
down into the bin below. So in every bin, the lower board emits and the upper board's TSOPs receive.

* **P1 / P3A (loopback):** each board reads its own TSOPs, which see the LEDs of the board below.
  Only the upper board of a bin gives a meaningful result. A board with nothing below it shows red
  (all beams faulted) after 1 s, which is expected.
* **P2 / P3B (stack cable):** each board reads the TSOPs of the board above it, which see its own
  LEDs, so the same board fires and detects. The top board has nothing above it and shows red in P2.
* **P3A CAN:** the loopbacks join each board's J3 to its own J4, so CAN does not reach the other
  boards. Add a 3-wire CAN_H / CAN_L / GND harness between the boards.
* **P3 termination:** SW3 on (120R) at the top and bottom boards, off on the middle one.

## Architecture

* **Core 1** runs only the detection loop (`hw.cpp` `hot_task`, IRAM). It makes no calls, takes no
  locks, and prints nothing. Each pass reads the CPU cycle counter (`rsr.ccount`) and the 5 RX pins in
  one instruction (`ee.get_gpio_in`, dedicated GPIO bundle). The fallback is `-DPTL_USE_DEDIC=0`,
  which uses `REG_READ(GPIO_IN_REG)`. Then it steps the engine. The core-1 task watchdog is off,
  because the task never yields.
* **TX.** Continuous mode uses one RMT channel looping {300 us carrier, 400 us idle} in hardware. Its
  GPIO-matrix output is copied to IO10..13, so all five LEDs fire with zero CPU time. Sequential mode
  runs LEDC at 38 kHz with 50 % duty all the time. `HwS3::gate()` switches each TX pin between the LEDC
  signal and a plain low output, using one GPIO-matrix register write per pin.
* **Core 0** runs `setup()`/`loop()`, with `ARDUINO_RUNNING_CORE=0`. It handles the WS2812 LEDs,
  SW4, CAN, the game and the stats print. Every driver interrupt is allocated there.
* **Core 1 -> core 0** traffic goes through a lock-free SPSC event ring (`ring.h`) and relaxed
  atomic status words (`Shared` in `det_core.h`). **Core 0 -> core 1** traffic is one command word,
  plus the SYNC reference.
* `det_core.h` is portable, with no IDF calls. `test/host/run.sh` builds it with g++ and runs it
  against simulated TSOP waveforms.

### Detection

Continuous (per beam): a TSOP low pulse 120..550 us wide is a good burst. If no good burst arrives
for `C_LOST_US` = 2.25 ms, the beam is **blocked**. It is clear again after `C_RESTORE_N` = 8
consecutive good bursts whose start-to-start time is 700 +/- 150 us.

Sequential (per beam): a slot gates its LED for 300 us. Each pass samples all 5 RX pins between 200
and 400 us into the slot, and a beam counts as seen if it is low for at least 70 % of those samples.
`S_MISS_N` = 1 missed frame makes the beam blocked, and `S_RESTORE_N` = 3 seen frames clear it. If
any TSOP is low in the dark slot, the frame is counted as interference and ignored.
`-DS_INTERLEAVED=1` fires LEDs {1,3,5} together, then {2,4}, for a 2.1 ms frame.

Both modes: a beam blocked for more than 1 s becomes a **fault**. It stays latched until the beam is
clear again and is left out of events. A beam that has never been seen clear is not armed and can't
start an event. A bin **event** starts when any armed, non-faulted beam is blocked, but not within
100 ms of the previous event's end. It ends when all beams have been clear for 30 ms. The END event
carries the mask of every beam that was blocked during the event, plus the duration.

All values are in `src/params.h` and can be overridden with `-DNAME=value`.

## Lights (D4..D6)

**P1 / P2**

| Colour | Meaning |
|---|---|
| dim green | all 5 beams armed and clear |
| blue | parcel event in progress (held at least 250 ms) |
| amber blinking | some beams not seen yet (first second after power-up) |
| amber | one or more beams faulted (blocked > 1 s) |
| red | all beams faulted (nothing lighting this board's receivers) |

**SW4 tap: beam map.** A white flash, then beams 1..5 one after another (green = clear, amber =
blocked or not armed, red = fault), then loop health (green = average pass under 1 us, amber under
2 us, red otherwise).

**P3 position setup.** Hold SW4 while powering up, or start a board with no position saved. D4 / D5
/ D6 lit cyan = top (0) / middle (1) / bottom (2). Tap to change, hold 1.5 s to save to NVS. On every
boot the position is shown for 1.5 s.

**P3 game.** The top board (position 0) is the master. Bin A is between positions 0 and 1, and its
light is position 1's D4..D6. Bin B is between positions 1 and 2, and its light is position 2's.

* A random bin turns **blue**, and the other bin is off. The same bin is never picked 3 times in a row.
* A parcel in the blue bin turns it **green** for 1.5 s, then the next round starts.
* A parcel in the wrong bin makes that bin **flicker red** (5 Hz) for 2 s, and the target stays blue.
* A bin whose beams have all faulted shows **amber** and is skipped.
* SW4 on the master starts a new round.
* Master's own LEDs: D4 = bin A, D5 = bin B (green ok, amber some beams faulted, red board offline),
  D6 = game (blue waiting for a parcel, green correct, blinking white waiting for boards).
* A light board that hears nothing from the master for 3 s blinks dim magenta.

Who detects which bin: in P3A, position 0 detects A and position 1 detects B (own TSOPs), and
position 2 only emits. In P3B, position 1 detects A and position 2 detects B (TSOPs of the board
above). Position 0 fires no IR and only keeps the frame clock, sending SYNC every 4 frames.
Position 2 runs half a frame (2.1 ms) after position 1.

## CAN (500 kbit/s, standard IDs)

| ID | From | Data |
|---|---|---|
| 0x080 SYNC | master | frame count u16, age u16 (us since the master's frame start) |
| 0x100+pos EVENT | detector | bin, type (1 start, 2 end, 3 fault, 4 fault clear), beam mask, seq, duration ms u16 |
| 0x200 LIGHT | master | bin, pattern (0 off, 1 blue, 2 green, 3 red flicker, 4 amber), hold ms u16, round |
| 0x700+pos HB | every board, 1 Hz | pos, flags, fault mask, blocked mask, loop max (0.1 us) u16, fw version |

Slaves stamp SYNC arrival in a high-priority RX task on core 0. Core 1 reads that once per frame and
corrects the next frame's length by e/4 of the phase error, at most 100 us per frame. Both slaves
receive the same SYNC frame, so CAN latency does not change their relative offset.

## Stats line (`_stats` envs)

```
t=12s loop avg 210 ns max 3.4 us | blk 00 flt 00 arm 1F | events 3 drop 0 | frames 238 interf 0 stalls 0
  seen/slot s0[0 0 0 0 0] s1[238 0 0 0 0] s2[0 238 0 0 0] ...    <- crosstalk matrix, per second
  low first..last us b1[148..392] ...                            <- TSOP delay, use it to tune S_WSTART/S_WEND
```

The continuous builds show good and bad burst counts and the min..max pulse width per beam. `max`
includes the 1 kHz FreeRTOS tick interrupt on core 1, which is the floor for the worst case.

## Known limits

* In continuous mode, an obstruction shorter than about 2 ms is not detected (T_LOST). At 2 m/s,
  that is a parcel under 4 mm, so it doesn't matter for real parcels.
* In sequential mode, detection is guaranteed only for obstructions of at least one frame
  (4.2 ms, or 2.1 ms interleaved).
* The loop and timing figures above are design estimates. Read the real ones from a `_stats` build.

## Host test

```
./test/host/run.sh                     # 14 cases: events, merging, faults, interference, SYNC lock
./test/host/run.sh -DS_INTERLEAVED=1
```
