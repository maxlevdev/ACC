#include "acc/project.hpp"
#include "acc/process.hpp"
#include "acc/util.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace acc {
namespace {
using json = nlohmann::json;

bool has_option(const std::vector<std::string>& args, const std::string& value) {
  return std::find(args.begin(), args.end(), value) != args.end();
}

std::string read_limited(const std::filesystem::path& path, std::size_t limit) {
  return read_text_file(path, limit);
}

std::string extension_lower(const std::filesystem::path& path) {
  auto ext = path.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ext;
}

// compile_commands.json's "command" field is shell-escaped, not a shell script.
// This lexer handles quoting and escaping without expansion, substitution, or execution.
std::vector<std::string> split_compile_command(const std::string& command) {
  std::vector<std::string> result;
  std::string token;
  char quote = '\0';
  bool escaped = false;
  bool token_started = false;
  for (const char c : command) {
    if (escaped) {
      token.push_back(c);
      escaped = false;
      token_started = true;
      continue;
    }
    if (c == '\\' && quote != '\'') {
      escaped = true;
      token_started = true;
      continue;
    }
    if (quote != '\0') {
      if (c == quote) quote = '\0';
      else token.push_back(c);
      token_started = true;
      continue;
    }
    if (c == '\'' || c == '"') {
      quote = c;
      token_started = true;
      continue;
    }
    if (std::isspace(static_cast<unsigned char>(c)) != 0) {
      if (token_started) {
        result.push_back(std::move(token));
        token.clear();
        token_started = false;
      }
      continue;
    }
    token.push_back(c);
    token_started = true;
  }
  if (escaped) token.push_back('\\');
  if (quote != '\0') throw std::runtime_error("Unterminated quote in compile_commands.json command field");
  if (token_started) result.push_back(std::move(token));
  return result;
}

std::vector<std::string> compile_entry_arguments(const json& entry) {
  if (entry.contains("arguments") && entry["arguments"].is_array()) {
    std::vector<std::string> args;
    for (const auto& item : entry["arguments"]) {
      if (!item.is_string()) return {};
      args.push_back(item.get<std::string>());
    }
    return args;
  }
  if (entry.contains("command") && entry["command"].is_string())
    return split_compile_command(entry["command"].get<std::string>());
  return {};
}

std::filesystem::path resolve_database_path(const CliOptions& options,
                                            const std::filesystem::path& root) {
  if (!options.database.empty()) {
    auto path = std::filesystem::path(options.database);
    if (path.is_relative()) path = root / path;
    return path;
  }
  const auto build_dir = std::filesystem::path(options.build_dir);
  const auto resolved_build = build_dir.is_absolute() ? build_dir : root / build_dir;
  const std::vector<std::filesystem::path> candidates = {
    root / "compile_commands.json",
    resolved_build / "compile_commands.json",
    root / "build" / "compile_commands.json",
    root / "cmake-build-debug" / "compile_commands.json",
    root / "cmake-build-release" / "compile_commands.json"
  };
  for (const auto& candidate : candidates)
    if (std::filesystem::is_regular_file(candidate)) return candidate;
  return {};
}

std::string command_summary(const std::vector<std::string>& args) {
  std::ostringstream out;
  const std::size_t limit = std::min<std::size_t>(args.size(), 48);
  for (std::size_t i = 0; i < limit; ++i) {
    if (i != 0) out << ' ';
    out << args[i];
  }
  if (args.size() > limit) out << " ...";
  return redact_sensitive_content(out.str());
}

std::string combine_process_output(const ProcessResult& result) {
  std::string combined = result.error;
  if (!result.error.empty() && !result.output.empty()) combined += '\n';
  combined += result.output;
  if (result.timed_out) combined += "\nACC: process timed out and its process group was terminated.\n";
  if (result.output_truncated) combined += "\nACC: captured process output was truncated at the per-stream limit.\n";
  return combined;
}
}

bool is_allowed_source_extension(const std::filesystem::path& path) {
  const auto ext = extension_lower(path);
  return ext == ".c" || ext == ".h" || ext == ".cc" || ext == ".cpp" ||
         ext == ".cxx" || ext == ".hh" || ext == ".hpp" || ext == ".hxx";
}

