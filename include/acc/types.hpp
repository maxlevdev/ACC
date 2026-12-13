#pragma once
#include <filesystem>
#include <string>
#include <vector>
namespace acc {
enum class AgentMode { None, All, Backup, Fix, CommentOnly, Review, Explain, Refactor, Optimize, Security, Test, Documentation, Prompt };
struct ProcessResult {
  int exit_code{0};
  bool timed_out{false};
  bool output_truncated{false};
  std::string output;
  std::string error;
};
struct CliOptions {
  std::string compiler;
  std::vector<std::string> compiler_args;
  AgentMode mode{AgentMode::None};
  std::string prompt, focus, scope{"project"}, model, rollback_id;
  std::string build_system{"auto"}, build_dir{"build"}, target, build_config, database;
  int jobs{0};
  int timeout_seconds{0};
  bool setup{false}, doctor{false}, init{false}, dry_run{false}, interactive{false};
  bool check_api{false}, run_tests{false};
  bool no_ai{false}, backup{true}, diff{false}, history{false}, stats{false}, report{false};
  bool verbose{false}, show_usage{false}, help{false}, version{false}, offline{false};
  bool build_project{false}, rollback_force{false};
};
struct Patch { std::filesystem::path relative_path; std::string content; };
struct AgentResult {
  std::string summary;
  std::vector<Patch> patches;
  std::vector<std::string> notes;
  std::string model_used;
  int prompt_tokens{0};
  int completion_tokens{0};
  int total_tokens{0};
};
}
