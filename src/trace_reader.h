// trace_reader.h - parses trace files into structured operations (owner: Hiba).
#pragma once
#include <string>
#include <vector>

#include "core.h"

// Parsed line from a trace file (plan Section 4.4)
struct TraceRecord {
    Cycle cycle              = 0;
    CpuOp op                 = CpuOp::LOAD;
    Addr  addr               = 0;
    bool  has_expected_value = false;
    Word  value              = 0;
    int   line_number        = 0;
};

class TraceReader {
public:
    explicit TraceReader(const std::string& filepath);

    bool hasNext() const { return cursor_ < records_.size(); }
    const TraceRecord& peek() const;
    TraceRecord next();
    void reset() { cursor_ = 0; }

    const std::vector<TraceRecord>& records() const { return records_; }
    size_t size() const { return records_.size(); }
    size_t remaining() const { return records_.size() - cursor_; }
    const std::string& filepath() const { return filepath_; }

private:
    std::string filepath_;
    std::vector<TraceRecord> records_;
    size_t cursor_ = 0;

    void parse();
};
