// cache.cpp - private L1 cache and MESI controller (owner: Aiman).
// Transition tables: plan Section 5 and docs/mesi_table.md.
#include "cache.h"

#include <sstream>
#include <stdexcept>

// Assertions stay on in every build (plan A3.3). Throwing makes them testable.
#define MESI_ASSERT(cond, msg)                                              \
    do {                                                                    \
        if (!(cond)) {                                                      \
            std::ostringstream mesi_oss_;                                   \
            mesi_oss_ << "MESI assert, cache " << core_id_ << ": " << msg;  \
            throw std::logic_error(mesi_oss_.str());                        \
        }                                                                   \
    } while (0)

char toChar(MesiState s) {
    switch (s) {
        case MesiState::M: return 'M';
        case MesiState::E: return 'E';
        case MesiState::S: return 'S';
        default: return 'I';
    }
}

Cache::Cache(int core_id, Stats* stats) : core_id_(core_id), stats_(stats) {}

void Cache::tick() {}

// ============================================================================
// Core side (plan Section 5, processor table)
// ============================================================================

CpuResp Cache::onCpuRequest(const CpuReq& req) {
    if (phase_ == Phase::Done) {  // access finished on the bus last cycle
        phase_ = Phase::Idle;
        return done_resp_;
    }
    if (phase_ != Phase::Idle) {  // still waiting for the bus
        MESI_ASSERT(req.addr == cur_.addr && req.op == cur_.op,
                    "core changed its request while stalled");
        return CpuResp{false, 0};
    }

    // New access
    cur_      = req;
    used_bus_ = false;
    CacheLine& l = lines_[indexOf(req.addr)];

    if (holds(l, req.addr)) {
        if (!isWrite(req.op)) {  // read hit in M, E or S
            finish(l.data[wordOffset(req.addr)]);
            phase_ = Phase::Idle;
            return done_resp_;
        }
        if (l.state == MesiState::M || l.state == MesiState::E) {  // silent upgrade
            l.state = MesiState::M;
            finish(applyWrite(l));
            phase_ = Phase::Idle;
            return done_resp_;
        }
        // Write or INC to S: invalidate the others, no data needed
        raise(BusType::BusUpgr, lineAddr(req.addr));
        used_bus_ = true;
        phase_    = Phase::WaitFill;
        return CpuResp{false, 0};
    }

    // Miss. Deal with the line currently at this index (plan 4.8).
    if (l.valid && l.state == MesiState::M) {
        // Dirty victim: Writeback first. It stays in M until the Writeback
        // completes so snoops still find it.
        raise(BusType::Writeback, makeAddr(l.tag, indexOf(req.addr)), l.data);
        phase_ = Phase::WaitWriteback;
    } else {
        if (l.valid) invalidate(l);  // E or S victim dropped silently
        raiseFill();
    }
    return CpuResp{false, 0};
}

void Cache::onBusComplete(const BusReq& req, bool shared, const LineData& data) {
    MESI_ASSERT(req.core_id == core_id_, "completion delivered to the wrong cache");
    CacheLine& l = lines_[indexOf(cur_.addr)];

    switch (req.type) {
        case BusType::Writeback: {
            MESI_ASSERT(phase_ == Phase::WaitWriteback, "unexpected Writeback completion");
            MESI_ASSERT(l.valid && l.state == MesiState::M && makeAddr(l.tag, indexOf(cur_.addr)) == req.addr,
                        "Writeback victim changed while the Writeback was in flight");
            invalidate(l);  // eviction, not counted as an invalidation
            raiseFill();
            return;
        }
        case BusType::BusRd: {
            MESI_ASSERT(phase_ == Phase::WaitFill && !isWrite(cur_.op), "unexpected BusRd completion");
            // E only in MESI with no other copy. MSI has no E (plan 4.10), so a later
            // write to this line takes the S path and raises BusUpgr.
            install(l, cur_.addr, data, (!shared && protocol_ == Protocol::MESI) ? MesiState::E : MesiState::S);
            finish(l.data[wordOffset(cur_.addr)]);
            return;
        }
        case BusType::BusRdX: {
            MESI_ASSERT(phase_ == Phase::WaitFill && isWrite(cur_.op), "unexpected BusRdX completion");
            install(l, cur_.addr, data, MesiState::M);
            finish(applyWrite(l));  // INC adds 1 to the data held now (plan 4.5)
            return;
        }
        case BusType::BusUpgr: {
            MESI_ASSERT(phase_ == Phase::WaitFill && isWrite(cur_.op), "unexpected BusUpgr completion");
            MESI_ASSERT(holds(l, cur_.addr) && l.state == MesiState::S,
                        "BusUpgr completed but the line is no longer S (onGrant should have converted it)");
            l.state = MesiState::M;
            finish(applyWrite(l));
            return;
        }
    }
}

