#pragma once
#include "acc/types.hpp"
#include <chrono>
#include <string>
#include <vector>
namespace acc {
ProcessResult run_process(const std::vector<std::string>& argv,
                          std::chrono::seconds timeout = std::chrono::seconds(0),
                          bool stream_output = false);
std::string find_executable(const std::string& name);
}
