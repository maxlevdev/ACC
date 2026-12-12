#include "acc/config.hpp"
#include "acc/util.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <termios.h>
#include <unistd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace acc {
namespace {
std::string unquote(std::string value) {
  value = trim(std::move(value));
  if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') ||
                            (value.front() == '\'' && value.back() == '\'')))
    return value.substr(1, value.size() - 2);
  return value;
}
std::string read_hidden(const std::string& prompt) {
  std::cerr << prompt << std::flush;
  termios old_state{};
  if (::tcgetattr(STDIN_FILENO, &old_state) != 0) {
    std::string value;
    std::getline(std::cin, value);
    return trim(std::move(value));
  }
  termios new_state = old_state;
  new_state.c_lflag &= static_cast<tcflag_t>(~ECHO);
  (void)::tcsetattr(STDIN_FILENO, TCSAFLUSH, &new_state);
  std::string value;
  std::getline(std::cin, value);
  (void)::tcsetattr(STDIN_FILENO, TCSAFLUSH, &old_state);
  std::cerr << '\n';
  return trim(std::move(value));
}
}
std::filesystem::path secret_file_path() { return user_config_dir() / "secrets" / "groq_api_key"; }

Config load_config() {
  Config cfg;
  const auto path = user_config_dir() / "config.toml";
  std::ifstream in(path);
  std::string line;
  while (std::getline(in, line)) {
    line = trim(std::move(line));
    if (line.empty() || line[0] == '#' || line.front() == '[') continue;
    const auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    const auto key = trim(line.substr(0, eq));
    const auto value = unquote(line.substr(eq + 1));
    if (key == "compiler") cfg.compiler = value;
    else if (key == "cpp_compiler") cfg.cpp_compiler = value;
    else if (key == "provider") cfg.provider = value;
    else if (key == "model") cfg.model = value;
    else if (key == "endpoint") cfg.endpoint = value;
    else if (key == "max_retries") cfg.max_retries = std::max(1, std::stoi(value));
    else if (key == "max_completion_tokens") cfg.max_completion_tokens = std::max(256, std::stoi(value));
    else if (key == "timeout_seconds") cfg.timeout_seconds = std::max(10, std::stoi(value));
    else if (key == "read_project_docs") cfg.read_project_docs = (value == "true");
    else if (key == "analyze_functions") cfg.analyze_functions = (value == "true");
    else if (key == "preserve_intent") cfg.preserve_intent = (value == "true");
    else if (key == "backup_before_patch") cfg.backup_before_patch = (value == "true");
  }
  return cfg;
}

void ensure_user_config(bool interactive_setup) {
  const auto dir = user_config_dir();
  std::filesystem::create_directories(dir / "secrets");
  std::filesystem::create_directories(dir / "cache");
  std::filesystem::create_directories(dir / "logs");
  (void)::chmod(dir.c_str(), S_IRWXU);
  (void)::chmod((dir / "secrets").c_str(), S_IRWXU);
  const auto config_path = dir / "config.toml";
  if (!std::filesystem::exists(config_path)) {
    const std::string defaults =
      "# ACC user configuration\n"
      "compiler = \"gcc\"\n"
      "cpp_compiler = \"g++\"\n"
      "provider = \"groq\"\n"
      "model = \"openai/gpt-oss-20b\"\n"
      "endpoint = \"https://api.groq.com/openai/v1/chat/completions\"\n"
      "max_retries = 5\n"
      "max_completion_tokens = 4096\n"
      "timeout_seconds = 90\n"
      "read_project_docs = true\n"
      "analyze_functions = true\n"
      "preserve_intent = true\n"
      "backup_before_patch = true\n";
    write_text_file_atomic(config_path, defaults);
    set_private_permissions(config_path);
  }
  if (interactive_setup && is_terminal_stdin() && load_api_key().empty()) run_setup();
}

void run_setup() {
  ensure_user_config(false);
  std::cout << "ACC — Agent + CC\n";
  std::cout << "Groq API key is stored outside your project with owner-only permissions.\n";
  const auto key = read_hidden("Groq API key (input hidden): ");
  if (key.empty()) {
    std::cout << "No key saved. Set GROQ_API_KEY or run acc --setup later.\n";
    return;
  }
  const auto path = secret_file_path();
  write_text_file_atomic(path, key + "\n");
  set_private_permissions(path);
  std::cout << "API key saved to " << path.string() << "\n";
}

namespace {
std::string project_dotenv_api_key() {
  const auto path = std::filesystem::current_path() / ".env";
  struct stat info{};
  if (::lstat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode) ||
      info.st_uid != ::geteuid() || (info.st_mode & 0077) != 0 || info.st_size < 0 || info.st_size > 16'384)
    return {};

  std::ifstream in(path);
  if (!in) return {};
  std::string line;
  while (std::getline(in, line)) {
    line = trim(std::move(line));
    if (line.empty() || line.front() == '#') continue;
    if (line.rfind("export ", 0) == 0) line = trim(line.substr(7));
    const auto equal = line.find('=');
    if (equal == std::string::npos || trim(line.substr(0, equal)) != "GROQ_API_KEY") continue;
    std::string value = trim(line.substr(equal + 1));
    if (value.size() >= 2 &&
        ((value.front() == '"' && value.back() == '"') ||
         (value.front() == '\'' && value.back() == '\''))) {
      value = value.substr(1, value.size() - 2);
    } else {
      const auto comment = value.find(" #");
      if (comment != std::string::npos) value.resize(comment);
      value = trim(std::move(value));
    }
    if (value.find_first_of("\r\n") == std::string::npos && value.find('\0') == std::string::npos) return value;
    return {};
  }
  return {};
}
}

std::string load_api_key() {
  if (const char* env = std::getenv("GROQ_API_KEY"); env != nullptr && *env != '\0') return env;
  const auto dotenv_key = project_dotenv_api_key();
  if (!dotenv_key.empty()) return dotenv_key;
  return trim(read_text_file(secret_file_path(), 4096));
}
}
