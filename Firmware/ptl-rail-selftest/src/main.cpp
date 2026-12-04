/* PTL-RAIL rev A — single-board hardware self-test.
 *
 * Open the USB serial monitor (115200, any baud works on native USB) and follow the prompts.
 * 'a' runs everything in order; each test can also be run on its own. See ../README.md.
 */
#include <Arduino.h>
#include "driver/gpio.h"
#include "driver/twai.h"
#include "esp_flash.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "pins.h"
#include "hw.h"
#include "ui.h"

#define FW_VERSION "selftest-1.1"

/* ------------------------------------------------------------------ test table */
typedef Result (*TestFn)();
struct Test { const char *id; const char *name; TestFn fn; bool needs_operator; };

static Result t_sysinfo();
static Result t_power();
static Result t_shorts();
static Result t_gate_pulldown();
static Result t_status_leds();
static Result t_buttons();
static Result t_can();
static Result t_ir_leds();
static Result t_tsop_loopback();
static Result t_pair_matrix();

static const Test TESTS[] = {
    {"1",  "ESP32-S3 module (chip, flash, MAC)",        t_sysinfo,       false},
    {"2",  "Power rails (operator measures TPs)",       t_power,         true },
    {"3",  "GPIO shorts / stuck pins",                   t_shorts,        false},
    {"4",  "TX gate pull-downs R10..R22",                t_gate_pulldown, false},
    {"5",  "Status LEDs D4..D6 (WS2812B)",               t_status_leds,   true },
    {"6",  "Buttons SW4 (ACK) and SW2 (BOOT)",           t_buttons,       true },
    {"7",  "CAN U5 SN65HVD230 (self-reception)",         t_can,           true },
    {"8",  "IR LEDs D7..D11 (phone camera)",             t_ir_leds,       true },
    {"9",  "TSOPs U6..U10 via loopback harness + remote", t_tsop_loopback, true },
    {"10", "Beam matrix with a second board (optional)", t_pair_matrix,   true },
};
#define N_TESTS (sizeof TESTS / sizeof TESTS[0])
static Result s_res[N_TESTS];
static char   s_note[N_TESTS][48];

static void note(int idx, const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    vsnprintf(s_note[idx], sizeof s_note[idx], fmt, ap);
    va_end(ap);
}
static int s_cur = 0;   /* index of the running test, for note() */
#define NOTE(...) note(s_cur, __VA_ARGS__)

static Result worst(Result a, Result b)
{
    auto rank = [](Result r) { return r == R_FAIL ? 4 : r == R_WARN ? 3 : r == R_PASS ? 2 : r == R_SKIP ? 1 : 0; };
    return rank(a) >= rank(b) ? a : b;
}

static void line() { say("--------------------------------------------------------------------------\n"); }

/* ------------------------------------------------------------------ 1. module */
static Result t_sysinfo()
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    uint32_t flash = 0;
    esp_flash_get_physical_size(NULL, &flash);
    say("  Chip    : %s rev %u, %u cores, %lu MHz\n", ESP.getChipModel(), ESP.getChipRevision(),
        ESP.getChipCores(), (unsigned long)ESP.getCpuFreqMHz());
    say("  Flash   : %lu MB physical\n", (unsigned long)(flash >> 20));
    say("  PSRAM   : %lu bytes (N8 has none)\n", (unsigned long)ESP.getPsramSize());
    say("  MAC     : %02X:%02X:%02X:%02X:%02X:%02X\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    say("  Die temp: %.1f C\n", temperatureRead());
    say("  Reset   : reason %d\n", (int)esp_reset_reason());

    Result r = R_PASS;
    if (strstr(ESP.getChipModel(), "S3") == nullptr) { say("  !! not an ESP32-S3\n"); r = R_FAIL; }
    if (flash < 8u * 1024 * 1024) { say("  !! flash < 8 MB: wrong module variant\n"); r = R_FAIL; }
    if (ESP.getPsramSize()) say("  note: PSRAM fitted (N8R8/N16R8?). IO35..37 are then unusable; rev A does not use them.\n");
    NOTE("%02X%02X%02X %luMB", mac[3], mac[4], mac[5], (unsigned long)(flash >> 20));
    return r;
}

