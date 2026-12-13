#pragma once
#include "acc/types.hpp"
#include <cstddef>
#include <chrono>
#include <string>
#include <vector>
namespace acc {
ProcessResult run_process(const std::vector<std::string>& argv,
                          std::chrono::seconds timeout = std::chrono::seconds(0),
                          bool stream_output = false,
                          std::size_t max_capture_bytes_per_stream = 2 * 1024 * 1024);
std::string find_executable(const std::string& name);
}
