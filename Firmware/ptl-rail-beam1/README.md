# PTL-RAIL single-beam test (TX1 -> RX1)

The smallest possible beam test: one LED, one TSOP. Flash the same firmware on both boards.

* **TX1** (IO9, D7) fires 38 kHz bursts forever, 300 us on and 400 us off, from the RMT in hardware. TX2..TX5 stay off.
* **RX1** (IO4 <- J4.10 <- TSOP_OUT_1) is timed by a tight loop on core 1. A low pulse 120..550 us wide is a valid burst.
* The receiving board needs the J3 -> J4 loopback, wired J3.n -> J4.(11-n).

| D4..D6 | Meaning |
|---|---|
| Blue | Valid bursts arriving (one in the last 50 ms) |
| Amber | Dropout: no valid burst for 50 ms .. 1.5 s |
| Red | No valid burst for more than 1.5 s: TX faulty, not aimed, or beam blocked |

```
pio run -t upload && pio device monitor
t=12s RX1 good 1428/s (expect ~1428) bad 0/s width 250..320 us  longest gap 0.7 ms  last valid 0 ms ago -> BLUE
```

Fields: `good` is valid bursts in that second. `bad` is pulses with the wrong width. `width` is the min..max
pulse width. `longest gap` is the largest start-to-start time between valid bursts: 0.7 ms means none were
missed, and 1.4 ms means one was skipped. Build with `-DBEAM_STATS=0` to switch the print off.
