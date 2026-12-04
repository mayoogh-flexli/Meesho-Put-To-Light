/* PTL-RAIL detection engine. Portable: no ESP-IDF calls, so the same code runs in the host test.
 *
 * Hw must provide:
 *   static constexpr uint32_t TPU;          ticks per microsecond of the `now` argument (240 on the S3)
 *   static void     gate(uint32_t txmask);  sequential mode: carrier on for LEDs in txmask, others low
 *   static uint32_t us();                   free-running microseconds (only read once per frame)
 *
 * Input word `in`: bit i = level of RX channel i (1 = high = no IR, 0 = TSOP sees the carrier).
 * Everything here runs on core 1. It never blocks; it only writes to Shared and pushes to the ring.
 */
#pragma once
#include <stdint.h>
#include <atomic>
#include "params.h"
#include "ring.h"

#ifndef PTL_HOT
#define PTL_HOT                 /* always_inline on the target, so it lands in the IRAM hot task */
#endif

enum EvType : uint8_t { EV_START = 1, EV_END = 2, EV_FAULT = 3, EV_FAULT_CLEAR = 4 };

struct Event {
    uint8_t  type;
    uint8_t  mask;      /* START/END: beams blocked during the event; FAULT*: fault mask after the change */
    uint16_t seq;
    uint32_t t_start;   /* ticks */
    uint32_t dur_us;    /* END only */
};

typedef Ring<Event, 32> EventRing;

static inline uint32_t ld(const std::atomic<uint32_t> &a) { return a.load(std::memory_order_relaxed); }
static inline void st(std::atomic<uint32_t> &a, uint32_t v) { a.store(v, std::memory_order_relaxed); }

/* Written by core 1, read by core 0 (except cmd / sync_* which go the other way). */
struct Shared {
    std::atomic<uint32_t> blocked, fault, armed;     /* beam masks */
    std::atomic<uint32_t> loop_max;                  /* ticks, max pass time since last CMD_RESET */
    std::atomic<uint32_t> passes;                    /* cumulative loop passes */
    std::atomic<uint32_t> events, ring_drop;
    /* continuous */
    std::atomic<uint32_t> good[NCH], bad[NCH], wmin[NCH], wmax[NCH];     /* widths in ticks */
    /* sequential */
    std::atomic<uint32_t> frames, interf, stalls;
    std::atomic<uint32_t> xt[S_NSLOT][NCH];          /* slot x rx "seen" counts: crosstalk matrix */
    std::atomic<uint32_t> cal_first[NCH], cal_last[NCH];   /* ticks from slot start, min first-low / max last-low */
    std::atomic<uint32_t> frame_us;                  /* master clock: us() at the last frame start */
    std::atomic<uint32_t> sync_ref_us, sync_seq;     /* slave: master frame start estimate, written by core 0 */
    std::atomic<uint32_t> sync_err;                  /* last phase error, us, as int32 */
    std::atomic<uint32_t> cmd;                       /* core 0 -> core 1 */
};
enum : uint32_t { CMD_RESET_STATS = 1 };

struct EngineCfg {
    bool seq = false;           /* sequential firing (step_seq) instead of continuous (step_cont) */
    bool tx_en = true;          /* drive the LEDs (sequential gating) */
    bool det_en = true;         /* evaluate beams and push events */
    bool clock_master = false;  /* publish frame start for SYNC */
    bool sync_slave = false;    /* follow sync_ref_us */
    uint32_t sync_off_us = 0;   /* this board's frame offset from the master */
};

template <class Hw>
class Engine {
public:
    static constexpr uint32_t T(uint32_t us) { return us * Hw::TPU; }

    Shared *sh = nullptr;
    EventRing *ring = nullptr;
    EngineCfg cfg;

