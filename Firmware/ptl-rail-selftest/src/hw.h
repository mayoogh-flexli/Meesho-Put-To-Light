/* Low-level drivers used by the tests: WS2812 chain, IR beam (RMT 38 kHz bursts), TSOP pulse counters. */
#pragma once
#include <Arduino.h>
#include "pins.h"

/* ---- WS2812B status chain (D4..D6) ---- */
bool ws_begin();
void ws_end();
void ws_set(uint8_t idx, uint8_t r, uint8_t g, uint8_t b);
void ws_fill(uint8_t r, uint8_t g, uint8_t b);
void ws_show();

/* ---- IR beam: endless 300 us burst / 400 us gap stream at 38 kHz on one TX node ---- */
bool beam_on(uint8_t node, uint8_t duty_pct = 50);   /* node 0..4; replaces any running beam */
void beam_off();
int  beam_node();                                     /* -1 if off */

/* ---- TSOP inputs IO4..IO8: edge ISR counts low pulses (TSOP output is low during a burst) ---- */
struct RxCount {
    uint32_t pulses;    /* all completed low pulses */
    uint32_t good;      /* low pulses IR_W_MIN_US..IR_W_MAX_US wide (a beam burst) */
    uint32_t w_min, w_max;
};
void rx_begin();                    /* internal pull-ups on, ISRs attached */
void rx_end();
void rx_clear();
void rx_read(RxCount out[PTL_NODES]);
uint8_t rx_levels();                /* bit i = current level of RX node i */

/* Puts every test pin back to its safe idle state (TX low, RX pulled up, others reset). */
void pins_idle();
