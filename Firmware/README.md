# PTL-RAIL firmware

All projects target the ESP32-S3-WROOM-1-N8 on PTL-RAIL rev A (Arduino core 3.x).

## Phase 1: bring-up and algorithm tests

| Folder | What it is |
|---|---|
| `ptl-rail-selftest/` | Single-board hardware self-test (PlatformIO) plus a browser test station (`web/dist/ptl-rail-test-station.html`, Web Serial + esptool-js) |
| `ptl-rail-detect/` | Detection-algorithm test: P1 continuous, P2 sequential, P3 two-bin CAN game (PlatformIO, host test in `test/host`) |
| `ptl-rail-beam1/` | Single-beam TX1 -> RX1 test (PlatformIO) |
| `ptl-rail-tsop-check/` | Checks all five TSOPs; a TSOP passes on a TV remote or a burst source (PlatformIO) |
| `PTL_Continuous_TX_Fast/`, `PTL_Sequential_RX_Fast/` | First through-beam rack sketches (Arduino IDE) |
| `docs/` | Expected TX/TSOP scope waveform and the test-station prompt for other teams |

## Phase 2: through-beam rack (`Phase 2/`)

| Folder | What it is |
|---|---|
| `PTL_Through_TX_RMT/` | Bottom rail: 5 x 350/450 us bursts + 1 ms gap, from the RMT in hardware, on all five LEDs |
| `PTL_Through_RX_Detect/` | Top rail (J3 -> J4 loopback): per-beam blocked detection. Any working beam blocked = parcel, and beams dark for more than 2 s are faulted |

Every cable, loopback or stack, must map **J3.n -> J4.(11-n)**. A straight cable puts VIN on IO6.
