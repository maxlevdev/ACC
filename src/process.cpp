#include "acc/process.hpp"
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace acc {
ProcessResult run_process(const std::vector<std::string>& argv, std::chrono::seconds timeout, bool stream_output) {
  ProcessResult result;
  if (argv.empty() || argv.front().empty()) {
    result.exit_code = 127;
    result.error = "Empty process command";
    return result;
  }

  int out_pipe[2]{-1, -1};
  int err_pipe[2]{-1, -1};
  if (::pipe(out_pipe) != 0 || ::pipe(err_pipe) != 0) {
    const int saved = errno;
    if (out_pipe[0] >= 0) { ::close(out_pipe[0]); ::close(out_pipe[1]); }
    if (err_pipe[0] >= 0) { ::close(err_pipe[0]); ::close(err_pipe[1]); }
    result.exit_code = 127;
    result.error = std::string("pipe failed: ") + std::strerror(saved);
    return result;
  }

  const pid_t pid = ::fork();
  if (pid < 0) {
    const int saved = errno;
    ::close(out_pipe[0]); ::close(out_pipe[1]);
    ::close(err_pipe[0]); ::close(err_pipe[1]);
    result.exit_code = 127;
    result.error = std::string("fork failed: ") + std::strerror(saved);
    return result;
  }

  if (pid == 0) {
    (void)::setpgid(0, 0);
    ::close(out_pipe[0]);
    ::close(err_pipe[0]);
    if (::dup2(out_pipe[1], STDOUT_FILENO) < 0 ||
        ::dup2(err_pipe[1], STDERR_FILENO) < 0) _exit(126);
    ::close(out_pipe[1]);
    ::close(err_pipe[1]);
    std::vector<char*> args;
    args.reserve(argv.size() + 1);
    for (const auto& item : argv) args.push_back(const_cast<char*>(item.c_str()));
    args.push_back(nullptr);
    ::execvp(args[0], args.data());
    const std::string message = std::string("exec failed: ") + std::strerror(errno) + "\n";
    (void)::write(STDERR_FILENO, message.data(), message.size());
    _exit(127);
  }

  (void)::setpgid(pid, pid);
  ::close(out_pipe[1]);
  ::close(err_pipe[1]);
  for (const int fd : {out_pipe[0], err_pipe[0]}) {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) (void)::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
  }

  const bool has_timeout = timeout.count() > 0;
  const auto deadline = has_timeout
      ? std::chrono::steady_clock::now() + timeout
      : std::chrono::steady_clock::time_point::max();
  bool child_done = false;
  bool out_done = false;
  bool err_done = false;
  int status = 0;
  char buffer[8192];

  auto drain = [&](int fd, std::string& destination, bool& done, int output_fd) {
    while (!done) {
      const ssize_t n = ::read(fd, buffer, sizeof(buffer));
      if (n > 0) {
        destination.append(buffer, static_cast<std::size_t>(n));
        if (stream_output) {
          ssize_t offset = 0;
          while (offset < n) {
            const ssize_t written = ::write(output_fd, buffer + offset, static_cast<std::size_t>(n - offset));
            if (written > 0) offset += written;
            else if (written < 0 && errno == EINTR) continue;
            else break;
          }
        }
      }
      else if (n == 0) done = true;
      else if (errno == EINTR) continue;
      else if (errno == EAGAIN || errno == EWOULDBLOCK) break;
      else done = true;
    }
  };

  while (!child_done || !out_done || !err_done) {
    pollfd fds[2] = {
      {out_pipe[0], static_cast<short>(POLLIN | POLLHUP), 0},
      {err_pipe[0], static_cast<short>(POLLIN | POLLHUP), 0}
    };
    (void)::poll(fds, 2, 100);
    if ((fds[0].revents & (POLLIN | POLLHUP | POLLERR)) != 0) drain(out_pipe[0], result.output, out_done, STDOUT_FILENO);
    if ((fds[1].revents & (POLLIN | POLLHUP | POLLERR)) != 0) drain(err_pipe[0], result.error, err_done, STDERR_FILENO);

    if (!child_done) {
      const pid_t waited = ::waitpid(pid, &status, WNOHANG);
      if (waited == pid) child_done = true;
    }
    if (!child_done && has_timeout && std::chrono::steady_clock::now() >= deadline) {
      result.timed_out = true;
      (void)::kill(-pid, SIGTERM);
      for (int i = 0; i < 10; ++i) {
        if (::waitpid(pid, &status, WNOHANG) == pid) { child_done = true; break; }
        ::usleep(100'000);
      }
      if (!child_done) {
        (void)::kill(-pid, SIGKILL);
        (void)::waitpid(pid, &status, 0);
        child_done = true;
      }
    }
    if (child_done) {
      drain(out_pipe[0], result.output, out_done, STDOUT_FILENO);
      drain(err_pipe[0], result.error, err_done, STDERR_FILENO);
    }
  }

  ::close(out_pipe[0]);
  ::close(err_pipe[0]);
  if (result.timed_out) result.exit_code = 124;
  else if (WIFEXITED(status)) result.exit_code = WEXITSTATUS(status);
  else if (WIFSIGNALED(status)) result.exit_code = 128 + WTERMSIG(status);
  else result.exit_code = 1;
  return result;
}

std::string find_executable(const std::string& name) {
  if (name.find('/') != std::string::npos) return ::access(name.c_str(), X_OK) == 0 ? name : std::string{};
  const char* path_env = std::getenv("PATH");
  if (path_env == nullptr) return {};
  std::string paths(path_env);
  std::size_t start = 0;
  while (start <= paths.size()) {
    const auto end = paths.find(':', start);
    const auto part = paths.substr(start, end == std::string::npos ? std::string::npos : end - start);
    const auto candidate = std::filesystem::path(part.empty() ? "." : part) / name;
    if (::access(candidate.c_str(), X_OK) == 0) return candidate.string();
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return {};
}
}
