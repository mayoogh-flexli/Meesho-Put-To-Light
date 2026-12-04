/* Host test for the detection engine: simulates TSOP38238 outputs and checks the events.
 * Build and run:  ./test/host/run.sh   (g++ only, no ESP-IDF) */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "../../src/det_core.h"

/* ---- simulated hardware ---- */
static uint64_t g_t;                 /* sim time, ticks (1/240 us) */
static uint32_t g_gate;              /* current sequential gate mask */
static uint64_t g_on[NCH], g_off[NCH];
struct SimHw {
    static constexpr uint32_t TPU = 240;
    static void gate(uint32_t m)
    {
        for (int i = 0; i < NCH; i++) {
            uint32_t b = 1u << i;
            if ((m & b) && !(g_gate & b)) g_on[i] = g_t;
            if (!(m & b) && (g_gate & b)) g_off[i] = g_t;
        }
        g_gate = m;
    }
    static uint32_t us() { return (uint32_t)(g_t / TPU); }
};

static const uint64_t US = 240;
static const uint64_t TD_ON = 150 * US, TD_OFF = 80 * US;  /* TSOP response delays (typical) */

struct Block { int ch; double t0_ms, t1_ms; };
static std::vector<Block> g_blocks;
static bool g_interf;                /* force every TSOP low (sunlight / foreign remote) */

static bool blocked_at(int ch, uint64_t t)
{
    double ms = (double)t / (US * 1000.0);
    for (auto &b : g_blocks) if (b.ch == ch && ms >= b.t0_ms && ms < b.t1_ms) return true;
    return false;
}

/* continuous: all LEDs burst together, period 700 us */
static uint32_t tsop_cont(uint64_t t)
{
    uint32_t in = ALL_MASK;
    if (g_interf) return 0;
    uint64_t per = C_PERIOD_US * US, k = t / per, ph = t - k * per;
    for (int i = 0; i < NCH; i++) {
        if (blocked_at(i, k * per)) continue;
        if (ph >= TD_ON && ph < C_BURST_US * US + TD_OFF) in &= ~(1u << i);
    }
    return in;
}

/* sequential: TSOP i follows LED i's gate with the response delays */
static uint32_t tsop_seq(uint64_t t)
{
    if (g_interf) return 0;
    uint32_t in = ALL_MASK;
    for (int i = 0; i < NCH; i++) {
        if (blocked_at(i, t)) continue;
        bool on = (g_gate >> i) & 1;
        uint64_t s = g_on[i], e = g_off[i];
        bool low = on ? (t - s >= TD_ON) : (e > s && t - s >= TD_ON && t < e + TD_OFF);
        if (low) in &= ~(1u << i);
    }
    return in;
}

static Shared sh;
static EventRing ring;
static std::vector<Event> evs;
static int fails;

#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static const char *tname(int t)
{
    switch (t) { case EV_START: return "START"; case EV_END: return "END"; case EV_FAULT: return "FAULT"; case EV_FAULT_CLEAR: return "FAULT_CLEAR"; }
    return "?";
}

static void run(bool seq, double ms, EngineCfg cfg = {}, void (*hook)(Engine<SimHw> &, uint64_t) = nullptr)
{
    memset((void *)&sh, 0, sizeof sh);
    evs.clear(); g_t = 0; g_gate = 0; memset(g_on, 0, sizeof g_on); memset(g_off, 0, sizeof g_off);
    static Engine<SimHw> e;
    e = Engine<SimHw>();
    e.sh = &sh; e.ring = &ring; cfg.seq = seq; e.cfg = cfg;
    e.begin(0);
    uint64_t end = (uint64_t)(ms * 1000 * US);
    uint64_t step = 60;                          /* 0.25 us per loop pass */
    for (; g_t < end; g_t += step) {
        uint32_t in = seq ? tsop_seq(g_t) : tsop_cont(g_t);
        if (seq) e.step_seq((uint32_t)g_t, in); else e.step_cont((uint32_t)g_t, in);
        if (hook) hook(e, g_t);
        Event v;
        while (ring.pop(v)) {
            evs.push_back(v);
            printf("    %8.3f ms  %-11s mask=%02X dur=%u us\n", g_t / (US * 1000.0), tname(v.type), v.mask, v.dur_us);
        }
    }
}

static int count(int type) { int n = 0; for (auto &v : evs) n += v.type == type; return n; }

static void t_cont_block(const char *name, std::vector<Block> b, int want_events, uint8_t want_mask, double total_ms = 2000)
{
    printf("[cont] %s\n", name);
    g_blocks = b; g_interf = false;
    run(false, total_ms);
    CHECK(count(EV_START) == want_events, "starts=%d want %d", count(EV_START), want_events);
    CHECK(count(EV_END) == want_events, "ends=%d want %d", count(EV_END), want_events);
    for (auto &v : evs) if (v.type == EV_END) { CHECK(v.mask == want_mask, "END mask=%02X want %02X", v.mask, want_mask); break; }
    CHECK(ld(sh.fault) == 0 || !b.empty(), "unexpected fault %02X", ld(sh.fault));
}

