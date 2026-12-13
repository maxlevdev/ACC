#pragma once
#include "acc/types.hpp"
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>
namespace acc {
struct ProjectContext {
  std::filesystem::path root;
  std::string documents, sources, compilation_database;
  std::vector<std::filesystem::path> source_files;
};
ProjectContext collect_project_context(const CliOptions& options);
std::vector<std::filesystem::path> source_arguments(const std::vector<std::string>& args);
std::string resolved_build_system(const CliOptions& options);
std::vector<std::string> project_build_command(const CliOptions& options);
std::vector<std::string> project_test_command(const CliOptions& options);
bool is_allowed_source_extension(const std::filesystem::path& path);
bool path_is_within(const std::filesystem::path& root, const std::filesystem::path& candidate);
std::string redact_sensitive_content(std::string value);
std::string diagnostics_for(const std::string& compiler, const std::vector<std::string>& args,
                            int* exit_code = nullptr,
                            std::chrono::seconds timeout = std::chrono::seconds(120));
}
