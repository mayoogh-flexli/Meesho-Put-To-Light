/* PTL-RAIL rev A pins (as-built schematic, 5 Nov 2026). */
#pragma once
#include <stdint.h>

static const uint8_t PIN_TX[5] = {9, 10, 11, 12, 13};   /* -> 100R -> AO3400A, 100k pull-down, IR333C + 180R from 5 V */
static const uint8_t PIN_RX[5] = {4, 5, 6, 7, 8};       /* <- J4.10..J4.6, no external pull-up (internal used) */
#define RX_SHIFT     4                                    /* RX bits are GPIO_IN[8:4] */
#define TX_MASK_GPIO (0x1Fu << 9)
#define PIN_CAN_TX   15                                   /* SN65HVD230 D */
#define PIN_CAN_RX   16                                   /* SN65HVD230 R */
#define PIN_WS2812   18                                   /* D4 -> D5 -> D6 */
#define PIN_SW4      14                                   /* to GND, 10k pull-up */
#define NLED         3
