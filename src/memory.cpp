// memory.cpp - 64 KB backing store (owner: Zaina). Z1A.3
#include "memory.h"

#include <cstdio>
#include <cstdlib>

#include "stats.h"

namespace {
void checkAddr(Addr a, const char* who) {
    if (a >= cfg::MEM_BYTES) {
        std::fprintf(stderr, "Memory::%s: address 0x%X outside 64 KB\n", who, a);
        std::abort();
    }
}
}  // namespace

Memory::Memory(Stats& stats, int latency)
    : stats_(stats), latency_(latency), words_(cfg::MEM_BYTES / cfg::WORD_BYTES, 0) {}

LineData Memory::read(Addr line_addr) {
    checkAddr(line_addr, "read");
    const size_t base = cfg::lineBase(line_addr) / cfg::WORD_BYTES;
    LineData d{};
    for (size_t i = 0; i < d.size(); ++i) d[i] = words_[base + i];
    ++stats_.mem_reads;
    return d;
}

void Memory::write(Addr line_addr, const LineData& d) {
    checkAddr(line_addr, "write");
    const size_t base = cfg::lineBase(line_addr) / cfg::WORD_BYTES;
    for (size_t i = 0; i < d.size(); ++i) words_[base + i] = d[i];
    ++stats_.mem_writes;
}

Word Memory::peekWord(Addr addr) const {
    checkAddr(addr, "peekWord");
    return words_[addr / cfg::WORD_BYTES];
}
