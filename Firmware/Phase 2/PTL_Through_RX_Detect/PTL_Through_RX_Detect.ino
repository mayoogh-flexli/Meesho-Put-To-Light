// PTL-RAIL rev A, through-beam RECEIVER (top rail). Parcel detection per beam.
// Wiring: J3 -> J4 loopback on this board (J3.n -> J4.(11-n)), so TSOP_OUT_1..5 reach IO4..IO8.
// Pair with PTL_Through_TX_RMT on the transmitter (bottom rail).
//
// How it works
//   Each beam keeps the time of its last valid TSOP pulse (low for kMinLowUs..kMaxLowUs).
//   A beam is BLOCKED when no valid pulse has arrived for kLostUs. A PARCEL event starts as soon as
//   any working beam is blocked, and ends when every beam has been clear for kClearUs.
//   A beam blocked for more than kFaultUs is a FAULT (misaligned or covered) and is ignored until it
//   sees light again, so one bad beam does not keep the bin "occupied".
//   Guaranteed detection: a beam must stay blocked for kLostUs + the TX's longest burst spacing
//   (2.5 + 1.45 ms = about 4 ms). For a 50 mm parcel face that is about 12 m/s.
//
// Speed: loop() is the detection loop (core 1). It reads all five inputs with one register read and
// the CPU cycle counter, uses no digitalRead/micros/Serial in the fast path, and runs well under 1 us per pass.
//
// Lights (D4..D6): BLUE = ready, GREEN = parcel detected (held at least kGreenMs),
//                  RED = one or more beams faulted (the others still work).
#include <Arduino.h>
#include <esp32-hal-rmt.h>
#include "esp_cpu.h"
#include "soc/gpio_reg.h"

#define PTL_DEBUG 1                       // 1: print each parcel event and a per-beam status line every 1 s on the USB console

#if PTL_DEBUG && !ARDUINO_USB_CDC_ON_BOOT
#error "Rev A has no UART0 wired: set Tools > USB CDC On Boot > Enabled (or set PTL_DEBUG 0)"
#endif

// ---------------- tuning ----------------
constexpr uint32_t kMinLowUs = 120;       // valid TSOP pulse width (350 us burst +/- TSOP spread)
constexpr uint32_t kMaxLowUs = 600;
constexpr uint32_t kLostUs = 2500;        // must exceed the TX's longest burst spacing (1.45 ms with PTL_Through_TX_RMT;
                                          // use 4000 with the old bit-banged PTL_Continuous_TX_Fast)
constexpr uint8_t  kRestorePulses = 3;    // valid pulses in a row to call a blocked beam clear
constexpr uint32_t kClearUs = 30000;      // event ends when all beams clear this long
constexpr uint32_t kHoldoffUs = 100000;   // no new event within this time after the previous one
constexpr uint32_t kFaultUs = 2000000;    // blocked longer than this = beam fault
constexpr uint32_t kGreenMs = 300;        // minimum green time per parcel

// ---------------- hardware ----------------
constexpr int kRxShift = 4;               // TSOP_OUT_1..5 = IO4..IO8
constexpr int kBeams = 5;
constexpr uint32_t kAll = 0x1F;
constexpr int kNeoPixelPin = 18;
constexpr uint32_t TPU = 240;             // CPU cycles per us (240 MHz)
constexpr uint32_t T(uint32_t us) { return us * TPU; }

struct Beam {
  uint32_t tFall, tGood, tBlock;
  uint8_t run;
  bool low;
};
Beam beams[kBeams];
uint32_t prevIn = kAll, blocked = kAll, fault = 0, armed = 0;
bool evOn = false;
uint32_t tEvStart, tEvActive, tEvEnd, evCount = 0, evMask = 0;
#if PTL_DEBUG
uint32_t dbgGood[kBeams], dbgBad[kBeams], dbgBadW[kBeams];   // per-second counters for the status line
#endif

// ---------------- WS2812 (D4..D6) ----------------
void writeIndicators(uint8_t r, uint8_t g, uint8_t b) {
  const uint8_t grb[] = {g, r, b};
  rmt_data_t symbols[3 * 24];
  size_t n = 0;
  for (int pixel = 0; pixel < 3; ++pixel)
    for (uint8_t c : grb)
      for (uint8_t mask = 0x80; mask; mask >>= 1) {
        const bool one = c & mask;
        rmt_data_t &s = symbols[n++];
        s.level0 = 1; s.duration0 = one ? 16 : 8;     // 20 MHz ticks
        s.level1 = 0; s.duration1 = one ? 9 : 17;
      }
  symbols[n - 1].duration1 += 6000;                   // 300 us latch
  rmtWrite(kNeoPixelPin, symbols, n, 20);
}

// ---------------- detection (fast path) ----------------
static inline void beamClear(int i) {
  const uint32_t bit = 1u << i;
  blocked &= ~bit; fault &= ~bit; armed |= bit;
}

