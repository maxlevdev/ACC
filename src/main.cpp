#include "acc/agent.hpp"
#include "acc/cli.hpp"
#include "acc/config.hpp"
#include "acc/process.hpp"
#include "acc/project.hpp"
#include "acc/util.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unistd.h>

namespace acc {
namespace {
void emit_process_result(const ProcessResult& result, bool already_streamed = false) {
  if (!already_streamed) {
    if (!result.output.empty()) std::cout << result.output;
    if (!result.error.empty()) std::cerr << result.error << '\n';
  }
  if (result.timed_out) std::cerr << "ACC: process timed out.\n";
}

std::string selected_compiler(const CliOptions& options, const Config& config) {
  const bool cpp = options.compiler == "g++";
  const char* override_value = std::getenv(cpp ? "CXX" : "CC");
  const std::string candidate = (override_value != nullptr && *override_value != '\0')
      ? override_value : (cpp ? config.cpp_compiler : config.compiler);
  const auto resolved = find_executable(candidate);
  if (resolved.empty()) throw std::runtime_error("Compiler not found in PATH: " + candidate);
  return resolved;
}

void doctor(const Config& config) {
  int passed = 0, warnings = 0;
  const auto check = [&](const std::string& label, const std::string& executable) {
    const auto path = find_executable(executable);
    const bool ok = !path.empty();
    std::cout << (ok ? "[OK]   " : "[FAIL] ") << label << ": " << executable;
    if (ok) {
      const auto version = run_process({path, "--version"}, std::chrono::seconds(5));
      std::string identity = version.output + version.error;
      const auto newline = identity.find('\n');
      if (newline != std::string::npos) identity.resize(newline);
      if (!identity.empty()) std::cout << " — " << identity;
      if (label == "GCC" && identity.find("clang") != std::string::npos)
        std::cout << " (Clang driver, not GNU GCC)";
      std::cout << '\n';
      ++passed;
    } else {
      std::cout << '\n';
      ++warnings;
    }
  };
  check("GCC", config.compiler);
  check("G++", config.cpp_compiler);
  check("curl", "curl");
  const auto key = load_api_key();
  std::cout << (key.empty() ? "[WARN] " : "[OK]   ") << "Groq API key: "
            << (key.empty() ? "not configured" : "configured") << '\n';
  if (key.empty()) ++warnings; else ++passed;
  std::cout << "[OK]   User config: " << user_config_dir().string() << '\n';
  ++passed;
  std::cout << "Result: " << passed << " passed, " << warnings << " warning(s).\n";
}

void initialize_project() {
  const auto root = project_root();
  const auto config_dir = root / ".acc";
  std::filesystem::create_directories(config_dir);
  const auto project_file = config_dir / "project.toml";
  if (!std::filesystem::exists(project_file)) {
    write_text_file_atomic(project_file,
      "schema_version = 1\n"
      "name = \"" + root.filename().string() + "\"\n"
      "context_documents = [\"AGENT.md\", \"README.md\"]\n");
  }
  std::cout << "ACC project initialized at " << config_dir.string() << '\n';
}

void print_stats(const std::filesystem::path& root) {
  const auto history = root / ".acc" / "history";
  std::size_t sessions = 0, backups = 0;
  if (std::filesystem::exists(history))
    for (const auto& entry : std::filesystem::directory_iterator(history))
      if (entry.path().extension() == ".json") ++sessions;
  const auto backup_root = root / ".acc" / "backups";
  if (std::filesystem::exists(backup_root))
    for (const auto& entry : std::filesystem::directory_iterator(backup_root))
      if (entry.is_directory()) ++backups;
  std::cout << "ACC local statistics\nSessions: " << sessions << "\nBackup sets: " << backups << '\n';
}

void show_latest_report(const std::filesystem::path& root) {
  const auto dir = root / ".acc" / "reports";
  if (!std::filesystem::exists(dir)) { std::cout << "No ACC reports yet.\n"; return; }
  std::filesystem::path latest;
  for (const auto& entry : std::filesystem::directory_iterator(dir))
    if (entry.path().extension() == ".txt" && (latest.empty() || entry.path().filename() > latest.filename()))
      latest = entry.path();
  if (latest.empty()) std::cout << "No ACC reports yet.\n";
  else std::cout << read_text_file(latest, 100'000);
}

bool confirm_patch() {
  if (!is_terminal_stdin()) return false;
  std::cerr << "Apply the proposed source patch? [y/N] " << std::flush;
  std::string answer;
  std::getline(std::cin, answer);
  return answer == "y" || answer == "Y" || answer == "yes" || answer == "YES";
}

void save_report(const std::filesystem::path& root, const std::string& id,
                 const std::string& content) {
  write_text_file_atomic(root / ".acc" / "reports" / (id + ".txt"), content);
}

int run_agent_workflow(const CliOptions& options, const Config& config, const std::string& compiler) {
  const auto root = project_root();
  const auto session = timestamp_id();
  ProjectContext context = collect_project_context(options);
  int diagnostic_exit = 0;
  std::string diagnostics = diagnostics_for(compiler, options.compiler_args, &diagnostic_exit);
  const bool mutating = options.mode == AgentMode::All || options.mode == AgentMode::Backup ||
      options.mode == AgentMode::Fix || options.mode == AgentMode::CommentOnly ||
      options.mode == AgentMode::Refactor || options.mode == AgentMode::Optimize || options.mode == AgentMode::Prompt;
  std::string report = "ACC session " + session + "\nMode: " + mode_name(options.mode) + "\n";

  if (!mutating) {
    const AgentResult result = ask_agent(config, options, diagnostics, context.documents + context.sources, root);
    record_usage(result, root, session);
    std::cout << "ACC Agent — " << mode_name(options.mode) << "\n" << result.summary << '\n';
    for (const auto& note : result.notes) std::cout << "- " << note << '\n';
    report += result.summary + "\n";
    save_report(root, session, report);
    return 0;
  }

  for (int attempt = 1; attempt <= config.max_retries; ++attempt) {
    std::cout << "[ACC] Diagnostic pass " << attempt << '/' << config.max_retries << "...\n";
    if (options.verbose && !diagnostics.empty()) std::cout << diagnostics;
    const AgentResult result = ask_agent(config, options, diagnostics, context.documents + context.sources, root);
    record_usage(result, root, session + "-" + std::to_string(attempt));
    std::cout << "[ACC] " << result.summary << '\n';
    for (const auto& note : result.notes) std::cout << "[ACC] " << note << '\n';
    report += "\nAttempt " + std::to_string(attempt) + ": " + result.summary + "\n";

    if (result.patches.empty()) {
      std::cout << "[ACC] Agent proposed no source changes. Running the requested compiler command.\n";
      const auto build = run_process([&] { std::vector<std::string> v{compiler}; v.insert(v.end(), options.compiler_args.begin(), options.compiler_args.end()); return v; }(),
                                       std::chrono::seconds(0), true);
      emit_process_result(build, true);
      report += "Final compiler exit: " + std::to_string(build.exit_code) + "\n";
      save_report(root, session, report);
      return build.exit_code;
    }

    if (options.dry_run) {
      std::cout << "[ACC] Dry run: " << result.patches.size() << " patch(es) proposed; nothing changed.\n";
      for (const auto& patch : result.patches) std::cout << "  " << patch.relative_path.generic_string() << '\n';
      report += "Dry run; no patch applied.\n";
      save_report(root, session, report);
      return 0;
    }
    if (options.interactive && !confirm_patch()) {
      std::cout << "[ACC] Patch declined. No files changed.\n";
      save_report(root, session, report + "Patch declined.\n");
      return 0;
    }
    if (options.mode == AgentMode::CommentOnly) {
      for (const auto& patch : result.patches) {
        auto target = patch.relative_path.is_absolute() ? patch.relative_path : root / patch.relative_path;
        if (!path_is_within(root, target)) throw std::runtime_error("Comment-only patch outside project root rejected.");
        const auto before = read_text_file(target, 1'000'001);
        if (!comments_only_change(before, patch.content))
          throw std::runtime_error("ACC rejected -Acmt patch because non-comment code tokens changed: " + patch.relative_path.string());
      }
    }
    const bool make_backup = options.mode == AgentMode::Backup || (options.backup && config.backup_before_patch);
    apply_patches(result, root, make_backup, session + "-" + std::to_string(attempt));
    if (result.patches.empty()) break;
    report += "Applied " + std::to_string(result.patches.size()) + " proposed patch(es).\n";

    context = collect_project_context(options);
    diagnostics = diagnostics_for(compiler, options.compiler_args, &diagnostic_exit);
    if (diagnostic_exit == 0) {
      std::vector<std::string> command{compiler};
      command.insert(command.end(), options.compiler_args.begin(), options.compiler_args.end());
      std::cout << "[ACC] Running final GCC/G++ build...\n";
      const auto build = run_process(command, std::chrono::seconds(0), true);
      emit_process_result(build, true);
      if (build.exit_code == 0) {
        std::cout << "[ACC] Verified: compiler command completed successfully.\n";
        report += "Verification: compiler exit 0.\n";
        save_report(root, session, report);
        return 0;
      }
      diagnostics = build.error;
      if (!build.error.empty() && !build.output.empty()) diagnostics += "\n";
      diagnostics += build.output;
      diagnostic_exit = build.exit_code;
    }
    std::cout << "[ACC] Verification still reports problems; continuing with updated diagnostics.\n";
  }

  std::cout << "[ACC] Repair limit reached. Running the original compiler command for final diagnostics.\n";
  std::vector<std::string> command{compiler};
  command.insert(command.end(), options.compiler_args.begin(), options.compiler_args.end());
  const auto final_build = run_process(command, std::chrono::seconds(0), true);
  emit_process_result(final_build, true);
  report += "Repair limit reached. Final compiler exit: " + std::to_string(final_build.exit_code) + "\n";
  save_report(root, session, report);
  return final_build.exit_code;
}
}
}

int main(int argc, char** argv) {
  using namespace acc;
  try {
    const std::string invoked = argc > 0 ? basename_of(argv[0]) : "acc";
    const CliOptions options = parse_cli(argc, argv);
    if (options.help) { print_help(invoked); return 0; }
    if (options.version) { print_version(); return 0; }

    const auto config_path = user_config_dir() / "config.toml";
    const bool first_run = !std::filesystem::exists(config_path);
    ensure_user_config(first_run && !options.setup);

    if (options.setup) { run_setup(); return 0; }
    if (options.doctor) { doctor(load_config()); return 0; }
    if (options.init) { initialize_project(); return 0; }

    const auto root = project_root();
    if (!options.rollback_id.empty()) { rollback_latest(root, options.rollback_id); return 0; }
    if (options.diff) { std::cout << latest_diff(root); return 0; }
    if (options.history) { std::cout << history_report(root); return 0; }
    if (options.stats) { print_stats(root); return 0; }
    if (options.report) { show_latest_report(root); return 0; }
    if (options.show_usage) { std::cout << usage_report(root); return 0; }

    if (options.compiler_args.empty() && options.mode == AgentMode::None) {
      print_help(invoked);
      return 0;
    }

    Config config = load_config();
    const std::string compiler = selected_compiler(options, config);
    if (options.mode == AgentMode::None) {
      std::vector<std::string> command{compiler};
      command.insert(command.end(), options.compiler_args.begin(), options.compiler_args.end());
      if (options.verbose) {
        std::cerr << "[ACC] Executing:";
        for (const auto& arg : command) std::cerr << ' ' << quote_for_display(arg);
        std::cerr << '\n';
      }
      const auto result = run_process(command, std::chrono::seconds(0), true);
      emit_process_result(result, true);
      return result.exit_code;
    }
    return run_agent_workflow(options, config, compiler);
  } catch (const std::exception& error) {
    std::cerr << "ACC error: " << error.what() << '\n';
    return 2;
  }
}