/* ------------------------------------------------------------------ 2. power */
static Result check_v(const char *q, float lo, float hi, Result *agg, float *got)
{
    float v;
    if (!ui_ask_float(q, &v)) { *agg = worst(*agg, R_SKIP); return R_SKIP; }
    *got = v;
    bool ok = v >= lo && v <= hi;
    say("    %.2f V  (limit %.2f .. %.2f)  %s\n", v, lo, hi, ok ? "ok" : "OUT OF RANGE");
    Result r = ok ? R_PASS : R_FAIL;
    *agg = worst(*agg, r);
    return r;
}

static Result t_power()
{
    say("  Supply the board with 24 V on J5 or J6 (pin VIN / GND), bench PSU current limit 200 mA.\n"
        "  USB on J1 can stay connected (D3 feeds +5V from USB, so +5V reads the higher of the two).\n"
        "  Measure with a DMM against TP18/TP19 (GND):\n");
    Result agg = R_PASS;
    float vin = 0, v5 = 0, v33 = 0, ma = 0;
    check_v("TP15 VIN  [V]", 20.0f, 28.0f, &agg, &vin);
    check_v("TP16 +5V  [V]", 4.85f, 5.25f, &agg, &v5);
    check_v("TP17 +3V3 [V]", 3.20f, 3.40f, &agg, &v33);
    if (ui_ask_float("Bench PSU current at 24 V, now [mA]", &ma)) {
        /* Estimate: ESP32 idle ~40 mA @3V3 via LDO from 5 V -> ~10 mA at 24 V after the buck, + TSOPs + WS2812 idle. */
        if (ma > 80) { say("    %.0f mA is high for idle (expect ~10..40 mA): look for a hot part\n", ma); agg = worst(agg, R_WARN); }
        else say("    %.0f mA ok\n", ma);
    }
    Result led = ui_ask_yn("Is power LED D2 on?");
    agg = worst(agg, led);
    NOTE("VIN %.1f 5V %.2f 3V3 %.2f %.0fmA", vin, v5, v33, ma);
    return agg;
}

/* ------------------------------------------------------------------ 3. shorts */
/* Every signal pin is driven low then high while all others are read with the internal pull that their
 * external circuit allows. A neighbour that follows the driven pin is a short (solder bridge on the module
 * castellations or the 0402s). The driven pin is also read back, which catches a short to GND or 3V3.
 * IO16 (CAN_RX) is driven by U5 and is left out; the CAN test covers it. */
struct PinUT { uint8_t pin; const char *net; bool up_ok; bool down_ok; };