    void begin(uint32_t now)
    {
        blocked = ALL_MASK; fault = 0; armed = 0; active = 0;
        for (int i = 0; i < NCH; i++) {
            ChC &c = cc[i];
            c.t_fall = c.t_prev = c.t_good = now; c.t_block = now; c.run = 0; c.low = 0;
            cs[i].miss = S_MISS_N; cs[i].ok = 0;
        }
        prev_in = ALL_MASK; rr = 0;
        ev_on = false; ev_mask = 0; t_ev_end = now - T(T_HOLDOFF_US); seq = 0;
        /* sequential */
#if S_INTERLEAVED
        slots[0] = {0, 0}; slots[1] = {0x15, 0x15}; slots[2] = {0x0A, 0x0A};
#else
        slots[0] = {0, 0};
        for (int i = 0; i < NCH; i++) slots[i + 1] = {(uint8_t)(1u << i), (uint8_t)(1u << i)};
#endif
        slot = 0; t_slot = now; slot_len = T(S_SLOT_US); tx_on = false;
        frame_seen = 0; interf = 0; frame_ok = true; adj = 0;
        slot_reset();
        reset_stats();
        publish_masks();
    }

    /* ================= continuous ================= */
    PTL_HOT void step_cont(uint32_t now, uint32_t in)
    {
        if (!cfg.det_en) return;            /* emit-only board: the RMT fires by itself */
        uint32_t ch = (in ^ prev_in) & ALL_MASK;
        if (ch) {
            prev_in = in;
            for (int i = 0; i < NCH; i++)
                if (ch & (1u << i)) cont_edge(i, now, (in >> i) & 1);
        }
        cont_check(rr, now);
        if (++rr == NCH) { rr = 0; bin_update(now); }
    }

    /* ================= sequential ================= */
    PTL_HOT void step_seq(uint32_t now, uint32_t in)
    {
        uint32_t dt = now - t_slot;
        if (tx_on && dt >= T(S_BURST_US)) { Hw::gate(0); tx_on = false; }
        if (dt >= T(S_WSTART_US) && dt < T(S_WEND_US)) {
            ns++;
            uint32_t lo = ~in;
            nl[0] += lo & 1; nl[1] += (lo >> 1) & 1; nl[2] += (lo >> 2) & 1;
            nl[3] += (lo >> 3) & 1; nl[4] += (lo >> 4) & 1;
        }
        if (!(in & cal_bit) && cal_bit) {
            if (cal_f == NONE) cal_f = dt;
            cal_l = dt;
        }
        if (dt >= slot_len) slot_end(now);
    }

    uint32_t blocked_mask() const { return blocked; }

private:
    static constexpr uint32_t NONE = 0xFFFFFFFFu;

    struct ChC { uint32_t t_fall, t_prev, t_good, t_block; uint8_t run, low; };
    struct ChS { uint8_t miss, ok; };
    struct Slot { uint8_t tx, rx; };

    ChC cc[NCH];
    ChS cs[NCH];
    uint32_t prev_in, blocked, fault, armed, active;
    uint8_t rr;

    bool ev_on; uint8_t ev_mask; uint16_t seq;
    uint32_t t_ev_start, t_ev_act, t_ev_end;

    Slot slots[S_NSLOT];
    uint8_t slot; bool tx_on, frame_ok;
    uint32_t t_slot, slot_len, t_frame;
    int32_t adj;
    uint32_t ns, nl[NCH], cal_bit, cal_ch, cal_f, cal_l;
    uint8_t frame_seen, interf;

    PTL_HOT void publish_masks()
    {
        active = blocked & ~fault & armed;
        st(sh->blocked, blocked); st(sh->fault, fault); st(sh->armed, armed);
    }

    PTL_HOT void push(uint8_t type, uint8_t mask, uint32_t t0, uint32_t dur_us)
    {
        Event e; e.type = type; e.mask = mask; e.seq = seq++; e.t_start = t0; e.dur_us = dur_us;
        if (!ring->push(e)) st(sh->ring_drop, ld(sh->ring_drop) + 1);
        st(sh->events, ld(sh->events) + 1);
    }

