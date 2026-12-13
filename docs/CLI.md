# CLI Reference — 0.4.0

## Driver aliases

- acc selects GCC.
- a++ selects G++.

ACC-owned options are consumed by ACC. Other arguments are forwarded. In particular, GCC's -v is passed through; use --verbose for ACC pipeline output. --build runs a complete project build; combine it with an agent mode to repair and verify a full project.

## Project build options

- --build: run a project build; with an agent mode, build output drives the repair loop
- --build-system auto|cmake|ninja|make|meson|bazel: select or detect the build tool (default auto)
- --build-dir DIR: build directory (default build)
- --target NAME: optional build target
- --config Debug|Release: CMake configuration
- --jobs N: parallel jobs
- --timeout SECONDS: optional per-process timeout (1–86400 seconds); default is unlimited
- --database PATH: explicit compile_commands.json; otherwise ACC checks the root and build directory
- --test: run the project test suite after a successful build; requires --build

Example:

    cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    acc -Aall --build --test --build-system auto --build-dir build --target app --jobs 4

## Agent modes

- -Aall: autonomous diagnostic and repair workflow
- -A.bak: repair with explicit backup-first behavior
- -Afix: diagnostic-focused patching
- -Acmt: comment-only source changes with token-preservation check
- -Areview: read-only review
- -Aexplain: read-only explanation
- -Arefactor: prompt-guided refactoring
- -Aopt: prompt-guided optimization
- -Asec: read-only security review
- -Atest: propose test cases; use --build --test to run the project’s existing test suite
- -Adoc: documentation proposals only

## Common options

- -pmt TEXT: user task; when used without another -A mode it activates prompt-driven patching and verification
- --focus FILE: focused source file
- --scope function|file|project: task scope
- --model NAME: provider model ID
- --dry-run: report proposals without modifying files
- --interactive: ask before applying
- --backup / --no-backup: backup policy
- --diff: latest patch diff
- --history: change history
- --rollback [ID]: restore a backup after SHA-256 conflict checks
- --rollback-force: explicitly override changed-file or legacy-backup conflicts
- --no-ai / --offline: compiler-only mode
- --setup: configure API key
- --init: create project metadata
- --doctor: toolchain check
- --check-api: live Groq API and structured-response probe
- --stats: local history statistics
- --report: latest ACC report
- --show-usage: aggregate recorded prompt/completion token counts by model

New backups store pre/post-patch SHA-256 fingerprints. Rollback checks all files before restoring any of them and refuses to overwrite files changed since the ACC patch. `--rollback-force` is only for cases where the conflict has been reviewed. It is an integrity check for accidental drift, not a signature against a malicious local user.

Process output is streamed live and captured as the last 2 MiB per stream. `--timeout` terminates the process group if the requested time is exceeded; without it, ordinary process execution is unlimited. AI-mode syntax diagnostics use a 120-second safety limit by default.

Project `.env` files are parsed as data, not sourced. ACC accepts only `GROQ_API_KEY` from a regular file owned by the current user with owner-only permissions (for example `chmod 600 .env`). Process environment variables take precedence over the project file, which takes precedence over the private user secret file.

Project .env files are parsed as data, not sourced. ACC accepts only GROQ_API_KEY from a regular file owned by the current user with owner-only permissions (for example chmod 600 .env). Process environment variables take precedence over the project file, which takes precedence over the private user secret file.
