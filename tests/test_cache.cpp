// test_cache.cpp - unit tests for Cache against a fake bus (owner: Aiman). Task A1.8.
//
// Build (from repo root):
//   g++ -std=c++17 -Wall -Wextra -Isrc tests/test_cache.cpp src/cache.cpp src/stats.cpp -o test_cache
//   ./test_cache
#include <cassert>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <vector>

#include "cache.h"
#include "stats.h"

// ---------------------------------------------------------------------------
// Fake memory and fake bus: grants at once, no latency, optional scripted snoop
// ---------------------------------------------------------------------------
struct FakeMemory {
    std::map<Addr, LineData> lines;
    int reads = 0, writes = 0;
    LineData read(Addr la) { ++reads; return lines.count(la) ? lines[la] : LineData{}; }
    void write(Addr la, const LineData& d) { ++writes; lines[la] = d; }
    Word word(Addr a) { return lines.count(Cache::lineAddr(a)) ? lines[Cache::lineAddr(a)][Cache::wordOffset(a)] : 0; }
};

struct FakeBus {
    std::vector<Cache*>      caches;
    FakeMemory               mem;
    Stats*                   stats = nullptr;
    std::optional<SnoopResp> scripted;  // if set, used instead of the other caches
    std::vector<BusType>     log;       // granted transactions, final type
    int                      cancelled = 0;
    int                      c2c       = 0;

    // Run one transaction. prefer >= 0 picks that cache if it has a request.
    bool step(int prefer = -1) {
        Cache* req_cache = nullptr;
        if (prefer >= 0 && caches[prefer]->hasBusRequest()) req_cache = caches[prefer];
        for (Cache* c : caches)
            if (!req_cache && c->hasBusRequest()) req_cache = c;
        if (!req_cache) return false;

        BusReq req = req_cache->busRequest();
        if (!req_cache->onGrant(req)) { ++cancelled; return true; }
        log.push_back(req.type);
        count(req.type);

        if (req.type == BusType::Writeback) {
            mem.write(req.addr, req.data);
            req_cache->onBusComplete(req, false, {});
            return true;
        }

        bool shared = false, supplied = false, modified = false;
        LineData data{};
        if (scripted) {
            shared = scripted->shared; supplied = scripted->supply_data;
            modified = scripted->has_modified; data = scripted->data;
        } else {
            int suppliers = 0;
            for (Cache* c : caches) {
                if (c == req_cache) continue;
                SnoopResp r = c->snoop(req);
                shared |= r.shared;
                if (r.supply_data) { ++suppliers; supplied = true; modified = r.has_modified; data = r.data; }
            }
            assert(suppliers <= 1);
        }
        if (req.type == BusType::BusUpgr) {
            data = {};
        } else if (supplied) {
            ++c2c;
            if (modified && req.type == BusType::BusRd) mem.write(req.addr, data);  // M flush
        } else {
            data = mem.read(req.addr);
        }
        req_cache->onBusComplete(req, shared, data);
        return true;
    }

    void count(BusType t) {
        if (!stats) return;
        switch (t) {
            case BusType::BusRd: ++stats->BusRd; break;
            case BusType::BusRdX: ++stats->BusRdX; break;
            case BusType::BusUpgr: ++stats->BusUpgr; break;
            case BusType::Writeback: ++stats->Writeback; break;
        }
    }
    int n(BusType t) const { int k = 0; for (auto x : log) k += (x == t); return k; }
};

static CpuReq mk(int core, CpuOp op, Addr a, Word v = 0) { return CpuReq{op, a, v, core}; }

// Issue one access and drive the bus until it completes. Returns rdata.
static Word run(Cache& c, FakeBus& bus, CpuReq req) {
    CpuResp r = c.onCpuRequest(req);
    int guard = 0;
    while (!r.ready) {
        bus.step();
        r = c.onCpuRequest(req);
        assert(++guard < 10);
    }
    return r.rdata;
}

static LineData line(Word a, Word b, Word c, Word d) { return LineData{a, b, c, d}; }

#define RUN_TEST(fn) do { std::cout << "[RUN] " #fn "\n"; fn(); std::cout << "[OK]  " #fn "\n"; } while (0)

