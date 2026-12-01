// core.cpp - implementation of Trace-replay Core (owner: Hiba).
#include "core.h"
#include "trace_reader.h"

#include <iomanip>
#include <sstream>
#include <stdexcept>

Core::Core(int core_id, const std::string& trace_path, Cache& cache)
    : core_id_(core_id),
      cache_(cache),
      reader_(std::make_unique<TraceReader>(trace_path)) {}

Core::~Core() = default;

bool Core::finished() const {
    return finished_;
}

void Core::handleResponse(const CpuResp& resp) {
    if (in_wait_) {
        if (resp.rdata == wait_target_val_) {
            // WAIT condition met
            in_wait_         = false;
            stalled_         = false;
        } else {
            // Still waiting, stay stalled so next tick() re-polls
            stalled_ = true;
        }
        return;
    }

    if (in_inc_na_) {
        if (!in_inc_na_step2_) {
            // Step 1 (LOAD) finished; now issue Step 2 (STORE loaded + 1)
            in_inc_na_step2_   = true;
            current_req_.op    = CpuOp::STORE;
            current_req_.wdata = resp.rdata + 1;
            CpuResp store_resp = cache_.onCpuRequest(current_req_);
            if (store_resp.ready) {
                in_inc_na_       = false;
                in_inc_na_step2_ = false;
                stalled_         = false;
            } else {
                stalled_ = true;
            }
            return;
        } else {
            // Step 2 (STORE) finished
            in_inc_na_       = false;
            in_inc_na_step2_ = false;
            stalled_         = false;
            return;
        }
    }

    if (current_req_.op == CpuOp::LOAD) {
        if (has_expected_val_ && resp.rdata != expected_val_) {
            std::ostringstream oss;
            oss << "Core " << core_id_ << " at cycle " << cycle_
                << ": LOAD mismatch at addr 0x" << std::hex << current_req_.addr
                << std::dec << " - expected " << expected_val_
                << ", got " << resp.rdata;
            throw std::runtime_error(oss.str());
        }
        stalled_ = false;
        return;
    }

    // Normal STORE or INC completed
    stalled_ = false;
}

void Core::tick() {
    if (finished_) {
        ++cycle_;
        return;
    }

    // Check elapsed time before polling or accepting any response.
    const Cycle wait_elapsed = cycle_ - wait_start_cycle_;
    if (in_wait_ && wait_elapsed > cfg::WAIT_TIMEOUT_CYCLES) {
        std::ostringstream oss;
        oss << "Core " << core_id_ << ": WAIT timeout on addr 0x"
            << std::hex << current_req_.addr << std::dec
            << " after " << wait_elapsed << " elapsed cycles"
            << " (limit " << cfg::WAIT_TIMEOUT_CYCLES << ")";
        throw std::runtime_error(oss.str());
    }

    // 1. If currently stalled waiting for a pending cache request
    if (stalled_) {
        CpuResp resp = cache_.onCpuRequest(current_req_);
        if (resp.ready) {
            handleResponse(resp);
        }
    }

    // 2. If not stalled, check if the next trace operation is ready to issue
    if (!stalled_ && reader_->hasNext()) {
        const auto& next_rec = reader_->peek();
        if (cycle_ >= next_rec.cycle) {
            auto rec = reader_->next();

            current_req_.core_id = core_id_;
            current_req_.addr    = rec.addr;
            current_req_.op      = rec.op;
            current_req_.wdata   = rec.value;
            has_expected_val_    = rec.has_expected_value;
            expected_val_        = rec.value;

            if (rec.op == CpuOp::WAIT) {
                in_wait_          = true;
                wait_target_val_  = rec.value;
                wait_start_cycle_ = cycle_;
                current_req_.op   = CpuOp::LOAD;  // Polls are issued as LOADs
            } else if (rec.op == CpuOp::INC_NA) {
                in_inc_na_        = true;
                in_inc_na_step2_  = false;
                current_req_.op   = CpuOp::LOAD;  // Step 1 is LOAD
            }

            // Issue request to cache
            CpuResp resp = cache_.onCpuRequest(current_req_);
            if (resp.ready) {
                handleResponse(resp);
            } else {
                stalled_ = true;
            }
        }
    }

    // 3. If trace is exhausted and no operations are pending
    if (!stalled_ && !reader_->hasNext() && !in_wait_ && !in_inc_na_) {
        finished_ = true;
    }

    ++cycle_;
}
