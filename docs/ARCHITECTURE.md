# ACC Architecture

## Driver contract

ACC is a compiler driver, not a replacement compiler. Its no-agent path passes compiler arguments to GCC/G++ as an argv vector. The driver does not concatenate untrusted arguments into a shell command.

## Execution path

1. CLI parser separates ACC-owned options from compiler arguments.
2. Driver selects GCC or G++ based on executable name and configuration.
3. Agent modes either collect compiler diagnostics with a syntax-only pass or execute a full CMake/Ninja/Make project build.
4. API credentials resolve in order: process `GROQ_API_KEY`, an owned mode-600 project `.env` assignment, then the private user secret file. `.env` is parsed as data, never sourced by a shell. Project context is bounded to selected project documents and source/header files. When present, compile_commands.json contributes translation-unit paths and compile flags. Common secret patterns are heuristically redacted before provider submission; the heuristic is not exhaustive.
5. Groq produces a structured JSON proposal; the default GPT-OSS model uses strict JSON Schema output.
6. ACC previews the diff and checks the target against the exact source-file allow-list included in model context.
7. Backups are written before atomic source replacement.
8. ACC reruns either the original compiler command or the same complete project build to verify the result.

## Modules

- cli: ACC options and GCC argument pass-through
- process: POSIX fork/exec, separate live stdout/stderr streaming, optional process-group timeout; the last 2 MiB of each stream are captured while live output continues streaming; commands remain unlimited unless `--timeout` is supplied, and AI syntax diagnostics default to 120 seconds
- config: TOML-like configuration and private key handling
- project: source discovery, compile_commands.json parsing, CMake/Ninja/Make/Meson/Bazel command construction and auto-detection, explicit test-suite execution, context bounds, compiler diagnostics
- agent: Groq chat completion, schema parsing, patch validation
- util: filesystem and terminal helpers

## Project validation

`--test` is an explicit opt-in. ACC runs the build first and then the selected build system’s conventional test command (CTest, Ninja `test`, Make `test`, Meson test, or Bazel test). In AI build mode, test failures are fed back as diagnostics and the same build-plus-test validation is repeated after a proposed source patch. Test execution is project-controlled code and is never silently enabled.

## Deliberate constraints

- No model-directed shell or tool execution.
- No automatic execution of generated test programs.
- Existing source files only; no patch-created paths.
- At most 16 patches, each at most 1 MiB.
- Source/header extensions only.
- Agent context has fixed size bounds.