// ---------------------------------------------------------------------------
// A1.1 address split and word access
// ---------------------------------------------------------------------------
static void test_address_split() {
    assert(Cache::indexOf(0x100) == 0 && Cache::tagOf(0x100) == 1);
    assert(Cache::indexOf(0x1234) == 3 && Cache::tagOf(0x1234) == 0x12 && Cache::wordOffset(0x1234) == 1);
    assert(Cache::indexOf(0x100) == Cache::indexOf(0x200) && Cache::indexOf(0x200) == Cache::indexOf(0x300));
    assert(Cache::lineAddr(0x103C) == 0x1030);
    assert(Cache::makeAddr(0x12, 3) == 0x1230);
}

// ---------------------------------------------------------------------------
// A1.2 / A1.3 reads
// ---------------------------------------------------------------------------
static void test_read_miss_no_sharer_installs_E() {
    Stats st; Cache c(0, &st); FakeBus bus; bus.caches = {&c}; bus.stats = &st;
    bus.mem.write(0x100, line(10, 11, 12, 13));
    assert(run(c, bus, mk(0, CpuOp::LOAD, 0x104)) == 11);
    assert(c.stateOf(0x100) == MesiState::E);
    assert(bus.n(BusType::BusRd) == 1);
    // read hit in E, no bus
    assert(run(c, bus, mk(0, CpuOp::LOAD, 0x10C)) == 13);
    assert(bus.log.size() == 1);
    assert(st.c0_hits == 1 && st.c0_misses == 1);
}

static void test_read_miss_shared_installs_S() {
    Cache c(0); FakeBus bus; bus.caches = {&c};
    bus.scripted = SnoopResp{true, false, false, {}};
    bus.mem.write(0x100, line(5, 0, 0, 0));
    assert(run(c, bus, mk(0, CpuOp::LOAD, 0x100)) == 5);
    assert(c.stateOf(0x100) == MesiState::S);
    // read hit in S
    assert(run(c, bus, mk(0, CpuOp::LOAD, 0x100)) == 5);
    assert(bus.log.size() == 1);
}

static void test_read_miss_supplied_by_cache() {
    Cache c(0); FakeBus bus; bus.caches = {&c};
    bus.scripted = SnoopResp{true, true, true, line(77, 0, 0, 0)};
    assert(run(c, bus, mk(0, CpuOp::LOAD, 0x100)) == 77);  // data from supplier, not memory
    assert(c.stateOf(0x100) == MesiState::S);
}

static void test_read_hit_in_M() {
    Cache c(0); FakeBus bus; bus.caches = {&c};
    run(c, bus, mk(0, CpuOp::STORE, 0x100, 9));
    assert(c.stateOf(0x100) == MesiState::M);
    size_t before = bus.log.size();
    assert(run(c, bus, mk(0, CpuOp::LOAD, 0x100)) == 9);
    assert(bus.log.size() == before);
}

// ---------------------------------------------------------------------------
// A1.4 / A1.5 writes
// ---------------------------------------------------------------------------
static void test_write_miss_BusRdX_installs_M() {
    Cache c(0); FakeBus bus; bus.caches = {&c};
    bus.mem.write(0x100, line(1, 2, 3, 4));
    run(c, bus, mk(0, CpuOp::STORE, 0x108, 99));
    assert(c.stateOf(0x100) == MesiState::M);
    assert(bus.n(BusType::BusRdX) == 1 && bus.log.size() == 1);
    Word w; c.peekWord(0x104, w); assert(w == 2);   // rest of the line kept
    c.peekWord(0x108, w); assert(w == 99);
}

static void test_write_hit_E_silent_to_M() {
    Stats st; Cache c(0, &st); FakeBus bus; bus.caches = {&c};
    run(c, bus, mk(0, CpuOp::LOAD, 0x100));
    assert(c.stateOf(0x100) == MesiState::E);
    run(c, bus, mk(0, CpuOp::STORE, 0x100, 5));
    assert(c.stateOf(0x100) == MesiState::M && bus.log.size() == 1);
    assert(st.c0_hits == 1 && st.c0_misses == 1);  // silent upgrade is a hit (plan 4.9)
}

