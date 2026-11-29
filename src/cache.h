// cache.h - private L1 cache and MESI controller (owner: Aiman). Frozen after D0.
//
// Direct-mapped, 16 lines x 16 bytes (plan 4.1). Blocking, in-order: at most one
// CPU access in flight (plan 4.2). The cache owns every MESI state change; the
// bus only moves transactions (plan Section 5).
//
// Bus contract (plan 4.2, 4.7), per transaction:
//   1. Bus sees hasBusRequest() and copies busRequest().
//   2. Arbiter picks this cache -> bus calls onGrant(req).
//        returns true  : go ahead with req (type may have changed BusUpgr -> BusRdX).
//        returns false : request cancelled (stale Writeback), no bus time used.
//                        The cache has already raised its fill request instead.
//   3. Bus calls snoop(req) on every OTHER cache and merges the replies.
//   4. After the latency, bus calls onBusComplete(req, shared, data) on the requester.
//        Writeback : data ignored, victim leaves the array, fill request is raised.
//        BusRd     : install E (shared == false) or S (shared == true). MSI: always S.
//        BusRdX    : install M, apply the write / INC.
//        BusUpgr   : S -> M, apply the write / INC.
//   The core keeps calling onCpuRequest() with the same request every cycle until
//   it returns ready.
#pragma once
#include <array>
#include <cstdint>

class Cache;  // core.h names Cache before this header finishes
#include "core.h"
#include "config.h"  // Protocol
#include "stats.h"

// One cache line of data: 4 words of 4 bytes (plan 4.1).
using LineData = std::array<Word, 4>;

#if __has_include("bus.h")
#include "bus.h"
#else
// Fallback until Zaina's bus.h is merged. Field names follow plan Section 6.
enum class BusType { BusRd, BusRdX, BusUpgr, Writeback };

struct BusReq {
    int      core_id = 0;
    BusType  type    = BusType::BusRd;
    Addr     addr    = 0;   // line-aligned address
    LineData data{};        // victim data for Writeback, unused otherwise
};

struct SnoopResp {
    bool     shared       = false;  // this cache held a valid copy at grant
    bool     has_modified = false;  // this cache held the line in M
    bool     supply_data  = false;  // this cache supplies the line (M or E owner)
    LineData data{};                // valid when supply_data is true
};
#endif

// Cache geometry (plan 4.1). Kept here, not in config.h, so Zaina's names never clash.
namespace cache_cfg {
constexpr int NUM_LINES  = 16;
constexpr int LINE_WORDS = 4;
constexpr int LINE_BYTES = 16;
}  // namespace cache_cfg

enum class MesiState { I, S, E, M };

char toChar(MesiState s);  // 'M', 'E', 'S' or 'I'

struct CacheLine {
    bool      valid = false;  // always equal to (state != I)
    uint32_t  tag   = 0;
    LineData  data{};
    MesiState state = MesiState::I;
};

class Cache {
public:
    explicit Cache(int core_id = 0, Stats* stats = nullptr);
    virtual ~Cache() = default;

    // ---- Protocol (plan 4.10) ----------------------------------------------
    // MSI = MESI without E: a read miss always installs S. Set before the first access.
    void     setProtocol(Protocol p) { protocol_ = p; }
    Protocol protocol() const { return protocol_; }

    // ---- Core side ---------------------------------------------------------
    // Start an access or poll the one in flight. Hits return ready at once.
    // LOAD returns the word. STORE returns rdata 0. INC returns the new value.
    virtual CpuResp onCpuRequest(const CpuReq& req);
    void tick();  // step 2 of the tick order (plan 4.2); nothing time-based yet

    // ---- Bus side ----------------------------------------------------------
    bool          hasBusRequest() const { return has_bus_req_; }
    const BusReq& busRequest() const { return bus_req_; }
    bool          onGrant(BusReq& req);
    SnoopResp     snoop(const BusReq& req);
    void          onBusComplete(const BusReq& req, bool shared, const LineData& data);

    // ---- Inspection (checker, expect.txt, tests) ---------------------------
    MesiState        stateOf(Addr addr) const;                // I if not present
    bool             peekWord(Addr addr, Word& out) const;    // false if not valid here
    const CacheLine& lineAt(int index) const { return lines_[static_cast<size_t>(index)]; }
    int              id() const { return core_id_; }
    bool             busy() const { return phase_ != Phase::Idle; }

    // ---- Address split (plan 4.1): offset 3:0, index 7:4, tag 15:8 ---------
    static uint32_t wordOffset(Addr a) { return (a >> 2) & 0x3; }
    static uint32_t indexOf(Addr a) { return (a >> 4) & 0xF; }
    static uint32_t tagOf(Addr a) { return a >> 8; }
    static Addr     lineAddr(Addr a) { return a & ~Addr(0xF); }
    static Addr     makeAddr(uint32_t tag, uint32_t index) { return (tag << 8) | (index << 4); }

private:
    enum class Phase { Idle, WaitWriteback, WaitFill, Done };

    int      core_id_;
    Stats*   stats_;
    Protocol protocol_ = Protocol::MESI;
    std::array<CacheLine, cache_cfg::NUM_LINES> lines_{};

    Phase   phase_    = Phase::Idle;
    CpuReq  cur_{};             // access in flight
    bool    used_bus_ = false;  // a BusRd / BusRdX / BusUpgr was needed (plan 4.9)
    CpuResp done_resp_{};

    bool   has_bus_req_ = false;  // waiting for a grant
    BusReq bus_req_{};            // pending or in-flight transaction

    static bool isWrite(CpuOp op) { return op == CpuOp::STORE || op == CpuOp::INC; }
    bool        holds(const CacheLine& l, Addr a) const { return l.valid && l.tag == tagOf(a); }

    void raise(BusType type, Addr line_addr, const LineData& data = {});
    void raiseFill();
    void install(CacheLine& l, Addr a, const LineData& data, MesiState st);
    void invalidate(CacheLine& l);
    Word applyWrite(CacheLine& l);  // STORE or INC on held data; returns rdata
    void finish(Word rdata);
};