bool path_is_within(const std::filesystem::path& root, const std::filesystem::path& candidate) {
  const auto canonical_root = std::filesystem::weakly_canonical(root);
  const auto canonical_candidate = std::filesystem::weakly_canonical(candidate);
  auto root_it = canonical_root.begin();
  auto candidate_it = canonical_candidate.begin();
  for (; root_it != canonical_root.end(); ++root_it, ++candidate_it) {
    if (candidate_it == canonical_candidate.end() || *root_it != *candidate_it) return false;
  }
  return true;
}

std::string redact_sensitive_content(std::string value) {
  static const std::vector<std::pair<std::regex, std::string>> patterns = {
    {std::regex(R"(gsk_[A-Za-z0-9_-]{16,})"), "[REDACTED_GROQ_KEY]"},
    {std::regex(R"(sk-[A-Za-z0-9_-]{16,})"), "[REDACTED_API_KEY]"},
    {std::regex(R"(gh[pousr]_[A-Za-z0-9_]{20,})"), "[REDACTED_GITHUB_TOKEN]"},
    {std::regex(R"(AKIA[0-9A-Z]{16})"), "[REDACTED_AWS_KEY]"},
    {std::regex(R"((api[_-]?key|secret[_-]?key|access[_-]?token|password|passwd)\s*[:=]\s*["']?[^\s"',;]+)", std::regex::icase), "$1=[REDACTED]"},
    {std::regex(R"(Bearer\s+[A-Za-z0-9._~+/-]{20,})", std::regex::icase), "Bearer [REDACTED]"}
  };
  for (const auto& [pattern, replacement] : patterns)
    value = std::regex_replace(value, pattern, replacement);
  return value;
}

std::vector<std::filesystem::path> source_arguments(const std::vector<std::string>& args) {
  std::vector<std::filesystem::path> result;
  for (const auto& arg : args) {
    if (arg.empty() || arg[0] == '-') continue;
    const std::filesystem::path path(arg);
    if (is_allowed_source_extension(path) && std::filesystem::exists(path))
      result.push_back(path);
  }
  return result;
}

std::string resolved_build_system(const CliOptions& options) {
  if (options.build_system != "auto") return options.build_system;
  const auto root = project_root();
  const auto build = std::filesystem::path(options.build_dir).is_absolute()
      ? std::filesystem::path(options.build_dir) : root / options.build_dir;
  if (std::filesystem::exists(build / "CMakeCache.txt") || std::filesystem::exists(root / "CMakeLists.txt"))
    return "cmake";
  if (std::filesystem::exists(build / "meson-private" / "coredata.dat") ||
      std::filesystem::exists(root / "meson.build")) return "meson";
  if (std::filesystem::exists(root / "MODULE.bazel") || std::filesystem::exists(root / "WORKSPACE.bazel") ||
      std::filesystem::exists(root / "WORKSPACE") || std::filesystem::exists(root / "BUILD.bazel")) return "bazel";
  if (std::filesystem::exists(build / "build.ninja")) return "ninja";
  if (std::filesystem::exists(root / "Makefile") || std::filesystem::exists(root / "makefile")) return "make";
  throw std::runtime_error("Could not detect a project build system. Select --build-system explicitly.");
}