static void test_write_hit_S_BusUpgr_to_M() {
    Stats st; Cache c(0, &st); FakeBus bus; bus.caches = {&c};
    bus.scripted = SnoopResp{true, false, false, {}};
    run(c, bus, mk(0, CpuOp::LOAD, 0x100));
    assert(c.stateOf(0x100) == MesiState::S);
    bus.scripted = SnoopResp{};
    run(c, bus, mk(0, CpuOp::STORE, 0x100, 6));
    assert(c.stateOf(0x100) == MesiState::M);
    assert(bus.n(BusType::BusUpgr) == 1);
    assert(st.c0_misses == 2 && st.c0_hits == 0);  // write to S counts as a miss
}

static void test_write_hit_M_silent() {
    Cache c(0); FakeBus bus; bus.caches = {&c};
    run(c, bus, mk(0, CpuOp::STORE, 0x100, 1));
    run(c, bus, mk(0, CpuOp::STORE, 0x100, 2));
    assert(bus.log.size() == 1);
    Word w; c.peekWord(0x100, w); assert(w == 2);
}

// ---------------------------------------------------------------------------
// A1.6 INC
// ---------------------------------------------------------------------------
static void test_inc_paths() {
    Cache c(0); FakeBus bus; bus.caches = {&c};
    bus.mem.write(0x100, line(41, 0, 0, 0));
    assert(run(c, bus, mk(0, CpuOp::INC, 0x100)) == 42);      // I: BusRdX
    assert(c.stateOf(0x100) == MesiState::M && bus.n(BusType::BusRdX) == 1);
    assert(run(c, bus, mk(0, CpuOp::INC, 0x100)) == 43);      // M: hit
    assert(bus.log.size() == 1);

    Cache d(1); FakeBus b2; b2.caches = {&d};
    b2.mem.write(0x200, line(7, 0, 0, 0));
    run(d, b2, mk(1, CpuOp::LOAD, 0x200));                     // E
    assert(run(d, b2, mk(1, CpuOp::INC, 0x200)) == 8);         // E: silent
    assert(b2.log.size() == 1);

    Cache e(2); FakeBus b3; b3.caches = {&e};
    b3.scripted = SnoopResp{true, false, false, {}};
    b3.mem.write(0x300, line(3, 0, 0, 0));
    run(e, b3, mk(2, CpuOp::LOAD, 0x300));                     // S
    b3.scripted = SnoopResp{};
    assert(run(e, b3, mk(2, CpuOp::INC, 0x300)) == 4);         // S: BusUpgr
    assert(b3.n(BusType::BusUpgr) == 1);
}

// INC uses the data held at completion, not at request time (plan 4.5).
static void test_inc_uses_data_at_completion() {
    Cache c0(0), c1(1); FakeBus bus; bus.caches = {&c0, &c1};
    run(c1, bus, mk(1, CpuOp::STORE, 0x100, 10));             // c1: M, value 10
    assert(!c0.onCpuRequest(mk(0, CpuOp::INC, 0x100)).ready); // c0 raises BusRdX
    bus.step(0);                                               // c1 supplies 10
    assert(c0.onCpuRequest(mk(0, CpuOp::INC, 0x100)).rdata == 11);
    assert(c1.stateOf(0x100) == MesiState::I);
}

// ---------------------------------------------------------------------------
// A1.7 eviction
// ---------------------------------------------------------------------------
static void test_T5_eviction_writeback() {
    Stats st; Cache c(0, &st); FakeBus bus; bus.caches = {&c}; bus.stats = &st;
    run(c, bus, mk(0, CpuOp::STORE, 0x100, 7));
    run(c, bus, mk(0, CpuOp::STORE, 0x200, 9));               // evicts dirty 0x100
    assert(bus.mem.word(0x100) == 7);
    assert(run(c, bus, mk(0, CpuOp::LOAD, 0x100)) == 7);      // evicts dirty 0x200, reads 7 from memory
    assert(bus.mem.word(0x200) == 9);
    assert(st.Writeback == 2 && st.BusRdX == 2 && st.BusRd == 1);
    // order: Writeback always before its fill
    std::vector<BusType> want = {BusType::BusRdX, BusType::Writeback, BusType::BusRdX,
                                 BusType::Writeback, BusType::BusRd};
    assert(bus.log == want);
    assert(c.stateOf(0x100) == MesiState::E && c.stateOf(0x200) == MesiState::I);
}

