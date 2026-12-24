// core.h - CPU operations, request/response types, and Core interface.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "config.h"

// CPU operation types supported by trace reader and core
enum class CpuOp {
    LOAD,     // Read a word. Verifies against expected value if specified in trace.
    STORE,    // Write a word to memory/cache.
    INC,      // Atomic increment of the word by 1.
    WAIT,     // Spin-wait: poll word until it equals expected value.
    INC_NA    // Non-atomic increment (T8): LOAD then STORE (loaded + 1).
};

// Request from Core to L1 Cache
struct CpuReq {
    CpuOp op      = CpuOp::LOAD;
    Addr  addr    = 0;
    Word  wdata   = 0;
    int   core_id = 0;
};

// Response from L1 Cache to Core
struct CpuResp {
    bool ready = false;
    Word rdata = 0;
};

#include "cache.h"

class TraceReader;  // trace_reader.h

// Trace-replay core interface
class Core {
public:
    Core(int core_id, const std::string& trace_path, Cache& cache);
    virtual ~Core();

    void tick();            // Step 1 of the tick order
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

    // WAIT operation tracking
    bool   in_wait_          = false;
    Cycle  wait_start_cycle_ = 0;
    Word   wait_target_val_  = 0;

    // INC_NA non-atomic increment tracking (T8)
    bool in_inc_na_       = false;
    bool in_inc_na_step2_ = false;

    void handleResponse(const CpuResp& resp);
};
