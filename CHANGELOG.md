# Changelog

## 0.4.0 — Conflict-safe recovery and bounded execution

- Added SHA-256 pre/post-content fingerprints to new backup manifests.
- Changed rollback to preflight every file and reject changed targets before restoring any file; `--rollback-force` provides an explicit override for reviewed conflicts and legacy backups.
- Added per-process `--timeout` (1–86400 seconds) for compiler, project build, and test subprocesses, including process-group termination when descendants retain output pipes.
- Bounded captured stdout/stderr to 2 MiB per stream while preserving live terminal streaming; truncation is reported.
- Added regression tests for rollback conflicts, forced rollback, SHA-256, timeout cleanup, and output capture bounds.
- Added OpenSSL Crypto as the SHA-256 implementation dependency.

## 0.3.0 — Project validation and provider reliability

- Added secure `.env` loading for `GROQ_API_KEY`: only the named variable is parsed, only from a regular file owned by the current user with owner-only permissions; no shell evaluation is used.
- Added `--check-api`, a live provider probe that exercises the configured model and the same strict structured-response parser used for agent tasks, with usage accounting.
- Added automatic build-system detection and Meson/Bazel command support alongside CMake, Ninja, and Make.
- Added explicit `--test` project validation after a successful build for CTest, Ninja, Make, Meson, and Bazel.
- Integrated project test failures into the AI repair loop so a proposed patch is checked by the same build-and-test sequence.
- Added unit coverage for dotenv precedence/permissions and Meson/Bazel build/test command generation.


## 0.2.0 — Project-aware build workflow

- Added full project build execution through CMake, Ninja, and Make.
- Added build directory, target, configuration, parallel-job, and compilation-database CLI options.
- Added automatic discovery and bounded parsing of compile_commands.json, preferring arguments arrays and using a non-expanding lexer for command strings.
- Added compilation flags and translation-unit metadata to bounded AI project context.
- Added full project build diagnostics and same-command verification after proposed changes.
- Added strict JSON Schema output and medium reasoning effort for supported GPT-OSS models; other configured models retain JSON Object mode.
- Added source-context allow-list enforcement so a model cannot patch a file it was not given.
- Added local diff previews before dry-run completion or interactive approval.
- Added CMake build-mode end-to-end integration coverage, including repair, build, execution, usage accounting, and rollback.

## 0.1.0 — Foundation

- Added GCC/G++-compatible driver entry points: acc and a++.
- Added ACC CLI modes for autonomous repair, fix, backup-first repair, comment-only review, read-only review/explanation, refactor, optimize, security review, test proposals, and documentation proposals.
- Added first-run user configuration and private Groq API key storage.
- Added Groq chat-completions integration through libcurl.
- Added bounded project-context collection.
- Added structured JSON agent responses and source patch validation.
- Added source backups, history, diff output, and rollback.
- Added compiler verification after source changes.
- Added heuristic secret redaction and provider token-usage accounting.
- Added live stdout/stderr forwarding; ordinary compiler runs have no ACC-imposed wall-clock timeout.
- Added Termux build, unit and mock-agent integration tests, CI, and GitHub Pages documentation site.