static void test_clean_victim_dropped_silently() {
    Cache c(0); FakeBus bus; bus.caches = {&c};
    run(c, bus, mk(0, CpuOp::LOAD, 0x100));                    // E
    run(c, bus, mk(0, CpuOp::LOAD, 0x200));                    // E victim dropped
    assert(bus.n(BusType::Writeback) == 0 && bus.log.size() == 2);
    bus.scripted = SnoopResp{true, false, false, {}};
    run(c, bus, mk(0, CpuOp::LOAD, 0x300));                    // E victim dropped, installs S
    bus.scripted.reset();
    run(c, bus, mk(0, CpuOp::LOAD, 0x100));                    // S victim dropped
    assert(bus.n(BusType::Writeback) == 0 && bus.log.size() == 4);
}

static void test_T1_hit_rate() {
    Stats st; Cache c(0, &st); FakeBus bus; bus.caches = {&c};
    for (Addr a = 0x1000; a <= 0x103C; a += 4) run(c, bus, mk(0, CpuOp::LOAD, a));
    for (Addr a = 0x1000; a <= 0x103C; a += 4) run(c, bus, mk(0, CpuOp::STORE, a, a));
    for (Addr a = 0x1000; a <= 0x103C; a += 4) assert(run(c, bus, mk(0, CpuOp::LOAD, a)) == a);
    assert(st.c0_hits == 44 && st.c0_misses == 4);
    assert(bus.n(BusType::BusRd) == 4 && bus.log.size() == 4);
}

// Core polls every cycle while stalled; the cache must not restart the access.
static void test_polling_is_idempotent() {
    Cache c(0); FakeBus bus; bus.caches = {&c};
    CpuReq r = mk(0, CpuOp::LOAD, 0x100);
    assert(!c.onCpuRequest(r).ready);
    assert(!c.onCpuRequest(r).ready);
    assert(c.hasBusRequest());
    bus.step();
    assert(!c.hasBusRequest());
    assert(c.onCpuRequest(r).ready);
    assert(!c.busy());
}

// ---------------------------------------------------------------------------
// A1B.1 to A1B.3 snoop side (two or three real caches)
// ---------------------------------------------------------------------------
static void test_T2_read_sharing() {
    Stats st; Cache c0(0, &st), c1(1, &st); FakeBus bus; bus.caches = {&c0, &c1}; bus.stats = &st;
    bus.mem.write(0x100, line(3, 0, 0, 0));
    run(c0, bus, mk(0, CpuOp::LOAD, 0x100));
    assert(c0.stateOf(0x100) == MesiState::E);
    assert(run(c1, bus, mk(1, CpuOp::LOAD, 0x100)) == 3);
    assert(c0.stateOf(0x100) == MesiState::S && c1.stateOf(0x100) == MesiState::S);
    assert(st.BusRd == 2 && bus.c2c == 1);
}

static void test_snoop_M_BusRd_flush() {
    Cache c0(0), c1(1); FakeBus bus; bus.caches = {&c0, &c1};
    run(c0, bus, mk(0, CpuOp::STORE, 0x100, 55));
    assert(run(c1, bus, mk(1, CpuOp::LOAD, 0x100)) == 55);
    assert(c0.stateOf(0x100) == MesiState::S && c1.stateOf(0x100) == MesiState::S);
    assert(bus.mem.word(0x100) == 55);  // flushed
}

static void test_snoop_BusRdX_invalidates() {
    // M
    Stats st; Cache c0(0, &st), c1(1, &st); FakeBus bus; bus.caches = {&c0, &c1};
    run(c0, bus, mk(0, CpuOp::STORE, 0x100, 1));
    run(c1, bus, mk(1, CpuOp::STORE, 0x104, 2));
    assert(c0.stateOf(0x100) == MesiState::I && c1.stateOf(0x100) == MesiState::M);
    Word w; c1.peekWord(0x100, w); assert(w == 1);  // got c0's dirty data
    assert(bus.mem.word(0x100) == 0);              // memory not updated on BusRdX
    assert(st.invalidations == 1 && bus.c2c == 1);
    // E
    run(c0, bus, mk(0, CpuOp::LOAD, 0x200));
    assert(c0.stateOf(0x200) == MesiState::E);
    run(c1, bus, mk(1, CpuOp::STORE, 0x200, 3));
    assert(c0.stateOf(0x200) == MesiState::I && st.invalidations == 2);
    // S
    run(c0, bus, mk(0, CpuOp::LOAD, 0x200));  // c1 M -> S, c0 S
    Cache c2(2, &st); bus.caches.push_back(&c2);
    run(c2, bus, mk(2, CpuOp::STORE, 0x200, 4));
    assert(c0.stateOf(0x200) == MesiState::I && c1.stateOf(0x200) == MesiState::I);
    assert(st.invalidations == 4);
}

