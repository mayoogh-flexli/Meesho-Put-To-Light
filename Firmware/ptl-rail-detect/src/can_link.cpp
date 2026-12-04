#include <Arduino.h>
#include "can_link.h"
#include "board.h"
#include "params.h"
#include "hw.h"
#include "driver/twai.h"
#include "esp_timer.h"

static QueueHandle_t s_q;
static bool s_sync_slave;
static uint32_t s_tx_fail;

/* High-priority RX task on core 0: wakes from the TWAI ISR, stamps the arrival time, handles SYNC at once. */
static void can_rx_task(void *)
{
    twai_message_t m;
    for (;;) {
        if (twai_receive(&m, portMAX_DELAY) != ESP_OK) { vTaskDelay(10); continue; }
        uint32_t now = (uint32_t)esp_timer_get_time();
        if (m.extd || m.rtr) continue;
        if (m.identifier == CAN_ID_SYNC && m.data_length_code >= 4) {
            if (s_sync_slave) {
                uint32_t age = m.data[2] | (m.data[3] << 8);
                st(g_sh.sync_ref_us, now - age - SYNC_LAT_US);
                st(g_sh.sync_seq, ld(g_sh.sync_seq) + 1);
            }
            continue;
        }
        CanMsg c;
        c.id = m.identifier; c.len = m.data_length_code > 8 ? 8 : m.data_length_code;
        memcpy(c.d, m.data, c.len); c.rx_us = now;
        xQueueSend(s_q, &c, 0);
    }
}

bool can_begin(bool sync_slave)
{
    s_sync_slave = sync_slave;
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT((gpio_num_t)PIN_CAN_TX, (gpio_num_t)PIN_CAN_RX, TWAI_MODE_NORMAL);
    g.tx_queue_len = 16;
    g.rx_queue_len = 32;
    g.intr_flags = ESP_INTR_FLAG_LEVEL1;       /* allocated on the calling core = core 0 */
#if CAN_KBPS == 1000
    twai_timing_config_t t = TWAI_TIMING_CONFIG_1MBITS();
#elif CAN_KBPS == 250
    twai_timing_config_t t = TWAI_TIMING_CONFIG_250KBITS();
#else
    twai_timing_config_t t = TWAI_TIMING_CONFIG_500KBITS();
#endif
    twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    if (twai_driver_install(&g, &t, &f) != ESP_OK) return false;
    if (twai_start() != ESP_OK) return false;
    s_q = xQueueCreate(32, sizeof(CanMsg));
    xTaskCreatePinnedToCore(can_rx_task, "can_rx", 3072, nullptr, configMAX_PRIORITIES - 3, nullptr, 0);
    return true;
}

bool can_send(uint32_t id, const uint8_t *d, uint8_t len)
{
    twai_message_t m = {};
    m.identifier = id;
    m.data_length_code = len;
    memcpy(m.data, d, len);
    if (twai_transmit(&m, 0) != ESP_OK) { s_tx_fail++; return false; }
    return true;
}

bool can_poll(CanMsg &m) { return s_q && xQueueReceive(s_q, &m, 0) == pdTRUE; }

uint32_t can_tx_fail() { return s_tx_fail; }

void can_service()
{
    twai_status_info_t s;
    if (twai_get_status_info(&s) != ESP_OK) return;
    if (s.state == TWAI_STATE_BUS_OFF) twai_initiate_recovery();
    else if (s.state == TWAI_STATE_STOPPED) twai_start();
}

/* ---------- SYNC master ---------- */
static uint16_t s_sync_cnt;
static void sync_cb(void *)
{
    uint32_t age = (uint32_t)esp_timer_get_time() - ld(g_sh.frame_us);
    if (age > 0xFFFF) return;
    uint8_t d[4] = {(uint8_t)s_sync_cnt, (uint8_t)(s_sync_cnt >> 8), (uint8_t)age, (uint8_t)(age >> 8)};
    s_sync_cnt++;
    can_send(CAN_ID_SYNC, d, 4);
}

void can_sync_master_start()
{
    esp_timer_create_args_t a = {};
    a.callback = sync_cb;
    a.name = "sync";
    esp_timer_handle_t h;
    esp_timer_create(&a, &h);
    esp_timer_start_periodic(h, (uint64_t)S_FRAME_US * SYNC_EVERY_FRAMES);
}