static Result t_shorts()
{
    ws_end(); beam_off(); rx_end();

    PinUT p[20]; int n = 0;
    for (int i = 0; i < PTL_NODES; i++) {
        static char nm[PTL_NODES][16];
        snprintf(nm[i], sizeof nm[i], "TSOP_OUT_%d_ESP", i + 1);
        /* Nothing on the board pulls these; with a harness the TSOP's ~30k pull-up makes a pull-down read ambiguous. */
        p[n++] = {PIN_RX[i], nm[i], true, false};
    }
    for (int i = 0; i < PTL_NODES; i++) {
        static char nm[PTL_NODES][8];
        snprintf(nm[i], sizeof nm[i], "TX_%d", i + 1);
        /* 100k gate pull-down: an internal pull-up only gets to ~2.2 V, so read these with pull-down only. */
        p[n++] = {PIN_TX[i], nm[i], false, true};
    }
    p[n++] = {PIN_ACK_BTN,    "ACK_BUTTON", true,  false};  /* R34 10k pull-up */
    p[n++] = {PIN_CAN_TX,     "CAN_TX",     true,  false};
    p[n++] = {PIN_STATUS_LED, "STATUS_LED", true,  true };
    p[n++] = {17,             "IO17 (nc)",  true,  true };
    p[n++] = {21,             "IO21 (nc)",  true,  true };

    int faults = 0;
    for (int d = 0; d < n; d++) {
        for (int lvl = 0; lvl <= 1; lvl++) {
            for (int r = 0; r < n; r++) {
                if (r == d) continue;
                gpio_num_t g = (gpio_num_t)p[r].pin;
                gpio_reset_pin(g);
                gpio_set_direction(g, GPIO_MODE_INPUT);
                bool use = lvl == 0 ? p[r].up_ok : p[r].down_ok;
                gpio_set_pull_mode(g, !use ? GPIO_FLOATING : lvl == 0 ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY);
            }
            gpio_num_t gd = (gpio_num_t)p[d].pin;
            gpio_reset_pin(gd);
            gpio_set_direction(gd, GPIO_MODE_INPUT_OUTPUT);
            gpio_set_level(gd, lvl);
            delay(5);                           /* C27 100nF on IO14: 10k x 100nF, 5 ms is > 3 tau */

            if (gpio_get_level(gd) != lvl) {
                say("  FAIL %-15s (IO%u) driven %s reads %s: shorted to %s\n", p[d].net, p[d].pin,
                    lvl ? "high" : "low", lvl ? "low" : "high", lvl ? "GND" : "a supply");
                faults++;
            }
            for (int r = 0; r < n; r++) {
                if (r == d) continue;
                bool use = lvl == 0 ? p[r].up_ok : p[r].down_ok;
                if (!use) continue;
                int got = gpio_get_level((gpio_num_t)p[r].pin);
                int idle = lvl == 0 ? 1 : 0;
                if (got != idle) {
                    say("  FAIL %-15s (IO%u) follows %s (IO%u) driven %s: short between them\n",
                        p[r].net, p[r].pin, p[d].net, p[d].pin, lvl ? "high" : "low");
                    faults++;
                }
            }
            gpio_set_level(gd, 0);
        }
    }
    /* Stuck-low check on pull-up pins with nothing driving */
    for (int r = 0; r < n; r++) {
        gpio_num_t g = (gpio_num_t)p[r].pin;
        gpio_reset_pin(g);
        gpio_set_direction(g, GPIO_MODE_INPUT);
        gpio_set_pull_mode(g, p[r].up_ok ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY);
    }
    delay(5);
    for (int r = 0; r < n; r++) {
        int idle = p[r].up_ok ? 1 : 0;
        int got = gpio_get_level((gpio_num_t)p[r].pin);
        if (got != idle) {
            say("  FAIL %-15s (IO%u) idles %s with nothing driving it\n", p[r].net, p[r].pin, got ? "high" : "low");
            faults++;
        }
    }
    pins_idle();
    say("  %d pins x 2 levels checked, %d fault(s)%s\n", n, faults,
        faults ? "" : ". Note: a short to an unlisted net (VIN, 5V on J4) shows up here as stuck/readback faults.");
    NOTE("%d fault(s)", faults);
    return faults ? R_FAIL : R_PASS;
}

/* ------------------------------------------------------------------ 4. gate pull-downs */
/* Drive the TX pin high for 1 ms (charges the AO3400A gate through R9), release it to a floating input
 * and read 2 ms later. With the 100k pull-down (tau = 100k x ~600 pF = 60 us) the gate has discharged and
 * the pin reads low. With R10 missing, or R9 open, the charge has nowhere to go and the pin still reads high.
 * A missing pull-down matters: the gate floats during reset and boot and the LED can stay lit. */
static Result t_gate_pulldown()
{
    beam_off();
    int bad = 0;
    for (int i = 0; i < PTL_NODES; i++) {
        gpio_num_t g = (gpio_num_t)PIN_TX[i];
        int highs = 0;
        for (int k = 0; k < 5; k++) {
            gpio_reset_pin(g);
            gpio_set_pull_mode(g, GPIO_FLOATING);
            gpio_set_direction(g, GPIO_MODE_INPUT_OUTPUT);
            gpio_set_level(g, 1);
            delayMicroseconds(1000);
            gpio_set_direction(g, GPIO_MODE_INPUT);   /* release: floating input */
            delayMicroseconds(2000);
            highs += gpio_get_level(g);
        }
        gpio_set_direction(g, GPIO_MODE_OUTPUT);
        gpio_set_level(g, 0);
        bool ok = highs == 0;
        say("  TX_%d IO%-2u: %s\n", i + 1, PIN_TX[i], ok ? "discharges, pull-down present" :
            "still high 2 ms after release: R(pull-down) missing/open or R(series) open");
        if (!ok) bad++;
    }
    pins_idle();
    NOTE(bad ? "%d node(s) bad" : "ok", bad);
    return bad ? R_FAIL : R_PASS;
}

