# CLI Reference — 0.2.0

## Driver aliases

- acc selects GCC.
- a++ selects G++.

ACC-owned options are consumed by ACC. Other arguments are forwarded. In particular, GCC's -v is passed through; use --verbose for ACC pipeline output. --build runs a complete project build; combine it with an agent mode to repair and verify a full project.

## Project build options

- --build: run a project build; with an agent mode, build output drives the repair loop
- --build-system cmake|ninja|make: select build tool (default cmake)
- --build-dir DIR: build directory (default build)
- --target NAME: optional build target
- --config Debug|Release: CMake configuration
- --jobs N: parallel jobs
- --database PATH: explicit compile_commands.json; otherwise ACC checks the root and build directory

Example:

    cmake -S . -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    acc -Aall --build --build-system cmake --build-dir build --target app --jobs 4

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
- -Atest: test proposals only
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
- --rollback [ID]: restore a backup
- --no-ai / --offline: compiler-only mode
- --setup: configure API key
- --init: create project metadata
- --doctor: toolchain check
- --stats: local history statistics
- --report: latest ACC report
- --show-usage: aggregate recorded prompt/completion token counts by model
