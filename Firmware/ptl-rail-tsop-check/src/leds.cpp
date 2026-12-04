#include <Arduino.h>
#include "leds.h"
#include "board.h"
#include "driver/rmt_tx.h"
#include "soc/soc_caps.h"

static rmt_channel_handle_t s_ch;
static rmt_encoder_handle_t s_enc;
static uint8_t s_grb[NLED * 3], s_sent[NLED * 3];
static bool s_dirty = true;

void leds_begin()
{
    rmt_tx_channel_config_t c = {};
    c.gpio_num = (gpio_num_t)PIN_WS2812;
    c.clk_src = RMT_CLK_SRC_DEFAULT;
    c.resolution_hz = 10000000;                 /* 0.1 us */
    c.mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL;
    c.trans_queue_depth = 2;
    ESP_ERROR_CHECK(rmt_new_tx_channel(&c, &s_ch));
    rmt_bytes_encoder_config_t e = {};
    e.bit0.level0 = 1; e.bit0.duration0 = 4; e.bit0.level1 = 0; e.bit0.duration1 = 8;
    e.bit1.level0 = 1; e.bit1.duration0 = 8; e.bit1.level1 = 0; e.bit1.duration1 = 4;
    e.flags.msb_first = 1;
    ESP_ERROR_CHECK(rmt_new_bytes_encoder(&e, &s_enc));
    ESP_ERROR_CHECK(rmt_enable(s_ch));
    leds_fill(C_OFF);
    leds_show();
}

void leds_set(int i, Rgb c, uint8_t level)
{
    if (i < 0 || i >= NLED) return;
    uint8_t *p = &s_grb[i * 3];
    p[0] = (uint16_t)c.g * level / 255; p[1] = (uint16_t)c.r * level / 255; p[2] = (uint16_t)c.b * level / 255;
}

void leds_fill(Rgb c, uint8_t level)
{
    for (int i = 0; i < NLED; i++) leds_set(i, c, level);
}

void leds_show()
{
    if (!s_dirty && memcmp(s_grb, s_sent, sizeof s_grb) == 0) return;
    s_dirty = false;
    memcpy(s_sent, s_grb, sizeof s_grb);
    rmt_transmit_config_t t = {};
    rmt_transmit(s_ch, s_enc, s_sent, sizeof s_sent, &t);   /* async; >280 us latch gap is guaranteed by the 20 ms UI tick */
}
