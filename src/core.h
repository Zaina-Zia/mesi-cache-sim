// core.h - CPU operations, request/response types, and Core interface (owner: Hiba). Frozen after D0.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#if __has_include("config.h")
#include "config.h"
#else
using Addr  = uint32_t;  // 16-bit address space, stored in 32 bits
using Word  = uint32_t;  // 4-byte word
using Cycle = uint64_t;
#endif

// CPU operation types supported by trace reader and core (plan 4.4, 4.5, 4.6)
enum class CpuOp {
    LOAD,     // Read a word. Verifies against expected value if specified in trace.
    STORE,    // Write a word to memory/cache.
    INC,      // Atomic increment of the word by 1 (plan 4.5).
    WAIT,     // Spin-wait: poll word until it equals expected value (plan 4.6).
    INC_NA    // Non-atomic increment (stretch goal T8): LOAD then STORE (loaded + 1).
};

// Request from Core to L1 Cache (plan Section 6)
struct CpuReq {
    CpuOp op      = CpuOp::LOAD;
    Addr  addr    = 0;
    Word  wdata   = 0;
    int   core_id = 0;
};

// Response from L1 Cache to Core (plan Section 6)
struct CpuResp {
    bool ready = false;
    Word rdata = 0;
};

#if __has_include("cache.h")
#include "cache.h"
#else
// Forward interface for L1 Cache until Aiman's cache.h is merged (plan Section 6)
class Cache {
public:
    virtual ~Cache() = default;
    virtual CpuResp onCpuRequest(const CpuReq& req) = 0;
};
#endif

class TraceReader;  // trace_reader.h

// Trace-replay core interface (plan 4.4, H1A.2)
class Core {
public:
    Core(int core_id, const std::string& trace_path, Cache& cache);
    virtual ~Core();

    void tick();            // Step 1 of the tick order (plan 4.2)
    bool finished() const;  // True when all trace operations have completed
    int  id() const { return core_id_; }
    Cycle currentCycle() const { return cycle_; }

private:
    int                          core_id_ = 0;
    Cache&                       cache_;
    std::unique_ptr<TraceReader> reader_;

    Cycle cycle_    = 0;
    bool  finished_ = false;

    // Stalled / in-flight request tracking
    bool   stalled_          = false;
    CpuReq current_req_{};
    bool   has_expected_val_ = false;
    Word   expected_val_     = 0;

    // WAIT operation tracking (plan 4.6)
    bool   in_wait_          = false;
    Cycle  wait_start_cycle_ = 0;
    Word   wait_target_val_  = 0;

    // INC_NA non-atomic increment tracking (stretch T8)
    bool in_inc_na_       = false;
    bool in_inc_na_step2_ = false;

    void handleResponse(const CpuResp& resp);
};
