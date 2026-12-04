/* Hardware side of the detector: TX setup, fast IO, and the core-1 hot loop. */
#include <Arduino.h>
#include "board.h"
#include "params.h"
#define PTL_HOT inline __attribute__((always_inline))   /* all engine code inlines into the IRAM hot_task */
#include "hw.h"
#include "esp_cpu.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rmt_tx.h"
#include "driver/dedic_gpio.h"
#include "hal/dedic_gpio_cpu_ll.h"
#include "soc/gpio_reg.h"
#include "soc/gpio_sig_map.h"
#include "soc/soc_caps.h"

#ifndef PTL_USE_DEDIC
#define PTL_USE_DEDIC 1           /* 0: read GPIO_IN_REG over the bus instead of the CPU's dedicated GPIO port */
#endif

Shared    g_sh;
EventRing g_ring;

static inline volatile uint32_t *func_out_sel(int pin)
{
    return (volatile uint32_t *)(GPIO_FUNC0_OUT_SEL_CFG_REG + 4 * pin);
}

/* Pre-computed GPIO matrix words: TX pin connected to the carrier, or to its plain GPIO output (held low). */
static DRAM_ATTR uint32_t s_sel_on, s_sel_off;

void IRAM_ATTR HwS3::gate(uint32_t m)
{
    *func_out_sel(9)  = (m & 0x01) ? s_sel_on : s_sel_off;
    *func_out_sel(10) = (m & 0x02) ? s_sel_on : s_sel_off;
    *func_out_sel(11) = (m & 0x04) ? s_sel_on : s_sel_off;
    *func_out_sel(12) = (m & 0x08) ? s_sel_on : s_sel_off;
    *func_out_sel(13) = (m & 0x10) ? s_sel_on : s_sel_off;
}

uint32_t IRAM_ATTR HwS3::us() { return (uint32_t)esp_timer_get_time(); }

static void tx_pins_gpio_low()
{
    gpio_config_t c = {};
    for (int i = 0; i < 5; i++) c.pin_bit_mask |= 1ULL << PIN_TX[i];
    c.mode = GPIO_MODE_OUTPUT;
    gpio_config(&c);
    REG_WRITE(GPIO_OUT_W1TC_REG, TX_MASK_GPIO);
    s_sel_off = SIG_GPIO_OUT_IDX | GPIO_FUNC0_OEN_SEL;    /* GPIO_OUT bit (low), OE from GPIO_ENABLE */
}

void tx_all_off()
{
    tx_pins_gpio_low();
    for (int i = 0; i < 5; i++) *func_out_sel(PIN_TX[i]) = s_sel_off;
}

/* ---------- continuous: one RMT channel, endless loop of {300 us carrier, 400 us idle} ---------- */
static rmt_channel_handle_t s_rmt;
static rmt_encoder_handle_t s_rmt_enc;
static rmt_symbol_word_t    s_sym;

void tx_begin_continuous()
{
    tx_pins_gpio_low();
    rmt_tx_channel_config_t c = {};
    c.gpio_num = (gpio_num_t)PIN_TX[0];
    c.clk_src = RMT_CLK_SRC_DEFAULT;
    c.resolution_hz = 1000000;
    c.mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL;
    c.trans_queue_depth = 1;
    ESP_ERROR_CHECK(rmt_new_tx_channel(&c, &s_rmt));
    rmt_copy_encoder_config_t ec = {};
    ESP_ERROR_CHECK(rmt_new_copy_encoder(&ec, &s_rmt_enc));
    rmt_carrier_config_t cc = {};
    cc.frequency_hz = IR_CARRIER_HZ;
    cc.duty_cycle = IR_DUTY_PCT / 100.0f;
    ESP_ERROR_CHECK(rmt_apply_carrier(s_rmt, &cc));
    ESP_ERROR_CHECK(rmt_enable(s_rmt));
    s_sym.level0 = 1; s_sym.duration0 = C_BURST_US;
    s_sym.level1 = 0; s_sym.duration1 = C_GAP_US;
    rmt_transmit_config_t tc = {};
    tc.loop_count = -1;                                    /* hardware repeats forever, zero CPU */
    ESP_ERROR_CHECK(rmt_transmit(s_rmt, s_rmt_enc, &s_sym, sizeof s_sym, &tc));

    /* The RMT driver routed its signal to IO9. Route the same signal to IO10..13 so all five LEDs fire together. */
    uint32_t sig = (*func_out_sel(PIN_TX[0]) & 0x1FF) | GPIO_FUNC0_OEN_SEL;
    for (int i = 1; i < 5; i++) *func_out_sel(PIN_TX[i]) = sig;
    REG_WRITE(GPIO_ENABLE_W1TS_REG, TX_MASK_GPIO);
}

