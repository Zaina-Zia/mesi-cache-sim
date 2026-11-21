// main.cpp - Z0.4: empty tick loop. Real CLI comes in Z1B.3.
#include <cstdio>

#include "bus.h"
#include "checker.h"
#include "config.h"
#include "memory.h"
#include "simulator.h"

int main() {
    Cycle cycle = 0;
    const Cycle max_cycles = 10;  // placeholder until Simulator::run() exists

    while (cycle < max_cycles) {
        // 1. core tick   2. cache tick   3. bus tick   4. memory tick
        // 5. stats, checker, VCD sampling
        ++cycle;
    }

    std::printf("mesi_sim skeleton OK: %llu empty cycles, %d cores, line %d B\n",
                static_cast<unsigned long long>(cycle), cfg::DEFAULT_CORES, cfg::LINE_BYTES);
    return 0;
}