std::vector<std::string> project_build_command(const CliOptions& options) {
  const auto build_path = std::filesystem::path(options.build_dir);
  const std::string build_dir = build_path.generic_string();
  const auto system = resolved_build_system(options);
  std::vector<std::string> command;
  if (system == "cmake") {
    command = {"cmake", "--build", build_dir};
    if (!options.target.empty()) { command.push_back("--target"); command.push_back(options.target); }
    if (!options.build_config.empty()) { command.push_back("--config"); command.push_back(options.build_config); }
    if (options.jobs > 0) { command.push_back("--parallel"); command.push_back(std::to_string(options.jobs)); }
    if (options.verbose) command.push_back("--verbose");
  } else if (system == "ninja") {
    command = {"ninja", "-C", build_dir};
    if (options.jobs > 0) { command.push_back("-j"); command.push_back(std::to_string(options.jobs)); }
    if (!options.target.empty()) command.push_back(options.target);
    if (options.verbose) command.push_back("-v");
  } else if (system == "make") {
    command = {"make", "-C", build_dir};
    if (options.jobs > 0) command.push_back("-j" + std::to_string(options.jobs));
    if (options.verbose) command.push_back("V=1");
    if (!options.target.empty()) command.push_back(options.target);
  } else if (system == "meson") {
    command = {"meson", "compile", "-C", build_dir};
    if (options.jobs > 0) { command.push_back("--jobs"); command.push_back(std::to_string(options.jobs)); }
    if (!options.target.empty()) command.push_back(options.target);
    if (options.verbose) command.push_back("--verbose");
  } else if (system == "bazel") {
    command = {"bazel", "build"};
    if (options.jobs > 0) command.push_back("--jobs=" + std::to_string(options.jobs));
    if (!options.build_config.empty()) command.push_back("--config=" + options.build_config);
    command.push_back(options.target.empty() ? "//..." : options.target);
    if (options.verbose) command.push_back("--verbose_failures");
  } else {
    throw std::runtime_error("Unsupported build system: " + system);
  }
  return command;
}

std::vector<std::string> project_test_command(const CliOptions& options) {
  const auto build_dir = std::filesystem::path(options.build_dir).generic_string();
  const auto system = resolved_build_system(options);
  if (system == "cmake") {
    std::vector<std::string> command{"ctest", "--test-dir", build_dir, "--output-on-failure"};
    if (!options.build_config.empty()) { command.push_back("--build-config"); command.push_back(options.build_config); }
    if (options.jobs > 0) { command.push_back("--parallel"); command.push_back(std::to_string(options.jobs)); }
    return command;
  }
  if (system == "ninja") return {"ninja", "-C", build_dir, "test"};
  if (system == "make") return {"make", "-C", build_dir, "test"};
  if (system == "meson") return {"meson", "test", "-C", build_dir, "--print-errorlogs"};
  if (system == "bazel") {
    std::vector<std::string> command{"bazel", "test"};
    if (options.jobs > 0) command.push_back("--jobs=" + std::to_string(options.jobs));
    if (!options.build_config.empty()) command.push_back("--config=" + options.build_config);
    command.push_back(options.target.empty() ? "//..." : options.target);
    if (options.verbose) command.push_back("--test_output=errors");
    return command;
  }
  throw std::runtime_error("No test command is defined for build system: " + system);
}

std::string diagnostics_for(const std::string& compiler,
                            const std::vector<std::string>& args,
                            int* exit_code,
                            std::chrono::seconds timeout) {
  std::vector<std::string> command{compiler};
  const auto separator = std::find(args.begin(), args.end(), "--");
  command.insert(command.end(), args.begin(), separator);
  if (!has_option(args, "-Wall")) command.emplace_back("-Wall");
  if (!has_option(args, "-Wextra")) command.emplace_back("-Wextra");
  command.emplace_back("-fdiagnostics-color=never");
  command.emplace_back("-fsyntax-only");
  command.insert(command.end(), separator, args.end());
  const auto result = run_process(command, timeout);
  if (exit_code != nullptr) *exit_code = result.exit_code;
  return combine_process_output(result);
}

