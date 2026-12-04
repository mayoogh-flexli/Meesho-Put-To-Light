// Receiver board: jumper J3 pins 1-5 to J4 pins 10-6 respectively.
// Run PTL_Sequential_TX_Fast on the separate transmitter board.
#include <Arduino.h>
#include <esp32-hal-rmt.h>

constexpr int kReceiverPins[] = {4, 5, 6, 7, 8};
constexpr int kNeoPixelPin = 18;
constexpr size_t kNeoPixelCount = 3;
constexpr uint8_t kBrightness = 255;
constexpr uint32_t kMinLowUs = 140;
constexpr uint32_t kMaxLowUs = 1000;
constexpr uint32_t kGreenHoldUs = 300000;

portMUX_TYPE pulseLock = portMUX_INITIALIZER_UNLOCKED;
struct ReceiverState {
  int pin;
  uint32_t lowSinceUs;
  bool sawFallingEdge;
};

ReceiverState receivers[sizeof(kReceiverPins) / sizeof(kReceiverPins[0])] = {};
volatile uint32_t lastDetectionUs = 0;
volatile bool detectionPending = false;

void ARDUINO_ISR_ATTR onReceiverPulse(void *argument) {
  auto &receiver = *static_cast<ReceiverState *>(argument);
  const uint32_t now = micros();
  if (digitalRead(receiver.pin) == LOW) {
    receiver.lowSinceUs = now;
    receiver.sawFallingEdge = true;
    return;
  }

  if (!receiver.sawFallingEdge) {
    return;
  }
  receiver.sawFallingEdge = false;
  const uint32_t lowUs = now - receiver.lowSinceUs;
  if (lowUs >= kMinLowUs && lowUs <= kMaxLowUs) {
    portENTER_CRITICAL_ISR(&pulseLock);
    lastDetectionUs = now;
    detectionPending = true;
    portEXIT_CRITICAL_ISR(&pulseLock);
  }
}
void writeIndicators(bool green) {
  // WS2812B uses GRB order and one 1.25 us symbol per bit.
  const uint8_t color[] = {green ? kBrightness : uint8_t{0}, 0,
                           green ? uint8_t{0} : kBrightness};
  rmt_data_t symbols[kNeoPixelCount * 24] = {};
  size_t index = 0;
  for (size_t pixel = 0; pixel < kNeoPixelCount; ++pixel) {
    for (uint8_t component : color) {
      for (uint8_t mask = 0x80; mask != 0; mask >>= 1) {
        const bool one = (component & mask) != 0;
        rmt_data_t &symbol = symbols[index++];
        symbol.level0 = 1;
        symbol.duration0 = one ? 16 : 8;
        symbol.level1 = 0;
        symbol.duration1 = one ? 9 : 17;
      }
    }
  }
  // Extend the final low level to latch all three pixels together.
  symbols[index - 1].duration1 += 6000;
  rmtWrite(kNeoPixelPin, symbols, index, 20);
}

void setup() {
  for (int pin : {9, 10, 11, 12, 13}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }

  rmtInit(kNeoPixelPin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_2, 20000000);
  rmtSetEOT(kNeoPixelPin, 0);
  writeIndicators(false);
  for (size_t channel = 0; channel < sizeof(kReceiverPins) / sizeof(kReceiverPins[0]); ++channel) {
    const int pin = kReceiverPins[channel];
    pinMode(pin, INPUT_PULLUP);
    receivers[channel].pin = pin;
    attachInterruptArg(pin, onReceiverPulse, &receivers[channel], CHANGE);
  }
}

void loop() {
  static bool green = false;
  static uint32_t lastParcelUs = 0;

  portENTER_CRITICAL(&pulseLock);
  const bool detected = detectionPending;
  if (detected) {
    lastParcelUs = lastDetectionUs;
    detectionPending = false;
  }
  portEXIT_CRITICAL(&pulseLock);

  const bool showGreen = (detected || green) && (micros() - lastParcelUs < kGreenHoldUs);
  if (showGreen != green) {
    green = showGreen;
    writeIndicators(green);
  }
  delay(1);
}
