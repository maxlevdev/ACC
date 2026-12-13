#include "acc/util.hpp"
#include <openssl/evp.h>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

namespace acc {
std::string trim(std::string value) {
  const auto first = value.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return {};
  const auto last = value.find_last_not_of(" \t\r\n");
  return value.substr(first, last - first + 1);
}
std::string timestamp_id() {
  const auto now = std::chrono::system_clock::now();
  const auto time = std::chrono::system_clock::to_time_t(now);
  std::tm tm{};
  localtime_r(&time, &tm);
  std::ostringstream out;
  out << std::put_time(&tm, "%Y%m%d-%H%M%S");
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
  out << '-' << std::setw(3) << std::setfill('0') << ms;
  return out.str();
}
std::filesystem::path user_config_dir() {
  const char* home = std::getenv("HOME");
  if (home == nullptr || *home == '\0') throw std::runtime_error("HOME is not set");
  return std::filesystem::path(home) / ".config" / "acc";
}
std::filesystem::path project_root() {
  return std::filesystem::current_path();
}
bool is_terminal_stdin() { return ::isatty(STDIN_FILENO) == 1; }
std::string read_text_file(const std::filesystem::path& path, std::size_t max_bytes) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  std::string data;
  data.resize(max_bytes + 1);
  in.read(data.data(), static_cast<std::streamsize>(data.size()));
  data.resize(static_cast<std::size_t>(in.gcount()));
  if (data.size() > max_bytes) data.resize(max_bytes);
  return data;
}
void set_private_permissions(const std::filesystem::path& path) {
  if (::chmod(path.c_str(), S_IRUSR | S_IWUSR) != 0)
    throw std::runtime_error("Could not restrict permissions for " + path.string());
}
void write_text_file_atomic(const std::filesystem::path& path, std::string_view content) {
  std::filesystem::create_directories(path.parent_path());
  const auto temp = path.string() + ".tmp." + timestamp_id();
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("Cannot write " + temp);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out) throw std::runtime_error("Failed writing " + temp);
  }
  std::filesystem::rename(temp, path);
}
std::string quote_for_display(std::string_view value) {
  std::string out = "'";
  for (char c : value) {
    if (c == '\'') out += "'\\''";
    else out += c;
  }
  out += "'";
  return out;
}
std::string basename_of(std::string_view path) {
  return std::filesystem::path(path).filename().string();
}
std::string sha256_hex(std::string_view value) {
  unsigned char digest[EVP_MAX_MD_SIZE]{};
  unsigned int digest_length = 0;
  if (EVP_Digest(value.empty() ? "" : value.data(), value.size(), digest, &digest_length, EVP_sha256(), nullptr) != 1)
    throw std::runtime_error("OpenSSL could not calculate SHA-256");
  std::ostringstream out;
  out << std::hex << std::setfill('0');
  for (unsigned int i = 0; i < digest_length; ++i)
    out << std::setw(2) << static_cast<unsigned int>(digest[i]);
  return out.str();
}
}
