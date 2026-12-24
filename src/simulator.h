// simulator.h - top level: builds the system, runs the tick loop.
// Tick order each cycle: core, cache, bus, memory, stats/checker/vcd, cycle++.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "bus.h"
#include "checker.h"
#include "config.h"
#include "memory.h"

class Cache;
class Core;
struct Stats;

struct Options {
    std::string trace_dir;
    std::string out = "results/stats.csv";
    int         cores      = cfg::DEFAULT_CORES;
    Protocol    protocol   = Protocol::MESI;
    Cycle       max_cycles = cfg::DEFAULT_MAX_CYCLES;
    bool        inject_bug = false;  // --inject-bug: break invalidation on BusRdX
    std::string vcd_path;
    Addr        vcd_addr = 0;
};

class Simulator {
public:
    explicit Simulator(const Options& opt);
    ~Simulator();  // defined in simulator.cpp (members use incomplete types)
    Simulator(const Simulator&) = delete;
    Simulator& operator=(const Simulator&) = delete;

    // Runs until all cores finish, deadlock, or max_cycles. Returns process exit code.
    int run();

private:
    Options opt_;
    Cycle   cycle_ = 0;

    std::unique_ptr<Stats>                 stats_;
    std::unique_ptr<Memory>                mem_;
    std::unique_ptr<Checker>               checker_;
    std::unique_ptr<Bus>                   bus_;
    std::vector<std::unique_ptr<Cache>>    caches_;
    std::vector<std::unique_ptr<Core>>     cores_;
};