static inline void onEdge(int i, uint32_t now, bool high) {
  Beam &b = beams[i];
  if (!high) { b.tFall = now; b.low = true; return; }     // TSOP low = carrier seen
  if (!b.low) return;
  b.low = false;
  const uint32_t w = now - b.tFall;
  if (w >= T(kMinLowUs) && w <= T(kMaxLowUs)) {
    b.tGood = now;
#if PTL_DEBUG
    dbgGood[i]++;
#endif
    if ((blocked >> i) & 1) {
      if (++b.run >= kRestorePulses) beamClear(i);
    }
  } else {
    b.run = 0;
#if PTL_DEBUG
    dbgBad[i]++; dbgBadW[i] = w / TPU;
#endif
  }
}

static inline void checkBeam(int i, uint32_t now) {
  const uint32_t bit = 1u << i;
  Beam &b = beams[i];
  if (!(blocked & bit)) {
    if (now - b.tGood > T(kLostUs)) { blocked |= bit; b.tBlock = now; b.run = 0; }
  } else if (!(fault & bit) && now - b.tBlock > T(kFaultUs)) {
    fault |= bit;            // latched until the beam is clear again
  }
}

static inline void binUpdate(uint32_t now) {
  const uint32_t active = blocked & ~fault & armed;
  if (!evOn) {
    if (now - tEvEnd > T(1000000)) tEvEnd = now - T(kHoldoffUs);   // keep the cycle counter from wrapping into the holdoff
    if (active && now - tEvEnd >= T(kHoldoffUs)) {
      evOn = true; tEvStart = now; tEvActive = now; evMask = active; evCount++;
    }
  } else if (active) {
    tEvActive = now; evMask |= active;
  } else if (now - tEvActive >= T(kClearUs)) {
    evOn = false; tEvEnd = now;
#if PTL_DEBUG
    Serial.printf("parcel %lu beams %02lX blocked %lu ms\n", (unsigned long)evCount, (unsigned long)evMask,
                  (unsigned long)((tEvActive - tEvStart) / TPU / 1000));
#endif
  }
}

void setup() {
#if PTL_DEBUG
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);               // never block when no host is listening
#endif
  for (int pin : {9, 10, 11, 12, 13}) {   // this board's own LEDs stay off
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  for (int i = 0; i < kBeams; ++i) pinMode(kRxShift + i, INPUT_PULLUP);   // no external pull-ups on rev A
  rmtInit(kNeoPixelPin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_2, 20000000);
  rmtSetEOT(kNeoPixelPin, 0);
  writeIndicators(0, 0, 40);

  const uint32_t now = esp_cpu_get_cycle_count();
  for (Beam &b : beams) { b = Beam{}; b.tFall = b.tGood = b.tBlock = now; }
  tEvEnd = now - T(kHoldoffUs);
}

void loop() {
  static uint8_t rr = 0;
  static uint32_t tUi = 0, greenUntilMs = 0, lastEv = 0;
  static uint8_t shown = 0xFF;

  const uint32_t now = esp_cpu_get_cycle_count();
  const uint32_t in = (REG_READ(GPIO_IN_REG) >> kRxShift) & kAll;
  const uint32_t changed = in ^ prevIn;
  if (changed) {
    prevIn = in;
    for (int i = 0; i < kBeams; ++i)
      if (changed & (1u << i)) onEdge(i, now, (in >> i) & 1);
  }
  checkBeam(rr, now);
  if (++rr == kBeams) { rr = 0; binUpdate(now); }

  // Lights: about every 20 ms, and only rewritten when the colour changes (~0.4 ms when it does).
  if (now - tUi > T(20000)) {
    tUi = now;
    const uint32_t ms = millis();
    if (evCount != lastEv) { lastEv = evCount; greenUntilMs = ms + kGreenMs; }
    const uint8_t state = (evOn || (int32_t)(greenUntilMs - ms) > 0) ? 1 : fault ? 2 : 0;
    if (state != shown) {
      shown = state;
      if (state == 1) writeIndicators(0, 200, 0);
      else if (state == 2) writeIndicators(150, 0, 0);
      else writeIndicators(0, 0, 40);
    }
  }

#if PTL_DEBUG
  // Status line every 1 s, one field per beam (TSOP_OUT_1..5 = IO4..IO8):
  //   state  C = clear, B = blocked, F = fault, '-' = never seen light since boot
  //   good   valid pulses in the last second (about 1000 with PTL_Through_TX_RMT)
  //   bad    pulses outside 120..600 us, with the last bad width in us
  //   pin    raw level now (1 = idle high, 0 = TSOP output low)
  static uint32_t tDbg = 0;
  if (now - tDbg > T(1000000)) {
    tDbg = now;
    Serial.print("beam:");
    for (int i = 0; i < kBeams; ++i) {
      const uint32_t bit = 1u << i;
      const char st = !(armed & bit) ? '-' : (fault & bit) ? 'F' : (blocked & bit) ? 'B' : 'C';
      Serial.printf("  %d:%c good=%-4lu bad=%-3lu(%luus) pin=%lu", i + 1, st, (unsigned long)dbgGood[i],
                    (unsigned long)dbgBad[i], (unsigned long)dbgBadW[i], (unsigned long)((in >> i) & 1));
      dbgGood[i] = dbgBad[i] = 0;
    }
    Serial.println();
  }
#endif
}