/* ------------------------------------------------------------------ 5. status LEDs */
static Result t_status_leds()
{
    if (!ws_begin()) { say("  RMT channel for IO18 failed\n"); return R_FAIL; }
    say("  Sequence on all 3 LEDs: RED, GREEN, BLUE, WHITE (1 s each), then one LED walking D4 -> D5 -> D6.\n"
        "  Rev A drives the 5 V WS2812B data from 3.3 V (VIH min 0.7 x VDD = 3.5 V). If D4 flickers or shows wrong\n"
        "  colours, that is the missing level shifter, not a bad LED.\n");
    Result r;
    do {
        const uint8_t seq[4][3] = {{40, 0, 0}, {0, 40, 0}, {0, 0, 40}, {25, 25, 25}};
        const char *nm[4] = {"RED", "GREEN", "BLUE", "WHITE"};
        for (int s = 0; s < 4; s++) { say("    %s\n", nm[s]); ws_fill(seq[s][0], seq[s][1], seq[s][2]); ws_show(); delay(1000); }
        for (int rep = 0; rep < 2; rep++)
            for (int i = 0; i < STATUS_LED_COUNT; i++) { ws_fill(0, 0, 0); ws_set(i, 0, 30, 30); ws_show(); delay(400); }
        ws_fill(0, 0, 0); ws_show();
        r = ui_ask_yn("Did all 3 LEDs show red, green, blue, white, and then walk in order?", true);
    } while (r == R_NOTRUN);
    if (r == R_FAIL) say("    Hint: D4 dark and D5/D6 dark -> data at D4 DIN (IO18) or D4 itself. D4 ok but D5 dark -> D4 DOUT/D5.\n");
    return r;
}

/* ------------------------------------------------------------------ 6. buttons */
static Result wait_button(uint8_t pin, const char *name)
{
    say("  Press and release %s within 15 s (s + Enter to skip)...\n", name);
    ui_event("{\"t\":\"wait\",\"q\":\"Press and release %s\",\"s\":15}", jstr(name));
    ui_flush_input();
    if (digitalRead(pin) == LOW) { say("    !! %s reads pressed before touching it (short to GND?)\n", name); return R_FAIL; }
    uint32_t t0 = millis();
    while (digitalRead(pin) == HIGH) {
        if (millis() - t0 > 15000) { say("    no press seen\n"); return R_FAIL; }
        if (Serial.available() && tolower(Serial.read()) == 's') return R_SKIP;
        delay(2);
    }
    uint32_t tp = millis();
    say("    pressed\n");
    while (digitalRead(pin) == LOW) {
        if (millis() - tp > 10000) { say("    !! still pressed after 10 s (stuck)\n"); return R_FAIL; }
        delay(2);
    }
    say("    released after %lu ms\n", (unsigned long)(millis() - tp));
    return R_PASS;
}

static Result t_buttons()
{
    pinMode(PIN_ACK_BTN, INPUT);            /* external R34 10k */
    pinMode(PIN_BOOT_BTN, INPUT_PULLUP);
    Result r = wait_button(PIN_ACK_BTN, "SW4 (user / ACK, IO14)");
    r = worst(r, wait_button(PIN_BOOT_BTN, "SW2 (BOOT, IO0)"));
    say("  SW1 (EN) resets the board, so check it by hand: tap it and the banner reprints.\n");
    return r;
}

/* ------------------------------------------------------------------ 7. CAN */
static bool can_start(twai_mode_t mode)
{
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)PIN_CAN_TX, (gpio_num_t)PIN_CAN_RX, mode);
    g.tx_queue_len = 5; g.rx_queue_len = 20;
    g.alerts_enabled = TWAI_ALERT_TX_SUCCESS | TWAI_ALERT_BUS_ERROR | TWAI_ALERT_ERR_PASS;
    twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    if (twai_driver_install(&g, &t, &f) != ESP_OK) return false;
    if (twai_start() != ESP_OK) { twai_driver_uninstall(); return false; }
    return true;
}
static void can_stop() { twai_stop(); twai_driver_uninstall(); }