/* ---------- sequential: LEDC 38 kHz 50 % runs freely; gate() connects it to one pin at a time ---------- */
void tx_begin_sequential()
{
    tx_pins_gpio_low();
    ledc_timer_config_t t = {};
    t.speed_mode = LEDC_LOW_SPEED_MODE;
    t.duty_resolution = LEDC_TIMER_10_BIT;
    t.timer_num = LEDC_TIMER_0;
    t.freq_hz = IR_CARRIER_HZ;
    t.clk_cfg = LEDC_AUTO_CLK;
    ESP_ERROR_CHECK(ledc_timer_config(&t));
    ledc_channel_config_t ch = {};
    ch.gpio_num = PIN_TX[0];
    ch.speed_mode = LEDC_LOW_SPEED_MODE;
    ch.channel = LEDC_CHANNEL_0;
    ch.timer_sel = LEDC_TIMER_0;
    ch.duty = (1u << 10) * IR_DUTY_PCT / 100;
    ESP_ERROR_CHECK(ledc_channel_config(&ch));
    s_sel_on = LEDC_LS_SIG_OUT0_IDX | GPIO_FUNC0_OEN_SEL;
    REG_WRITE(GPIO_ENABLE_W1TS_REG, TX_MASK_GPIO);
    HwS3::gate(0);                                         /* undo the LEDC routing to IO9: all dark */
}

void rx_begin()
{
    gpio_config_t c = {};
    for (int i = 0; i < 5; i++) c.pin_bit_mask |= 1ULL << PIN_RX[i];
    c.mode = GPIO_MODE_INPUT;
    c.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&c);
}

/* ---------- core-1 hot loop ---------- */
static Engine<HwS3> s_eng;

static void IRAM_ATTR hot_task(void *)
{
#if PTL_USE_DEDIC
    /* The bundle belongs to the CPU that creates it, so it is created here, on core 1. */
    static int gpios[5] = {PIN_RX[0], PIN_RX[1], PIN_RX[2], PIN_RX[3], PIN_RX[4]};
    dedic_gpio_bundle_config_t bc = {};
    bc.gpio_array = gpios;
    bc.array_size = 5;
    bc.flags.in_en = 1;
    dedic_gpio_bundle_handle_t b;
    ESP_ERROR_CHECK(dedic_gpio_new_bundle(&bc, &b));
    uint32_t off = 0;
    dedic_gpio_get_in_offset(b, &off);
    for (int i = 0; i < 5; i++) gpio_pullup_en((gpio_num_t)PIN_RX[i]);
#define READ_IN() ((dedic_gpio_cpu_ll_read_in() >> off) & ALL_MASK)
#else
#define READ_IN() ((REG_READ(GPIO_IN_REG) >> RX_SHIFT) & ALL_MASK)
#endif
    uint32_t prev = esp_cpu_get_cycle_count();
    s_eng.begin(prev);
    uint32_t max = 0, n = 0, t_srv = prev;
    for (;;) {
        uint32_t now = esp_cpu_get_cycle_count();
        uint32_t in = READ_IN();
#if PTL_FIRING_SEQ
        s_eng.step_seq(now, in);
#else
        s_eng.step_cont(now, in);
#endif
        uint32_t dt = now - prev; prev = now;
        if (dt > max) max = dt;
        n++;
        if ((now - t_srv) > (1u << 20)) {                  /* every ~4.4 ms: publish loop stats, read commands */
            t_srv = now;
            if (ld(g_sh.cmd) & CMD_RESET_STATS) max = 0;
            st(g_sh.loop_max, max);
            st(g_sh.passes, n);
            s_eng.service();
        }
    }
}

void hot_start(const EngineCfg &cfg)
{
    s_eng.sh = &g_sh;
    s_eng.ring = &g_ring;
    s_eng.cfg = cfg;
    disableCore1WDT();                                     /* the hot task never yields */
    xTaskCreatePinnedToCore(hot_task, "detect", 4096, nullptr, configMAX_PRIORITIES - 2, nullptr, 1);
}
