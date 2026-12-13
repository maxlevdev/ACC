#include "acc/agent.hpp"
#include "acc/cli.hpp"
#include "acc/config.hpp"
#include "acc/process.hpp"
#include "acc/project.hpp"
#include "acc/util.hpp"
#include <cstdlib>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace acc {
namespace {
void emit_process_result(const ProcessResult& result, bool already_streamed = false) {
  if (!already_streamed) {
    if (!result.output.empty()) std::cout << result.output;
    if (!result.error.empty()) std::cerr << result.error << '\n';
  }
  if (result.timed_out) std::cerr << "ACC: process timed out and its process group was terminated.\n";
  if (result.output_truncated) std::cerr << "ACC: captured output exceeded the per-stream limit; full output was still streamed to the terminal when enabled.\n";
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
      "schema_version = 2\n"
      "name = \"" + root.filename().string() + "\"\n"
      "context_documents = [\"AGENT.md\", \"README.md\"]\n"
      "build_system = \"cmake\"\n"
      "build_dir = \"build\"\n");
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

std::string process_diagnostics(const ProcessResult& result) {
  std::string text = result.error;
  if (!result.error.empty() && !result.output.empty()) text += '\n';
  text += result.output;
  if (result.timed_out) text += "\nACC: process timed out and its process group was terminated.\n";
  if (result.output_truncated) text += "\nACC: captured process output was truncated at the per-stream limit.\n";
  return text;
}

void append_captured_tail(std::string& destination, const std::string& addition,
                          bool& truncated, std::size_t limit = 2 * 1024 * 1024) {
  if (addition.empty()) return;
  if (limit == 0) {
    truncated = true;
    destination.clear();
    return;
  }
  if (addition.size() >= limit) {
    if (addition.size() > limit || !destination.empty()) truncated = true;
    destination.assign(addition.end() - static_cast<std::ptrdiff_t>(limit), addition.end());
    return;
  }
  destination += addition;
  if (destination.size() > limit) {
    destination.erase(0, destination.size() - limit);
    truncated = true;
  }
}

ProcessResult run_project_build(const CliOptions& options) {
  const auto command = project_build_command(options);
  if (options.verbose) {
    std::cerr << "[ACC] Build command:";
    for (const auto& arg : command) std::cerr << ' ' << quote_for_display(arg);
    std::cerr << '\n';
  }
  const auto timeout = std::chrono::seconds(options.timeout_seconds);
  auto build = run_process(command, timeout, true);
  if (build.exit_code != 0 || !options.run_tests) return build;

  std::cout << "[ACC] Running " << resolved_build_system(options) << " project tests...\n";
  const auto test_command = project_test_command(options);
  if (options.verbose) {
    std::cerr << "[ACC] Test command:";
    for (const auto& arg : test_command) std::cerr << ' ' << quote_for_display(arg);
    std::cerr << '\n';
  }
  const auto tests = run_process(test_command, timeout, true);
  build.exit_code = tests.exit_code;
  build.timed_out = build.timed_out || tests.timed_out;
  build.output_truncated = build.output_truncated || tests.output_truncated;
  if (!tests.output.empty()) {
    if (!build.output.empty()) append_captured_tail(build.output, "\n", build.output_truncated);
    append_captured_tail(build.output, tests.output, build.output_truncated);
  }
  if (!tests.error.empty()) {
    if (!build.error.empty()) append_captured_tail(build.error, "\n", build.output_truncated);
    append_captured_tail(build.error, tests.error, build.output_truncated);
  }
  return build;
}

ProcessResult run_compiler_build(const std::string& compiler,
                                 const std::vector<std::string>& args,
                                 int timeout_seconds) {
  std::vector<std::string> command{compiler};
  command.insert(command.end(), args.begin(), args.end());
  return run_process(command, std::chrono::seconds(timeout_seconds), true);
}

bool is_mutating_mode(AgentMode mode) {
  return mode == AgentMode::All || mode == AgentMode::Backup || mode == AgentMode::Fix ||
         mode == AgentMode::CommentOnly || mode == AgentMode::Refactor ||
         mode == AgentMode::Optimize || mode == AgentMode::Prompt;
}

int run_agent_workflow(const CliOptions& options, const Config& config, const std::string& compiler) {
  const auto root = project_root();
  const auto session = timestamp_id();
  ProjectContext context = collect_project_context(options);
  int diagnostic_exit = 0;
  std::string diagnostics;

  if (options.build_project) {
    std::cout << "[ACC] Running initial " << resolved_build_system(options) << " project build...\n";
    const auto initial_build = run_project_build(options);
    emit_process_result(initial_build, true);
    diagnostic_exit = initial_build.exit_code;
    diagnostics = process_diagnostics(initial_build);
  } else {
    diagnostics = diagnostics_for(compiler, options.compiler_args, &diagnostic_exit,
                                  std::chrono::seconds(options.timeout_seconds > 0 ? options.timeout_seconds : 120));
  }

  const bool mutating = is_mutating_mode(options.mode);
  std::string report = "ACC session " + session + "\nMode: " + mode_name(options.mode) + "\n";
  report += "Build mode: " + std::string(options.build_project ? options.build_system : "compiler driver") + "\n";

  if (!mutating) {
    const std::string project_context = context.documents + context.compilation_database + context.sources;
    const AgentResult result = ask_agent(config, options, diagnostics, project_context, root);
    record_usage(result, root, session);
    std::cout << "ACC Agent — " << mode_name(options.mode) << "\n" << result.summary << '\n';
    for (const auto& note : result.notes) std::cout << "- " << note << '\n';
    report += result.summary + "\n";
    save_report(root, session, report);
    return 0;
  }

  for (int attempt = 1; attempt <= config.max_retries; ++attempt) {
    std::cout << "[ACC] Agent repair pass " << attempt << '/' << config.max_retries << "...\n";
    if (options.verbose && !diagnostics.empty()) std::cout << diagnostics;
    const std::string current_context = context.documents + context.compilation_database + context.sources;
    const AgentResult result = ask_agent(config, options, diagnostics, current_context, root);
    record_usage(result, root, session + "-" + std::to_string(attempt));
    std::cout << "[ACC] " << result.summary << '\n';
    for (const auto& note : result.notes) std::cout << "[ACC] " << note << '\n';
    if (!result.patches.empty()) {
      const auto preview = preview_patches(result, root, context.source_files);
      std::cout << "[ACC] Proposed patch preview:\n" << preview;
    }
    report += "\nAttempt " + std::to_string(attempt) + ": " + result.summary + "\n";

    if (result.patches.empty()) {
      std::cout << "[ACC] Agent proposed no source changes.\n";
      report += "No patch was proposed. Initial verification exit: " + std::to_string(diagnostic_exit) + "\n";
      save_report(root, session, report);
      if (options.build_project) return diagnostic_exit;
      const auto build = run_compiler_build(compiler, options.compiler_args, options.timeout_seconds);
      emit_process_result(build, true);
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
        const auto target = patch.relative_path.is_absolute() ? patch.relative_path : root / patch.relative_path;
        if (!path_is_within(root, target))
          throw std::runtime_error("Comment-only patch outside project root rejected.");
        const auto before = read_text_file(target, 1'000'001);
        if (!comments_only_change(before, patch.content))
          throw std::runtime_error("ACC rejected -Acmt patch because non-comment code tokens changed: " +
                                   patch.relative_path.string());
      }
    }

    const bool make_backup = options.mode == AgentMode::Backup ||
                             (options.backup && config.backup_before_patch);
    apply_patches(result, root, make_backup, session + "-" + std::to_string(attempt), context.source_files);
    report += "Applied " + std::to_string(result.patches.size()) + " proposed patch(es).\n";
    context = collect_project_context(options);

    if (options.build_project) {
      std::cout << "[ACC] Verifying complete " << resolved_build_system(options) << " project build and tests...\n";
      const auto build = run_project_build(options);
      emit_process_result(build, true);
      diagnostic_exit = build.exit_code;
      diagnostics = process_diagnostics(build);
      if (build.exit_code == 0) {
        std::cout << "[ACC] Verified: project build completed successfully.\n";
        report += "Project build verification: exit 0.\n";
        save_report(root, session, report);
        return 0;
      }
    } else {
      diagnostics = diagnostics_for(compiler, options.compiler_args, &diagnostic_exit,
                                  std::chrono::seconds(options.timeout_seconds > 0 ? options.timeout_seconds : 120));
      if (diagnostic_exit == 0) {
        std::cout << "[ACC] Running final GCC/G++ compile command...\n";
        const auto build = run_compiler_build(compiler, options.compiler_args, options.timeout_seconds);
        emit_process_result(build, true);
        if (build.exit_code == 0) {
          std::cout << "[ACC] Verified: compiler command completed successfully.\n";
          report += "Compiler verification: exit 0.\n";
          save_report(root, session, report);
          return 0;
        }
        diagnostics = process_diagnostics(build);
        diagnostic_exit = build.exit_code;
      }
    }

    std::cout << "[ACC] Verification still reports problems; continuing with updated diagnostics.\n";
  }