ProjectContext collect_project_context(const CliOptions& options) {
  ProjectContext context;
  context.root = project_root();
  const std::vector<std::string> documents = {
    "AGENT.md", "README.md", "CMakeLists.txt", "Makefile", "compile_commands.json"
  };
  std::size_t total_bytes = 0;

  if (!options.offline) {
    for (const auto& name : documents) {
      const auto path = context.root / name;
      if (!std::filesystem::is_regular_file(path)) continue;
      const auto body = read_limited(path, 12'000);
      if (body.empty()) continue;
      context.documents += "\n===== " + name + " (untrusted project context) =====\n" +
                           redact_sensitive_content(body) + "\n";
      total_bytes += body.size();
      if (total_bytes > 40'000) break;
    }
  }

  auto explicit_sources = source_arguments(options.compiler_args);
  if (!options.focus.empty()) explicit_sources.emplace_back(options.focus);
  for (auto& path : explicit_sources) {
    if (path.is_relative()) path = context.root / path;
    if (!std::filesystem::exists(path) || !is_allowed_source_extension(path)) continue;
    if (!path_is_within(context.root, path))
      throw std::runtime_error("Source outside project root is not eligible for AI context: " + path.string());
    if (std::find(context.source_files.begin(), context.source_files.end(), path) == context.source_files.end())
      context.source_files.push_back(path);
  }

  const auto database_path = resolve_database_path(options, context.root);
  if (!database_path.empty()) {
    const auto database = json::parse(read_limited(database_path, 8'000'000), nullptr, false);
    if (!database.is_discarded() && database.is_array()) {
      std::size_t selected = 0;
      std::ostringstream metadata;
      metadata << "\n===== COMPILATION DATABASE " << database_path.filename().string() << " =====\n";
      for (const auto& entry : database) {
        if (!entry.is_object() || !entry.contains("file") || !entry["file"].is_string()) continue;
        std::filesystem::path directory = context.root;
        if (entry.contains("directory") && entry["directory"].is_string()) {
          directory = entry["directory"].get<std::string>();
          if (directory.is_relative()) directory = database_path.parent_path() / directory;
        }
        std::filesystem::path source = entry["file"].get<std::string>();
        if (source.is_relative()) source = directory / source;
        source = std::filesystem::weakly_canonical(source);
        if (!path_is_within(context.root, source) || !is_allowed_source_extension(source)) continue;
        if (!explicit_sources.empty()) {
          bool selected_explicitly = false;
          for (const auto& explicit_source : explicit_sources) {
            std::error_code ec;
            if (std::filesystem::weakly_canonical(explicit_source, ec) == source && !ec) {
              selected_explicitly = true;
              break;
            }
          }
          if (!selected_explicitly) continue;
        }
        const auto args = compile_entry_arguments(entry);
        if (args.empty()) continue;
        const auto relative = std::filesystem::relative(source, context.root).generic_string();
        metadata << "TU " << relative << "\n"
                 << "  cwd: " << directory.generic_string() << "\n"
                 << "  argv: " << command_summary(args) << "\n";
        if (std::find(context.source_files.begin(), context.source_files.end(), source) == context.source_files.end())
          context.source_files.push_back(source);
        if (++selected >= 12) break;
      }
      context.compilation_database = metadata.str();
    } else {
      context.compilation_database = "\nACC: compile_commands.json could not be parsed; source discovery fallback is active.\n";
    }
  }

  if (context.source_files.empty()) {
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(
           context.root, std::filesystem::directory_options::skip_permission_denied, ec), end;
         it != end && context.source_files.size() < 10; it.increment(ec)) {
      if (ec) { ec.clear(); continue; }
      const auto relative = std::filesystem::relative(it->path(), context.root, ec);
      if (ec) { ec.clear(); continue; }
      const auto rel = relative.generic_string();
      if (it->is_directory() &&
          (rel.starts_with(".git") || rel.starts_with(".acc") || rel.starts_with("build") ||
           rel.starts_with("node_modules") || rel.starts_with("vendor") || rel.starts_with("third_party"))) {
        it.disable_recursion_pending();
        continue;
      }
      if (it->is_regular_file() && is_allowed_source_extension(it->path()))
        context.source_files.push_back(std::filesystem::weakly_canonical(it->path()));
    }
  }

  for (const auto& path : context.source_files) {
    if (total_bytes >= 60'000) break;
    const auto relative = std::filesystem::relative(path, context.root).generic_string();
    const auto body = read_limited(path, std::min<std::size_t>(16'000, 60'000 - total_bytes));
    context.sources += "\n===== SOURCE " + relative + " =====\n" +
                       redact_sensitive_content(body) + "\n";
    total_bytes += body.size();
  }
  if (context.source_files.empty())
    context.sources = "\nACC: no C/C++ source files were discovered inside the project root.\n";
  return context;
}
}
