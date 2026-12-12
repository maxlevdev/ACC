#include "acc/agent.hpp"
#include "acc/cli.hpp"
#include "acc/project.hpp"
#include "acc/util.hpp"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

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
  acc::apply_patches(patch, temp, true, "unit-test");
  assert(acc::read_text_file(source) == "int answer(void) { return 2; }\n");
  acc::rollback_latest(temp, "unit-test");
  assert(acc::read_text_file(source) == "int answer(void) { return 1; }\n");

  bool traversal_rejected = false;
  try {
    acc::AgentResult unsafe;
    unsafe.patches.push_back({"../outside.c", "int bad;\n"});
    acc::apply_patches(unsafe, temp, true, "unsafe-test");
  } catch (const std::exception&) {
    traversal_rejected = true;
  }
  assert(traversal_rejected);
  assert(acc::read_text_file(source) == "int answer(void) { return 1; }\n");
  std::filesystem::remove_all(temp);

  std::cout << "ACC unit tests passed.\n";
}
