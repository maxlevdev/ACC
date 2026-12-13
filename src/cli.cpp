#include "acc/cli.hpp"
#include "acc/util.hpp"
#include <iostream>
#include <stdexcept>

namespace acc {
std::string mode_name(AgentMode mode) {
  switch (mode) {
    case AgentMode::All: return "autonomous repair";
    case AgentMode::Backup: return "backup-first repair";
    case AgentMode::Fix: return "diagnostic repair";
    case AgentMode::CommentOnly: return "comment-only review";
    case AgentMode::Review: return "code review";
    case AgentMode::Explain: return "explanation";
    case AgentMode::Refactor: return "refactoring";
    case AgentMode::Optimize: return "optimization";
    case AgentMode::Security: return "security review";
    case AgentMode::Test: return "test proposal";
    case AgentMode::Documentation: return "documentation";
    case AgentMode::Prompt: return "prompt task";
    case AgentMode::None: return "compiler";
  }
  return "unknown";
}

CliOptions parse_cli(int argc, char** argv) {
  CliOptions options;
  const std::string invoked = argc > 0 ? basename_of(argv[0]) : "acc";
  options.compiler = (invoked == "a++" || invoked == "acc++") ? "g++" : "gcc";
  bool forward_all = false;
  auto take_value = [&](int& i, const std::string& option) -> std::string {
    if (i + 1 >= argc) throw std::runtime_error("Missing value for " + option);
    return argv[++i];
  };
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (forward_all) { options.compiler_args.push_back(arg); continue; }
    if (arg == "--") { forward_all = true; options.compiler_args.push_back(arg); continue; }
    if (arg == "--help" || arg == "-h") options.help = true;
    else if (arg == "--version" || arg == "-V") options.version = true;
    else if (arg == "--setup") options.setup = true;
    else if (arg == "--doctor") options.doctor = true;
    else if (arg == "--check-api") options.check_api = true;
    else if (arg == "--test") options.run_tests = true;
    else if (arg == "--init") options.init = true;
    else if (arg == "--dry-run") options.dry_run = true;
    else if (arg == "--interactive") options.interactive = true;
    else if (arg == "--no-ai") options.no_ai = true;
    else if (arg == "--offline") options.offline = true;
    else if (arg == "--no-backup") options.backup = false;
    else if (arg == "--backup") options.backup = true;
    else if (arg == "--diff") options.diff = true;
    else if (arg == "--history") options.history = true;
    else if (arg == "--stats") options.stats = true;
    else if (arg == "--report") options.report = true;
    else if (arg == "--verbose") options.verbose = true;
    else if (arg == "--show-usage") options.show_usage = true;
    else if (arg == "--build") options.build_project = true;
    else if (arg == "--build-system") options.build_system = take_value(i, arg);
    else if (arg == "--build-dir") options.build_dir = take_value(i, arg);
    else if (arg == "--target") options.target = take_value(i, arg);
    else if (arg == "--config") options.build_config = take_value(i, arg);
    else if (arg == "--database") options.database = take_value(i, arg);
    else if (arg == "--jobs") {
      try { options.jobs = std::stoi(take_value(i, arg)); }
      catch (...) { throw std::runtime_error("--jobs requires a positive integer"); }
      if (options.jobs < 1 || options.jobs > 256) throw std::runtime_error("--jobs must be between 1 and 256");
    }
    else if (arg == "--focus") options.focus = take_value(i, arg);
    else if (arg == "--scope") options.scope = take_value(i, arg);
    else if (arg == "--model") options.model = take_value(i, arg);
    else if (arg == "-pmt") options.prompt = take_value(i, arg);
    else if (arg.rfind("-pmt=", 0) == 0) options.prompt = arg.substr(5);
    else if (arg == "--rollback-force") options.rollback_force = true;
    else if (arg == "--timeout") {
      const auto value = take_value(i, arg);
      std::size_t consumed = 0;
      try { options.timeout_seconds = std::stoi(value, &consumed); }
      catch (...) { throw std::runtime_error("--timeout requires a positive integer number of seconds"); }
      if (consumed != value.size() || options.timeout_seconds < 1 || options.timeout_seconds > 86400)
        throw std::runtime_error("--timeout must be between 1 and 86400 seconds");
    }
    else if (arg == "--rollback") {
      options.rollback_id = "latest";
      if (i + 1 < argc && argv[i + 1][0] != '-') options.rollback_id = argv[++i];
    }
    else if (arg == "-Aall") options.mode = AgentMode::All;
    else if (arg == "-A.bak") { options.mode = AgentMode::Backup; options.backup = true; }
    else if (arg == "-Afix") options.mode = AgentMode::Fix;
    else if (arg == "-Acmt") options.mode = AgentMode::CommentOnly;
    else if (arg == "-Areview") options.mode = AgentMode::Review;
    else if (arg == "-Aexplain") options.mode = AgentMode::Explain;
    else if (arg == "-Arefactor") options.mode = AgentMode::Refactor;
    else if (arg == "-Aopt") options.mode = AgentMode::Optimize;
    else if (arg == "-Asec") options.mode = AgentMode::Security;
    else if (arg == "-Atest") options.mode = AgentMode::Test;
    else if (arg == "-Adoc") options.mode = AgentMode::Documentation;
    else options.compiler_args.push_back(arg);
  }
  if (options.no_ai || options.offline) options.mode = AgentMode::None;
  else if (options.mode == AgentMode::None && !options.prompt.empty()) options.mode = AgentMode::Prompt;
  if (options.scope != "project" && options.scope != "file" && options.scope != "function")
    throw std::runtime_error("Invalid --scope. Use project, file, or function.");
  if (options.build_system != "auto" && options.build_system != "cmake" &&
      options.build_system != "ninja" && options.build_system != "make" &&
      options.build_system != "meson" && options.build_system != "bazel")
    throw std::runtime_error("Invalid --build-system. Use auto, cmake, ninja, make, meson, or bazel.");
  if (options.rollback_force && options.rollback_id.empty())
    throw std::runtime_error("--rollback-force requires --rollback [ID]");
  if (options.run_tests && !options.build_project)
    throw std::runtime_error("--test requires --build so ACC can run the selected project test suite.");
  if (options.mode != AgentMode::None && options.compiler_args.empty() && !options.focus.empty())
    options.compiler_args.push_back(options.focus);
  if (options.mode != AgentMode::None && options.compiler_args.empty() && options.focus.empty() && !options.build_project)
    throw std::runtime_error("An AI mode requires source/build arguments, --focus FILE, or --build");
  return options;
}