static Result t_can()
{
    pinMode(PIN_CAN_RX, INPUT);
    int idle = digitalRead(PIN_CAN_RX);
    say("  CAN_RX (U5 R) idle level: %s\n", idle ? "HIGH (recessive, ok)" : "LOW");
    if (!idle) say("  !! R stuck low: U5 not powered (check C21/3V3), bus held dominant, or CAN_H/CAN_L shorted on J3..J6\n");

    if (!ui_wait_enter("Set SW3 ON (120R termination). Leave J3..J6 CAN pins open, or on a terminated bus."))
        return R_SKIP;

    Result r = R_PASS;
    /* Step 1: self-reception. NO_ACK mode lets a lone node send without an ACK. The frame goes
     * TX pin -> U5 -> bus -> U5 receiver -> RX pin, so this exercises the whole transceiver path. */
    if (!can_start(TWAI_MODE_NO_ACK)) { say("  !! TWAI driver start failed\n"); return R_FAIL; }
    const int N = 20;
    int ok = 0;
    for (int i = 0; i < N; i++) {
        twai_message_t m = {};
        m.identifier = 0x123; m.data_length_code = 8; m.self = 1;
        for (int b = 0; b < 8; b++) m.data[b] = (uint8_t)(i * 8 + b) ^ 0xA5;
        if (twai_transmit(&m, pdMS_TO_TICKS(50)) != ESP_OK) continue;
        twai_message_t rx;
        if (twai_receive(&rx, pdMS_TO_TICKS(50)) == ESP_OK && rx.identifier == m.identifier &&
            rx.data_length_code == 8 && memcmp(rx.data, m.data, 8) == 0) ok++;
    }
    twai_status_info_t st;
    twai_get_status_info(&st);
    can_stop();
    say("  Self-reception: %d/%d frames echoed, TEC %lu REC %lu, bus errors %lu, state %d\n", ok, N,
        (unsigned long)st.tx_error_counter, (unsigned long)st.rx_error_counter, (unsigned long)st.bus_error_count, (int)st.state);
    if (ok != N || st.bus_error_count) {
        r = R_FAIL;
        say("  Hint: 0 echoed with RX idle HIGH -> CAN_TX path (IO15 -> U5 D) or U5 Rs (R8) / supply.\n"
            "        Partial with bus errors -> termination missing (SW3/R7) or CR1 / CAN_H-CAN_L fault.\n");
    }

    /* Step 2 (optional): ACK from a real node proves CAN_H/CAN_L reach the connectors. */
    Result ext = ui_ask_yn("Is another CAN node (USB-CAN adapter at 500 kbit/s, or a second board) on J5/J6/J3/J4? y = test it");
    if (ext == R_PASS) {
        if (!can_start(TWAI_MODE_NORMAL)) return R_FAIL;
        uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA);
        twai_message_t m = {};
        m.identifier = 0x7E0; m.data_length_code = 6; memcpy(m.data, mac, 6);
        bool acked = false;
        if (twai_transmit(&m, pdMS_TO_TICKS(100)) == ESP_OK) {
            /* Without an ACK the controller retries forever, so success can only mean another node ACKed. */
            uint32_t t1 = millis(), alerts;
            while (!acked && millis() - t1 < 300)
                if (twai_read_alerts(&alerts, pdMS_TO_TICKS(50)) == ESP_OK && (alerts & TWAI_ALERT_TX_SUCCESS)) acked = true;
        }
        say("  Sent ID 0x7E0 (MAC). %s\n", acked ? "ACKed by the other node" : "NOT acknowledged");
        say("  Listening 3 s for frames from the other node...\n");
        uint32_t t0 = millis(); int rxn = 0;
        while (millis() - t0 < 3000) {
            twai_message_t rx;
            if (twai_receive(&rx, pdMS_TO_TICKS(100)) == ESP_OK) {
                if (rxn++ < 10) {
                    say("    rx 0x%03lX [%d]", (unsigned long)rx.identifier, rx.data_length_code);
                    for (int b = 0; b < rx.data_length_code; b++) say(" %02X", rx.data[b]);
                    say("\n");
                }
            }
        }
        can_stop();
        say("  %d frame(s) received\n", rxn);
        if (!acked) r = R_FAIL;
    } else {
        say("  External bus check skipped (connector CAN pins not proven).\n");
    }
    pinMode(PIN_CAN_TX, INPUT_PULLUP);
    NOTE("echo %d/%d%s", ok, N, ext == R_PASS ? " +ext" : "");
    return r;
}

/* ------------------------------------------------------------------ 8. IR LEDs */
static Result t_ir_leds()
{
    say("  Each node fires the real beam (38 kHz, 300/400 us bursts, ~20 mA peak through 180R) for as long as\n"
        "  you need. Look at the LED through a phone camera: the selfie camera usually has no IR-cut filter.\n"
        "  A scope on TP5..TP9 (TX_1..5) shows the gate drive.\n");
    Result agg = R_PASS;
    int bad = 0;
    for (int i = 0; i < PTL_NODES; i++) {
        Result r;
        do {
            if (!beam_on(i)) { say("  !! RMT start failed\n"); return R_FAIL; }
            say("  Node %d: D%d firing (IO%u)\n", i + 1, 7 + i, PIN_TX[i]);
            char q[48]; snprintf(q, sizeof q, "Is D%d glowing (and only D%d)?", 7 + i, 7 + i);
            r = ui_ask_yn(q, true);
        } while (r == R_NOTRUN);
        beam_off();
        if (r == R_FAIL) bad++;
        agg = worst(agg, r);
    }
    pins_idle();
    NOTE(bad ? "%d dark" : "all lit", bad);
    return agg;
}

