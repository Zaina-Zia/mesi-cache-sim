// test_core.cpp - unit tests for Core, TraceReader, CacheStub, and Stats (owner: Hiba).
#include <cassert>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "bus.h"
#include "core.h"
#include "memory.h"
#include "stats.h"
#include "trace_reader.h"

// Always-hit Cache Stub (H1A.3)
class CacheStub : public Cache {
public:
    explicit CacheStub(int latency = 0) : stall_latency_(latency) {}

    CpuResp onCpuRequest(const CpuReq& req) override {
        ++request_count;

        // If configured with stall latency, simulate multi-cycle stall
        if (stall_latency_ > 0 && current_stall_ < stall_latency_) {
            ++current_stall_;
            return CpuResp{false, 0};
        }
        current_stall_ = 0;

        if (req.op == CpuOp::STORE) {
            mem_[req.addr] = req.wdata;
            return CpuResp{true, 0};
        } else if (req.op == CpuOp::LOAD) {
            Word val = mem_.count(req.addr) ? mem_[req.addr] : default_read_val_;
            return CpuResp{true, val};
        } else if (req.op == CpuOp::INC) {
            Word val = mem_.count(req.addr) ? mem_[req.addr] : 0;
            mem_[req.addr] = val + 1;
            return CpuResp{true, val + 1};
        }
        return CpuResp{true, 0};
    }

    void setWord(Addr addr, Word val) { mem_[addr] = val; }
    Word getWord(Addr addr) const { auto it = mem_.find(addr); return (it != mem_.end()) ? it->second : default_read_val_; }
    void setDefaultReadVal(Word val) { default_read_val_ = val; }
    void setLatency(int l) { stall_latency_ = l; }

    int request_count = 0;

private:
    int stall_latency_ = 0;
    int current_stall_ = 0;
    Word default_read_val_ = 0;
    std::unordered_map<Addr, Word> mem_;
};

static void test_trace_reader_valid() {
    std::cout << "[RUN] test_trace_reader_valid...\n";
    std::string path = "test_valid.trace";
    {
        std::ofstream out(path);
        out << "# A sample trace file\n"
            << "0 LOAD 0x100 -\n"
            << "\n"
            << "  10 STORE 0x200 42   # inline comment\n"
            << "20 INC 0x300 -\n"
            << "30 WAIT 0x400 99\n"
            << "40 INC_NA 0x500 -\n";
    }

    TraceReader tr(path);
    assert(tr.size() == 5);

    auto r0 = tr.next();
    assert(r0.cycle == 0 && r0.op == CpuOp::LOAD && r0.addr == 0x100 && !r0.has_expected_value);

    auto r1 = tr.next();
    assert(r1.cycle == 10 && r1.op == CpuOp::STORE && r1.addr == 0x200 && r1.value == 42);

    auto r2 = tr.next();
    assert(r2.cycle == 20 && r2.op == CpuOp::INC && r2.addr == 0x300);

    auto r3 = tr.next();
    assert(r3.cycle == 30 && r3.op == CpuOp::WAIT && r3.addr == 0x400 && r3.value == 99);

    auto r4 = tr.next();
    assert(r4.cycle == 40 && r4.op == CpuOp::INC_NA && r4.addr == 0x500);

    assert(!tr.hasNext());
    std::remove(path.c_str());
    std::cout << "[PASS] test_trace_reader_valid\n";
}

static void test_trace_reader_syntax_error() {
    std::cout << "[RUN] test_trace_reader_syntax_error...\n";
    std::string path = "test_invalid.trace";
    {
        std::ofstream out(path);
        out << "0 LOAD 0x100 -\n"
            << "5 BADOP 0x100 1\n";
    }

    bool caught = false;
    try {
        TraceReader tr(path);
    } catch (const std::runtime_error& e) {
        caught = true;
        std::string msg = e.what();
        assert(msg.find("test_invalid.trace:2") != std::string::npos);
    }
    assert(caught);
    std::remove(path.c_str());
    std::cout << "[PASS] test_trace_reader_syntax_error\n";
}

