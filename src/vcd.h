// Waveform observation (owner: Zaina). Z2B.2
#pragma once

#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "config.h"

class Bus;
class Cache;

class VcdWriter {
public:
    VcdWriter(const std::string& path, Addr addr, int cores);
    void sample(Cycle cycle, const Bus& bus, const std::vector<std::unique_ptr<Cache>>& caches);
    void close();

private:
    std::string path_;
    std::ofstream out_;
    Addr line_;
};