/* ------------------------------------------------------------------ 9. TSOP loopback */
static void print_counts(const char *tag, const RxCount c[PTL_NODES])
{
    say("    %-8s", tag);
    for (int i = 0; i < PTL_NODES; i++) say("  U%-2d %5lu", 6 + i, (unsigned long)c[i].pulses);
    say("\n");
    ui_event("{\"t\":\"rx\",\"tag\":\"%s\",\"c\":[%lu,%lu,%lu,%lu,%lu]}", tag, (unsigned long)c[0].pulses,
             (unsigned long)c[1].pulses, (unsigned long)c[2].pulses, (unsigned long)c[3].pulses, (unsigned long)c[4].pulses);
}

static Result t_tsop_loopback()
{
    say("  This board's TSOPs (U6..U10) only reach J3, and the ESP32 reads J4. Fit a 5-wire loopback:\n"
        "      J3.1 -> J4.10   J3.2 -> J4.9   J3.3 -> J4.8   J3.4 -> J4.7   J3.5 -> J4.6\n"
        "  Crossed on purpose: J4 is pin-reversed against J3 on rev A. Do NOT use a straight J3->J4 cable:\n"
        "  it puts VIN (24 V) on IO6, and CAN and GND on IO8/IO5/IO4.\n");
    if (!ui_wait_enter("Loopback fitted CROSSED (J3.1-J4.10, J3.2-J4.9, J3.3-J4.8, J3.4-J4.7, J3.5-J4.6), board powered, no IR remote pointing at it")) return R_SKIP;

    rx_begin();
    delay(50);
    uint8_t lv = rx_levels();
    say("    Idle levels (expect all 1): ");
    for (int i = 0; i < PTL_NODES; i++) say("U%d=%d ", 6 + i, (lv >> i) & 1);
    say("\n");

    Result r = R_PASS;
    RxCount c[PTL_NODES];
    rx_clear(); delay(2000); rx_read(c);
    print_counts("quiet", c);
    for (int i = 0; i < PTL_NODES; i++) {
        if (!((lv >> i) & 1)) { say("    !! U%d output low at idle: TSOP stuck, OUT shorted, or loopback wire on GND\n", 6 + i); r = R_FAIL; }
        if (c[i].pulses > 5) { say("    !! U%d sees %lu pulses with no IR source: ambient light / noise / Vs ripple\n", 6 + i, (unsigned long)c[i].pulses); r = worst(r, R_WARN); }
    }

    say("  Now point any IR remote (TV/AC/set-top) at the TSOP row from 20..50 cm and HOLD a button,\n"
        "  sweeping slowly along U6..U10. 10 s, live counts below:\n");
    ui_flush_input();
    rx_clear();
    for (int s = 0; s < 10; s++) { delay(1000); rx_read(c); char t[8]; snprintf(t, sizeof t, "%2ds", s + 1); print_counts(t, c); }
    rx_end();
    int dead = 0;
    for (int i = 0; i < PTL_NODES; i++) {
        if (c[i].pulses < 10) {
            dead++;
            say("    !! U%d: %lu pulses. TSOP dead/unpowered (R%d, C%d), R%d open, or loopback wire\n", 6 + i,
                (unsigned long)c[i].pulses, 25 + 2 * i, 22 + i, 24 + 2 * i);
        }
    }
    if (dead) r = R_FAIL;
    NOTE(dead ? "%d silent" : "all respond", dead);
    pins_idle();
    return r;
}