static void test_snoop_S_BusRd_asserts_shared_no_supply() {
    Cache c0(0), c1(1), c2(2); FakeBus bus; bus.caches = {&c0, &c1, &c2};
    bus.mem.write(0x100, line(8, 0, 0, 0));
    run(c0, bus, mk(0, CpuOp::LOAD, 0x100));
    run(c1, bus, mk(1, CpuOp::LOAD, 0x100));  // both S now
    int c2c_before = bus.c2c;
    assert(run(c2, bus, mk(2, CpuOp::LOAD, 0x100)) == 8);
    assert(bus.c2c == c2c_before);            // S copies do not supply
    assert(c2.stateOf(0x100) == MesiState::S);
}

static void test_snoop_S_BusUpgr_invalidates() {
    Stats st; Cache c0(0, &st), c1(1, &st); FakeBus bus; bus.caches = {&c0, &c1};
    run(c0, bus, mk(0, CpuOp::LOAD, 0x100));
    run(c1, bus, mk(1, CpuOp::LOAD, 0x100));
    run(c0, bus, mk(0, CpuOp::STORE, 0x100, 5));
    assert(bus.n(BusType::BusUpgr) == 1);
    assert(c0.stateOf(0x100) == MesiState::M && c1.stateOf(0x100) == MesiState::I);
    assert(st.invalidations == 1);
}

static void test_snoop_impossible_BusUpgr_asserts() {
    Cache c0(0); FakeBus bus; bus.caches = {&c0};
    run(c0, bus, mk(0, CpuOp::LOAD, 0x100));  // E
    bool threw = false;
    try { c0.snoop(BusReq{1, BusType::BusUpgr, 0x100, {}}); } catch (const std::logic_error&) { threw = true; }
    assert(threw);
    run(c0, bus, mk(0, CpuOp::STORE, 0x100, 1));  // M
    threw = false;
    try { c0.snoop(BusReq{1, BusType::BusUpgr, 0x100, {}}); } catch (const std::logic_error&) { threw = true; }
    assert(threw);
}

static void test_writeback_not_snooped() {
    Cache c0(0); FakeBus bus; bus.caches = {&c0};
    run(c0, bus, mk(0, CpuOp::STORE, 0x100, 1));
    SnoopResp r = c0.snoop(BusReq{1, BusType::Writeback, 0x100, {}});
    assert(!r.shared && !r.supply_data && c0.stateOf(0x100) == MesiState::M);
}

// ---------------------------------------------------------------------------
// A2A.1 grant-time rule
// ---------------------------------------------------------------------------
static void test_T6_upgrade_race() {
    Stats st; Cache c0(0, &st), c1(1, &st); FakeBus bus; bus.caches = {&c0, &c1}; bus.stats = &st;
    run(c0, bus, mk(0, CpuOp::LOAD, 0x100));
    run(c1, bus, mk(1, CpuOp::LOAD, 0x100));
    // both want to write at the same time
    assert(!c0.onCpuRequest(mk(0, CpuOp::STORE, 0x100, 7)).ready);
    assert(!c1.onCpuRequest(mk(1, CpuOp::STORE, 0x100, 9)).ready);
    assert(c0.busRequest().type == BusType::BusUpgr && c1.busRequest().type == BusType::BusUpgr);
    bus.step(0);                               // core 0 wins, c1 -> I while waiting
    assert(c1.stateOf(0x100) == MesiState::I);
    bus.step(1);                               // c1's BusUpgr converted to BusRdX
    assert(c0.onCpuRequest(mk(0, CpuOp::STORE, 0x100, 7)).ready);
    assert(c1.onCpuRequest(mk(1, CpuOp::STORE, 0x100, 9)).ready);
    assert(st.BusRd == 2 && st.BusUpgr == 1 && st.BusRdX == 1);
    assert(bus.c2c == 2 && st.invalidations == 2);
    assert(c0.stateOf(0x100) == MesiState::I && c1.stateOf(0x100) == MesiState::M);
    Word w; c1.peekWord(0x100, w); assert(w == 9);
}

