#pragma once
#include "acc/types.hpp"
#include <chrono>
#include <string>
#include <vector>
namespace acc {
ProcessResult run_process(const std::vector<std::string>& argv,
                          std::chrono::seconds timeout = std::chrono::seconds(120));
std::string find_executable(const std::string& name);
}
