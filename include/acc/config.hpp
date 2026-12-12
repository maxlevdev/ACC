#pragma once
#include <filesystem>
#include <string>
namespace acc {
struct Config {
  std::string compiler{"gcc"}, cpp_compiler{"g++"}, provider{"groq"};
  std::string model{"llama-3.3-70b-versatile"};
  std::string endpoint{"https://api.groq.com/openai/v1/chat/completions"};
  int max_retries{5}, max_completion_tokens{4096}, timeout_seconds{90};
  bool read_project_docs{true}, analyze_functions{true}, preserve_intent{true}, backup_before_patch{true};
};
Config load_config();
void ensure_user_config(bool interactive_setup);
void run_setup();
std::string load_api_key();
std::filesystem::path secret_file_path();
}