static void test_writeback_cancelled_after_snoop() {
    Stats st; Cache c0(0, &st), c1(1, &st); FakeBus bus; bus.caches = {&c0, &c1}; bus.stats = &st;
    run(c0, bus, mk(0, CpuOp::STORE, 0x100, 7));                 // c0: 0x100 M
    assert(!c0.onCpuRequest(mk(0, CpuOp::STORE, 0x200, 9)).ready);  // c0 wants to evict 0x100
    assert(c0.busRequest().type == BusType::Writeback);
    assert(!c1.onCpuRequest(mk(1, CpuOp::LOAD, 0x100)).ready);
    bus.step(1);                                                 // c1's BusRd wins: c0 flushes, M -> S
    assert(bus.mem.word(0x100) == 7 && c0.stateOf(0x100) == MesiState::S);
    assert(c1.onCpuRequest(mk(1, CpuOp::LOAD, 0x100)).rdata == 7);
    bus.step(0);                                                 // Writeback cancelled
    assert(bus.cancelled == 1 && c0.stateOf(0x100) == MesiState::I);
    assert(c0.busRequest().type == BusType::BusRdX);
    bus.step(0);                                                 // the fill
    assert(c0.onCpuRequest(mk(0, CpuOp::STORE, 0x200, 9)).ready);
    assert(c0.stateOf(0x200) == MesiState::M && st.Writeback == 0);
}

static void test_snoop_finds_victim_during_writeback_wait() {
    Cache c0(0), c1(1); FakeBus bus; bus.caches = {&c0, &c1};
    run(c0, bus, mk(0, CpuOp::STORE, 0x100, 5));
    assert(!c0.onCpuRequest(mk(0, CpuOp::LOAD, 0x200)).ready);   // Writeback pending
    assert(!c1.onCpuRequest(mk(1, CpuOp::STORE, 0x100, 6)).ready);
    bus.step(1);                                                 // BusRdX takes the M victim
    assert(c0.stateOf(0x100) == MesiState::I);
    assert(c1.onCpuRequest(mk(1, CpuOp::STORE, 0x100, 6)).ready);
    Word w; c1.peekWord(0x100, w); assert(w == 6);
    bus.step(0);                                                 // cancelled
    bus.step(0);                                                 // BusRd 0x200
    assert(c0.onCpuRequest(mk(0, CpuOp::LOAD, 0x200)).ready);
    assert(bus.n(BusType::Writeback) == 0);
}

static void test_T3_counter_two_caches() {
    Cache c0(0), c1(1); FakeBus bus; bus.caches = {&c0, &c1};
    CpuReq r0 = mk(0, CpuOp::INC, 0x100), r1 = mk(1, CpuOp::INC, 0x100);
    int done0 = 0, done1 = 0, turn = 0;
    while (done0 < 100 || done1 < 100) {
        if (done0 < 100 && c0.onCpuRequest(r0).ready) ++done0;
        if (done1 < 100 && c1.onCpuRequest(r1).ready) ++done1;
        bus.step(turn); turn ^= 1;  // alternate priority, like round robin
    }
    Word v = 0;
    if (!c0.peekWord(0x100, v) || c0.stateOf(0x100) != MesiState::M) c1.peekWord(0x100, v);
    assert(v == 200);
}

// ---------------------------------------------------------------------------
// A2B.1 MSI mode (plan 4.10): no E, so a read miss always installs S
// ---------------------------------------------------------------------------
static void test_msi_private_read_installs_S() {
    Stats st; Cache c(0, &st); FakeBus bus; bus.caches = {&c}; bus.stats = &st;
    c.setProtocol(Protocol::MSI);
    assert(c.protocol() == Protocol::MSI);
    bus.mem.write(0x100, line(4, 0, 0, 0));
    assert(run(c, bus, mk(0, CpuOp::LOAD, 0x100)) == 4);
    assert(c.stateOf(0x100) == MesiState::S);                    // no sharer, still S (MESI: E)
    run(c, bus, mk(0, CpuOp::STORE, 0x100, 5));
    assert(c.stateOf(0x100) == MesiState::M);
    assert(bus.n(BusType::BusRd) == 1 && bus.n(BusType::BusUpgr) == 1 && bus.log.size() == 2);
    assert(st.c0_hits == 0 && st.c0_misses == 2);                // the write to S is a miss
    Word w; c.peekWord(0x100, w); assert(w == 5);
}

