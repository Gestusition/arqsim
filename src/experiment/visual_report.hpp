#pragma once
// Generates a side-by-side visual HTML comparison report for two ARQ protocols
// transferring a real image between Server 1 (Sender) and Server 2 (Receiver).
#include <cstdint>
#include <string>
#include <vector>

#include "experiment/runner.hpp"

namespace arq {

struct VisualCompareEntry {
    std::string label;             // e.g., "Stop-and-Wait (N=1)"
    std::string shortName;         // e.g., "sw"
    std::string receivedImageRel;  // relative filename in report dir, e.g. "received_sw.avif"
    RunResult result;
    std::vector<std::uint32_t> droppedData;  // DATA sequence numbers, one entry per lost attempt
};

struct VisualCompareReportSpec {
    std::string originalImageName; // e.g., "NationalGeographic_2572187_16x9.avif"
    std::string originalImageRel;  // relative filename in report dir
    std::string server1Addr;       // e.g., "127.0.0.1:50000"
    std::string server2Addr;       // e.g., "127.0.0.1:50020"
    std::string lossSource;        // e.g., "code default (src/config.hpp)" or "CLI (--loss)"
    VisualCompareEntry proto1;
    VisualCompareEntry proto2;
};

void writeVisualCompareHtml(const std::string& htmlPath, const VisualCompareReportSpec& spec);

}  // namespace arq
