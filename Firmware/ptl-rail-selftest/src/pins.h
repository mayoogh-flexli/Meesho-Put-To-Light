/* PTL-RAIL rev A pin map — taken from the KiCad schematic (esp32.kicad_sch, can.kicad_sch), 5 Nov 2026.
 * Module: ESP32-S3-WROOM-1-N8 (U3).
 */
#pragma once
#include <Arduino.h>

#define PTL_NODES 5

/* TX: IO -> R9/R12/R15/R18/R21 100R -> AO3400A gate (Q1..Q5), 100k pull-down (R10..R22).
 * LED D7..D11 (IR333C) + 180R from +5V, ~20 mA peak. */
static const uint8_t PIN_TX[PTL_NODES]   = {9, 10, 11, 12, 13};

/* RX: IO4..IO8 <- J4 (TSOP outputs of the board above). J4 order is REVERSED vs J3:
 *   J4.10 -> IO4 (TSOP_OUT_1_ESP) ... J4.6 -> IO8 (TSOP_OUT_5_ESP), J4.5 CAN_H, J4.4 CAN_L, J4.3 VIN, J4.1/2 GND.
 * No external pull-up on these nets in rev A, so firmware enables the internal pull-up. */
static const uint8_t PIN_RX[PTL_NODES]   = {4, 5, 6, 7, 8};

/* This board's own TSOPs (U6..U10) go only to J3.1..J3.5 (TSOP_OUT_1..5), not to the ESP32. */

#define PIN_CAN_TX     15   /* -> U5 SN65HVD230 D  */
#define PIN_CAN_RX     16   /* <- U5 SN65HVD230 R  */
#define PIN_STATUS_LED 18   /* WS2812B chain D4 -> D5 -> D6 DIN (3.3 V data into 5 V parts) */
#define PIN_ACK_BTN    14   /* SW4 to GND, R34 10k pull-up, C27 100nF */
#define PIN_BOOT_BTN    0   /* SW2 to GND (strapping pin, readable after boot) */
#define STATUS_LED_COUNT 3

/* Unconnected pins next to used ones on the module — included in the short test. */
static const uint8_t PIN_NC_NEIGHBOURS[] = {17, 21};

/* Beam timing: TSOP38238 limits (burst >= 10 cyc, gap >= 12 cyc, <= 1700 bursts/s). Same as fov-test-v2. */
#define IR_CARRIER_HZ   38000UL
#define IR_BURST_US     300U
#define IR_GAP_US       400U
#define IR_PERIOD_US    (IR_BURST_US + IR_GAP_US)
#define IR_W_MIN_US     120U    /* valid TSOP low pulse = burst +/- 132 us, plus margin */
#define IR_W_MAX_US     550U
