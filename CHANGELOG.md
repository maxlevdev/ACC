# Changelog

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
