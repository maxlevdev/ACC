# ACC — Agent + CC

An AI-assisted C/C++ compilation system built around GCC and G++.

**Status: 0.4.0 — conflict-safe recovery and bounded process execution.** ACC provides GCC/G++-compatible drivers, CMake/Ninja/Make/Meson/Bazel orchestration, automatic build-system detection, compilation-database context, private `.env` key loading, a live Groq API probe, bounded source patches, SHA-256-verified rollback, process-group timeouts, bounded log capture, and optional project-test verification. It does not claim full C/C++ semantic understanding or guaranteed correctness.

## Design

- GCC/G++ remain the compiler backends.
- AI is opt-in. Plain compilation needs no API key or network.
- Project context is bounded; ACC does not upload an entire repository by default.
- AI changes are restricted to source/header files, backed up, and recorded.
- Model output is never treated as proof of a successful build.

## Build on Termux

Dependencies: C++20 compiler, CMake 3.20+, libcurl, OpenSSL Crypto, nlohmann/json, and Git.

    pkg install clang cmake ninja libcurl openssl nlohmann-json git
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    cmake --build build
    ctest --test-dir build --output-on-failure
    ./scripts/install.sh

CTest runs unit tests plus offline mock-provider integrations for single-file and full CMake project repair. Unit tests cover private `.env` parsing, build/test command generation for Meson and Bazel, SHA-256 manifests, rollback conflict rejection/force behavior, timeout cleanup, output capture limits, context redaction, compilation-database parsing, strict JSON Schema requests, patch previews, compiler verification, history, and usage accounting. The mock-provider tests use local loopback servers and do not contact Groq.

The install script runs the test suite and refuses to overwrite an existing acc or a++ command. For a deliberate upgrade, use `ACC_FORCE_INSTALL=1 ./scripts/install.sh`; the old command paths are renamed with a timestamped `.backup.*` suffix first.

On the Termux environment used to validate ACC 0.1.0, the gcc and g++ command names reported Clang 21.1.8. ACC forwards arguments to the configured commands; it does not claim this specific Termux toolchain is the GNU GCC implementation.

## Usage

    acc -Wall -Wextra -O2 -o main main.c
    a++ -std=c++20 -Wall -Wextra -O2 -o app main.cpp
    acc -c source.c -o source.o
    acc -E source.c
    acc -S source.c

    acc --setup
    acc --doctor
    acc --check-api
    acc --init
    acc --build --build-system auto --build-dir build --target app --jobs 4
    acc --build --test --build-system auto --build-dir build --jobs 4
    acc --build --timeout 900 --build-system auto --build-dir build
    acc -Aall --build --test --build-system auto --build-dir build --target app --jobs 4
    acc -Aall -o main main.c
    acc -A.bak -o main main.c
    acc -Acmt source.c
    acc -Afix -o main main.c
    acc -Areview source.c
    acc -Aexplain source.c
    acc -Arefactor -pmt "Reduce unnecessary copying" source.cpp
    acc -pmt "Add bounds checking and explain the change" source.cpp
    acc --dry-run -Aall source.c
    acc --diff
    acc --history
    acc --show-usage
    acc --rollback
    acc --rollback session-id
    acc --rollback session-id --rollback-force  # intentional overwrite after conflict review
    acc --no-ai -Wall -Wextra main.c

## Project build mode

ACC can run a complete project build directly or use that build as the agent's diagnostic and verification loop:

    acc --build --build-system auto --build-dir build --target app --jobs 4
    acc --build --test --build-system auto --build-dir build --jobs 4
    acc --build --timeout 900 --build-system auto --build-dir build
    acc -Aall --build --test --build-system auto --build-dir build --target app --jobs 4
    acc -Areview --build --build-system ninja --build-dir out
    acc -Afix --build --build-system make --build-dir build --target app

Supported build systems are CMake, Ninja, Make, Meson, and Bazel. `--build-system auto` detects a project marker or configured build directory; an explicit build-system selection remains available. The build and test commands are launched as argv vectors, not through a shell. `--test` runs the project test target only after a successful build; it is opt-in because project test targets execute project-controlled code. --config is forwarded for CMake multi-configuration builds. The compilation database is auto-detected in the project root or selected build directory; pass --database PATH to select another file. CMake can generate it with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON.

For AI edits, ACC loads at most 12 relevant translation units from the compilation database. Patches are accepted only for existing source/header files included in the context sent to the model. Every applied patch is followed by the same full project build command.

