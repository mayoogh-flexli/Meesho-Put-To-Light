// PTL-RAIL rev A, through-beam TRANSMITTER (bottom rail), LEDC version.
// Fallback for PTL_Through_TX_RMT. It uses the same LEDC carrier as PTL_Continuous_TX_Fast,
// but times the bursts against absolute timestamps with no delay(), so there is no drift and
// no random gap. Same frame as the RMT version:
//   5 bursts of 350 us @ 38 kHz with 450 us gaps, then 1 ms extra off (5.0 ms frame).
// Pair with PTL_Through_RX_Detect (kLostUs 2500).
// loop() owns core 1 completely (busy-wait); nothing else runs on this board.
#include <Arduino.h>

constexpr int kEmitterPins[] = {9, 10, 11, 12, 13};
constexpr uint8_t kChannel = 0;
constexpr uint32_t kCarrierHz = 38000;
constexpr uint8_t kResBits = 8;
constexpr uint32_t kOnDuty = 128;        // 50 %
constexpr int64_t kBurstUs = 350;
constexpr int64_t kGapUs = 450;
constexpr int kBurstsPerBatch = 5;
constexpr int64_t kBatchGapUs = 1000;

static inline void waitUntil(int64_t t) {
  while (esp_timer_get_time() < t) {}
}

void setup() {
  for (const int pin : kEmitterPins) {
    if (!ledcAttachChannel(pin, kCarrierHz, kResBits, kChannel)) {
      pinMode(pin, OUTPUT);              // attach failed: keep the LED off
      digitalWrite(pin, LOW);
    }
  }
  ledcWriteChannel(kChannel, 0);
}

void loop() {
  static int64_t t = esp_timer_get_time();
  for (int i = 0; i < kBurstsPerBatch; ++i) {
    ledcWriteChannel(kChannel, kOnDuty);
    t += kBurstUs;
    waitUntil(t);
    ledcWriteChannel(kChannel, 0);
    t += kGapUs + (i == kBurstsPerBatch - 1 ? kBatchGapUs : 0);
    waitUntil(t);
  }
  const int64_t now = esp_timer_get_time();
  if (now - t > 5000) t = now;           // resync if something held us up
}
