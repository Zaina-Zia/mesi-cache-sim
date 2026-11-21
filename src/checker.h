// checker.h - coherence invariants + expect.txt check (owner: Zaina).
//  Inv1 single writer, Inv2 loads return latest write, Inv3 E/S copies equal memory.
// A failure prints cycle/core/addr/states and exits non-zero.
#pragma once
#include <string>
#include <unordered_map>
#include <vector>

#include "bus.h"
#include "config.h"

class Cache;
class Memory;

class Checker {
public:
    Checker(int n_cores, Memory& mem) : n_(n_cores), mem_(mem) {}

    void attachCaches(const std::vector<Cache*>& caches) { caches_ = caches; }

    // Called by the cache when an op completes (Inv2 + shadow memory update).
    void onLoad(int core, Addr addr, Word value, Cycle now);   // LOAD and WAIT polls
    void onStore(int core, Addr addr, Word value, Cycle now);
    void onInc(int core, Addr addr, Word new_value, Cycle now);

    // Called by the bus after each transaction completes (Inv1 + Inv3).
    void checkAfterTransaction(const BusReq& req, Cycle now);

    // End of run: expect.txt (VALUE addr n; STATE core addr M|E|S|I).
    // Returns true if every line holds; prints failures.
    bool checkFinal(const std::string& expect_path);

private:
    [[noreturn]] void fail(const char* what, Cycle now, int core, Addr addr);

    int n_;
    Memory& mem_;
    std::vector<Cache*> caches_;
    std::unordered_map<Addr, Word> shadow_;  // word addr -> latest value (default 0)
};
