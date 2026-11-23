// main.cpp - command line (owner: Zaina). Z1B.3
//   mesi_sim --trace-dir traces/t2_read_sharing [--cores 2] [--protocol mesi|msi]
//            [--out results/stats.csv] [--max-cycles N] [--inject-bug]
#include <cstdio>
#include <cstdlib>
#include <string>

#include "config.h"
#include "simulator.h"

static void usage() {
    std::fprintf(stderr,
                 "usage: mesi_sim --trace-dir DIR [--cores 1-4] [--protocol mesi|msi]\n"
                 "                [--out FILE.csv] [--max-cycles N] [--inject-bug]\n");
}

int main(int argc, char** argv) {
    Options opt;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> const char* {
            if (i + 1 >= argc) { std::fprintf(stderr, "missing value after %s\n", a.c_str()); usage(); std::exit(2); }
            return argv[++i];
        };
        if (a == "--trace-dir")       opt.trace_dir = value();
        else if (a == "--out")        opt.out = value();
        else if (a == "--cores")      opt.cores = std::atoi(value());
        else if (a == "--max-cycles") opt.max_cycles = static_cast<Cycle>(std::strtoull(value(), nullptr, 10));
        else if (a == "--inject-bug") opt.inject_bug = true;
        else if (a == "--protocol") {
            const std::string p = value();
            if (p == "mesi")      opt.protocol = Protocol::MESI;
            else if (p == "msi")  opt.protocol = Protocol::MSI;
            else { std::fprintf(stderr, "unknown protocol '%s'\n", p.c_str()); usage(); return 2; }
        } else { std::fprintf(stderr, "unknown option '%s'\n", a.c_str()); usage(); return 2; }
    }

    if (opt.trace_dir.empty()) { usage(); return 2; }
    if (opt.cores < 1 || opt.cores > cfg::MAX_CORES) {
        std::fprintf(stderr, "--cores must be 1..%d\n", cfg::MAX_CORES);
        return 2;
    }
    if (opt.protocol == Protocol::MSI) std::fprintf(stderr, "note: --protocol msi is not implemented in the cache yet (stretch goal)\n");
    if (opt.inject_bug) std::fprintf(stderr, "note: --inject-bug is not implemented yet (Z2A.5)\n");

    Simulator sim(opt);
    return sim.run();
}
