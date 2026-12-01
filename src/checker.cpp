// checker.cpp - invariants and expect.txt check (owner: Zaina). Z1A.6, Z2A.1-Z2A.3
#include "checker.h"

#include <cstdio>
#include <stdexcept>
#include <fstream>
#include <set>
#include <sstream>

#include "cache.h"
#include "memory.h"

void Checker::fail(const char* what, Cycle now, int core, Addr addr) {
    std::fprintf(stderr, "\n*** CHECKER FAILURE: %s\n    cycle=%llu core=%d addr=0x%04X\n    states:",
                 what, static_cast<unsigned long long>(now), core, addr);
    for (size_t i = 0; i < caches_.size(); ++i)
        std::fprintf(stderr, " c%zu=%c", i, toChar(caches_[i]->stateOf(addr)));
    std::fprintf(stderr, "\n");
    throw std::runtime_error("coherence check failed");
}

// ---- Invariant 2 (latest write) -------------------------------------------------
void Checker::onLoad(int core, Addr addr, Word value, Cycle now) {
    auto it = shadow_.find(addr);
    const Word expect = (it == shadow_.end()) ? 0 : it->second;
    if (value != expect) {
        std::fprintf(stderr, "    load returned %u but latest write is %u\n", value, expect);
        fail("Inv2: load did not return the latest write (stale data)", now, core, addr);
    }
}

void Checker::onStore(int, Addr addr, Word value, Cycle) { shadow_[addr] = value; }

void Checker::onInc(int core, Addr addr, Word new_value, Cycle now) {
    auto it = shadow_.find(addr);
    const Word old = (it == shadow_.end()) ? 0 : it->second;
    if (new_value != old + 1) {
        std::fprintf(stderr, "    INC produced %u but latest value was %u\n", new_value, old);
        fail("Inv2: INC was not applied to the latest value (lost update)", now, core, addr);
    }
    shadow_[addr] = new_value;
}

// ---- Invariants 1 and 3, after every transaction ----------------------------------
void Checker::checkAfterTransaction(const BusReq& req, Cycle now) {
    std::set<Addr> lines;
    lines.insert(req.addr);
    for (const Cache* c : caches_)
        for (int idx = 0; idx < cache_cfg::NUM_LINES; ++idx) {
            const CacheLine& l = c->lineAt(idx);
            if (l.valid) lines.insert(Cache::makeAddr(l.tag, static_cast<uint32_t>(idx)));
        }

    for (Addr a : lines) {
        int n_m = 0, n_e = 0, n_valid = 0;
        for (const Cache* c : caches_) {
            const MesiState s = c->stateOf(a);
            if (s != MesiState::I) ++n_valid;
            if (s == MesiState::M) ++n_m;
            if (s == MesiState::E) ++n_e;
        }
        if (n_m > 1) fail("Inv1: two caches hold the line in M", now, req.core_id, a);
        if ((n_m + n_e) > 0 && n_valid > 1)
            fail("Inv1: an M/E line also has another valid copy", now, req.core_id, a);

        for (const Cache* c : caches_) {  // Inv3: E and S copies equal memory
            const MesiState s = c->stateOf(a);
            if (s != MesiState::E && s != MesiState::S) continue;
            for (int w = 0; w < cfg::WORDS_PER_LINE; ++w) {
                const Addr wa = a + static_cast<Addr>(w * cfg::WORD_BYTES);
                Word v = 0;
                if (!c->peekWord(wa, v) || v != mem_.peekWord(wa))
                    fail("Inv3: clean (E/S) copy differs from memory", now, req.core_id, wa);
            }
        }
    }
}

// ---- end-of-run expect.txt (plan 4.4) ----------------------------------------------
bool Checker::checkFinal(const std::string& expect_path) {
    std::ifstream in(expect_path);
    if (!in) return true;  // no expect.txt (e.g. T8): nothing to check

    bool ok = true;
    std::string line;
    int lineno = 0;
    while (std::getline(in, line)) {
        ++lineno;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        std::istringstream ss(line);
        std::string kind;
        if (!(ss >> kind)) continue;

        if (kind == "VALUE") {
            std::string a_s;
            long long want = 0;
            if (!(ss >> a_s >> want)) { std::printf("expect.txt:%d bad VALUE line\n", lineno); ok = false; continue; }
            const Addr a = static_cast<Addr>(std::stoul(a_s, nullptr, 0));
            Word got = 0;
            bool found = false;
            for (const Cache* c : caches_)
                if (c->stateOf(a) == MesiState::M) found = c->peekWord(a, got);
            if (!found) got = mem_.peekWord(a);
            if (static_cast<long long>(got) != want) {
                std::printf("FAIL expect.txt:%d VALUE %s: expected %lld, got %u\n", lineno, a_s.c_str(), want, got);
                ok = false;
            }
        } else if (kind == "STATE") {
            int core = 0;
            std::string a_s, st;
            if (!(ss >> core >> a_s >> st) || core < 0 || static_cast<size_t>(core) >= caches_.size()) {
                std::printf("expect.txt:%d bad STATE line\n", lineno);
                ok = false;
                continue;
            }
            const Addr a = static_cast<Addr>(std::stoul(a_s, nullptr, 0));
            const char got = toChar(caches_[static_cast<size_t>(core)]->stateOf(a));
            if (st.empty() || st[0] != got) {
                std::printf("FAIL expect.txt:%d STATE core %d %s: expected %s, got %c\n", lineno, core, a_s.c_str(),
                            st.c_str(), got);
                ok = false;
            }
        } else {
            std::printf("expect.txt:%d unknown directive '%s'\n", lineno, kind.c_str());
            ok = false;
        }
    }
    return ok;
}
