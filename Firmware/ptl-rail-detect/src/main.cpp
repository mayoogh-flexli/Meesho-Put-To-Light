/* PTL-RAIL rev A parcel-detection test firmware.
 *
 *   PTL_PROGRAM 1  continuous firing, each board reads its own TSOPs (J3->J4 loopback), no CAN
 *   PTL_PROGRAM 2  sequential firing, each board reads the TSOPs of the board above (stack cable), no CAN
 *   PTL_PROGRAM 3  two-bin put-to-light game over CAN; PTL_FIRING_SEQ picks P3A (0) or P3B (1)
 *
 * Core 1 runs only the detection loop (hw.cpp). Everything here runs on core 0: LEDs, button, CAN, game,
 * optional 1 Hz stats print (PTL_STATS=1). No Serial output at all in the default build.
 */
#include <Arduino.h>
#include <Preferences.h>
#include "board.h"
#include "params.h"
#include "hw.h"
#include "leds.h"
#include "soc/gpio_reg.h"
#include "driver/gpio.h"
#if PTL_PROGRAM == 3
#include "can_link.h"
#include "game.h"
#endif

#ifndef PTL_PROGRAM
#define PTL_PROGRAM 1
#endif
#ifndef PTL_FIRING_SEQ
#define PTL_FIRING_SEQ 0
#endif
#ifndef PTL_STATS
#define PTL_STATS 0
#endif
#define FW_VER 1

/* ================= SW4 ================= */
struct Button {
    bool down = false, long_fired = false;
    uint32_t t_edge = 0, t_down = 0;
    bool tap = false, hold = false;            /* one-shot flags, cleared by the reader */
};
static Button s_btn;

static inline bool sw4_pressed() { return !((REG_READ(GPIO_IN_REG) >> PIN_SW4) & 1); }

static void button_update(uint32_t now)
{
    bool p = sw4_pressed();
    if (p != s_btn.down && now - s_btn.t_edge >= 30) {
        s_btn.t_edge = now;
        s_btn.down = p;
        if (p) { s_btn.t_down = now; s_btn.long_fired = false; }
        else if (!s_btn.long_fired) s_btn.tap = true;
    }
    if (s_btn.down && !s_btn.long_fired && now - s_btn.t_down >= 1500) { s_btn.long_fired = true; s_btn.hold = true; }
}

/* ================= loop health ================= */
static uint32_t s_pass_rate;      /* passes per second, measured each second */
static uint32_t avg_pass_ns() { return s_pass_rate ? 1000000000u / s_pass_rate : 0; }

/* ================= P1 / P2 local light ================= */
static bool     s_ev_on;
static uint32_t s_ev_min_until, s_ev_count;
static int      s_map_step = -1;   /* SW4 beam map: -1 off, 0 white intro, 1..5 beams, 6 loop health */
static uint32_t s_map_t;

static void local_event(const Event &e, uint32_t now)
{
    if (e.type == EV_START) { s_ev_on = true; s_ev_min_until = now + UI_BLUE_MIN_MS; s_ev_count++; }
    else if (e.type == EV_END) s_ev_on = false;
}

static Rgb beam_colour(int i)
{
    uint32_t b = 1u << i;
    if (ld(g_sh.fault) & b) return C_RED;
    if ((ld(g_sh.blocked) & b) || !(ld(g_sh.armed) & b)) return C_AMBER;
    return C_GREEN;
}