static void test_core_stall_and_resume() {
    std::cout << "[RUN] test_core_stall_and_resume...\n";
    std::string path = "test_stall.trace";
    {
        std::ofstream out(path);
        out << "0 STORE 0x100 55\n"
            << "0 LOAD 0x100 55\n";
    }

    CacheStub cache(2);  // 2-cycle stall per access
    Core core(0, path, cache);

    // Step cycle by cycle until finished
    int max_cycles = 50;
    while (!core.finished() && max_cycles-- > 0) {
        core.tick();
    }

    assert(core.finished());
    assert(cache.request_count >= 2);
    std::remove(path.c_str());
    std::cout << "[PASS] test_core_stall_and_resume\n";
}

static void test_core_issue_after_cache_fill() {
    const std::string path = "test_issue_after_fill.trace";
    {
        std::ofstream out(path);
        out << "0 LOAD 0x100 0\n"
            << "0 STORE 0x100 7\n";
    }

    Stats stats;
    Memory memory(stats);
    Cache cache(0, &stats);
    Bus bus(1, memory, stats);
    bus.attachCache(0, &cache);
    Core core(0, path, cache);
    const auto tick = [&]() {
        const Cycle cycle = core.currentCycle();
        core.tick();
        cache.tick();
        bus.tick(cycle);
        memory.tick();
    };

    for (Cycle cycle = 0; cycle < 11; ++cycle) {
        tick();
        assert(!core.finished());
        assert(cache.stateOf(0x100) == MesiState::I);
        assert(bus.busy());
    }
    tick();  // Cycle 11: bus finishes after the core tick and the cache latches its response.
    assert(!core.finished());
    assert(!bus.busy());
    assert(cache.stateOf(0x100) == MesiState::E);
    tick();  // Cycle 12: the core accepts the LOAD and issues the eligible STORE.
    assert(core.finished() && core.currentCycle() == 13);
    assert(cache.stateOf(0x100) == MesiState::M);
    Word value = 0;
    assert(cache.peekWord(0x100, value) && value == 7);
    assert(stats.BusRd == 1 && stats.bus_busy_cycles == 12);
    std::remove(path.c_str());
}

static void test_core_hit_and_trace_issue_cycles() {
    const std::string path = "test_hit_issue_cycles.trace";
    {
        std::ofstream out(path);
        out << "0 STORE 0x100 1\n"
            << "0 STORE 0x100 2\n"
            << "4 STORE 0x100 3\n";
    }

    CacheStub cache;
    Core core(0, path, cache);
    core.tick();  // Cycle 0
    assert(cache.getWord(0x100) == 1 && cache.request_count == 1);
    core.tick();  // Cycle 1
    assert(cache.getWord(0x100) == 2 && cache.request_count == 2);
    core.tick();  // Cycle 2
    core.tick();  // Cycle 3
    assert(!core.finished() && cache.request_count == 2);
    core.tick();  // Cycle 4
    assert(core.finished() && core.currentCycle() == 5);
    assert(cache.getWord(0x100) == 3 && cache.request_count == 3);
    std::remove(path.c_str());
}

static void test_core_load_mismatch() {
    std::cout << "[RUN] test_core_load_mismatch...\n";
    std::string path = "test_mismatch.trace";
    {
        std::ofstream out(path);
        out << "0 LOAD 0x100 999\n";  // Expect 999, but cache will return 0
    }

    CacheStub cache(0);
    cache.setWord(0x100, 42);  // Actual is 42
    Core core(0, path, cache);

    bool caught = false;
    try {
        core.tick();
    } catch (const std::runtime_error& e) {
        caught = true;
        std::string msg = e.what();
        assert(msg.find("LOAD mismatch") != std::string::npos);
    }
    assert(caught);
    std::remove(path.c_str());
    std::cout << "[PASS] test_core_load_mismatch\n";
}

