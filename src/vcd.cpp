// Waveform observation (owner: Zaina). Z2B.2
#include "vcd.h"

#include <bitset>
#include <stdexcept>

#include "bus.h"
#include "cache.h"

namespace {

unsigned stateCode(MesiState state) {
    switch (state) {
        case MesiState::I: return 0;
        case MesiState::S: return 1;
        case MesiState::E: return 2;
        case MesiState::M: return 3;
    }
    return 0;
}

unsigned typeCode(BusType type) {
    switch (type) {
        case BusType::BusRd: return 1;
        case BusType::BusRdX: return 2;
        case BusType::BusUpgr: return 3;
        case BusType::Writeback: return 4;
    }
    return 0;
}

}  // namespace

VcdWriter::VcdWriter(const std::string& path, Addr addr, int cores)
    : path_(path), out_(path), line_(cfg::lineBase(addr)) {
    if (!out_) throw std::runtime_error("cannot open VCD output: " + path_);
    out_ << "$timescale 1ns $end\n"
         << "$comment Observed cache line " << line_
         << " (decimal). Each cycle is 10 ns. Signals sample the end of the cycle. $end\n"
         << "$comment State: 0 I, 1 S, 2 E, 3 M. "
            "Type: 0 idle, 1 BusRd, 2 BusRdX, 3 BusUpgr, 4 Writeback. "
            "Owner: 0-3 core ID, 7 idle. Address is 0 when idle. $end\n"
         << "$scope module mesi $end\n"
         << "$var wire 1 clk clk $end\n"
         << "$var wire 64 cyc cycle $end\n"
         << "$var wire 1 busy bus_busy $end\n"
         << "$var wire 3 own bus_owner $end\n"
         << "$var wire 3 type bus_type $end\n"
         << "$var wire 16 addr bus_addr $end\n";
    for (int i = 0; i < cores; ++i) {
        out_ << "$var wire 2 s" << i << " c" << i << "_state $end\n"
             << "$var wire 1 r" << i << " c" << i << "_request_valid $end\n";
    }
    out_ << "$upscope $end\n$enddefinitions $end\n#0\n0clk\n";
}

void VcdWriter::sample(Cycle cycle, const Bus& bus,
                       const std::vector<std::unique_ptr<Cache>>& caches) {
    const BusReq* req = bus.occupiedTransaction();
    out_ << '#' << cycle << "5\n1clk\n"
         << 'b' << std::bitset<64>(cycle) << " cyc\n"
         << (req ? '1' : '0') << "busy\n"
         << 'b' << std::bitset<3>(req ? static_cast<unsigned>(req->core_id) : 7u) << " own\n"
         << 'b' << std::bitset<3>(req ? typeCode(req->type) : 0u) << " type\n"
         << 'b' << std::bitset<16>(req ? req->addr : 0u) << " addr\n";
    for (size_t i = 0; i < caches.size(); ++i) {
        out_ << 'b' << std::bitset<2>(stateCode(caches[i]->stateOf(line_))) << " s" << i << '\n'
             << (caches[i]->hasBusRequest() ? '1' : '0') << 'r' << i << '\n';
    }
    out_ << '#' << cycle + 1 << "0\n0clk\n";
    if (!out_) throw std::runtime_error("cannot write VCD output: " + path_);
}

void VcdWriter::close() {
    out_.close();
    if (!out_) throw std::runtime_error("cannot write VCD output: " + path_);
}
