# Changelog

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