static void test_core_wait_polling() {
    std::cout << "[RUN] test_core_wait_polling...\n";
    std::string path = "test_wait.trace";
    {
        std::ofstream out(path);
        out << "0 WAIT 0x200 1\n"
            << "0 LOAD 0x300 77\n";
    }

    CacheStub cache(0);
    cache.setWord(0x200, 0);  // Initially 0
    cache.setWord(0x300, 77);
    Core core(0, path, cache);

    // Poll 5 times while value is 0
    for (int i = 0; i < 5; ++i) {
        core.tick();
        assert(!core.finished());
    }

    // Now update flag to 1
    cache.setWord(0x200, 1);

    // Next ticks should satisfy WAIT and complete LOAD
    for (int i = 0; i < 5; ++i) {
        core.tick();
    }

    assert(core.finished());
    std::remove(path.c_str());
    std::cout << "[PASS] test_core_wait_polling\n";
}

static void expect_wait_timeout(Core& core, const CacheStub& cache, Cycle deadline) {
    assert(core.currentCycle() == deadline + 1);
    assert(!core.finished());
    const int requests = cache.request_count;
    bool caught = false;
    try {
        core.tick();
    } catch (const std::runtime_error& e) {
        const std::string message = e.what();
        assert(message.find("WAIT timeout on addr 0x200") != std::string::npos);
        assert(message.find("after 100001 elapsed cycles (limit 100000)") != std::string::npos);
        caught = true;
    }
    assert(caught);
    assert(cache.request_count == requests);
}

static void test_core_wait_match_at_deadline_after_delayed_issue() {
    constexpr Cycle start = 7;
    constexpr Cycle limit = cfg::WAIT_TIMEOUT_CYCLES;
    const std::string path = "test_wait_at_deadline.trace";
    {
        std::ofstream out(path);
        out << start << " WAIT 0x200 1\n";
    }

    CacheStub cache(static_cast<int>(limit));
    cache.setWord(0x200, 1);
    Core core(0, path, cache);
    while (core.currentCycle() < start) core.tick();
    assert(cache.request_count == 0);
    while (core.currentCycle() < start + limit) core.tick();
    assert(!core.finished() && cache.request_count == static_cast<int>(limit));
    core.tick();  // First ready response arrives exactly at the deadline.
    assert(core.finished() && core.currentCycle() == start + limit + 1);
    std::remove(path.c_str());
}

static void test_core_wait_timeouts() {
    constexpr Cycle limit = cfg::WAIT_TIMEOUT_CYCLES;
    const std::string path = "test_wait_timeouts.trace";
    {
        std::ofstream out(path);
        out << "0 WAIT 0x200 1\n";
    }

    for (int latency : {0, static_cast<int>(limit + 1), static_cast<int>(limit + 2)}) {
        CacheStub cache(latency);
        if (latency != 0) cache.setWord(0x200, 1);
        Core core(0, path, cache);
        while (core.currentCycle() <= limit) core.tick();
        // Covers failed hits, a first matching response one cycle late, and a still-unready request.
        assert(cache.request_count == static_cast<int>(limit + 1));
        expect_wait_timeout(core, cache, limit);
    }
    std::remove(path.c_str());
}

static void test_core_consecutive_wait_deadlines() {
    constexpr Cycle limit = cfg::WAIT_TIMEOUT_CYCLES;
    const std::string path = "test_consecutive_waits.trace";
    {
        std::ofstream out(path);
        out << "0 WAIT 0x200 1\n"
            << "0 WAIT 0x300 2\n";
    }

    CacheStub cache;
    Core core(0, path, cache);
    while (core.currentCycle() < limit) core.tick();
    cache.setWord(0x200, 1);
    core.tick();  // First WAIT accepts its match and the second WAIT starts in this tick.
    assert(!core.finished() && core.currentCycle() == limit + 1);
    assert(cache.request_count == static_cast<int>(limit + 2));
    while (core.currentCycle() < 2 * limit) core.tick();
    cache.setWord(0x300, 2);
    core.tick();
    assert(core.finished() && core.currentCycle() == 2 * limit + 1);
    std::remove(path.c_str());
}

