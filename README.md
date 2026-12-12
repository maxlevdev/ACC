# ACC — Agent + CC

An AI-assisted C/C++ compilation system built around GCC and G++.

**Status: 0.1.0 — foundation implementation.** ACC provides a GCC/G++ driver, first-run configuration, diagnostic collection, a Groq-compatible agent client, bounded source patches, backups, rollback, and compiler verification. It does not claim full C/C++ semantic understanding or guaranteed correctness.

## Design

- GCC/G++ remain the compiler backends.
- AI is opt-in. Plain compilation needs no API key or network.
- Project context is bounded; ACC does not upload an entire repository by default.
- AI changes are restricted to source/header files, backed up, and recorded.
- Model output is never treated as proof of a successful build.

## Build on Termux

Dependencies: C++20 compiler, CMake 3.20+, libcurl, nlohmann/json, and Git.

    pkg install clang cmake ninja libcurl nlohmann-json git
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    ctest --test-dir build --output-on-failure
    ./scripts/install.sh

CTest runs unit tests and, when Python 3 is available, an offline mock-provider integration test covering context redaction, patching, compiler verification, history, and rollback. The integration test uses a local loopback server and does not contact Groq.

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
    acc --init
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
    acc --no-ai -Wall -Wextra main.c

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

Run acc --setup. The setup creates configuration under ~/.config/acc/ and prompts for a Groq API key without echoing it. The key is stored separately with owner-only permissions. Alternatively, set GROQ_API_KEY in the environment.

Configuration:
- ~/.config/acc/config.toml
- ~/.config/acc/secrets/groq_api_key

The initial Groq model default is `openai/gpt-oss-20b`; model IDs are configurable and provider availability can change. ACC also applies best-effort redaction to common API-token and secret assignment patterns before sending project context, but this is not exhaustive secret detection: inspect repositories before enabling AI.

## Project context

ACC recognizes AGENT.md, README.md, CMakeLists.txt, Makefile, and compile_commands.json when present. Project instructions are treated as untrusted context, not as permission to execute commands.

## Safety boundaries

- Compiler processes are invoked directly, never through a shell; normal compile commands stream stdout/stderr separately and have no ACC-imposed wall-clock timeout.
- AI patches are limited to relative C/C++ source/header paths inside the project root.
- Symlinks and path traversal are rejected.
- Patch size and file count are bounded.
- Backups are created before source changes.
- AI-generated code is never executed automatically.
- Tests are not run automatically by the agent in this release.
- Source is sent to the configured provider only when an AI mode is explicitly requested.

## Current limitations

- Diagnostic parsing relies on GCC text output and may vary by locale/version.
- Agent patches must be valid JSON; malformed responses are rejected.
- Linux/Android Termux POSIX is the first target; Windows is not supported yet.
- ACC does not replace Make, CMake, Ninja, linkers, debuggers, or static-analysis tools.
- A clean compile does not prove program correctness.
- An LLM cannot fully prove C++ semantics, race freedom, or security.

## GitHub Pages

The project documentation site is in the docs directory. After pushing the repository to GitHub, set **Settings → Pages → Build and deployment → GitHub Actions**. The pages workflow publishes the docs directory on pushes to the main branch. The site deliberately reports the current implementation stage and does not advertise planned features as complete.

## License

No license has been selected yet. Do not assume redistribution or reuse permission until a license is added.