static void t_seq_block(const char *name, std::vector<Block> b, int want_events, uint8_t want_mask)
{
    printf("[seq]  %s\n", name);
    g_blocks = b; g_interf = false;
    run(true, 2000);
    CHECK(count(EV_START) == want_events, "starts=%d want %d", count(EV_START), want_events);
    CHECK(count(EV_END) == want_events, "ends=%d want %d", count(EV_END), want_events);
    for (auto &v : evs) if (v.type == EV_END) { CHECK(v.mask == want_mask, "END mask=%02X want %02X", v.mask, want_mask); break; }
}

/* sync: master frame starts at 1234 us + k*FRAME; slave must lock to it (+offset) */
static uint32_t g_off_us;
static void sync_hook(Engine<SimHw> &, uint64_t t)
{
    uint32_t u = (uint32_t)(t / US);
    if (u % (S_FRAME_US * SYNC_EVERY_FRAMES) == 0 && t % US == 0) {
        uint32_t k = (u > 1234) ? (u - 1234) / S_FRAME_US : 0;
        st(sh.sync_ref_us, 1234 + k * S_FRAME_US);
        st(sh.sync_seq, ld(sh.sync_seq) + 1);
    }
}

int main()
{
    printf("frame %u us, %u slots\n", S_FRAME_US, S_NSLOT);

    /* ---------- continuous ---------- */
    t_cont_block("no parcel -> no event", {}, 0, 0);
    t_cont_block("beam 3 blocked 5 ms -> 1 event", {{2, 1000, 1005}}, 1, 0x04);
    t_cont_block("beams 2+3 blocked 50 ms -> 1 event", {{1, 1500, 1550}, {2, 1510, 1560}}, 1, 0x06);
    t_cont_block("beam 1 blocked 1.0 ms -> below T_LOST, no event (known limit)", {{0, 1000, 1001}}, 0, 0);
    t_cont_block("two parcels 300 ms apart -> 2 events", {{4, 800, 820}, {4, 1120, 1140}}, 2, 0x10);
    t_cont_block("two parcels 50 ms apart -> merged by T_HOLDOFF/T_CLEAR", {{4, 800, 820}, {4, 845, 865}}, 1, 0x10);

    printf("[cont] beam 1 held 1.5 s -> START, FAULT, END, FAULT_CLEAR\n");
    g_blocks = {{0, 500, 2000}};
    run(false, 2500);
    CHECK(evs.size() == 4 && evs[0].type == EV_START && evs[1].type == EV_FAULT && evs[2].type == EV_END &&
          evs[3].type == EV_FAULT_CLEAR, "sequence wrong (%zu events)", evs.size());

    printf("[cont] beam 5 never sees light -> FAULT after 1 s, no START\n");
    g_blocks = {{4, 0, 1e9}};
    run(false, 1500);
    CHECK(count(EV_START) == 0 && count(EV_FAULT) == 1 && ld(sh.fault) == 0x10, "fault=%02X", ld(sh.fault));
    {
        uint32_t w = ld(sh.wmin[0]) / 240, W = ld(sh.wmax[0]) / 240;
        printf("    widths %u..%u us, good bursts beam1 %u\n", w, W, ld(sh.good[0]));
    }

    /* ---------- sequential ---------- */
    t_seq_block("no parcel -> no event", {}, 0, 0);
    t_seq_block("beam 3 blocked 10 ms -> 1 event", {{2, 1000, 1010}}, 1, 0x04);
    t_seq_block("beams 1..5 blocked 40 ms -> 1 event", {{0, 900, 940}, {1, 900, 940}, {2, 900, 940}, {3, 900, 940}, {4, 900, 940}}, 1, 0x1F);
    printf("    frames %u, interference frames %u, crosstalk slot2: %u %u %u %u %u\n", ld(sh.frames), ld(sh.interf),
           ld(sh.xt[2][0]), ld(sh.xt[2][1]), ld(sh.xt[2][2]), ld(sh.xt[2][3]), ld(sh.xt[2][4]));
    printf("    calibration beam1: first low %u us, last low %u us after slot start\n",
           ld(sh.cal_first[0]) / 240, ld(sh.cal_last[0]) / 240);
    CHECK(ld(sh.cal_first[0]) / 240 >= 145 && ld(sh.cal_first[0]) / 240 <= 155, "cal_first");

    printf("[seq]  sunlight (all TSOPs low) 200 ms -> frames ignored, no event\n");
    g_blocks = {}; g_interf = false;
    run(true, 1500, {}, [](Engine<SimHw> &, uint64_t t) { g_interf = t >= 800ull * 1000 * 240 && t < 1000ull * 1000 * 240; });
    g_interf = false;
    CHECK(count(EV_START) == 0, "starts=%d", count(EV_START));
    CHECK(ld(sh.interf) >= 40, "interf=%u", ld(sh.interf));
    printf("    interference frames %u\n", ld(sh.interf));

    for (uint32_t off : {0u, (uint32_t)(S_FRAME_US / 2)}) {
        printf("[seq]  SYNC slave offset %u us locks to the master\n", off);
        EngineCfg c; c.sync_slave = true; c.sync_off_us = off; g_off_us = off;
        g_blocks = {};
        run(true, 1000, c, sync_hook);
        int32_t e = (int32_t)ld(sh.sync_err);
        printf("    final phase error %d us\n", e);
        CHECK(e >= -3 && e <= 3, "sync error %d", e);
        CHECK(count(EV_START) == 0, "sync caused events");
    }

    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