void print_version() {
#ifndef ACC_VERSION
#define ACC_VERSION "0.4.0"
#endif
  std::cout << "ACC " << ACC_VERSION << " (Agent + CC)\n";
}
void print_help(const std::string& invoked_as) {
  std::cout <<
    "ACC — Agent + CC, version " ACC_VERSION "\n\n"
    "Usage: " << invoked_as << " [ACC options] [GCC/G++ options] source...\n\n"
    "Compiler driver:\n"
    "  acc ...                    GCC-compatible C driver\n"
    "  a++ ...                    G++-compatible C++ driver\n"
    "  -o FILE, -c, -E, -S       Passed to GCC/G++\n\n"
    "Project build mode:\n"
    "  --build                    Run a full project build\n"
    "  --build-system NAME        auto, cmake, ninja, make, meson, or bazel (default auto)\n"
    "  --build-dir DIR            Build directory (default build)\n"
    "  --target NAME              Build a specific target\n"
    "  --config NAME              Build-system configuration (CMake config or Bazel config name)\n"
    "  --jobs N                   Parallel build jobs\n"
    "  --timeout SECONDS          Stop compiler/build/test process groups after this time\n"
    "  --test                     Run project tests after a successful build\n"
    "  --database PATH            Explicit compile_commands.json path\n\n"
    "Agent modes:\n"
    "  -Aall                      Analyze, repair, and rebuild\n"
    "  -A.bak                     Repair with explicit backup-first policy\n"
    "  -Afix                      Focus on compiler diagnostics\n"
    "  -Acmt                      Add comments only (code tokens preserved)\n"
    "  -Areview                   Read-only code review\n"
    "  -Aexplain                  Explain diagnostics and code\n"
    "  -Arefactor                 Prompt-guided refactoring\n"
    "  -Aopt                      Prompt-guided optimization\n"
    "  -Asec                      Security-oriented review\n"
    "  -Atest                     Propose test cases (not executed; use --build --test for existing tests)\n"
    "  -Adoc                      Documentation review/proposals\n"
    "  -pmt TEXT                  Prompt task (activates prompt mode by itself)\n"
    "  --focus FILE               Focus analysis on a file\n"
    "  --scope function|file|project  Set task scope\n"
    "  --model NAME               Select provider model\n\n"
    "Safety and history:\n"
    "  --dry-run                  Do not apply patches\n"
    "  --interactive              Ask before applying patches\n"
    "  --backup / --no-backup     Control source backups\n"
    "  --diff                     Show the latest recorded diff\n"
    "  --history                  Show AI change history\n"
    "  --rollback [ID]            Restore latest or selected backup (integrity checked)\n"
    "  --rollback-force           Override changed-file/legacy-backup conflict checks\n"
    "  --no-ai                    Run only the compiler driver\n"
    "  --offline                  Disable AI and run compiler only\n\n"
    "Environment:\n"
    "  GROQ_API_KEY               API key (environment, private .env, then secret file)\n"
    "  CC / CXX                   Optional compiler executable overrides\n\n"
    "Management:\n"
    "  --setup                    Configure the Groq API key\n"
    "  --init                     Initialize .acc in current project\n"
    "  --doctor                   Check local toolchain/configuration\n"
    "  --check-api                Make a small live Groq API/schema probe\n"
    "  --stats                    Show local ACC history counts\n"
    "  --report                   Show latest ACC report\n"
    "  --show-usage               Show recorded provider token usage\n"
    "  --verbose                  Print pipeline details\n"
    "  --version                  Print version\n"
    "  --help                     Print this help\n\n"
    "Unknown compiler arguments are forwarded to GCC/G++.\n";
}
}
