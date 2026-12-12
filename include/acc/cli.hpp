#pragma once
#include "acc/types.hpp"
#include <string>
namespace acc {
CliOptions parse_cli(int argc, char** argv);
void print_help(const std::string& invoked_as);
void print_version();
std::string mode_name(AgentMode mode);
}