static void local_render(uint32_t now)
{
    if (s_map_step >= 0) {
        static const uint16_t on_ms[7] = {300, 400, 400, 400, 400, 400, 600};
        uint32_t dt = now - s_map_t;
        if (dt >= on_ms[s_map_step] + 150u) {
            s_map_t = now; dt = 0;
            if (++s_map_step > 6) s_map_step = -1;
        }
        if (s_map_step >= 0) {
            Rgb c = C_OFF;
            if (dt < on_ms[s_map_step]) {
                if (s_map_step == 0) c = C_WHITE;
                else if (s_map_step <= 5) c = beam_colour(s_map_step - 1);
                else { uint32_t ns = avg_pass_ns(); c = ns && ns < 1000 ? C_GREEN : ns && ns < 2000 ? C_AMBER : C_RED; }
            }
            leds_fill(c, 120);
            return;
        }
    }
    uint32_t f = ld(g_sh.fault);
    if (s_ev_on || (int32_t)(s_ev_min_until - now) > 0) leds_fill(C_BLUE, 200);
    else if (f == ALL_MASK) leds_fill(C_RED, UI_BRIGHT);
    else if (f) leds_fill(C_AMBER, UI_BRIGHT);
    else if (ld(g_sh.armed) != ALL_MASK) leds_fill(C_AMBER, (now / 250) & 1 ? UI_BRIGHT : 0);   /* waiting for light */
    else leds_fill(C_GREEN, UI_BRIGHT);
}

/* ================= P3 ================= */
#if PTL_PROGRAM == 3
static uint8_t  s_pos;                         /* 0 = top = master, 1 = middle, 2 = bottom */
static uint8_t  s_light = L_OFF;               /* this board's bin light, set by the master */
static uint32_t s_master_seen, s_boot_ms;
static int      s_my_bin = -1;                 /* bin this board detects, -1 if none */

/* Hold SW4 at power-up (or no position saved yet): tap = next position, hold 1.5 s = save. */
static void role_setup()
{
    Preferences p;
    p.begin("ptl", false);
    int pos = p.getUChar("pos", 0xFF);
    bool setup = pos > 2;
    uint32_t t0 = millis();
    while (millis() - t0 < 300) if (sw4_pressed()) setup = true;
    if (setup) {
        if (pos > 2) pos = 0;
        while (sw4_pressed()) { leds_fill(C_WHITE, 60); leds_show(); delay(20); }   /* wait for release */
        s_btn = Button();
        for (;;) {
            uint32_t now = millis();
            button_update(now);
            if (s_btn.tap) { s_btn.tap = false; pos = (pos + 1) % 3; }
            if (s_btn.hold) break;
            for (int i = 0; i < NLED; i++) leds_set(i, i == pos ? C_CYAN : C_OFF, 150);
            leds_show();
            delay(10);
        }
        p.putUChar("pos", pos);
        for (int k = 0; k < 3; k++) { leds_fill(C_WHITE, 150); leds_show(); delay(120); leds_fill(C_OFF); leds_show(); delay(120); }
        s_btn = Button();
    }
    p.end();
    s_pos = pos;
}

static void p3_send_hb()
{
    uint32_t lm = ld(g_sh.loop_max) * 10 / HwS3::TPU;    /* 0.1 us units */
    if (lm > 0xFFFF) lm = 0xFFFF;
    uint8_t flags = (s_my_bin >= 0 ? 1 : 0) | (PTL_FIRING_SEQ ? 2 : 0);
    uint8_t d[7] = {s_pos, flags, (uint8_t)ld(g_sh.fault), (uint8_t)ld(g_sh.blocked), (uint8_t)lm, (uint8_t)(lm >> 8), FW_VER};
    can_send(CAN_ID_HB + s_pos, d, 7);
}

static void p3_event(const Event &e, uint32_t now)
{
    if (s_my_bin < 0) return;
    if (s_pos == 0) { game_event(s_my_bin, e.type, e.mask, now); return; }
    uint32_t ms = e.dur_us / 1000; if (ms > 0xFFFF) ms = 0xFFFF;
    uint8_t d[6] = {(uint8_t)s_my_bin, e.type, e.mask, (uint8_t)e.seq, (uint8_t)ms, (uint8_t)(ms >> 8)};
    can_send(CAN_ID_EVENT + s_pos, d, 6);
}

