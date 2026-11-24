// stats.cpp - implementation of Stats (owner: Hiba).
#include "stats.h"

#include <fstream>
#include <iomanip>
#include <iostream>

void Stats::reset() {
    total_cycles    = 0;
    bus_busy_cycles = 0;

    BusRd     = 0;
    BusRdX    = 0;
    BusUpgr   = 0;
    Writeback = 0;

    invalidations = 0;
    c2c           = 0;

    mem_reads  = 0;
    mem_writes = 0;

    c0_hits   = 0;
    c0_misses = 0;
    c1_hits   = 0;
    c1_misses = 0;
    c2_hits   = 0;
    c2_misses = 0;
    c3_hits   = 0;
    c3_misses = 0;
}

void Stats::print(std::ostream& os) const {
    os << "================ SIMULATION STATISTICS ================\n";
    os << std::left << std::setw(28) << "Total Cycles:"       << total_cycles << "\n";
    os << std::left << std::setw(28) << "Bus Busy Cycles:"    << bus_busy_cycles;
    if (total_cycles > 0) {
        double util = (100.0 * bus_busy_cycles) / total_cycles;
        os << " (" << std::fixed << std::setprecision(1) << util << "% bus utilization)";
    }
    os << "\n";

    os << "---------------- Bus Transactions ---------------------\n";
    os << std::left << std::setw(28) << "BusRd (Read Miss):"      << BusRd << "\n";
    os << std::left << std::setw(28) << "BusRdX (Write Miss):"    << BusRdX << "\n";
    os << std::left << std::setw(28) << "BusUpgr (Upgrade S->M):" << BusUpgr << "\n";
    os << std::left << std::setw(28) << "Writeback (Eviction):"   << Writeback << "\n";
    uint64_t total_bus = BusRd + BusRdX + BusUpgr + Writeback;
    os << std::left << std::setw(28) << "Total Granted Tx:"       << total_bus << "\n";

    os << "---------------- Coherence Events --------------------\n";
    os << std::left << std::setw(28) << "Invalidations:"          << invalidations << "\n";
    os << std::left << std::setw(28) << "Cache-to-Cache (c2c):"   << c2c << "\n";

    os << "---------------- Memory Accesses ---------------------\n";
    os << std::left << std::setw(28) << "Memory Reads:"           << mem_reads << "\n";
    os << std::left << std::setw(28) << "Memory Writes:"          << mem_writes << "\n";

    os << "---------------- Cache Hit / Miss --------------------\n";
    auto print_core_stats = [&](int core_id, uint64_t h, uint64_t m) {
        uint64_t total = h + m;
        double rate = (total > 0) ? (100.0 * h / total) : 0.0;
        os << "Core " << core_id << ": " << h << " hits, " << m << " misses";
        if (total > 0) {
            os << " (Hit Rate: " << std::fixed << std::setprecision(1) << rate << "%)";
        }
        os << "\n";
    };

    print_core_stats(0, c0_hits, c0_misses);
    print_core_stats(1, c1_hits, c1_misses);
    if (c2_hits > 0 || c2_misses > 0 || c3_hits > 0 || c3_misses > 0) {
        print_core_stats(2, c2_hits, c2_misses);
        print_core_stats(3, c3_hits, c3_misses);
    }
    os << "=======================================================\n";
}

void Stats::writeCsv(const std::string& filepath,
                     const std::string& test_name,
                     const std::string& protocol,
                     int num_cores) const {
    bool needs_header = true;
    {
        std::ifstream check(filepath, std::ios::binary | std::ios::ate);
        if (check.is_open() && check.tellg() > 0) {
            needs_header = false;  // File exists and already has content
        }
    }

    std::ofstream out(filepath, std::ios::app);
    if (!out.is_open()) {
        std::cerr << "Warning: failed to open stats CSV at '" << filepath << "'\n";
        return;
    }

    // Write header if file was newly created or empty
    if (needs_header) {
        out << "test,protocol,cores,total_cycles,bus_busy_cycles,"
            << "BusRd,BusRdX,BusUpgr,Writeback,invalidations,c2c,"
            << "mem_reads,mem_writes,c0_hits,c0_misses,c1_hits,c1_misses";
        if (num_cores > 2) {
            out << ",c2_hits,c2_misses,c3_hits,c3_misses";
        }
        out << "\n";
    }

    // Write row matching Section 9 format
    out << test_name << ","
        << protocol << ","
        << num_cores << ","
        << total_cycles << ","
        << bus_busy_cycles << ","
        << BusRd << ","
        << BusRdX << ","
        << BusUpgr << ","
        << Writeback << ","
        << invalidations << ","
        << c2c << ","
        << mem_reads << ","
        << mem_writes << ","
        << c0_hits << ","
        << c0_misses << ","
        << c1_hits << ","
        << c1_misses;

    if (num_cores > 2) {
        out << "," << c2_hits << "," << c2_misses
            << "," << c3_hits << "," << c3_misses;
    }
    out << "\n";
}
