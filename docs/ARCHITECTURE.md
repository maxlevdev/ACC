# ACC Architecture

## Driver contract

ACC is a compiler driver, not a replacement compiler. Its no-agent path passes compiler arguments to GCC/G++ as an argv vector. The driver does not concatenate untrusted arguments into a shell command.

## Execution path

1. CLI parser separates ACC-owned options from compiler arguments.
2. Driver selects GCC or G++ based on executable name and configuration.
3. Agent modes collect compiler diagnostics with an additional syntax-only pass.
4. Project context is bounded to selected project documents and source/header files. Common secret patterns are heuristically redacted before provider submission; the heuristic is not exhaustive.
5. Groq produces a structured JSON proposal.
6. Patch validation checks file type, path containment, symlinks, and size.
7. Backups are written before atomic source replacement.
8. GCC/G++ is invoked again to verify the resulting source.

## Modules

- cli: ACC options and GCC argument pass-through
- process: POSIX fork/exec, separate live stdout/stderr streaming, optional process-group timeout; ordinary compiler invocations have no ACC-imposed timeout
- config: TOML-like configuration and private key handling
- project: source discovery, context bounds, compiler diagnostics
- agent: Groq chat completion, schema parsing, patch validation
- util: filesystem and terminal helpers

## Deliberate constraints

- No model-directed shell or tool execution.
- No automatic execution of generated test programs.
- Existing source files only; no patch-created paths in 0.1.0.
- At most 16 patches, each at most 1 MiB.
- Source/header extensions only.
- Agent context has fixed size bounds.
