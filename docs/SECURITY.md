# Security Model

ACC is allowed to read selected project files and, when an explicit AI mode is used, submit bounded context to the configured AI provider.

## Protected assets

- Groq API key
- User source files and uncommitted changes
- Files outside the current project root
- Build and configuration scripts

## Controls in 0.2.0

- Secret stored separately under the user configuration directory with owner-only permissions.
- Environment variable GROQ_API_KEY takes precedence and is never printed.
- Compiler arguments are passed through execvp, not a shell.
- Model output is parsed as JSON and rejected on schema errors.
- Patches are limited to existing C/C++ source/header files under the project root and to the exact source-file allow-list sent in the request.
- Absolute paths, parent traversal, symlink targets, non-source files, oversized files, excessive patch counts, and files outside the request's source allow-list are rejected.
- Proposed changes are rendered as a local diff preview before dry-run completion or interactive approval.
- Source backups are created before patch application by default; -A.bak forces this policy even if the user configuration disables default backups.
- Before sending context, ACC applies heuristic redaction to common Groq/OpenAI/GitHub/AWS token shapes, bearer tokens, and key-like assignments. This is best-effort only and cannot detect every secret format.
- File replacement uses a temporary file and rename.
- Model-proposed shell commands are never executed.
- Generated code/tests are never run automatically.

## User responsibilities

Review project content before sending it to an AI provider. Do not use AI modes on repositories containing secrets or source that must not leave the device. Test any applied changes. A successful compile does not prove correctness.

## Known gaps

The initial release does not sandbox user-requested compiler execution or cryptographically sign backups. Timeouts terminate the spawned process group, but this is not a security sandbox. Diagnostic parsing is not a complete parser for every GCC diagnostic format. Do not treat ACC as a security boundary against hostile native source code.
