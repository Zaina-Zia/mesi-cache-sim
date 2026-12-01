// config.h - all system parameters and timing (owner: Zaina). Frozen after D0.
#pragma once
#include <cstdint>

using Addr  = uint32_t;  // 16-bit address space, stored in 32 bits
using Word  = uint32_t;  // 4-byte word
using Cycle = uint64_t;

namespace cfg {

// ---- Geometry (plan 4.1) ----
constexpr int WORD_BYTES      = 4;
constexpr int LINE_BYTES      = 16;
constexpr int WORDS_PER_LINE  = LINE_BYTES / WORD_BYTES;  // 4
constexpr int LINES_PER_CACHE = 16;                       // direct-mapped
constexpr uint32_t MEM_BYTES  = 64 * 1024;                // 0x0000..0xFFFF

constexpr int OFFSET_BITS = 4;  // bits 3:0
constexpr int INDEX_BITS  = 4;  // bits 7:4
constexpr int TAG_BITS    = 8;  // bits 15:8

constexpr int DEFAULT_CORES = 2;
constexpr int MAX_CORES     = 4;

// ---- Timing in cycles (plan 4.1) ----
constexpr int HIT_CYCLES         = 1;
constexpr int ARB_CYCLES         = 1;
constexpr int SNOOP_CYCLES       = 1;
constexpr int MEM_DATA_CYCLES    = 10;  // data from memory / memory write
constexpr int C2C_DATA_CYCLES    = 2;   // data from another cache
constexpr int UPGR_DATA_CYCLES   = 0;   // BusUpgr moves no data

// Resulting totals; the bus is busy for the whole time.
constexpr int BUSRD_MEM_CYCLES = ARB_CYCLES + SNOOP_CYCLES + MEM_DATA_CYCLES;   // 12
constexpr int BUSRD_C2C_CYCLES = ARB_CYCLES + SNOOP_CYCLES + C2C_DATA_CYCLES;   // 4
constexpr int BUSUPGR_CYCLES   = ARB_CYCLES + SNOOP_CYCLES + UPGR_DATA_CYCLES;  // 2
constexpr int WRITEBACK_CYCLES = ARB_CYCLES + MEM_DATA_CYCLES;                  // 11 (no snoop)

static_assert(BUSRD_MEM_CYCLES == 12, "BusRd/BusRdX from memory must be 12");
static_assert(BUSRD_C2C_CYCLES == 4,  "cache-to-cache must be 4");
static_assert(BUSUPGR_CYCLES == 2,    "BusUpgr must be 2");
static_assert(WRITEBACK_CYCLES == 11, "Writeback must be 11");

// ---- Limits ----
constexpr Cycle WAIT_TIMEOUT_CYCLES = 100000;  // WAIT elapsed-cycle limit (4.6)
constexpr Cycle DEADLOCK_CYCLES     = 10000;   // no progress guard (Z1B.2)
constexpr Cycle DEFAULT_MAX_CYCLES  = 10000000;

// ---- Address helpers ----
constexpr Addr offsetOf(Addr a)   { return a & 0xF; }
constexpr Addr indexOf(Addr a)    { return (a >> OFFSET_BITS) & 0xF; }
constexpr Addr tagOf(Addr a)      { return (a >> (OFFSET_BITS + INDEX_BITS)) & 0xFF; }
constexpr Addr lineBase(Addr a)   { return a & ~Addr(LINE_BYTES - 1); }
constexpr int  wordInLine(Addr a) { return static_cast<int>(offsetOf(a) / WORD_BYTES); }

}  // namespace cfg

enum class Protocol { MESI, MSI };  // --protocol mesi|msi
