#include "hw.h"
#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"
#include "driver/gpio.h"
#include "soc/gpio_reg.h"
#include "soc/soc_caps.h"

/* ================= WS2812B ================= */
static rmt_channel_handle_t s_ws_ch;
static rmt_encoder_handle_t s_ws_enc;
static uint8_t s_ws_grb[STATUS_LED_COUNT * 3];

bool ws_begin()
{
    if (s_ws_ch) return true;
    rmt_tx_channel_config_t c = {};
    c.gpio_num = (gpio_num_t)PIN_STATUS_LED;
    c.clk_src = RMT_CLK_SRC_DEFAULT;
    c.resolution_hz = 10000000;                 /* 0.1 us ticks */
    c.mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL;
    c.trans_queue_depth = 2;
    if (rmt_new_tx_channel(&c, &s_ws_ch) != ESP_OK) { s_ws_ch = nullptr; return false; }

    rmt_bytes_encoder_config_t e = {};
    e.bit0.level0 = 1; e.bit0.duration0 = 4;    /* T0H 0.4 us */
    e.bit0.level1 = 0; e.bit0.duration1 = 8;    /* T0L 0.8 us */
    e.bit1.level0 = 1; e.bit1.duration0 = 8;    /* T1H 0.8 us */
    e.bit1.level1 = 0; e.bit1.duration1 = 4;    /* T1L 0.4 us */
    e.flags.msb_first = 1;
    if (rmt_new_bytes_encoder(&e, &s_ws_enc) != ESP_OK) {
        rmt_del_channel(s_ws_ch); s_ws_ch = nullptr; return false;
    }
    rmt_enable(s_ws_ch);
    return true;
}

void ws_end()
{
    if (!s_ws_ch) return;
    rmt_disable(s_ws_ch);
    rmt_del_channel(s_ws_ch);
    rmt_del_encoder(s_ws_enc);
    s_ws_ch = nullptr; s_ws_enc = nullptr;
    gpio_reset_pin((gpio_num_t)PIN_STATUS_LED);
}

void ws_set(uint8_t i, uint8_t r, uint8_t g, uint8_t b)
{
    if (i >= STATUS_LED_COUNT) return;
    s_ws_grb[i * 3 + 0] = g; s_ws_grb[i * 3 + 1] = r; s_ws_grb[i * 3 + 2] = b;
}

void ws_fill(uint8_t r, uint8_t g, uint8_t b)
{
    for (uint8_t i = 0; i < STATUS_LED_COUNT; i++) ws_set(i, r, g, b);
}

void ws_show()
{
    if (!s_ws_ch && !ws_begin()) return;
    rmt_transmit_config_t t = {};
    rmt_transmit(s_ws_ch, s_ws_enc, s_ws_grb, sizeof s_ws_grb, &t);
    rmt_tx_wait_all_done(s_ws_ch, 50);
    delayMicroseconds(300);                     /* > 280 us reset/latch */
}

/* ================= IR beam ================= */
static rmt_channel_handle_t s_ir_ch;
static rmt_encoder_handle_t s_ir_enc;
static rmt_symbol_word_t    s_ir_sym;
static int s_beam_node = -1;

void beam_off()
{
    if (!s_ir_ch) return;
    rmt_disable(s_ir_ch);                       /* aborts the endless loop, line returns to idle low */
    rmt_del_channel(s_ir_ch);
    rmt_del_encoder(s_ir_enc);
    s_ir_ch = nullptr; s_ir_enc = nullptr;
    gpio_num_t p = (gpio_num_t)PIN_TX[s_beam_node];
    gpio_reset_pin(p);
    gpio_set_direction(p, GPIO_MODE_OUTPUT);
    gpio_set_level(p, 0);
    s_beam_node = -1;
}

bool beam_on(uint8_t node, uint8_t duty_pct)
{
    if (node >= PTL_NODES) return false;
    beam_off();

    rmt_tx_channel_config_t c = {};
    c.gpio_num = (gpio_num_t)PIN_TX[node];
    c.clk_src = RMT_CLK_SRC_DEFAULT;
    c.resolution_hz = 1000000;                  /* 1 us ticks */
    c.mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL;
    c.trans_queue_depth = 1;
    if (rmt_new_tx_channel(&c, &s_ir_ch) != ESP_OK) { s_ir_ch = nullptr; return false; }

    rmt_copy_encoder_config_t ec = {};
    rmt_new_copy_encoder(&ec, &s_ir_enc);

    rmt_carrier_config_t cc = {};
    cc.frequency_hz = IR_CARRIER_HZ;
    cc.duty_cycle = duty_pct / 100.0f;
    cc.flags.polarity_active_low = false;
    rmt_apply_carrier(s_ir_ch, &cc);
    rmt_enable(s_ir_ch);

    s_ir_sym.level0 = 1; s_ir_sym.duration0 = IR_BURST_US;
    s_ir_sym.level1 = 0; s_ir_sym.duration1 = IR_GAP_US;
    rmt_transmit_config_t tc = {};
    tc.loop_count = -1;                         /* hardware repeats forever, zero CPU */
    tc.flags.eot_level = 0;
    s_beam_node = node;
    if (rmt_transmit(s_ir_ch, s_ir_enc, &s_ir_sym, sizeof s_ir_sym, &tc) != ESP_OK) {
        beam_off();
        return false;
    }
    return true;
}