// T1 pattern on one cache: MSI pays one BusUpgr per line where MESI upgrades E silently.
static void test_msi_vs_mesi_T1_traffic() {
    Stats s_mesi, s_msi;
    Cache mesi(0, &s_mesi), msi(0, &s_msi);
    msi.setProtocol(Protocol::MSI);
    assert(mesi.protocol() == Protocol::MESI);                   // default
    FakeBus b_mesi, b_msi; b_mesi.caches = {&mesi}; b_msi.caches = {&msi};
    for (int pass = 0; pass < 3; ++pass)                         // LOAD, STORE, LOAD
        for (Addr a = 0x1000; a <= 0x103C; a += 4) {
            CpuReq r = (pass == 1) ? mk(0, CpuOp::STORE, a, a) : mk(0, CpuOp::LOAD, a);
            Word v_mesi = run(mesi, b_mesi, r), v_msi = run(msi, b_msi, r);
            if (pass == 2) assert(v_mesi == a && v_msi == a);
        }
    assert(b_mesi.n(BusType::BusRd) == 4 && b_mesi.n(BusType::BusUpgr) == 0 && b_mesi.log.size() == 4);
    assert(s_mesi.c0_hits == 44 && s_mesi.c0_misses == 4);
    assert(b_msi.n(BusType::BusRd) == 4 && b_msi.n(BusType::BusUpgr) == 4 && b_msi.log.size() == 8);
    assert(s_msi.c0_hits == 40 && s_msi.c0_misses == 8);
}

// Two MSI caches read one line: both S, and the second fill comes from memory because
// an S copy never supplies (in MESI the first cache would be E and supply it).
static void test_msi_never_uses_E_two_cores() {
    Stats st; Cache c0(0, &st), c1(1, &st); FakeBus bus; bus.caches = {&c0, &c1}; bus.stats = &st;
    c0.setProtocol(Protocol::MSI);
    c1.setProtocol(Protocol::MSI);
    bus.mem.write(0x100, line(20, 0, 0, 0));
    assert(run(c0, bus, mk(0, CpuOp::LOAD, 0x100)) == 20);
    assert(c0.stateOf(0x100) == MesiState::S);
    assert(run(c1, bus, mk(1, CpuOp::LOAD, 0x100)) == 20);
    assert(c0.stateOf(0x100) == MesiState::S && c1.stateOf(0x100) == MesiState::S);
    assert(bus.c2c == 0 && bus.mem.reads == 2);                  // no cache-to-cache transfer
    assert(run(c1, bus, mk(1, CpuOp::INC, 0x100)) == 21);
    assert(c1.stateOf(0x100) == MesiState::M && c0.stateOf(0x100) == MesiState::I);
    assert(st.BusRd == 2 && st.BusUpgr == 1 && st.BusRdX == 0 && st.invalidations == 1);
    Word w; c1.peekWord(0x100, w); assert(w == 21);
}

// ---------------------------------------------------------------------------
// A2B.2 four caches
// ---------------------------------------------------------------------------
static void test_4cache_BusRdX_invalidates_three_sharers() {
    Stats st; Cache c0(0, &st), c1(1, &st), c2(2, &st), c3(3, &st);
    FakeBus bus; bus.caches = {&c0, &c1, &c2, &c3}; bus.stats = &st;
    bus.mem.write(0x100, line(1, 0, 0, 0));
    for (Cache* c : {&c0, &c1, &c2}) run(*c, bus, mk(c->id(), CpuOp::LOAD, 0x100));
    for (Cache* c : {&c0, &c1, &c2}) assert(c->stateOf(0x100) == MesiState::S);
    assert(st.invalidations == 0);
    run(c3, bus, mk(3, CpuOp::STORE, 0x100, 9));
    assert(st.BusRdX == 1 && bus.n(BusType::BusRdX) == 1 && st.invalidations == 3);
    for (Cache* c : {&c0, &c1, &c2}) assert(c->stateOf(0x100) == MesiState::I);
    assert(c3.stateOf(0x100) == MesiState::M);
    Word w; c3.peekWord(0x100, w); assert(w == 9);
}

