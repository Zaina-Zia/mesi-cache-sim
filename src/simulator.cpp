// simulator.cpp - builds the system and runs the tick loop (owner: Zaina). Z1B.1, Z1B.2
#include "simulator.h"

#include <cstdio>
#include <string>

#include "cache.h"
#include "core.h"
#include "stats.h"
#include "vcd.h"

namespace {

// A Cache that reports every completed access to the checker (invariant 2). It wraps
// onCpuRequest(), which is virtual, so Aiman's cache code needs no change.
class CheckedCache : public Cache {
public:
    CheckedCache(int id, Stats* stats, Checker* checker, const Cycle* now)
        : Cache(id, stats), checker_(checker), now_(now) {}

    CpuResp onCpuRequest(const CpuReq& req) override {
        const CpuResp r = Cache::onCpuRequest(req);
        if (r.ready) {
            switch (req.op) {
                case CpuOp::LOAD:
                case CpuOp::WAIT: checker_->onLoad(id(), req.addr, r.rdata, *now_); break;
                case CpuOp::STORE: checker_->onStore(id(), req.addr, req.wdata, *now_); break;
                case CpuOp::INC: checker_->onInc(id(), req.addr, r.rdata, *now_); break;
                case CpuOp::INC_NA: break;  // the core splits it into a LOAD and a STORE
            }
        }
        return r;
    }

private:
    Checker*     checker_;
    const Cycle* now_;
};

std::string testName(std::string dir) {
    while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
    const size_t p = dir.find_last_of("/\\");
    return (p == std::string::npos) ? dir : dir.substr(p + 1);
}

}  // namespace

Simulator::Simulator(const Options& opt) : opt_(opt) {
    stats_   = std::make_unique<Stats>();
    mem_     = std::make_unique<Memory>(*stats_);
    checker_ = std::make_unique<Checker>(opt_.cores, *mem_);
    bus_     = std::make_unique<Bus>(opt_.cores, *mem_, *stats_, checker_.get());

    if (opt_.inject_bug) bus_->enableBugInjection();

    std::vector<Cache*> raw;
    for (int i = 0; i < opt_.cores; ++i) {
        caches_.push_back(std::make_unique<CheckedCache>(i, stats_.get(), checker_.get(), &cycle_));
        caches_.back()->setProtocol(opt_.protocol);
        bus_->attachCache(i, caches_.back().get());
        raw.push_back(caches_.back().get());
    }
    checker_->attachCaches(raw);

    for (int i = 0; i < opt_.cores; ++i) {
        const std::string path = opt_.trace_dir + "/core" + std::to_string(i) + ".trace";
        cores_.push_back(std::make_unique<Core>(i, path, *caches_[static_cast<size_t>(i)]));
    }
}

Simulator::~Simulator() = default;

int Simulator::run() {
    std::unique_ptr<VcdWriter> vcd;
    if (!opt_.vcd_path.empty())
        vcd = std::make_unique<VcdWriter>(opt_.vcd_path, opt_.vcd_addr, opt_.cores);
    auto accesses = [&]() {  // completed accesses over all cores: the progress measure
        uint64_t n = 0;
        for (int i = 0; i < opt_.cores; ++i) n += stats_->hits(i) + stats_->misses(i);
        return n;
    };

    uint64_t last_progress   = 0;
    Cycle    last_change     = 0;
    bool     all_done        = false;

    for (cycle_ = 0; cycle_ < opt_.max_cycles; ++cycle_) {
        // Tick order (plan 4.2): core, cache, bus, memory, then stats/checker/vcd.
        for (auto& c : cores_) c->tick();
        for (auto& c : caches_) c->tick();
        bus_->tick(cycle_);
        mem_->tick();
        if (vcd) vcd->sample(cycle_, *bus_, caches_);

        all_done = true;
        for (auto& c : cores_) all_done = all_done && c->finished();
        if (all_done) { ++cycle_; break; }

        // Deadlock guard (Z1B.2)
        const uint64_t p = accesses();
        if (p != last_progress) { last_progress = p; last_change = cycle_; }
        if (cycle_ - last_change >= cfg::DEADLOCK_CYCLES) {
            std::fprintf(stderr, "DEADLOCK: no core completed an access for %llu cycles (cycle %llu)\n",
                         static_cast<unsigned long long>(cfg::DEADLOCK_CYCLES),
                         static_cast<unsigned long long>(cycle_));
            for (int i = 0; i < opt_.cores; ++i)
                std::fprintf(stderr, "  core %d: %s, bus request pending: %s\n", i,
                             cores_[static_cast<size_t>(i)]->finished() ? "finished" : "stalled",
                             caches_[static_cast<size_t>(i)]->hasBusRequest() ? "yes" : "no");
            return 3;
        }
    }

    if (vcd) vcd->close();

    if (!all_done) {
        std::fprintf(stderr, "TIMEOUT: cores not finished after --max-cycles=%llu\n",
                     static_cast<unsigned long long>(opt_.max_cycles));
        return 4;
    }

    stats_->total_cycles = cycle_;
    const std::string name = testName(opt_.trace_dir);
    const std::string proto = (opt_.protocol == Protocol::MSI) ? "msi" : "mesi";

    stats_->print();
    stats_->writeCsv(opt_.out, name, proto, opt_.cores);

    const bool ok = checker_->checkFinal(opt_.trace_dir + "/expect.txt");
    std::printf("RESULT: %s %s\n", ok ? "PASS" : "FAIL", name.c_str());
    return ok ? 0 : 1;
}
