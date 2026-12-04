#include <Arduino.h>
#include "game.h"
#include "params.h"
#include "can_link.h"
#include "leds.h"
#include "esp_random.h"
#include "det_core.h"

enum GState : uint8_t { G_WAIT, G_PLAY, G_GOOD };

static GState   s_state = G_WAIT;
static int      s_target = -1, s_last = -1, s_streak = 0;
static uint8_t  s_round;
static uint32_t s_good_until, s_red_until[NBIN], s_resend_at;
static uint32_t s_seen_ms[3];
static bool     s_seen_ever[3];
static uint8_t  s_fault[3];
static uint8_t  s_sent[NBIN] = {0xFF, 0xFF};

static bool alive(int pos, uint32_t now)
{
    if (pos == 0) return true;                               /* the master itself */
    return s_seen_ever[pos] && (now - s_seen_ms[pos]) < HB_TIMEOUT_MS;
}

/* A bin is playable when its detector and its light are online and not every beam is faulted. */
static bool usable(int b, uint32_t now)
{
    return alive(det_pos(b), now) && alive(light_pos(b), now) && s_fault[det_pos(b)] != ALL_MASK;
}

void game_begin() { s_state = G_WAIT; }

void game_board_seen(int pos, uint8_t fault, uint32_t now)
{
    if (pos < 0 || pos > 2) return;
    s_seen_ms[pos] = now; s_seen_ever[pos] = true; s_fault[pos] = fault;
}

void game_next_round(uint32_t now)
{
    int cand[NBIN], n = 0;
    for (int b = 0; b < NBIN; b++) if (usable(b, now)) cand[n++] = b;
    if (!n) { s_state = G_WAIT; s_target = -1; return; }
    int t = cand[esp_random() % n];
    if (n > 1 && t == s_last && s_streak >= 2) t = cand[(esp_random() % (n - 1) + 1 + t) % n];  /* never 3 in a row */
    s_streak = (t == s_last) ? s_streak + 1 : 1;
    s_last = t; s_target = t; s_round++;
    s_state = G_PLAY;
}

void game_event(int bin, uint8_t type, uint8_t, uint32_t now)
{
    if (bin < 0 || bin >= NBIN || type != EV_START) return;
    if (s_state != G_PLAY) return;                           /* ignore drops while showing green */
    if (bin == s_target) { s_state = G_GOOD; s_good_until = now + G_GREEN_MS; }
    else s_red_until[bin] = now + G_RED_MS;                  /* wrong bin: red flicker there, target stays blue */
}

static uint8_t want(int b, uint32_t now)
{
    if (b == s_target && s_state == G_GOOD) return L_GREEN;
    if (b == s_target && s_state == G_PLAY) return L_BLUE;
    if ((int32_t)(s_red_until[b] - now) > 0) return L_RED_FLICKER;
    if (alive(det_pos(b), now) && s_fault[det_pos(b)] == ALL_MASK) return L_AMBER;
    return L_OFF;
}

void game_tick(uint32_t now)
{
    if (s_state == G_GOOD && (int32_t)(now - s_good_until) >= 0) game_next_round(now);
    if (s_state == G_WAIT || (s_target >= 0 && !usable(s_target, now))) {
        if (s_state != G_GOOD) game_next_round(now);
    }
    bool resend = (int32_t)(now - s_resend_at) >= 0;
    if (resend) s_resend_at = now + G_RESEND_MS;
    for (int b = 0; b < NBIN; b++) {
        uint8_t w = want(b, now);
        if (w != s_sent[b] || resend) {
            uint8_t d[5] = {(uint8_t)b, w, 0, 0, s_round};
            if (can_send(CAN_ID_LIGHT, d, 5)) s_sent[b] = w;
        }
    }
}

void game_render(uint32_t now)
{
    for (int b = 0; b < NBIN; b++) {
        Rgb c = C_RED;                                       /* detector or light board offline */
        if (usable(b, now)) c = s_fault[det_pos(b)] ? C_AMBER : C_GREEN;
        else if (alive(det_pos(b), now) && alive(light_pos(b), now)) c = C_AMBER;
        leds_set(b, c, UI_BRIGHT);
    }
    Rgb g = s_state == G_PLAY ? C_BLUE : s_state == G_GOOD ? C_GREEN : C_WHITE;
    leds_set(2, g, s_state == G_WAIT ? ((now / 500) & 1 ? UI_BRIGHT : 0) : UI_BRIGHT);
}
