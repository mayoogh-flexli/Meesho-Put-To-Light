#pragma once
#include <stdint.h>
#include "det_core.h"

struct HwS3 {
    static constexpr uint32_t TPU = 240;     /* CPU cycles per us at 240 MHz */
    static void gate(uint32_t txmask);       /* sequential: IRAM, ~5 register writes */
    static uint32_t us();
};

extern Shared    g_sh;
extern EventRing g_ring;

void tx_begin_continuous();      /* RMT burst/gap loop with carrier, mirrored to IO9..13 */
void tx_begin_sequential();      /* LEDC 38 kHz always running, gated per pin by the GPIO matrix */
void tx_all_off();
void rx_begin();                 /* RX pins input + pull-up */
void hot_start(const EngineCfg &cfg);   /* creates the core-1 task; call from core 0 */
