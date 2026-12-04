/* PTL-RAIL rev A TSOP checker.
 *
 * Reads all five TSOPs (RX1..RX5 = IO4..IO8, reached through J4, so the board needs its J3 -> J4 loopback,
 * wired J3.n -> J4.(11-n)). Any TSOP that produces a valid low pulse (120..550 us) is latched as PASS.
 * Source of IR: a TV remote pointed at each TSOP in turn, or a second board running this same firmware,
 * which fires 300 us / 400 us bursts on all five LEDs (TX_BURSTS=0 to switch that off).
 *
 *   D4..D6  RED            no TSOP has passed yet
 *           AMBER          some TSOPs passed (USB console says which)
 *           GREEN          all five passed
 *           BLUE flash     valid pulses arriving right now on any TSOP
 *   SW4     clear the PASS latches and start again
 *
 * USB console, once per second:
 *   RX1 PASS  412/s  w 230..310 us | RX2 ---- 0/s | ...
 */
#include <Arduino.h>
#include "leds.h"
#include "driver/rmt_tx.h"
#include "driver/gpio.h"
#include "soc/gpio_reg.h"
#include "soc/soc_caps.h"

#ifndef TX_BURSTS
#define TX_BURSTS 1
#endif

const int N = 5;
const int RXP[N] = {4, 5, 6, 7, 8};
const int TXP[N] = {9, 10, 11, 12, 13};
const int SW4 = 14;
const uint32_t W_MIN = 120, W_MAX = 550;      /* valid TSOP pulse width, us */

struct Ch {
  volatile uint32_t tFall, good, bad, wMin, wMax;
  volatile bool pass;
};
Ch ch[N];

void IRAM_ATTR onEdge(void *arg) {
  Ch &c = *(Ch *)arg;
  int pin = RXP[&c - ch];
  uint32_t now = micros();
  if (!((REG_READ(GPIO_IN_REG) >> pin) & 1)) { c.tFall = now; return; }   /* low = TSOP sees carrier */
  uint32_t w = now - c.tFall;
  if (w >= W_MIN && w <= W_MAX) {
    c.good = c.good + 1;
    c.pass = true;
    if (w < c.wMin) c.wMin = w;
    if (w > c.wMax) c.wMax = w;
  } else {
    c.bad = c.bad + 1;
  }
}

/* 300 us of 38 kHz, 400 us off, forever, from the RMT; the same signal is routed to all five LEDs */
void txStart() {
  static rmt_channel_handle_t chn;
  static rmt_encoder_handle_t enc;
  static rmt_symbol_word_t sym;
  rmt_tx_channel_config_t c = {};
  c.gpio_num = (gpio_num_t)TXP[0];
  c.clk_src = RMT_CLK_SRC_DEFAULT;
  c.resolution_hz = 1000000;
  c.mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL;
  c.trans_queue_depth = 1;
  rmt_new_tx_channel(&c, &chn);
  rmt_copy_encoder_config_t ec = {};
  rmt_new_copy_encoder(&ec, &enc);
  rmt_carrier_config_t cc = {};
  cc.frequency_hz = 38000;
  cc.duty_cycle = 0.5f;
  rmt_apply_carrier(chn, &cc);
  rmt_enable(chn);
  sym.level0 = 1; sym.duration0 = 300;
  sym.level1 = 0; sym.duration1 = 400;
  rmt_transmit_config_t tc = {};
  tc.loop_count = -1;
  rmt_transmit(chn, enc, &sym, sizeof sym, &tc);
  uint32_t sig = (REG_READ(GPIO_FUNC0_OUT_SEL_CFG_REG + 4 * TXP[0]) & 0x1FF) | GPIO_FUNC0_OEN_SEL;
  for (int i = 1; i < N; i++) {
    pinMode(TXP[i], OUTPUT);
    REG_WRITE(GPIO_FUNC0_OUT_SEL_CFG_REG + 4 * TXP[i], sig);
  }
}

void clearAll() {
  for (int i = 0; i < N; i++) {
    noInterrupts();
    ch[i].good = 0; ch[i].bad = 0; ch[i].wMin = UINT32_MAX; ch[i].wMax = 0; ch[i].pass = false;
    interrupts();
  }
}

void setup() {
  Serial.begin(115200);
  leds_begin();
  pinMode(SW4, INPUT);                        /* 10k external pull-up */
  clearAll();
  for (int i = 0; i < N; i++) {
    pinMode(RXP[i], INPUT_PULLUP);             /* rev A has no external pull-ups on RX */
    attachInterruptArg(digitalPinToInterrupt(RXP[i]), onEdge, &ch[i], CHANGE);
  }
#if TX_BURSTS
  txStart();
#else
  for (int i = 0; i < N; i++) { pinMode(TXP[i], OUTPUT); digitalWrite(TXP[i], LOW); }
#endif
}

void loop() {
  static uint32_t tPrint, tUi, lastGood, tActive;
  static bool swPrev = true;
  uint32_t now = millis();

  bool sw = digitalRead(SW4);
  if (!sw && swPrev) { clearAll(); Serial.println("-- cleared --"); }
  swPrev = sw;

  uint32_t total = 0;
  int passed = 0;
  for (int i = 0; i < N; i++) { total += ch[i].good; passed += ch[i].pass; }
  if (total != lastGood) { lastGood = total; tActive = now; }

  if (now - tUi >= 20) {
    tUi = now;
    if (now - tActive < 60 && total) leds_fill(C_BLUE, 150);
    else if (passed == N) leds_fill(C_GREEN, 60);
    else if (passed) leds_fill(C_AMBER, 60);
    else leds_fill(C_RED, 60);
    leds_show();
  }

  if (now - tPrint >= 1000) {
    tPrint = now;
    for (int i = 0; i < N; i++) {
      noInterrupts();
      uint32_t g = ch[i].good, b = ch[i].bad, a = ch[i].wMin, z = ch[i].wMax;
      bool p = ch[i].pass;
      ch[i].good = 0; ch[i].bad = 0; ch[i].wMin = UINT32_MAX; ch[i].wMax = 0;
      interrupts();
      if (g) Serial.printf("RX%d %s %4lu/s w %lu..%lu us", i + 1, p ? "PASS" : "----", g, a, z);
      else   Serial.printf("RX%d %s %4lu/s           ", i + 1, p ? "PASS" : "----", g);
      if (b) Serial.printf(" bad %lu", b);
      Serial.print(i < N - 1 ? " | " : "\n");
    }
    lastGood = 0;
  }
  delay(1);                                   /* let IDLE0 run, or the task watchdog resets the chip */
}
