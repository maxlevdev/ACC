# Contributing to ACC

## Before changing code

1. Read AGENT.md and docs/ARCHITECTURE.md.
2. Keep GCC/G++ argument pass-through unchanged unless a compatibility test covers the change.
3. Never route compiler arguments through a shell.
4. Keep API keys and personal credentials out of source, logs, tests, and commits.
5. Restrict model-proposed file changes to validated project source/header paths.

## Development

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
    cmake --build build
    ctest --test-dir build --output-on-failure

For a release-style test:

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    ctest --test-dir build --output-on-failure

## Pull request expectations

- Explain behavior and compatibility impact.
- Add tests for parsing, process execution, path validation, or patch behavior as applicable.
- Include exact build/test commands and results.
- Update CLI and security documentation when behavior changes.
- Do not claim semantic correctness based on compilation alone.
