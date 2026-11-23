// test_bus.cpp - arbiter, memory and bus timing tests (owner: Zaina). Z1A.2, Z1A.3, Z1A.5
// Uses the real Cache (Aiman) so the bus is tested against the actual interface.
#include <cstdio>
#include <vector>

#include "bus.h"
#include "cache.h"
#include "checker.h"
#include "config.h"
#include "memory.h"
#include "stats.h"

static int g_fail = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);      \
            ++g_fail;                                                     \
        }                                                                 \
    } while (0)

// ---------------------------------------------------------------- Arbiter (Z1A.2)
static void testArbiter() {
    Arbiter a(4);
    // Everyone pending: grants must rotate 0,1,2,3,0,1 (fairness).
    std::vector<bool> all(4, true);
    const int expect_rot[] = {0, 1, 2, 3, 0, 1};
    for (int e : expect_rot) CHECK(a.grant(all) == e);

    // Pointer is at 2 now. Only cores 0 and 1 pending -> wraps to 0, then 1.
    std::vector<bool> p01 = {true, true, false, false};
    CHECK(a.grant(p01) == 0);
    CHECK(a.grant(p01) == 1);

    // Nobody pending.
    std::vector<bool> none(4, false);
    CHECK(a.grant(none) == -1);

    // Plan T6: pointer starts at core 0, so with both pending core 0 wins first.
    Arbiter b(2);
    std::vector<bool> both = {true, true};
    CHECK(b.grant(both) == 0);
    CHECK(b.grant(both) == 1);

    // Pointer moves to winner + 1: core 1 wins alone, then core 0 wins over core 1 only if ptr is 0.
    Arbiter c(2);
    std::vector<bool> only1 = {false, true};
    CHECK(c.grant(only1) == 1);  // ptr -> 0
    CHECK(c.grant(both) == 0);
}

// ---------------------------------------------------------------- Memory (Z1A.3)
static void testMemory() {
    Stats s;
    Memory m(s);
    CHECK(m.peekWord(0x0) == 0);
    CHECK(m.peekWord(0xFFFC) == 0);

    LineData d{};
    d[0] = 11; d[1] = 22; d[2] = 33; d[3] = 44;
    m.write(0x105, d);  // not aligned: goes to the line at 0x100
    CHECK(s.mem_writes == 1);
    CHECK(m.peekWord(0x100) == 11);
    CHECK(m.peekWord(0x10C) == 44);
    CHECK(m.peekWord(0x110) == 0);  // next line untouched

    LineData r = m.read(0x10F);
    CHECK(s.mem_reads == 1);
    CHECK(r[0] == 11 && r[3] == 44);
    CHECK(s.mem_writes == 1);  // peekWord counts nothing
}

// ---------------------------------------------------------------- Bus timing (Z1A.5)
struct Rig {
    Stats   stats;
    Memory  mem;
    Checker checker;
    Bus     bus;
    Cache   c0, c1;
    Cycle   now = 0;

    Rig() : mem(stats), checker(2, mem), bus(2, mem, stats, &checker), c0(0, &stats), c1(1, &stats) {
        bus.attachCache(0, &c0);
        bus.attachCache(1, &c1);
        checker.attachCaches({&c0, &c1});
    }

    // Plays the core: same request every cycle until ready. Tick order: core, cache, bus.
    CpuResp access(Cache& c, CpuOp op, Addr a, Word w = 0) {
        CpuReq r;
        r.op = op; r.addr = a; r.wdata = w; r.core_id = c.id();
        for (int i = 0; i < 1000; ++i) {
            const CpuResp resp = c.onCpuRequest(r);
            c0.tick();
            c1.tick();
            bus.tick(now);
            ++now;
            if (resp.ready) return resp;
        }
        std::printf("FAIL: access timed out (addr 0x%X)\n", a);
        ++g_fail;
        return CpuResp{};
    }
};

static void testTiming() {
    // --- read from memory = 12, then cache-to-cache = 4, then BusUpgr = 2, then M supplies = 4
    {
        Rig t;
        t.access(t.c0, CpuOp::LOAD, 0x100);
        CHECK(t.stats.BusRd == 1);
        CHECK(t.stats.bus_busy_cycles == 12);  // BusRd from memory
        CHECK(t.stats.mem_reads == 1);
        CHECK(t.c0.stateOf(0x100) == MesiState::E);

        t.access(t.c1, CpuOp::LOAD, 0x100);  // c0 supplies from E
        CHECK(t.stats.BusRd == 2);
        CHECK(t.stats.bus_busy_cycles == 12 + 4);  // cache-to-cache
        CHECK(t.stats.c2c == 1);
        CHECK(t.stats.mem_reads == 1);  // memory not touched
        CHECK(t.c0.stateOf(0x100) == MesiState::S);
        CHECK(t.c1.stateOf(0x100) == MesiState::S);

        t.access(t.c0, CpuOp::STORE, 0x100, 7);  // S -> BusUpgr
        CHECK(t.stats.BusUpgr == 1);
        CHECK(t.stats.bus_busy_cycles == 12 + 4 + 2);  // BusUpgr
        CHECK(t.c1.stateOf(0x100) == MesiState::I);
        CHECK(t.c0.stateOf(0x100) == MesiState::M);

        const CpuResp r = t.access(t.c1, CpuOp::LOAD, 0x100);  // c0 supplies from M + flush
        CHECK(r.rdata == 7);
        CHECK(t.stats.bus_busy_cycles == 12 + 4 + 2 + 4);
        CHECK(t.stats.c2c == 2);
        CHECK(t.stats.mem_writes == 1);  // the overlapped flush counts as a memory write
        CHECK(t.mem.peekWord(0x100) == 7);
        CHECK(t.c0.stateOf(0x100) == MesiState::S);
        CHECK(t.c1.stateOf(0x100) == MesiState::S);
    }

    // --- eviction (plan T5): Writeback = 11, no snoop
    {
        Rig t;
        t.access(t.c0, CpuOp::STORE, 0x100, 7);  // BusRdX from memory: 12
        CHECK(t.stats.BusRdX == 1);
        CHECK(t.stats.bus_busy_cycles == 12);

        t.access(t.c0, CpuOp::STORE, 0x200, 9);  // same index: Writeback 11 + BusRdX 12
        CHECK(t.stats.Writeback == 1);
        CHECK(t.stats.BusRdX == 2);
        CHECK(t.stats.bus_busy_cycles == 12 + 11 + 12);
        CHECK(t.mem.peekWord(0x100) == 7);

        const CpuResp r = t.access(t.c0, CpuOp::LOAD, 0x100);  // Writeback 11 + BusRd 12
        CHECK(r.rdata == 7);
        CHECK(t.stats.Writeback == 2);
        CHECK(t.stats.BusRd == 1);
        CHECK(t.stats.bus_busy_cycles == 12 + 23 + 23);
        CHECK(t.mem.peekWord(0x200) == 9);
    }
}

int main() {
    testArbiter();
    testMemory();
    testTiming();
    if (g_fail == 0) std::printf("test_bus: ALL PASSED\n");
    else std::printf("test_bus: %d FAILED\n", g_fail);
    return g_fail == 0 ? 0 : 1;
}
