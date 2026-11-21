// stats.h - simulation statistics and CSV reporting (owner: Hiba). Frozen after D0.
#pragma once
#include <cstdint>
#include <iostream>
#include <string>

#if __has_include("config.h")
#include "config.h"
#else
using Addr  = uint32_t;
using Word  = uint32_t;
using Cycle = uint64_t;
#endif

// Shared statistics object incremented by cores, caches, bus, and memory (plan Section 9).
struct Stats {
    // Cycle counters
    uint64_t total_cycles    = 0;  // Cycle at which the last core finished
    uint64_t bus_busy_cycles = 0;  // Cycles during which a transaction was in flight

    // Bus transactions granted, by final type (after any conversion at grant)
    uint64_t BusRd     = 0;
    uint64_t BusRdX    = 0;
    uint64_t BusUpgr   = 0;
    uint64_t Writeback = 0;

    // Coherence event counters
    uint64_t invalidations = 0;  // Lines moved to I due to snooped BusRdX / BusUpgr (not evictions)
    uint64_t c2c           = 0;  // Cache-to-cache transfers (fills supplied by another cache)

    // Main memory access counters
    uint64_t mem_reads  = 0;  // Memory reads
    uint64_t mem_writes = 0;  // Memory writes (including overlapped M flush on BusRd)

    // Per-core hit / miss counters (plan 4.9: hit = completed with no bus transaction)
    uint64_t c0_hits   = 0;
    uint64_t c0_misses = 0;
    uint64_t c1_hits   = 0;
    uint64_t c1_misses = 0;
    uint64_t c2_hits   = 0;  // for 4-core stretch goal
    uint64_t c2_misses = 0;
    uint64_t c3_hits   = 0;
    uint64_t c3_misses = 0;

    // Per-core hit / miss accessors
    uint64_t& hits(int core_id) {
        switch (core_id) {
            case 0: return c0_hits;
            case 1: return c1_hits;
            case 2: return c2_hits;
            default: return c3_hits;
        }
    }
    uint64_t hits(int core_id) const {
        switch (core_id) {
            case 0: return c0_hits;
            case 1: return c1_hits;
            case 2: return c2_hits;
            default: return c3_hits;
        }
    }
    uint64_t& misses(int core_id) {
        switch (core_id) {
            case 0: return c0_misses;
            case 1: return c1_misses;
            case 2: return c2_misses;
            default: return c3_misses;
        }
    }
    uint64_t misses(int core_id) const {
        switch (core_id) {
            case 0: return c0_misses;
            case 1: return c1_misses;
            case 2: return c2_misses;
            default: return c3_misses;
        }
    }

    // Reset all counter fields to zero
    void reset();

    // Print statistics summary table to output stream (default stdout)
    void print(std::ostream& os = std::cout) const;

    // Append/write one row of statistics to CSV matching Section 9 exact header:
    // test,protocol,cores,total_cycles,bus_busy_cycles,BusRd,BusRdX,BusUpgr,Writeback,invalidations,c2c,mem_reads,mem_writes,c0_hits,c0_misses,c1_hits,c1_misses
    void writeCsv(const std::string& filepath,
                  const std::string& test_name,
                  const std::string& protocol,
                  int num_cores) const;
};