/* ------------------------------------------------------------------ 10. pair matrix */
static Result t_pair_matrix()
{
    say("  End-to-end beam test, as in the rack. Needs a second assembled rail (board B, any firmware, powered).\n"
        "  - Put B's TSOP edge facing this board's LED edge, nodes aligned, 10..45 cm apart.\n"
        "  - Wire B's J3 to THIS board's J4 crossed: J3.n -> J4.(11-n) for n = 1..5, plus B J3.10 -> J4.1 (GND).\n"
        "    (A fully reversed 10-way cable J3.n -> J4.(11-n) is also correct for CAN/VIN/GND.)\n"
        "  Each node fires alone; every TSOP is counted. Row = node firing, column = TSOP on board B.\n");
    if (!ui_wait_enter("Board B facing this LED row, B J3.n wired to this J4.(11-n), never straight. Ready?")) return R_SKIP;

    rx_begin();
    const uint32_t win_ms = 350;
    const uint32_t expected = win_ms * 1000 / IR_PERIOD_US;
    uint32_t hit[PTL_NODES + 1][PTL_NODES];
    for (int row = 0; row <= PTL_NODES; row++) {
        if (row == 0) beam_off(); else beam_on(row - 1);
        delay(40);                              /* TSOP AGC settle */
        rx_clear();
        delay(win_ms);
        RxCount c[PTL_NODES]; rx_read(c);
        for (int i = 0; i < PTL_NODES; i++) hit[row][i] = c[i].good * 100 / expected;
    }
    beam_off();
    rx_end();

    say("\n    hit %%      B-U6  B-U7  B-U8  B-U9 B-U10\n");
    Result r = R_PASS;
    for (int row = 0; row <= PTL_NODES; row++) {
        if (row == 0) say("    dark   "); else say("    node %d ", row);
        for (int i = 0; i < PTL_NODES; i++) say(" %5lu", (unsigned long)hit[row][i]);
        say("\n");
        for (int i = 0; i < PTL_NODES; i++) {
            if (row == 0 && hit[0][i] > 2) { say("      !! TSOP %d active with every LED off\n", i + 1); r = worst(r, R_WARN); }
            if (row > 0 && i == row - 1 && hit[row][i] < 90) { say("      !! node %d beam only %lu%% on its own TSOP\n", row, (unsigned long)hit[row][i]); r = R_FAIL; }
        }
    }
    {
        char js[400]; size_t n = snprintf(js, sizeof js, "{\"t\":\"matrix\",\"rows\":[");
        for (int row = 0; row <= PTL_NODES; row++)
            n += snprintf(js + n, sizeof js - n, "%s[%lu,%lu,%lu,%lu,%lu]", row ? "," : "", (unsigned long)hit[row][0],
                          (unsigned long)hit[row][1], (unsigned long)hit[row][2], (unsigned long)hit[row][3], (unsigned long)hit[row][4]);
        snprintf(js + n, sizeof js - n, "]}");
        ui_event("%s", js);
    }
    say("    Off-diagonal = crosstalk at this distance/alignment (informational; shrouds and slots handle it).\n");
    pins_idle();
    return r;
}

/* ------------------------------------------------------------------ console */
static void summary()
{
    uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA);
    line();
    say("  PTL-RAIL rev A self-test summary  (%s, MAC %02X:%02X:%02X:%02X:%02X:%02X)\n", FW_VERSION,
        mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    line();
    Result all = R_PASS;
    for (size_t i = 0; i < N_TESTS; i++) {
        say("  %-3s %-45s %s  %s\n", TESTS[i].id, TESTS[i].name, result_str(s_res[i]), s_note[i]);
        if (s_res[i] == R_FAIL || s_res[i] == R_WARN) all = worst(all, s_res[i]);
    }
    line();
    say("  BOARD: %s\n", all == R_FAIL ? "FAIL" : all == R_WARN ? "PASS with warnings" : "PASS (skipped tests not counted)");
    /* One machine-readable line for a test log */
    say("CSV,%02X%02X%02X%02X%02X%02X,%s", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], FW_VERSION);
    for (size_t i = 0; i < N_TESTS; i++) say(",%s", result_str(s_res[i]));
    say("\n");
    line();
    {
        char csv[160]; size_t n = snprintf(csv, sizeof csv, "CSV,%02X%02X%02X%02X%02X%02X,%s", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], FW_VERSION);
        for (size_t i = 0; i < N_TESTS; i++) n += snprintf(csv + n, sizeof csv - n, ",%s", result_str(s_res[i]));
        ui_event("{\"t\":\"summary\",\"board\":\"%s\",\"csv\":\"%s\"}", all == R_FAIL ? "FAIL" : all == R_WARN ? "WARN" : "PASS", csv);
    }
    ws_fill(all == R_FAIL ? 40 : 0, all == R_FAIL ? 0 : 40, 0);
    ws_show();
}