static void p3_can_rx(uint32_t now)
{
    CanMsg m;
    while (can_poll(m)) {
        if (m.id >= CAN_ID_HB && m.id < CAN_ID_HB + 3 && m.len >= 4) {
            int pos = m.id - CAN_ID_HB;
            if (pos == 0) s_master_seen = now;
            if (s_pos == 0) game_board_seen(pos, m.d[2], now);
        } else if (m.id == CAN_ID_LIGHT && m.len >= 2) {
            s_master_seen = now;
            if (light_pos(m.d[0]) == s_pos) s_light = m.d[1];
        } else if (s_pos == 0 && m.id >= CAN_ID_EVENT && m.id < CAN_ID_EVENT + 3 && m.len >= 3) {
            game_event(m.d[0], m.d[1], m.d[2], now);
        }
    }
}

static void p3_render(uint32_t now)
{
    if (now - s_boot_ms < 1500) {                        /* show position: D4 = top, D5 = middle, D6 = bottom */
        for (int i = 0; i < NLED; i++) leds_set(i, i == s_pos ? C_CYAN : C_OFF, 120);
        return;
    }
    if (s_pos == 0) { game_render(now); return; }
    if (now - s_master_seen > HB_TIMEOUT_MS) {           /* no master on the bus */
        leds_fill(C_MAGENTA, (now / 500) & 1 ? 30 : 0);
        return;
    }
    switch (s_light) {
    case L_BLUE:        leds_fill(C_BLUE, 200); break;
    case L_GREEN:       leds_fill(C_GREEN, 200); break;
    case L_RED_FLICKER: leds_fill(C_RED, (now / G_FLICKER_MS) & 1 ? 200 : 0); break;
    case L_AMBER:       leds_fill(C_AMBER, UI_BRIGHT); break;
    default:            leds_fill(C_OFF); break;
    }
}
#endif

/* ================= stats (PTL_STATS=1 only) ================= */
#if PTL_STATS
static void print_stats(uint32_t now)
{
    uint32_t lm = ld(g_sh.loop_max);
    Serial.printf("t=%lus loop avg %lu ns max %lu.%lu us | blk %02lX flt %02lX arm %02lX | events %lu drop %lu",
                  (unsigned long)(now / 1000), (unsigned long)avg_pass_ns(), (unsigned long)(lm / 240),
                  (unsigned long)(lm % 240 * 10 / 240), (unsigned long)ld(g_sh.blocked), (unsigned long)ld(g_sh.fault),
                  (unsigned long)ld(g_sh.armed), (unsigned long)ld(g_sh.events), (unsigned long)ld(g_sh.ring_drop));
#if PTL_FIRING_SEQ
    Serial.printf(" | frames %lu interf %lu stalls %lu\n  seen/slot", (unsigned long)ld(g_sh.frames),
                  (unsigned long)ld(g_sh.interf), (unsigned long)ld(g_sh.stalls));
    for (int s = 0; s < S_NSLOT; s++) {
        Serial.printf(" s%d[", s);
        for (int r = 0; r < NCH; r++) Serial.printf(r ? " %lu" : "%lu", (unsigned long)ld(g_sh.xt[s][r]));
        Serial.print("]");
    }
    Serial.print("\n  low first..last us");
    for (int r = 0; r < NCH; r++) {
        uint32_t f = ld(g_sh.cal_first[r]);
        if (f == 0xFFFFFFFFu) Serial.printf(" b%d[-]", r + 1);
        else Serial.printf(" b%d[%lu..%lu]", r + 1, (unsigned long)(f / 240), (unsigned long)(ld(g_sh.cal_last[r]) / 240));
    }
#if PTL_PROGRAM == 3
    Serial.printf("\n  sync err %ld us", (long)(int32_t)ld(g_sh.sync_err));
#endif
#else
    Serial.print("\n  good/bad width us");
    for (int r = 0; r < NCH; r++) {
        uint32_t w0 = ld(g_sh.wmin[r]);
        Serial.printf(" b%d[%lu/%lu %lu..%lu]", r + 1, (unsigned long)ld(g_sh.good[r]), (unsigned long)ld(g_sh.bad[r]),
                      (unsigned long)(w0 == 0xFFFFFFFFu ? 0 : w0 / 240), (unsigned long)(ld(g_sh.wmax[r]) / 240));
    }
#endif
#if PTL_PROGRAM == 3
    Serial.printf("\n  pos %u bin %d light %u can_tx_fail %lu", s_pos, s_my_bin, s_light, (unsigned long)can_tx_fail());
#endif
    Serial.println();
}
#endif