  std::cout << "[ACC] Repair limit reached. Running final verification.\n";
  ProcessResult final_build;
  if (options.build_project) final_build = run_project_build(options);
  else final_build = run_compiler_build(compiler, options.compiler_args, options.timeout_seconds);
  emit_process_result(final_build, true);
  report += "Repair limit reached. Final build exit: " + std::to_string(final_build.exit_code) + "\n";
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
    if (options.check_api) {
      Config config = load_config();
      CliOptions probe;
      probe.mode = AgentMode::Review;
      probe.model = options.model;
      probe.prompt = "Perform a minimal connectivity probe. Return a one-sentence confirmation that the structured response channel works.";
      const auto result = ask_agent(config, probe, {}, "ACC connectivity probe; no project source is included.", project_root());
      record_usage(result, project_root(), "api-probe-" + timestamp_id());
      std::cout << "[OK] Groq API request succeeded.\n"
                << "Model: " << result.model_used << "\n"
                << "Tokens: " << result.total_tokens << " (prompt " << result.prompt_tokens
                << ", completion " << result.completion_tokens << ")\n";
      return 0;
    }
    if (options.init) { initialize_project(); return 0; }

    const auto root = project_root();
    if (!options.rollback_id.empty()) { rollback_latest(root, options.rollback_id, options.rollback_force); return 0; }
    if (options.diff) { std::cout << latest_diff(root); return 0; }
    if (options.history) { std::cout << history_report(root); return 0; }
    if (options.stats) { print_stats(root); return 0; }
    if (options.report) { show_latest_report(root); return 0; }
    if (options.show_usage) { std::cout << usage_report(root); return 0; }