static void run(size_t i)
{
    s_cur = (int)i;
    line();
    say("[%s] %s\n", TESTS[i].id, TESTS[i].name);
    ui_event("{\"t\":\"start\",\"id\":\"%s\"}", TESTS[i].id);
    s_note[i][0] = 0;
    s_res[i] = TESTS[i].fn();
    say("[%s] -> %s\n", TESTS[i].id, result_str(s_res[i]));
    ui_event("{\"t\":\"result\",\"id\":\"%s\",\"res\":\"%s\",\"note\":\"%s\"}", TESTS[i].id, result_str(s_res[i]), jstr(s_note[i]));
    pins_idle();
}

static void menu()
{
    line();
    say("  PTL-RAIL rev A hardware self-test  " FW_VERSION "\n");
    line();
    for (size_t i = 0; i < N_TESTS; i++) say("  %-3s %-45s [%s]\n", TESTS[i].id, TESTS[i].name, result_str(s_res[i]));
    say("  a   run all tests in order          s   summary\n"
        "  f N fire node N beam continuously   x   stop beam\n"
        "  m   monitor TSOP inputs (J4)        h   this menu\n"
        "  At any y/n prompt: y = pass, n = fail, s = skip.\n");
}

/* Web test station handshake: switch to JSON lines and describe the board and the test list. */
static void hello()
{
    g_json = true;
    uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char js[1024];
    size_t n = snprintf(js, sizeof js, "{\"t\":\"hello\",\"fw\":\"%s\",\"board\":\"PTL-RAIL rev A\",\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"tests\":[",
                        FW_VERSION, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    for (size_t i = 0; i < N_TESTS; i++)
        n += snprintf(js + n, sizeof js - n, "%s{\"id\":\"%s\",\"name\":\"%s\",\"op\":%d}", i ? "," : "",
                      TESTS[i].id, jstr(TESTS[i].name), TESTS[i].needs_operator ? 1 : 0);
    snprintf(js + n, sizeof js - n, "]}");
    ui_event("%s", js);
}

static void monitor_rx()
{
    say("  TSOP inputs IO4..IO8 (from J4), pulses per 500 ms. Any key stops.\n");
    rx_begin();
    ui_flush_input();
    while (!ui_key_pressed()) {
        RxCount c[PTL_NODES];
        rx_clear(); delay(500); rx_read(c);
        uint8_t lv = rx_levels();
        say("    ");
        for (int i = 0; i < PTL_NODES; i++)
            say("RX%d lvl %d pulses %4lu good %4lu | ", i + 1, (lv >> i) & 1, (unsigned long)c[i].pulses, (unsigned long)c[i].good);
        say("beam %d\n", beam_node() + 1);
    }
    rx_end();
}

void setup()
{
    pins_idle();                        /* LEDs off before anything else */
    Serial.begin(115200);
    uint32_t t0 = millis();
    while (!Serial && millis() - t0 < 4000) delay(10);
    delay(200);
    ws_begin(); ws_fill(0, 0, 20); ws_show();   /* dim blue = self-test firmware alive */
    menu();
}

void loop()
{
    char b[24];
    if (!g_json) say("\n> ");
    if (ui_read_line(b, sizeof b, 0) < 0) return;
    if (!g_json) say("\n");
    char c = (char)tolower(b[0]);
    if (!strcmp(b, "@json")) {
        hello();
    } else if (!strcmp(b, "@text")) {
        g_json = false; menu();
    } else if (!strcmp(b, "@reset")) {
        for (size_t i = 0; i < N_TESTS; i++) { s_res[i] = R_NOTRUN; s_note[i][0] = 0; }
        ui_event("{\"t\":\"reset\"}");
    } else if (c == 'a') {
        for (size_t i = 0; i < N_TESTS; i++) run(i);
        summary();
    } else if (c == 's') {
        summary();
    } else if (c == 'h' || c == '?') {
        if (g_json) hello(); else menu();
    } else if (c == 'f') {
        int n = atoi(b + 1);
        if (n >= 1 && n <= PTL_NODES && beam_on(n - 1)) say("  node %d beam ON (IO%u). 'x' stops.\n", n, PIN_TX[n - 1]);
        else say("  usage: f 1..5\n");
    } else if (c == 'x') {
        beam_off(); pins_idle(); say("  beam off\n");
    } else if (c == 'm') {
        monitor_rx();
    } else {
        int n = atoi(b);
        if (n >= 1 && n <= (int)N_TESTS) run(n - 1);
        else if (g_json) ui_event("{\"t\":\"err\",\"m\":\"unknown command %s\"}", jstr(b));
        else menu();
    }
}
