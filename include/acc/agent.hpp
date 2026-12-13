#pragma once
#include "acc/config.hpp"
#include "acc/types.hpp"
#include <filesystem>
#include <string>
namespace acc {
AgentResult ask_agent(const Config& config, const CliOptions& options,
                      const std::string& diagnostics, const std::string& context,
                      const std::filesystem::path& root);
std::string preview_patches(const AgentResult& result, const std::filesystem::path& root,
                            const std::vector<std::filesystem::path>& allowed_paths,
                            std::size_t max_bytes = 100'000);
void apply_patches(const AgentResult& result, const std::filesystem::path& root,
                   bool make_backup, const std::string& session_id,
                   const std::vector<std::filesystem::path>& allowed_paths);
void rollback_latest(const std::filesystem::path& root, const std::string& id = {},
                     bool force = false);
std::string latest_diff(const std::filesystem::path& root);
std::string history_report(const std::filesystem::path& root);
void record_usage(const AgentResult& result, const std::filesystem::path& root,
                 const std::string& session_id);
std::string usage_report(const std::filesystem::path& root);
bool comments_only_change(const std::string& before, const std::string& after);
}