int beam_node() { return s_beam_node; }

/* ================= TSOP pulse counters ================= */
struct RxIsr {
    uint8_t pin;
    uint32_t t_fall;            /* all fields guarded by s_rx_mux */
    bool low;
    uint32_t pulses, good, w_min, w_max;
};
static DRAM_ATTR RxIsr s_rx[PTL_NODES];
static bool s_rx_on;
static portMUX_TYPE s_rx_mux = portMUX_INITIALIZER_UNLOCKED;

static void IRAM_ATTR rx_isr(void *arg)
{
    RxIsr *r = (RxIsr *)arg;
    uint32_t now = (uint32_t)esp_timer_get_time();
    bool lvl = (REG_READ(GPIO_IN_REG) >> r->pin) & 1;
    portENTER_CRITICAL_ISR(&s_rx_mux);
    if (!lvl) {
        if (!r->low) { r->t_fall = now; r->low = true; }
    } else if (r->low) {
        uint32_t w = now - r->t_fall;
        r->low = false;
        r->pulses++;
        if (w >= IR_W_MIN_US && w <= IR_W_MAX_US) r->good++;
        if (w < r->w_min) r->w_min = w;
        if (w > r->w_max) r->w_max = w;
    }
    portEXIT_CRITICAL_ISR(&s_rx_mux);
}

void rx_clear()
{
    for (int i = 0; i < PTL_NODES; i++) {
        portENTER_CRITICAL(&s_rx_mux);
        s_rx[i].pulses = 0; s_rx[i].good = 0; s_rx[i].w_min = UINT32_MAX; s_rx[i].w_max = 0;
        portEXIT_CRITICAL(&s_rx_mux);
    }
}

void rx_begin()
{
    if (s_rx_on) { rx_clear(); return; }
    for (int i = 0; i < PTL_NODES; i++) {
        static_assert(sizeof(PIN_RX) == PTL_NODES, "");
        s_rx[i].pin = PIN_RX[i];
        s_rx[i].low = false;
        pinMode(PIN_RX[i], INPUT_PULLUP);
    }
    rx_clear();
    for (int i = 0; i < PTL_NODES; i++)
        attachInterruptArg(digitalPinToInterrupt(PIN_RX[i]), rx_isr, &s_rx[i], CHANGE);
    s_rx_on = true;
}

void rx_end()
{
    if (!s_rx_on) return;
    for (int i = 0; i < PTL_NODES; i++) detachInterrupt(digitalPinToInterrupt(PIN_RX[i]));
    s_rx_on = false;
}

void rx_read(RxCount out[PTL_NODES])
{
    for (int i = 0; i < PTL_NODES; i++) {
        portENTER_CRITICAL(&s_rx_mux);
        out[i].pulses = s_rx[i].pulses; out[i].good = s_rx[i].good;
        out[i].w_min = s_rx[i].w_min;   out[i].w_max = s_rx[i].w_max;
        portEXIT_CRITICAL(&s_rx_mux);
    }
}

uint8_t rx_levels()
{
    uint32_t in = REG_READ(GPIO_IN_REG);
    uint8_t m = 0;
    for (int i = 0; i < PTL_NODES; i++) if ((in >> PIN_RX[i]) & 1) m |= 1 << i;
    return m;
}

void pins_idle()
{
    beam_off();
    for (int i = 0; i < PTL_NODES; i++) {
        gpio_reset_pin((gpio_num_t)PIN_TX[i]);
        pinMode(PIN_TX[i], OUTPUT);
        digitalWrite(PIN_TX[i], LOW);
        if (!s_rx_on) pinMode(PIN_RX[i], INPUT_PULLUP);
    }
    pinMode(PIN_ACK_BTN, INPUT);        /* R34 10k external pull-up */
    pinMode(PIN_BOOT_BTN, INPUT_PULLUP);
    for (uint8_t p : PIN_NC_NEIGHBOURS) gpio_reset_pin((gpio_num_t)p);
}