// ============================================================================
// Grant-time rule (plan 4.7)
// ============================================================================

bool Cache::onGrant(BusReq& req) {
    MESI_ASSERT(has_bus_req_, "granted without a pending request");
    MESI_ASSERT(req.core_id == core_id_ && req.addr == bus_req_.addr && req.type == bus_req_.type,
                "granted request does not match the pending one");
    has_bus_req_ = false;
    CacheLine& l = lines_[indexOf(req.addr)];

    if (req.type == BusType::BusUpgr) {
        // Line was invalidated while we waited -> we need the data again.
        if (!(holds(l, req.addr) && l.state == MesiState::S)) {
            req.type = bus_req_.type = BusType::BusRdX;
        }
        return true;
    }

    if (req.type == BusType::Writeback) {
        bool still_m = l.valid && l.state == MesiState::M && makeAddr(l.tag, indexOf(req.addr)) == req.addr;
        if (!still_m) {
            // A snoop already flushed (BusRd, now S) or took (BusRdX, now I) the
            // victim. Cancel and go straight to the fill.
            if (l.valid && makeAddr(l.tag, indexOf(req.addr)) == req.addr) invalidate(l);
            raiseFill();
            return false;
        }
        req.data = bus_req_.data = l.data;  // latest victim data
    }
    return true;
}

// ============================================================================
// Snoop side (plan Section 5, snoop table)
// ============================================================================

SnoopResp Cache::snoop(const BusReq& req) {
    SnoopResp r{};
    MESI_ASSERT(req.core_id != core_id_, "a cache must not snoop its own transaction");
    if (req.type == BusType::Writeback) return r;  // Writebacks are not snooped

    CacheLine& l = lines_[indexOf(req.addr)];
    if (!holds(l, req.addr)) return r;  // I: nothing to do

    r.shared = true;
    switch (l.state) {
        case MesiState::M:
        case MesiState::E: {
            const bool was_m = (l.state == MesiState::M);
            MESI_ASSERT(req.type != BusType::BusUpgr,
                        "BusUpgr seen while this cache holds the line in " << toChar(l.state)
                            << " (requester in S means nobody else is in M or E), addr 0x"
                            << std::hex << req.addr);
            r.has_modified = was_m;
            r.supply_data  = true;  // cache-to-cache
            r.data         = l.data;
            if (req.type == BusType::BusRd) {
                l.state = MesiState::S;  // M: bus also writes the data to memory (flush)
            } else {                     // BusRdX
                invalidate(l);
                if (stats_) ++stats_->invalidations;
            }
            break;
        }
        case MesiState::S: {
            if (req.type != BusType::BusRd) {  // BusRdX or BusUpgr
                invalidate(l);
                if (stats_) ++stats_->invalidations;
            }
            // S copies never supply data; shared is already asserted
            break;
        }
        case MesiState::I: break;
    }
    return r;
}

// ============================================================================
// Inspection
// ============================================================================

MesiState Cache::stateOf(Addr addr) const {
    const CacheLine& l = lines_[indexOf(addr)];
    return holds(l, addr) ? l.state : MesiState::I;
}

bool Cache::peekWord(Addr addr, Word& out) const {
    const CacheLine& l = lines_[indexOf(addr)];
    if (!holds(l, addr)) return false;
    out = l.data[wordOffset(addr)];
    return true;
}

// ============================================================================
// Helpers
// ============================================================================

void Cache::raise(BusType type, Addr line_addr, const LineData& data) {
    MESI_ASSERT(!has_bus_req_, "second bus request raised while one is pending");
    bus_req_     = BusReq{core_id_, type, line_addr, data};
    has_bus_req_ = true;
}

void Cache::raiseFill() {
    raise(isWrite(cur_.op) ? BusType::BusRdX : BusType::BusRd, lineAddr(cur_.addr));
    used_bus_ = true;
    phase_    = Phase::WaitFill;
}

void Cache::install(CacheLine& l, Addr a, const LineData& data, MesiState st) {
    l.valid = true;
    l.tag   = tagOf(a);
    l.data  = data;
    l.state = st;
}

void Cache::invalidate(CacheLine& l) {
    l.valid = false;
    l.state = MesiState::I;
}

Word Cache::applyWrite(CacheLine& l) {
    Word& w = l.data[wordOffset(cur_.addr)];
    if (cur_.op == CpuOp::INC) {
        w += 1;
        return w;
    }
    w = cur_.wdata;
    return 0;
}

void Cache::finish(Word rdata) {
    if (stats_) {
        if (used_bus_) ++stats_->misses(core_id_);
        else           ++stats_->hits(core_id_);
    }
    done_resp_ = CpuResp{true, rdata};
    phase_     = Phase::Done;
}
