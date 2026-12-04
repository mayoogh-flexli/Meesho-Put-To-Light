# PTL-RAIL TSOP checker

Checks all five TSOPs one by one. `pio run -t upload && pio device monitor`.

* The board under test needs its **J3 -> J4 loopback** (J3.n -> J4.(11-n)), because its own TSOPs reach the ESP32 only through J4.
* **IR source:** a TV remote pointed at each TSOP in turn, or a second board running this firmware. That board fires 300/400 us bursts on all 5 LEDs. Build with `-DTX_BURSTS=0` to keep the LEDs off.
* A TSOP that gives a valid low pulse (120..550 us) is latched **PASS**. SW4 clears the latches.

| D4..D6 | Meaning |
|---|---|
| Red | No TSOP has passed yet |
| Amber | Some TSOPs passed (the console says which) |
| Green | All five passed |
| Blue flash | Valid pulses arriving right now |

Console, once per second: `RX1 PASS  412/s w 230..310 us | RX2 ----    0/s | ...`. Each entry shows that TSOP's
valid pulses in the last second, the width range, and `bad N` if there were pulses outside 120..550 us.