static void test_4cache_BusUpgr_invalidates_three_sharers() {
    Stats st; Cache c0(0, &st), c1(1, &st), c2(2, &st), c3(3, &st);
    FakeBus bus; bus.caches = {&c0, &c1, &c2, &c3}; bus.stats = &st;
    bus.mem.write(0x200, line(30, 0, 0, 0));
    for (Cache* c : bus.caches) run(*c, bus, mk(c->id(), CpuOp::LOAD, 0x200));
    for (Cache* c : bus.caches) assert(c->stateOf(0x200) == MesiState::S);
    assert(run(c1, bus, mk(1, CpuOp::INC, 0x200)) == 31);
    assert(st.BusUpgr == 1 && st.BusRdX == 0 && st.invalidations == 3);
    assert(c1.stateOf(0x200) == MesiState::M);
    for (Cache* c : {&c0, &c2, &c3}) assert(c->stateOf(0x200) == MesiState::I);
}

// Four cores, 50 INCs each on one counter, bus priority rotating like the round robin.
static void test_4cache_counter() {
    Stats st; Cache c0(0, &st), c1(1, &st), c2(2, &st), c3(3, &st);
    FakeBus bus; bus.caches = {&c0, &c1, &c2, &c3}; bus.stats = &st;
    Cache* cs[4] = {&c0, &c1, &c2, &c3};
    int done[4] = {0, 0, 0, 0}, turn = 0, guard = 0;
    while (done[0] < 50 || done[1] < 50 || done[2] < 50 || done[3] < 50) {
        for (int i = 0; i < 4; ++i)
            if (done[i] < 50 && cs[i]->onCpuRequest(mk(i, CpuOp::INC, 0x100)).ready) ++done[i];
        bus.step(turn); turn = (turn + 1) % 4;
        assert(++guard < 10000);
    }
    int n_m = 0; Word v = 0;
    for (Cache* c : cs) {
        if (c->stateOf(0x100) == MesiState::M) { ++n_m; c->peekWord(0x100, v); }
        else assert(c->stateOf(0x100) == MesiState::I);
    }
    assert(n_m == 1 && v == 200);
    for (int i = 0; i < 4; ++i) assert(st.hits(i) + st.misses(i) == 50);
}

int main() {
    RUN_TEST(test_address_split);
    RUN_TEST(test_read_miss_no_sharer_installs_E);
    RUN_TEST(test_read_miss_shared_installs_S);
    RUN_TEST(test_read_miss_supplied_by_cache);
    RUN_TEST(test_read_hit_in_M);
    RUN_TEST(test_write_miss_BusRdX_installs_M);
    RUN_TEST(test_write_hit_E_silent_to_M);
    RUN_TEST(test_write_hit_S_BusUpgr_to_M);
    RUN_TEST(test_write_hit_M_silent);
    RUN_TEST(test_inc_paths);
    RUN_TEST(test_inc_uses_data_at_completion);
    RUN_TEST(test_T5_eviction_writeback);
    RUN_TEST(test_clean_victim_dropped_silently);
    RUN_TEST(test_T1_hit_rate);
    RUN_TEST(test_polling_is_idempotent);
    RUN_TEST(test_T2_read_sharing);
    RUN_TEST(test_snoop_M_BusRd_flush);
    RUN_TEST(test_snoop_BusRdX_invalidates);
    RUN_TEST(test_snoop_S_BusRd_asserts_shared_no_supply);
    RUN_TEST(test_snoop_S_BusUpgr_invalidates);
    RUN_TEST(test_snoop_impossible_BusUpgr_asserts);
    RUN_TEST(test_writeback_not_snooped);
    RUN_TEST(test_T6_upgrade_race);
    RUN_TEST(test_writeback_cancelled_after_snoop);
    RUN_TEST(test_snoop_finds_victim_during_writeback_wait);
    RUN_TEST(test_T3_counter_two_caches);
    RUN_TEST(test_msi_private_read_installs_S);
    RUN_TEST(test_msi_vs_mesi_T1_traffic);
    RUN_TEST(test_msi_never_uses_E_two_cores);
    RUN_TEST(test_4cache_BusRdX_invalidates_three_sharers);
    RUN_TEST(test_4cache_BusUpgr_invalidates_three_sharers);
    RUN_TEST(test_4cache_counter);
    std::cout << "\nAll cache tests passed.\n";
    return 0;
}