    PTL_HOT void reset_stats()
    {
        for (int i = 0; i < NCH; i++) {
            st(sh->good[i], 0); st(sh->bad[i], 0); st(sh->wmin[i], NONE); st(sh->wmax[i], 0);
            st(sh->cal_first[i], NONE); st(sh->cal_last[i], 0);
            for (int s = 0; s < S_NSLOT; s++) st(sh->xt[s][i], 0);
        }
        st(sh->frames, 0); st(sh->interf, 0); st(sh->stalls, 0);
    }

public:
    /* called by the hot loop now and then (not every pass) */
    PTL_HOT void service()
    {
        if (ld(sh->cmd) & CMD_RESET_STATS) { reset_stats(); st(sh->cmd, 0); }
    }

private:
    /* ---------- beam state changes (shared by both modes) ---------- */
    PTL_HOT void beam_block(int i, uint32_t now)
    {
        blocked |= 1u << i; cc[i].t_block = now;
        publish_masks();
    }
    PTL_HOT void beam_clear(int i)
    {
        uint32_t b = 1u << i;
        blocked &= ~b; armed |= b;
        if (fault & b) { fault &= ~b; publish_masks(); if (cfg.det_en) push(EV_FAULT_CLEAR, fault, 0, 0); return; }
        publish_masks();
    }
    PTL_HOT void beam_fault_check(int i, uint32_t now)
    {
        uint32_t b = 1u << i;
        if ((blocked & b) && !(fault & b) && (now - cc[i].t_block) > T(T_FAULT_US)) {
            fault |= b;          /* latched until the beam is clear again, so cycle-counter wrap can't clear it */
            publish_masks();
            if (cfg.det_en) push(EV_FAULT, fault, 0, 0);
        }
    }

    /* ---------- continuous ---------- */
    PTL_HOT void cont_edge(int i, uint32_t now, uint32_t high)
    {
        ChC &c = cc[i];
        if (!high) { c.t_fall = now; c.low = 1; return; }
        if (!c.low) return;
        c.low = 0;
        uint32_t w = now - c.t_fall;
        if (w >= T(C_WMIN_US) && w <= T(C_WMAX_US)) {
            uint32_t p = c.t_fall - c.t_prev;
            c.t_prev = c.t_fall; c.t_good = now;
            if (p >= T(C_PERIOD_US - C_PTOL_US) && p <= T(C_PERIOD_US + C_PTOL_US)) {
                if (c.run < 255) c.run++;
            } else c.run = 1;
            st(sh->good[i], ld(sh->good[i]) + 1);
            if (w < ld(sh->wmin[i])) st(sh->wmin[i], w);
            if (w > ld(sh->wmax[i])) st(sh->wmax[i], w);
            if ((blocked >> i) & 1 && c.run >= C_RESTORE_N) beam_clear(i);
        } else {
            c.run = 0;
            st(sh->bad[i], ld(sh->bad[i]) + 1);
        }
    }
    PTL_HOT void cont_check(int i, uint32_t now)
    {
        if (!((blocked >> i) & 1)) {
            if ((now - cc[i].t_good) > T(C_LOST_US)) { cc[i].run = 0; beam_block(i, now); }
        } else beam_fault_check(i, now);
    }

    /* ---------- bin event ---------- */
    PTL_HOT void bin_update(uint32_t now)
    {
        if (!cfg.det_en) return;
        if (!ev_on) {
            if (active && (now - t_ev_end) >= T(T_HOLDOFF_US)) {
                ev_on = true; ev_mask = active; t_ev_act = now;
                t_ev_start = now - (cfg.seq ? T(S_FRAME_US * S_MISS_N) : T(C_LOST_US));
                push(EV_START, ev_mask, t_ev_start, 0);
            }
        } else if (active) {
            ev_mask |= active; t_ev_act = now;
        } else if ((now - t_ev_act) >= T(T_CLEAR_US)) {
            ev_on = false; t_ev_end = now;
            push(EV_END, ev_mask, t_ev_start, (t_ev_act - t_ev_start) / Hw::TPU);
        }
    }