## Supported agent modes

| Mode | Behavior |
|---|---|
| -Aall | Diagnose, inspect context, repair, and rebuild |
| -A.bak | Repair workflow with explicit backup-first policy |
| -Afix | Focus on compiler diagnostics |
| -Acmt | Review and add comments only; code-token preservation is checked |
| -Areview | Read-only code review |
| -Aexplain | Explain diagnostics and relevant code |
| -Arefactor | Prompt-guided refactoring |
| -Aopt | Prompt-guided optimization |
| -Asec | Security-oriented review |
| -Atest | Propose tests; generated tests are not executed automatically |
| -Adoc | Documentation suggestions |
| -pmt TEXT | Prompt-driven task mode; applies a bounded patch and verifies compilation |

ACC-specific options are parsed before forwarding remaining arguments. GCC/G++ options not owned by ACC are passed through. Compatibility still needs testing against specific compiler versions and build systems.

## First-run setup

Run acc --setup. The setup creates configuration under ~/.config/acc/ and prompts for a Groq API key without echoing it. The key is stored separately with owner-only permissions. Alternatively, set GROQ_API_KEY in the process environment or place it in a project-root `.env` file with mode 600. ACC reads only the GROQ_API_KEY assignment from `.env`; it never evaluates shell syntax. Process environment takes priority over `.env`, which takes priority over the user secret file. `acc --check-api` makes a small live request using the configured model and validates the structured response path.

Configuration:
- ~/.config/acc/config.toml
- ~/.config/acc/secrets/groq_api_key

The initial Groq model default is `openai/gpt-oss-20b`; model IDs are configurable and provider availability can change. ACC also applies best-effort redaction to common API-token and secret assignment patterns before sending project context, but this is not exhaustive secret detection: inspect repositories before enabling AI.

## Project context

ACC recognizes AGENT.md, README.md, CMakeLists.txt, Makefile, and compile_commands.json when present. Project instructions are treated as untrusted context, not as permission to execute commands.

## Safety boundaries

- Compiler processes are invoked directly, never through a shell; normal compile commands stream stdout/stderr separately. They have no time limit unless `--timeout` is supplied.
- AI patches are limited to relative C/C++ source/header paths inside the project root and to files explicitly included in the model context.
- Symlinks and path traversal are rejected.
- Patch size and file count are bounded. Proposed diffs are previewed before dry-run completion or interactive approval.
- Backups are created before source changes. Each new manifest stores SHA-256 fingerprints of the pre-patch and post-patch contents. Normal rollback verifies every target before restoring any file and refuses to overwrite files changed since the ACC patch.
- `--rollback-force` is an explicit override for changed files or legacy backups that predate integrity metadata. Review those files first. The hash check detects drift; it is not a digital signature or protection against a malicious local user changing both a backup and its manifest.
- Process output is streamed live and captured separately with a 2 MiB per-stream tail cap. This bounds diagnostic memory use; truncation is reported. An explicit `--timeout` terminates the spawned process group after a grace period. AI-mode syntax diagnostics use the same explicit timeout, or a 120-second safety limit when none is supplied.
- AI-generated code is never executed automatically.
- Tests run only when the user explicitly supplies `--test`; ACC does not infer whether a project test target is safe or meaningful.
- Source is sent to the configured provider only when an AI mode is explicitly requested.

## Current limitations

- Diagnostic parsing relies on compiler text output and may vary by compiler and locale. Project builds provide full build-system output; compilation database entries provide compiler flags and translation-unit context.
- Agent patches must be valid JSON; malformed responses are rejected.
- Linux/Android Termux POSIX is the first target; Windows is not supported yet. Build orchestration supports CMake, Ninja, Make, Meson, and Bazel; auto-detection is based on common project markers and may require an explicit `--build-system` in unusual monorepos.
- ACC does not replace Make, CMake, Ninja, linkers, debuggers, or static-analysis tools.
- A clean compile does not prove program correctness.
- An LLM cannot fully prove C++ semantics, race freedom, or security.

## GitHub Pages

The project documentation site is in the docs directory. After pushing the repository to GitHub, set **Settings → Pages → Build and deployment → GitHub Actions**. The pages workflow publishes the docs directory on pushes to the main branch. The site deliberately reports the current implementation stage and does not advertise planned features as complete.

## License

No license has been selected yet. Do not assume redistribution or reuse permission until a license is added.
