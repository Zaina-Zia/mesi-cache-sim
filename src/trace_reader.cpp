// trace_reader.cpp - implementation of TraceReader (owner: Hiba).
#include "trace_reader.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

static inline std::string trim(const std::string& str) {
    const auto start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    const auto end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

TraceReader::TraceReader(const std::string& filepath) : filepath_(filepath) {
    parse();
}

const TraceRecord& TraceReader::peek() const {
    if (!hasNext()) {
        throw std::runtime_error(filepath_ + ": no more trace records");
    }
    return records_[cursor_];
}

TraceRecord TraceReader::next() {
    if (!hasNext()) {
        throw std::runtime_error(filepath_ + ": no more trace records");
    }
    return records_[cursor_++];
}

void TraceReader::parse() {
    records_.clear();
    cursor_ = 0;

    std::ifstream file(filepath_);
    if (!file.is_open()) {
        throw std::runtime_error("TraceReader: failed to open file '" + filepath_ + "'");
    }

    std::string raw_line;
    int line_number = 0;

    while (std::getline(file, raw_line)) {
        ++line_number;

        // Strip comments starting with '#'
        auto comment_pos = raw_line.find('#');
        std::string line = (comment_pos != std::string::npos) ? raw_line.substr(0, comment_pos) : raw_line;
        line = trim(line);
        if (line.empty()) {
            continue;
        }

        std::istringstream iss(line);
        std::vector<std::string> tokens;
        std::string tok;
        while (iss >> tok) {
            tokens.push_back(tok);
        }

        if (tokens.size() != 4) {
            throw std::runtime_error(filepath_ + ":" + std::to_string(line_number) +
                                     ": syntax error - expected 4 tokens (<cycle> <OP> <addr> <value>), got " +
                                     std::to_string(tokens.size()));
        }

        TraceRecord rec;
        rec.line_number = line_number;

        // 1. Parse cycle
        try {
            rec.cycle = static_cast<Cycle>(std::stoull(tokens[0]));
        } catch (...) {
            throw std::runtime_error(filepath_ + ":" + std::to_string(line_number) +
                                     ": invalid cycle number '" + tokens[0] + "'");
        }

        // 2. Parse operation
        const std::string& op_str = tokens[1];
        if (op_str == "LOAD") {
            rec.op = CpuOp::LOAD;
        } else if (op_str == "STORE") {
            rec.op = CpuOp::STORE;
        } else if (op_str == "INC") {
            rec.op = CpuOp::INC;
        } else if (op_str == "WAIT") {
            rec.op = CpuOp::WAIT;
        } else if (op_str == "INC_NA") {
            rec.op = CpuOp::INC_NA;
        } else {
            throw std::runtime_error(filepath_ + ":" + std::to_string(line_number) +
                                     ": unknown operation mnemonic '" + op_str + "'");
        }

        // 3. Parse hexadecimal address
        try {
            size_t idx = 0;
            rec.addr = static_cast<Addr>(std::stoul(tokens[2], &idx, 16));
            if (idx != tokens[2].size()) {
                throw std::runtime_error("trailing characters in address");
            }
        } catch (...) {
            throw std::runtime_error(filepath_ + ":" + std::to_string(line_number) +
                                     ": invalid hex address '" + tokens[2] + "'");
        }

        // Check word alignment (4-byte aligned)
        if ((rec.addr & 0x3) != 0) {
            throw std::runtime_error(filepath_ + ":" + std::to_string(line_number) +
                                     ": unaligned word address '" + tokens[2] + "' (must be 4-byte aligned)");
        }

        // 4. Parse value or '-'
        const std::string& val_str = tokens[3];
        if (val_str == "-") {
            if (rec.op == CpuOp::STORE) {
                throw std::runtime_error(filepath_ + ":" + std::to_string(line_number) +
                                         ": STORE requires a numeric value, not '-'");
            }
            if (rec.op == CpuOp::WAIT) {
                throw std::runtime_error(filepath_ + ":" + std::to_string(line_number) +
                                         ": WAIT requires a target value to wait for, not '-'");
            }
            rec.has_expected_value = false;
            rec.value = 0;
        } else {
            try {
                size_t idx = 0;
                rec.value = static_cast<Word>(std::stoul(val_str, &idx, 10));
                if (idx != val_str.size()) {
                    throw std::runtime_error("trailing characters in value");
                }
                rec.has_expected_value = true;
            } catch (...) {
                throw std::runtime_error(filepath_ + ":" + std::to_string(line_number) +
                                         ": invalid integer value '" + val_str + "'");
            }
        }

        records_.push_back(rec);
    }
}
