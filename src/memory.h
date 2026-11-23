// memory.h - 64 KB backing store, line granularity (owner: Zaina).
#pragma once
#include <vector>

#include "bus.h"
#include "config.h"

struct Stats;  // Hiba

class Memory {
public:
    explicit Memory(Stats& stats, int latency = cfg::MEM_DATA_CYCLES);

    // Line-granular access by the bus. Each call counts one mem_read / mem_write
    // (the M flush on BusRd calls write() too, with no extra cycles).
    LineData read(Addr line_addr);
    void     write(Addr line_addr, const LineData& d);

    // Uncounted word peek for the checker and expect.txt.
    Word peekWord(Addr addr) const;

    int latency() const { return latency_; }
    void tick() {}  // step 4 of the tick order; latency is modelled by the bus

private:
    Stats&            stats_;
    int               latency_;
    std::vector<Word> words_;  // MEM_BYTES / 4, all 0
};