    if (options.compiler_args.empty() && options.mode == AgentMode::None && !options.build_project) {
      print_help(invoked);
      return 0;
    }

    Config config = load_config();
    if (options.build_project && options.mode == AgentMode::None) {
      const auto command = project_build_command(options);
      if (options.verbose) {
        std::cerr << "[ACC] Build command:";
        for (const auto& arg : command) std::cerr << ' ' << quote_for_display(arg);
        std::cerr << '\n';
      }
      const auto result = run_project_build(options);
      emit_process_result(result, true);
      return result.exit_code;
    }

    const std::string compiler = options.build_project ? std::string{} : selected_compiler(options, config);
    if (options.mode == AgentMode::None) {
      if (options.build_project) throw std::runtime_error("Internal error: build mode dispatch failed.");
      std::vector<std::string> command{compiler};
      command.insert(command.end(), options.compiler_args.begin(), options.compiler_args.end());
      if (options.verbose) {
        std::cerr << "[ACC] Executing:";
        for (const auto& arg : command) std::cerr << ' ' << quote_for_display(arg);
        std::cerr << '\n';
      }
      const auto result = run_process(command, std::chrono::seconds(options.timeout_seconds), true);
      emit_process_result(result, true);
      return result.exit_code;
    }
    return run_agent_workflow(options, config, compiler);
  } catch (const std::exception& error) {
    std::cerr << "ACC error: " << error.what() << '\n';
    return 2;
  }
}
