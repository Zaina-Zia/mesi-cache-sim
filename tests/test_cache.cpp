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
    RUN_TEST(test_T5_eviction_writeback);
    RUN_TEST(test_clean_victim_dropped_silently);
    RUN_TEST(test_T1_hit_rate);
    RUN_TEST(test_polling_is_idempotent);
    std::cout << "\nAll cache tests passed.\n";
    return 0;
}