/* ================= setup / loop (core 0) ================= */
void setup()
{
#if PTL_STATS
    Serial.begin(115200);
#endif
    gpio_config_t b = {};
    b.pin_bit_mask = 1ULL << PIN_SW4;
    b.mode = GPIO_MODE_INPUT;                 /* R34 10k external pull-up */
    gpio_config(&b);
    leds_begin();

    EngineCfg cfg;
    cfg.seq = PTL_FIRING_SEQ;
#if PTL_PROGRAM == 3
    role_setup();
    s_boot_ms = millis();
#if PTL_FIRING_SEQ
    /* P3B: pos0 has nobody above it to light, so it only keeps the frame clock and sends SYNC. */
    cfg.tx_en = s_pos != 0;
    cfg.det_en = s_pos != 0;
    cfg.clock_master = s_pos == 0;
    cfg.sync_slave = s_pos != 0;
    cfg.sync_off_us = s_pos == 2 ? S_FRAME_US / 2 : 0;
    s_my_bin = s_pos ? s_pos - 1 : -1;
#else
    /* P3A: pos0 and pos1 read their own TSOPs (bins A and B), pos1 and pos2 fire up into them. */
    cfg.tx_en = s_pos != 0;
    cfg.det_en = s_pos != 2;
    s_my_bin = s_pos < 2 ? s_pos : -1;
#endif
#endif

    rx_begin();
    if (!cfg.tx_en) tx_all_off();
    else if (PTL_FIRING_SEQ) tx_begin_sequential();
    else tx_begin_continuous();

#if PTL_PROGRAM == 3
    can_begin(cfg.sync_slave);
    if (cfg.clock_master) can_sync_master_start();
    if (s_pos == 0) game_begin();
#endif
    hot_start(cfg);
}

void loop()
{
    static uint32_t t_ui, t_sec, t_hb, prev_passes;
    uint32_t now = millis();

    button_update(now);
    Event e;
    while (g_ring.pop(e)) {
#if PTL_PROGRAM == 3
        p3_event(e, now);
#else
        local_event(e, now);
#endif
    }

#if PTL_PROGRAM == 3
    p3_can_rx(now);
    if (s_btn.tap) { s_btn.tap = false; if (s_pos == 0) game_next_round(now); }
    s_btn.hold = false;
    if (s_pos == 0) {
        if (s_my_bin >= 0) game_board_seen(0, (uint8_t)ld(g_sh.fault), now);   /* P3A: master detects bin A itself */
        game_tick(now);
    }
    if (now - t_hb >= HB_MS) { t_hb = now; p3_send_hb(); can_service(); }
#else
    if (s_btn.tap) { s_btn.tap = false; s_map_step = 0; s_map_t = now; }
    s_btn.hold = false;
    (void)t_hb;
#endif

    if (now - t_ui >= 20) {
        t_ui = now;
#if PTL_PROGRAM == 3
        p3_render(now);
#else
        local_render(now);
#endif
        leds_show();
    }

    if (now - t_sec >= 1000) {
        uint32_t p = ld(g_sh.passes);
        s_pass_rate = (uint32_t)((uint64_t)(p - prev_passes) * 1000 / (now - t_sec));
        prev_passes = p;
        t_sec = now;
#if PTL_STATS
        print_stats(now);
#endif
        st(g_sh.cmd, CMD_RESET_STATS);
    }
    vTaskDelay(1);
}
