#pragma once
#include <filesystem>
#include <string>
#include <string_view>
namespace acc {
std::string trim(std::string value);
std::string timestamp_id();
std::filesystem::path user_config_dir();
std::filesystem::path project_root();
bool is_terminal_stdin();
std::string read_text_file(const std::filesystem::path& path, std::size_t max_bytes = 1'000'000);
void write_text_file_atomic(const std::filesystem::path& path, std::string_view content);
void set_private_permissions(const std::filesystem::path& path);
std::string quote_for_display(std::string_view value);
std::string basename_of(std::string_view path);
std::string sha256_hex(std::string_view value);
}