static void test_core_inc_na() {
    std::cout << "[RUN] test_core_inc_na...\n";
    std::string path = "test_inc_na.trace";
    {
        std::ofstream out(path);
        out << "0 INC_NA 0x100 -\n";
    }

    CacheStub cache(0);
    cache.setWord(0x100, 10);
    Core core(0, path, cache);

    // Step 1: LOAD (read current value 10)
    core.tick();
    // Step 2: STORE (write incremented value 11)
    core.tick();

    assert(cache.getWord(0x100) == 11);
    assert(core.finished());

    std::remove(path.c_str());
    std::cout << "[PASS] test_core_inc_na\n";
}

static void test_stats_and_csv() {
    std::cout << "[RUN] test_stats_and_csv...\n";
    Stats s;
    s.total_cycles = 150;
    s.bus_busy_cycles = 30;
    s.BusRd = 4;
    s.BusRdX = 2;
    s.BusUpgr = 1;
    s.Writeback = 1;
    s.invalidations = 2;
    s.c2c = 1;
    s.mem_reads = 5;
    s.mem_writes = 2;
    s.c0_hits = 40;
    s.c0_misses = 4;
    s.c1_hits = 30;
    s.c1_misses = 6;

    std::string csv_path = "test_stats.csv";
    std::remove(csv_path.c_str());

    // 1. Write to non-existent file
    s.writeCsv(csv_path, "T1", "MESI", 2);

    {
        std::ifstream in(csv_path);
        assert(in.is_open());
        std::string header, row;
        std::getline(in, header);
        std::getline(in, row);
        assert(header == "test,protocol,cores,total_cycles,bus_busy_cycles,BusRd,BusRdX,BusUpgr,Writeback,invalidations,c2c,mem_reads,mem_writes,c0_hits,c0_misses,c1_hits,c1_misses");
        assert(row.find("T1,MESI,2,150,30,4,2,1,1,2,1,5,2,40,4,30,6") != std::string::npos);
    }
    std::remove(csv_path.c_str());

    // 2. Write to existing 0-byte file (edge case where empty file already exists)
    {
        std::ofstream empty_f(csv_path);  // creates 0-byte file
    }
    s.writeCsv(csv_path, "T1", "MESI", 2);

    {
        std::ifstream in(csv_path);
        assert(in.is_open());
        std::string header, row;
        std::getline(in, header);
        std::getline(in, row);
        assert(header == "test,protocol,cores,total_cycles,bus_busy_cycles,BusRd,BusRdX,BusUpgr,Writeback,invalidations,c2c,mem_reads,mem_writes,c0_hits,c0_misses,c1_hits,c1_misses");
        assert(row.find("T1,MESI,2,150,30,4,2,1,1,2,1,5,2,40,4,30,6") != std::string::npos);
    }

    std::remove(csv_path.c_str());
    std::cout << "[PASS] test_stats_and_csv\n";
}

int main() {
    std::cout << "=== Running Core, TraceReader, and Stats Unit Tests ===\n";
    test_trace_reader_valid();
    test_trace_reader_syntax_error();
    test_core_stall_and_resume();
    test_core_issue_after_cache_fill();
    test_core_hit_and_trace_issue_cycles();
    test_core_load_mismatch();
    test_core_wait_polling();
    test_core_wait_match_at_deadline_after_delayed_issue();
    test_core_wait_timeouts();
    test_core_consecutive_wait_deadlines();
    test_core_inc_na();
    test_stats_and_csv();
    std::cout << "All unit tests passed successfully!\n";
    return 0;
}
