/* P3 CAN link (TWAI, 500 kbit/s, SN65HVD230). Runs on core 0 only.
 *
 *   ID          dir            data
 *   0x080       master -> all  SYNC  [0..1] frame count, [2..3] age us (time since the master's frame start)
 *   0x100+pos   det -> master  EVENT [0] bin, [1] type (EvType), [2] mask, [3] seq, [4..5] duration ms
 *   0x200       master -> all  LIGHT [0] bin, [1] pattern, [2..3] hold ms (0 = until changed), [4] round
 *   0x700+pos   all            HB    [0] pos, [1] flags, [2] fault mask, [3] blocked mask,
 *                                    [4..5] loop max (0.1 us), [6] fw version
 */
#pragma once
#include <stdint.h>

#define CAN_ID_SYNC   0x080
#define CAN_ID_EVENT  0x100
#define CAN_ID_LIGHT  0x200
#define CAN_ID_HB     0x700

struct CanMsg { uint32_t id; uint8_t len; uint8_t d[8]; uint32_t rx_us; };

bool can_begin(bool sync_slave);   /* sync_slave: SYNC frames update g_sh.sync_ref_us from the RX task */
bool can_send(uint32_t id, const uint8_t *d, uint8_t len);
bool can_poll(CanMsg &m);          /* non-blocking, from loop() */
void can_service();                /* bus-off recovery; call ~1 Hz */
void can_sync_master_start();      /* periodic SYNC from esp_timer (P3B master) */
uint32_t can_tx_fail();
