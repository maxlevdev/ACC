#include "acc/agent.hpp"
#include "acc/cli.hpp"
#include "acc/config.hpp"
#include "acc/project.hpp"
#include "acc/util.hpp"
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <sys/stat.h>

namespace {
acc::CliOptions parse(std::vector<std::string> args) {
  std::vector<char*> argv;
  for (auto& arg : args) argv.push_back(arg.data());
  return acc::parse_cli(static_cast<int>(argv.size()), argv.data());
}
}

int main() {
  {
    auto options = parse({"acc", "-Wall", "-Wextra", "-o", "main", "main.c"});
    assert(options.mode == acc::AgentMode::None);
    assert(options.compiler == "gcc");
    assert(options.compiler_args.size() == 5);
    assert(options.compiler_args[0] == "-Wall");
  }
  {
    auto options = parse({"acc", "-v", "-c", "main.c"});
    assert(options.compiler_args.size() == 3);
    assert(options.compiler_args.front() == "-v");
  }
  {
    auto options = parse({"a++", "-std=c++20", "-o", "app", "main.cpp"});
    assert(options.compiler == "g++");
    assert(options.compiler_args.size() == 4);
  }
  {
    auto options = parse({"acc", "-Aall", "-pmt", "repair safely", "main.c"});
    assert(options.mode == acc::AgentMode::All);
    assert(options.prompt == "repair safely");
    assert(options.compiler_args.size() == 1);
  }
  {
    auto options = parse({"acc", "-pmt", "add bounds checks", "main.c"});
    assert(options.mode == acc::AgentMode::Prompt);
    assert(options.prompt == "add bounds checks");
  }
  {
    auto options = parse({"acc", "-Acmt", "--dry-run", "main.c"});
    assert(options.mode == acc::AgentMode::CommentOnly);
    assert(options.dry_run);
  }
  {
    auto options = parse({"acc", "--no-ai", "-Aall", "main.c"});
    assert(options.mode == acc::AgentMode::None);
    assert(options.no_ai);
  }
  {
    auto options = parse({"acc", "-Aall", "--focus", "src/main.c"});
    assert(options.compiler_args.size() == 1);
    assert(options.compiler_args.front() == "src/main.c");
  }
  {
    auto options = parse({"acc", "--build", "--build-system", "ninja",
                          "--build-dir", "out", "--target", "demo", "--jobs", "3"});
    assert(options.build_project);
    assert(options.build_system == "ninja");
    assert(options.build_dir == "out");
    assert(options.target == "demo");
    assert(options.jobs == 3);
    const auto command = acc::project_build_command(options);
    assert((command == std::vector<std::string>{"ninja", "-C", "out", "-j", "3", "demo"}));
  }
  {
    auto options = parse({"acc", "-Aall", "--build", "--build-system", "cmake",
                          "--build-dir", "cmake-out", "--target", "app", "--config", "Release"});
    assert(options.mode == acc::AgentMode::All);
    assert(options.build_project);
    assert(options.compiler_args.empty());
    const auto command = acc::project_build_command(options);
    assert((command == std::vector<std::string>{"cmake", "--build", "cmake-out",
                                                 "--target", "app", "--config", "Release"}));
  }
  {
    auto options = parse({"acc", "--build", "--build-system", "make", "--build-dir", "out",
                          "--target", "install", "--jobs", "3", "--verbose"});
    const auto command = acc::project_build_command(options);
    assert((command == std::vector<std::string>{"make", "-C", "out", "-j3", "V=1", "install"}));
  }

  {
    auto options = parse({"acc", "--build", "--build-system", "meson", "--build-dir", "out",
                          "--jobs", "2", "--target", "app", "--test"});
    assert(options.run_tests);
    assert((acc::project_build_command(options) ==
            std::vector<std::string>{"meson", "compile", "-C", "out", "--jobs", "2", "app"}));
    assert((acc::project_test_command(options) ==
            std::vector<std::string>{"meson", "test", "-C", "out", "--print-errorlogs"}));
  }
  {
    auto options = parse({"acc", "--build", "--build-system", "bazel", "--jobs", "4",
                          "--config", "opt", "--target", "//app:demo", "--test"});
    assert((acc::project_build_command(options) ==
            std::vector<std::string>{"bazel", "build", "--jobs=4", "--config=opt", "//app:demo"}));
    assert((acc::project_test_command(options) ==
            std::vector<std::string>{"bazel", "test", "--jobs=4", "--config=opt", "//app:demo"}));
  }
  {
    bool test_without_build_rejected = false;
    try { (void)parse({"acc", "--test"}); }
    catch (const std::exception&) { test_without_build_rejected = true; }
    assert(test_without_build_rejected);
  }

  {
    const auto auto_root = std::filesystem::temp_directory_path() / ("acc-auto-detect-" + acc::timestamp_id());
    std::filesystem::create_directories(auto_root);
    acc::write_text_file_atomic(auto_root / "CMakeLists.txt", "project(AutoDetect)\n");
    const auto original_cwd = std::filesystem::current_path();
    std::filesystem::current_path(auto_root);
    auto options = parse({"acc", "--build"});
    assert(options.build_system == "auto");
    assert(acc::resolved_build_system(options) == "cmake");
    assert((acc::project_build_command(options) ==
            std::vector<std::string>{"cmake", "--build", "build"}));
    std::filesystem::current_path(original_cwd);
    std::filesystem::remove_all(auto_root);
  }

  assert(acc::timestamp_id().size() >= 18);
  assert(acc::quote_for_display("a'b") == "'a'\\''b'");
  assert(acc::comments_only_change("int main(){return 0;}\n",
                                   "int main(){return 0;} // explanation\n"));
  assert(!acc::comments_only_change("int main(){return 0;}\n",
                                    "int main(){return 1;} // explanation\n"));
  const auto redacted = acc::redact_sensitive_content("GROQ_API_KEY=gsk_abcdefghijklmnopqrstuvwxyz0123456789");
  assert(redacted.find("gsk_") == std::string::npos);
  assert(redacted.find("[REDACTED]") != std::string::npos);

  const auto temp = std::filesystem::temp_directory_path() / ("acc-unit-" + acc::timestamp_id());
  std::filesystem::create_directories(temp);
  const auto source = temp / "sample.c";
  acc::write_text_file_atomic(source, "int answer(void) { return 1; }\n");
  acc::AgentResult patch;
  patch.summary = "Unit test patch";
  patch.patches.push_back({"sample.c", "int answer(void) { return 2; }\n"});
  const std::vector<std::filesystem::path> allowed_sources{source};
  const auto preview = acc::preview_patches(patch, temp, allowed_sources);
  assert(preview.find("+int answer(void) { return 2; }") != std::string::npos);
  acc::apply_patches(patch, temp, true, "unit-test", allowed_sources);
  assert(acc::read_text_file(source) == "int answer(void) { return 2; }\n");
  acc::rollback_latest(temp, "unit-test");
  assert(acc::read_text_file(source) == "int answer(void) { return 1; }\n");

  bool traversal_rejected = false;
  try {
    acc::AgentResult unsafe;
    unsafe.patches.push_back({"../outside.c", "int bad;\n"});
    acc::apply_patches(unsafe, temp, true, "unsafe-test", allowed_sources);
  } catch (const std::exception&) {
    traversal_rejected = true;
  }
  assert(traversal_rejected);
  assert(acc::read_text_file(source) == "int answer(void) { return 1; }\n");

  const auto unlisted = temp / "unlisted.c";
  acc::write_text_file_atomic(unlisted, "int untouched(void) { return 7; }\n");
  bool unlisted_rejected = false;
  try {
    acc::AgentResult outside_context;
    outside_context.patches.push_back({"unlisted.c", "int untouched(void) { return 0; }\n"});
    acc::apply_patches(outside_context, temp, true, "unlisted-test", allowed_sources);
  } catch (const std::exception&) {
    unlisted_rejected = true;
  }
  assert(unlisted_rejected);
  assert(acc::read_text_file(unlisted) == "int untouched(void) { return 7; }\n");

  const auto database = temp / "compile_commands.json";
  const std::string compile_db =
    "[{\"directory\":\"" + temp.generic_string() + "\","
    "\"arguments\":[\"clang\",\"-DUNIT_CONTEXT=1\",\"-Iinclude\",\"-c\",\"sample.c\"],"
    "\"file\":\"sample.c\"},"
    "{\"directory\":\"" + temp.generic_string() + "\","
    "\"command\":\"clang -DUNIT_COMMAND='two words' -c sample.c\","
    "\"file\":\"sample.c\"}]";
  acc::write_text_file_atomic(database, compile_db);
  const auto original_cwd = std::filesystem::current_path();
  std::filesystem::current_path(temp);
  acc::CliOptions context_options;
  const auto context = acc::collect_project_context(context_options);
  std::filesystem::current_path(original_cwd);
  assert(context.compilation_database.find("UNIT_CONTEXT") != std::string::npos);
  assert(context.compilation_database.find("UNIT_COMMAND") != std::string::npos);
  assert(context.compilation_database.find("two words") != std::string::npos);
  assert(context.compilation_database.find("TU sample.c") != std::string::npos);
  assert(std::find(context.source_files.begin(), context.source_files.end(),
                   std::filesystem::weakly_canonical(source)) != context.source_files.end());

  // .env loading is deliberately limited to GROQ_API_KEY and private, owned regular files.
  const auto env_root = temp / "dotenv-case";
  const auto env_home = env_root / "home";
  std::filesystem::create_directories(env_home);
  const auto env_path = env_root / ".env";
  acc::write_text_file_atomic(env_path, "# local credentials\nexport GROQ_API_KEY=dotenv-unit-token\nOTHER=value\n");
  assert(::chmod(env_path.c_str(), S_IRUSR | S_IWUSR) == 0);
  const auto old_cwd = std::filesystem::current_path();
  const char* old_home_value = std::getenv("HOME");
  const std::string old_home = old_home_value ? old_home_value : "";
  const char* old_key_value = std::getenv("GROQ_API_KEY");
  const std::string old_key = old_key_value ? old_key_value : "";
  const bool had_home = old_home_value != nullptr;
  const bool had_key = old_key_value != nullptr;
  (void)::unsetenv("GROQ_API_KEY");
  assert(::setenv("HOME", env_home.c_str(), 1) == 0);
  std::filesystem::current_path(env_root);
  assert(acc::load_api_key() == "dotenv-unit-token");
  assert(::setenv("GROQ_API_KEY", "process-env-wins", 1) == 0);
  assert(acc::load_api_key() == "process-env-wins");
  (void)::unsetenv("GROQ_API_KEY");
  assert(::chmod(env_path.c_str(), S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH) == 0);
  assert(acc::load_api_key().empty());
  std::filesystem::current_path(old_cwd);
  if (had_home) assert(::setenv("HOME", old_home.c_str(), 1) == 0);
  else (void)::unsetenv("HOME");
  if (had_key) assert(::setenv("GROQ_API_KEY", old_key.c_str(), 1) == 0);
  else (void)::unsetenv("GROQ_API_KEY");

  std::filesystem::remove_all(temp);

  std::cout << "ACC unit tests passed.\n";
}
