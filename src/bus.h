// bus.h - bus request types, snoop response, arbiter, atomic bus (owner: Zaina).
#pragma once
#include <array>
#include <vector>

#include "config.h"

class Cache;    // Aiman
class Memory;   // memory.h
class Checker;  // checker.h
struct Stats;   // Hiba

enum class BusType { BusRd, BusRdX, BusUpgr, Writeback };

// Same type as in cache.h (a repeated alias of one type is legal C++).
using LineData = std::array<Word, cfg::WORDS_PER_LINE>;

// Cache -> Bus. addr is the line-aligned address; data is used by Writeback only.
struct BusReq {
    int      core_id = 0;
    BusType  type    = BusType::BusRd;
    Addr     addr    = 0;
    LineData data{};
};

// Cache -> Bus, answer to snoop().
struct SnoopResp {
    bool     shared       = false;  // this cache held a valid copy at grant
    bool     has_modified = false;  // this cache held the line in M
    bool     supply_data  = false;  // this cache supplies the line (M or E owner)
    LineData data{};
};

// Round robin (plan 4.3). Pointer starts at core 0, moves to winner + 1.
class Arbiter {
public:
    explicit Arbiter(int n_cores) : n_(n_cores) {}
    // pending[i] true if core i has a request. Returns winner or -1 if none.
    int grant(const std::vector<bool>& pending);

private:
    int n_;
    int ptr_ = 0;
};

// Atomic bus: one transaction in flight. The grant cycle is the serialization point
// (plan 4.2): arbitrate -> requester onGrant() -> snoop() on all others -> merge ->
// pick data source -> stay busy N cycles -> onBusComplete() on the requester.
// The bus polls the caches (hasBusRequest/busRequest); caches never push.
class Bus {
public:
    Bus(int n_cores, Memory& mem, Stats& stats, Checker* checker = nullptr);

    void attachCache(int core_id, Cache* c);
    void enableBugInjection() { inject_bug_ = true; }

    void tick(Cycle now);  // step 3 of the tick order

    bool    busy() const { return remaining_ > 0; }
    int     owner() const { return busy() ? cur_.core_id : -1; }  // for VCD / tests
    BusType currentType() const { return cur_.type; }

    // Includes the completion cycle even when busy() has already cleared.
    const BusReq* occupiedTransaction() const { return occupied_ ? &cur_ : nullptr; }

private:
    void grantNext();
    void launch(const BusReq& req);
    void snoopAll(const BusReq& req);
    void complete(Cycle now);

    int      n_;
    Memory&  mem_;
    Stats&   stats_;
    Checker* checker_;  // may be null (unit tests)
    Arbiter  arb_;
    std::vector<Cache*> caches_;

    // transaction in flight
    BusReq    cur_{};
    SnoopResp merged_{};
    LineData  fill_{};
    int       remaining_ = 0;
    bool      occupied_ = false;
    bool      inject_bug_ = false;
};