    /* ---------- sequential ---------- */
    PTL_HOT void slot_reset()
    {
        ns = 0; nl[0] = nl[1] = nl[2] = nl[3] = nl[4] = 0;
        uint32_t rx = slots[slot].rx;
        cal_bit = rx & (~rx + 1);           /* lowest beam of this slot */
        cal_ch = 0;
        for (int i = 0; i < NCH; i++) if (cal_bit == (1u << i)) cal_ch = i;
        cal_f = NONE; cal_l = 0;
    }

    PTL_HOT void slot_end(uint32_t now)
    {
        uint32_t seen = 0;
        if (ns) {
            uint32_t thr = ns * S_SEEN_PCT;
            for (int r = 0; r < NCH; r++) if (nl[r] * 100 >= thr) seen |= 1u << r;
        }
        const Slot &s = slots[slot];
        for (int r = 0; r < NCH; r++) if (seen & (1u << r)) st(sh->xt[slot][r], ld(sh->xt[slot][r]) + 1);
        if (!s.tx) interf |= seen;
        else frame_seen |= seen & s.rx;
        if (cal_bit && cal_f != NONE) {
            if (cal_f < ld(sh->cal_first[cal_ch])) st(sh->cal_first[cal_ch], cal_f);
            if (cal_l > ld(sh->cal_last[cal_ch])) st(sh->cal_last[cal_ch], cal_l);
        }

        t_slot += slot_len;
        if ((now - t_slot) > T(S_SLOT_US)) {    /* stalled (flash/IPC): restart timing, drop this frame */
            t_slot = now; frame_ok = false;
            st(sh->stalls, ld(sh->stalls) + 1);
        }
        if (++slot == S_NSLOT) { slot = 0; frame_end(now); }
        slot_len = slot ? T(S_SLOT_US) : (uint32_t)((int32_t)T(S_SLOT_US) + adj);
        slot_reset();
        if (s.tx && tx_on) { Hw::gate(0); tx_on = false; }
        uint8_t tx = slots[slot].tx;
        if (tx && cfg.tx_en) { Hw::gate(tx); tx_on = true; }
    }

    PTL_HOT void frame_end(uint32_t now)
    {
        st(sh->frames, ld(sh->frames) + 1);
        if (interf) st(sh->interf, ld(sh->interf) + 1);
        if (cfg.det_en && frame_ok && !interf) {
            for (int i = 0; i < NCH; i++) {
                ChS &c = cs[i];
                uint32_t b = 1u << i;
                if (frame_seen & b) {
                    c.miss = 0;
                    if (c.ok < 255) c.ok++;
                    if ((blocked & b) && c.ok >= S_RESTORE_N) beam_clear(i);
                } else {
                    c.ok = 0;
                    if (c.miss < 255) c.miss++;
                    if (!(blocked & b) && c.miss >= S_MISS_N) beam_block(i, now);
                }
            }
        }
        if (cfg.det_en)
            for (int i = 0; i < NCH; i++) beam_fault_check(i, now);
        bin_update(now);
        frame_seen = 0; interf = 0; frame_ok = true;

        if (cfg.clock_master || cfg.sync_slave) {
            uint32_t u = Hw::us();
            if (cfg.clock_master) st(sh->frame_us, u);
            adj = 0;
            if (cfg.sync_slave && ld(sh->sync_seq)) {
                uint32_t age = u - ld(sh->sync_ref_us);
                if (age < 500000) {
                    int32_t e = (int32_t)((age % S_FRAME_US + S_FRAME_US - cfg.sync_off_us % S_FRAME_US) % S_FRAME_US);
                    if (e > S_FRAME_US / 2) e -= S_FRAME_US;      /* + = this board is late */
                    st(sh->sync_err, (uint32_t)e);
                    int32_t c = -e / 4;
                    if (c > SYNC_CLAMP_US) c = SYNC_CLAMP_US;
                    if (c < -SYNC_CLAMP_US) c = -SYNC_CLAMP_US;
                    adj = c * (int32_t)Hw::TPU;
                }
            }
        }
    }
};
