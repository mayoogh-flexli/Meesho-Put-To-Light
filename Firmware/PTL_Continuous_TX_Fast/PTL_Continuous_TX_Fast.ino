// PTL-RAIL rev A: all five emitters burst together.
// Use PTL_Sequential_RX_Fast on the separate receiver board.
#include <Arduino.h>

constexpr int kEmitterPins[] = {9, 10, 11, 12, 13};
constexpr uint32_t kCarrierHz = 38000;
constexpr uint32_t kBurstUs = 350;
constexpr uint32_t kGapUs = 450;
constexpr uint8_t kPwmBits = 8;
constexpr uint32_t kHalfDuty = 1U << (kPwmBits - 1);
constexpr int kBurstsPerBatch = 5;
bool emittersReady = false;

void setup() {
  for (const int pin : kEmitterPins) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }

  // All five outputs share one hardware PWM channel and switch together.
  for (const int pin : kEmitterPins) {
    if (!ledcAttachChannel(pin, kCarrierHz, kPwmBits, 0)) {
      return;
    }
  }
  ledcWriteChannel(0, 0);
  emittersReady = true;
}

void loop() {
  if (emittersReady) {
    for (int burst = 0; burst < kBurstsPerBatch; ++burst) {
      ledcWriteChannel(0, kHalfDuty);
      delayMicroseconds(kBurstUs);
      ledcWriteChannel(0, 0);
      delayMicroseconds(kGapUs);
    }
  }
  // Yield with all emitters off.
  delay(1);
}
