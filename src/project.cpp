#include "acc/project.hpp"
#include "acc/process.hpp"
#include "acc/util.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <regex>

namespace acc {
namespace {
bool has_option(const std::vector<std::string>& args, const std::string& value) {
  return std::find(args.begin(), args.end(), value) != args.end();
}
std::string read_limited(const std::filesystem::path& path, std::size_t limit) {
  return read_text_file(path, limit);
}
std::string extension_lower(const std::filesystem::path& p) {
  auto ext = p.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ext;
}
}
bool is_allowed_source_extension(const std::filesystem::path& path) {
  const auto ext = extension_lower(path);
  return ext == ".c" || ext == ".h" || ext == ".cc" || ext == ".cpp" ||
         ext == ".cxx" || ext == ".hh" || ext == ".hpp" || ext == ".hxx";
}
bool path_is_within(const std::filesystem::path& root, const std::filesystem::path& candidate) {
  const auto r = std::filesystem::weakly_canonical(root);
  const auto c = std::filesystem::weakly_canonical(candidate);
  auto ri = r.begin(); auto ci = c.begin();
  for (; ri != r.end(); ++ri, ++ci) {
    if (ci == c.end() || *ri != *ci) return false;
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
    const std::filesystem::path p(arg);
    if (is_allowed_source_extension(p) && std::filesystem::exists(p)) result.push_back(p);
  }
  return result;
}
std::string diagnostics_for(const std::string& compiler, const std::vector<std::string>& args, int* exit_code) {
  std::vector<std::string> command{compiler};
  const auto separator = std::find(args.begin(), args.end(), "--");
  command.insert(command.end(), args.begin(), separator);
  if (!has_option(args, "-Wall")) command.emplace_back("-Wall");
  if (!has_option(args, "-Wextra")) command.emplace_back("-Wextra");
  command.emplace_back("-fdiagnostics-color=never");
  command.emplace_back("-fsyntax-only");
  command.insert(command.end(), separator, args.end());
  const auto result = run_process(command, std::chrono::seconds(120));
  if (exit_code != nullptr) *exit_code = result.exit_code;
  std::string out = result.error;
  if (!result.error.empty() && !result.output.empty()) out += "\n";
  out += result.output;
  if (result.timed_out) out += "\nACC: diagnostic pass timed out.\n";
  return out;
}

ProjectContext collect_project_context(const CliOptions& options) {
  ProjectContext context;
  context.root = project_root();
  const std::vector<std::string> docs = {"AGENT.md", "README.md", "CMakeLists.txt", "Makefile", "compile_commands.json"};
  std::size_t total = 0;
  if (!options.offline) {
    for (const auto& name : docs) {
      const auto path = context.root / name;
      if (!std::filesystem::is_regular_file(path)) continue;
      const auto body = read_limited(path, 12'000);
      if (body.empty()) continue;
      context.documents += "\n===== " + name + " (untrusted project context) =====\n" + redact_sensitive_content(body) + "\n";
      total += body.size();
      if (total > 40'000) break;
    }
  }
  auto explicit_sources = source_arguments(options.compiler_args);
  if (!options.focus.empty()) explicit_sources.emplace_back(options.focus);
  for (auto& path : explicit_sources) {
    if (path.is_relative()) path = context.root / path;
    if (!std::filesystem::exists(path) || !is_allowed_source_extension(path)) continue;
    if (!path_is_within(context.root, path)) throw std::runtime_error("Source outside project root is not eligible for AI context: " + path.string());
    if (std::find(context.source_files.begin(), context.source_files.end(), path) == context.source_files.end())
      context.source_files.push_back(path);
  }
  if (context.source_files.empty()) {
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(context.root, std::filesystem::directory_options::skip_permission_denied, ec), end;
         it != end && context.source_files.size() < 10; it.increment(ec)) {
      if (ec) { ec.clear(); continue; }
      const auto rel = std::filesystem::relative(it->path(), context.root, ec);
      if (ec) { ec.clear(); continue; }
      const auto rels = rel.generic_string();
      if (it->is_directory() && (rels.starts_with(".git") || rels.starts_with(".acc") ||
          rels.starts_with("build") || rels.starts_with("node_modules"))) { it.disable_recursion_pending(); continue; }
      if (it->is_regular_file() && is_allowed_source_extension(it->path())) context.source_files.push_back(it->path());
    }
  }
  for (const auto& path : context.source_files) {
    if (total >= 60'000) break;
    const auto rel = std::filesystem::relative(path, context.root).generic_string();
    const auto body = read_limited(path, std::min<std::size_t>(16'000, 60'000 - total));
    context.sources += "\n===== SOURCE " + rel + " =====\n" + redact_sensitive_content(body) + "\n";
    total += body.size();
  }
  return context;
}
}
