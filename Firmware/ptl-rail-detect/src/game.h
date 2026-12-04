/* P3 put-to-light game, runs on the master (position 0, top board). Core 0 only.
 * Two bins: A between positions 0 and 1, B between 1 and 2. The light for bin b is D4..D6 on position b+1. */
#pragma once
#include <stdint.h>

#define NBIN 2
enum Light : uint8_t { L_OFF = 0, L_BLUE = 1, L_GREEN = 2, L_RED_FLICKER = 3, L_AMBER = 4 };

/* Which board detects bin b, and which board's D4..D6 is bin b's light. */
static inline int det_pos(int bin) {
#if PTL_FIRING_SEQ
    return bin + 1;      /* P3B: the board below reads the TSOPs above it over the stack cable */
#else
    return bin;          /* P3A: the board above reads its own TSOPs over its J3->J4 loopback */
#endif
}
static inline int light_pos(int bin) { return bin + 1; }

void game_begin();
void game_board_seen(int pos, uint8_t fault, uint32_t now_ms);   /* heartbeat or any frame from that board */
void game_event(int bin, uint8_t type, uint8_t mask, uint32_t now_ms);
void game_tick(uint32_t now_ms);                                  /* sends LIGHT frames on change and every 1 s */
void game_next_round(uint32_t now_ms);                            /* SW4 on the master */
void game_render(uint32_t now_ms);                                /* master's own D4..D6: bin A, bin B, game */
