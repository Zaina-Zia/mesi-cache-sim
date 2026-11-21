// bus.h - bus request types, snoop response, arbiter, atomic bus (owner: Zaina).
#pragma once
#include <array>
#include <optional>
#include <vector>

#include "config.h"

class Cache;    // Aiman
class Memory;   // memory.h
class Checker;  // checker.h
struct Stats;   // Hiba

enum class BusType { BusRd, BusRdX, BusUpgr, Writeback };

struct LineData {
    std::array<Word, cfg::WORDS_PER_LINE> w{};
};

// Cache -> Bus. addr is the line-aligned address; data is used by Writeback only.
struct BusReq {
    int      core_id = 0;
    BusType  type    = BusType::BusRd;
    Addr     addr    = 0;
    LineData data{};
};

// Cache -> Bus, answer to snoop().
struct SnoopResp {
    bool     shared      = false;  // I hold a valid copy
    bool     has_modified = false; // my copy was M (memory is stale)
    bool     supply_data = false;  // I (an M or E owner) supply the line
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

// Atomic bus: one transaction in flight. Grant cycle is the serialization point (4.2):
// arbitrate -> requester onGrant() -> snoop() on all others -> merge -> pick data
// source -> busy countdown -> deliver fill.
class Bus {
public:
    Bus(int n_cores, Memory& mem, Stats& stats, Checker& checker);

    void attachCache(int core_id, Cache* c);

    // A cache posts its (single) outstanding request. May be cancelled/converted
    // later through onGrant().
    void request(const BusReq& r);
    bool hasPending(int core_id) const { return pending_[core_id].has_value(); }
    bool busy() const { return remaining_ > 0; }

    void tick();  // step 3 of the tick order

private:
    int  n_;
    Memory&  mem_;
    Stats&   stats_;
    Checker& checker_;
    Arbiter  arb_;
    std::vector<Cache*> caches_;
    std::vector<std::optional<BusReq>> pending_;

    // transaction in flight
    BusReq    cur_{};
    SnoopResp merged_{};
    LineData  fill_{};
    int       remaining_ = 0;
};
