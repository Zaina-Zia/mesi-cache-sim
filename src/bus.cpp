// bus.cpp - arbiter and atomic bus (owner: Zaina). Z1A.1, Z1A.2, Z1A.4
#include "bus.h"

#include <cstdio>
#include <cstdlib>

#include "cache.h"
#include "checker.h"
#include "memory.h"
#include "stats.h"

// ---------------------------------------------------------------- Arbiter (plan 4.3)
int Arbiter::grant(const std::vector<bool>& pending) {
    for (int k = 0; k < n_; ++k) {
        const int i = (ptr_ + k) % n_;
        if (pending[static_cast<size_t>(i)]) {
            ptr_ = (i + 1) % n_;
            return i;
        }
    }
    return -1;
}

// ---------------------------------------------------------------- Bus
Bus::Bus(int n_cores, Memory& mem, Stats& stats, Checker* checker)
    : n_(n_cores),
      mem_(mem),
      stats_(stats),
      checker_(checker),
      arb_(n_cores),
      caches_(static_cast<size_t>(n_cores), nullptr) {}

void Bus::attachCache(int core_id, Cache* c) { caches_[static_cast<size_t>(core_id)] = c; }

// One call per cycle. A transaction granted in cycle t keeps the bus busy for N cycles
// (t .. t+N-1), is delivered in cycle t+N-1, and the next grant is possible at t+N.
void Bus::tick(Cycle now) {
    if (remaining_ == 0) grantNext();
    occupied_ = remaining_ > 0;
    if (occupied_) {
        ++stats_.bus_busy_cycles;
        if (--remaining_ == 0) complete(now);
    }
}

void Bus::grantNext() {
    std::vector<bool> pending(static_cast<size_t>(n_), false);
    // A cancelled grant (stale Writeback, plan 4.7) uses no bus time, so arbitrate again
    // in the same cycle. The cache has already raised its fill request instead.
    for (int tries = 0; tries <= n_; ++tries) {
        for (int i = 0; i < n_; ++i) {
            Cache* c = caches_[static_cast<size_t>(i)];
            pending[static_cast<size_t>(i)] = (c != nullptr) && c->hasBusRequest();
        }
        const int w = arb_.grant(pending);
        if (w < 0) return;

        BusReq req = caches_[static_cast<size_t>(w)]->busRequest();
        req.core_id = w;
        if (!caches_[static_cast<size_t>(w)]->onGrant(req)) continue;  // cancelled
        launch(req);
        return;
    }
}

void Bus::snoopAll(const BusReq& req) {
    for (int i = 0; i < n_; ++i) {
        if (i == req.core_id) continue;
        Cache* c = caches_[static_cast<size_t>(i)];
        if (c == nullptr) continue;
        const SnoopResp r = c->snoop(req);  // all state changes in the other caches happen now
        merged_.shared       = merged_.shared || r.shared;
        merged_.has_modified = merged_.has_modified || r.has_modified;
        if (r.supply_data) {
            if (merged_.supply_data) {
                std::fprintf(stderr, "BUS ERROR: two caches supply line 0x%X (core %d and another)\n",
                             req.addr, i);
                std::abort();
            }
            merged_.supply_data = true;
            merged_.data        = r.data;
        }
    }
}

// The grant cycle: counts the final request type, snoops, picks the data source and
// sets how long the bus stays busy (plan 4.1 / 4.2).
void Bus::launch(const BusReq& req) {
    cur_    = req;
    merged_ = SnoopResp{};
    fill_   = LineData{};

    switch (req.type) {
        case BusType::Writeback:  // memory write, no snoop, nobody else reacts
            ++stats_.Writeback;
            mem_.write(req.addr, req.data);
            remaining_ = cfg::ARB_CYCLES + mem_.latency();
            break;

        case BusType::BusUpgr:  // invalidate sharers, no data
            ++stats_.BusUpgr;
            snoopAll(req);
            remaining_ = cfg::BUSUPGR_CYCLES;
            break;

        case BusType::BusRd:
        case BusType::BusRdX:
            if (req.type == BusType::BusRd) ++stats_.BusRd; else ++stats_.BusRdX;
            if (!inject_bug_ || req.type != BusType::BusRdX) snoopAll(req);
            if (merged_.supply_data) {  // cache-to-cache
                fill_ = merged_.data;
                ++stats_.c2c;
                // M owner on BusRd: memory is updated at the same time, overlapped, free.
                if (req.type == BusType::BusRd && merged_.has_modified) mem_.write(req.addr, merged_.data);
                remaining_ = cfg::BUSRD_C2C_CYCLES;
            } else {
                fill_      = mem_.read(req.addr);
                remaining_ = cfg::ARB_CYCLES + cfg::SNOOP_CYCLES + mem_.latency();
            }
            break;
    }
}

void Bus::complete(Cycle now) {
    caches_[static_cast<size_t>(cur_.core_id)]->onBusComplete(cur_, merged_.shared, fill_);
    if (checker_ != nullptr) checker_->checkAfterTransaction(cur_, now);
}
