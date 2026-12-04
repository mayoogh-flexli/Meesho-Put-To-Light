/* PTL-RAIL detection test: all timing parameters in one place.
 * Every value can be overridden from platformio.ini with -DNAME=value.
 * Units are in the name (_US microseconds, _MS milliseconds). */
#pragma once

#define NCH       5          /* beams per bin (TX IO9..13 -> RX IO4..8) */
#define ALL_MASK  0x1Fu

/* ---- IR burst (TSOP38238: burst >= 10 cycles, gap >= 12 cycles, <= 1700 bursts/s) ---- */
#ifndef IR_CARRIER_HZ
#define IR_CARRIER_HZ   38000
#endif
#ifndef IR_DUTY_PCT
#define IR_DUTY_PCT     50
#endif

/* ---- Continuous firing (P1, P3A): all 5 LEDs burst together, 300 us on / 400 us off ---- */
#ifndef C_BURST_US
#define C_BURST_US      300
#endif
#ifndef C_GAP_US
#define C_GAP_US        400
#endif
#define C_PERIOD_US     (C_BURST_US + C_GAP_US)
#ifndef C_WMIN_US
#define C_WMIN_US       120      /* valid TSOP low pulse width */
#endif
#ifndef C_WMAX_US
#define C_WMAX_US       550
#endif
#ifndef C_PTOL_US
#define C_PTOL_US       150      /* start-to-start = period +/- this */
#endif
#ifndef C_LOST_US
#define C_LOST_US       2250     /* no good burst for this long -> beam blocked (about 3 periods) */
#endif
#ifndef C_RESTORE_N
#define C_RESTORE_N     8        /* consecutive good bursts to call the beam clear again */
#endif

/* ---- Sequential firing (P2, P3B): one slot per LED plus a dark slot ---- */
#ifndef S_SLOT_US
#define S_SLOT_US       700
#endif
#ifndef S_BURST_US
#define S_BURST_US      300
#endif
#ifndef S_WSTART_US
#define S_WSTART_US     200      /* sample window, from slot start */
#endif
#ifndef S_WEND_US
#define S_WEND_US       400
#endif
#ifndef S_SEEN_PCT
#define S_SEEN_PCT      70       /* % of window samples low -> beam seen in this slot */
#endif
#ifndef S_MISS_N
#define S_MISS_N        1        /* missed frames -> blocked */
#endif
#ifndef S_RESTORE_N
#define S_RESTORE_N     3        /* seen frames -> clear */
#endif
#ifndef S_INTERLEAVED
#define S_INTERLEAVED   0        /* 1: slots {dark, LED1+3+5, LED2+4}, 2.1 ms frame, no crosstalk separation */
#endif
#if S_INTERLEAVED
#define S_NSLOT         3
#else
#define S_NSLOT         (NCH + 1)
#endif
#define S_FRAME_US      (S_NSLOT * S_SLOT_US)

/* ---- Beam fault and bin event ---- */
#ifndef T_FAULT_US
#define T_FAULT_US      1000000  /* blocked longer than this -> beam fault, left out of events */
#endif
#ifndef T_HOLDOFF_US
#define T_HOLDOFF_US    100000   /* no new event within this time after the last one ended */
#endif
#ifndef T_CLEAR_US
#define T_CLEAR_US      30000    /* all beams clear this long -> event ends */
#endif

/* ---- P1/P2 local light ---- */
#ifndef UI_BLUE_MIN_MS
#define UI_BLUE_MIN_MS  250      /* blue stays at least this long so a fast parcel is visible */
#endif
#ifndef UI_BRIGHT
#define UI_BRIGHT       40       /* 0..255 WS2812 level for steady colours */
#endif

/* ---- P3 game and CAN ---- */
#ifndef CAN_KBPS
#define CAN_KBPS        500
#endif
#ifndef G_GREEN_MS
#define G_GREEN_MS      1500
#endif
#ifndef G_RED_MS
#define G_RED_MS        2000
#endif
#ifndef G_FLICKER_MS
#define G_FLICKER_MS    100      /* red on/off half period: 5 Hz */
#endif
#ifndef G_RESEND_MS
#define G_RESEND_MS     1000
#endif
#ifndef HB_MS
#define HB_MS           1000
#endif
#ifndef HB_TIMEOUT_MS
#define HB_TIMEOUT_MS   3000
#endif
#ifndef SYNC_EVERY_FRAMES
#define SYNC_EVERY_FRAMES 4
#endif
#ifndef SYNC_CLAMP_US
#define SYNC_CLAMP_US   100      /* max frame-length correction per frame */
#endif
#ifndef SYNC_LAT_US
#define SYNC_LAT_US     190      /* SOF->RX of a 4-byte frame at 500 kbit/s plus driver; same on every slave */
#endif
