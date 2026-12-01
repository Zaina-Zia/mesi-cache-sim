// main.cpp - command line (owner: Zaina). Z1B.3
//   mesi_sim --trace-dir traces/read_sharing [options]
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string>
#include <string_view>

#include "config.h"
#include "simulator.h"

static void usage() {
    std::fprintf(stderr,
                 "usage: mesi_sim --trace-dir DIR [--cores 1-4] [--protocol mesi|msi]\n"
                 "                [--out FILE.csv] [--max-cycles N] [--inject-bug]\n"
                 "                [--vcd FILE] [--vcd-addr ADDR]\n");
}

template <typename T>
static bool parseNumber(std::string_view text, T& out, int base = 10) {
    const auto result = std::from_chars(text.data(), text.data() + text.size(), out, base);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

int main(int argc, char** argv) {
    Options opt;
    bool vcd_addr_set = false;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "missing value after %s\n", a.c_str()); usage(); std::exit(2); }
            return argv[++i];
        };
        if (a == "--trace-dir")       opt.trace_dir = value();
        else if (a == "--out")        opt.out = value();
        else if (a == "--cores") {
            if (!parseNumber(value(), opt.cores) || opt.cores < 1 || opt.cores > cfg::MAX_CORES) {
                std::fprintf(stderr, "--cores must be 1..%d\n", cfg::MAX_CORES);
                return 2;
            }
        } else if (a == "--max-cycles") {
            if (!parseNumber(value(), opt.max_cycles) || opt.max_cycles == 0) {
                std::fprintf(stderr, "--max-cycles requires a positive integer\n");
                return 2;
            }
        } else if (a == "--vcd") {
            opt.vcd_path = value();
            if (opt.vcd_path.empty()) { usage(); return 2; }
        } else if (a == "--vcd-addr") {
            std::string_view addr = value();
            const bool hex = addr.substr(0, 2) == "0x" || addr.substr(0, 2) == "0X";
            if (hex) addr.remove_prefix(2);
            if (!parseNumber(addr, opt.vcd_addr, hex ? 16 : 10) || opt.vcd_addr >= cfg::MEM_BYTES) {
                std::fprintf(stderr, "--vcd-addr requires an address in 0x0000..0xFFFF\n");
                return 2;
            }
            vcd_addr_set = true;
        } else if (a == "--inject-bug") opt.inject_bug = true;
        else if (a == "--protocol") {
            const std::string p = value();
            if (p == "mesi")      opt.protocol = Protocol::MESI;
            else if (p == "msi")  opt.protocol = Protocol::MSI;
            else { std::fprintf(stderr, "unknown protocol '%s'\n", p.c_str()); usage(); return 2; }
        } else { std::fprintf(stderr, "unknown option '%s'\n", a.c_str()); usage(); return 2; }
    }

    if (opt.trace_dir.empty()) { usage(); return 2; }
    if (vcd_addr_set && opt.vcd_path.empty()) {
        std::fprintf(stderr, "--vcd-addr requires --vcd\n");
        return 2;
    }
    if (opt.inject_bug)
        std::fprintf(stderr, "WARNING: --inject-bug disables BusRdX snooping for the checker demonstration\n");

    try {
        Simulator sim(opt);
        return sim.run();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "ERROR: %s\n", error.what());
        return 1;
    }
}
