# Security Model

ACC is allowed to read selected project files and, when an explicit AI mode is used, submit bounded context to the configured AI provider.

## Protected assets

- Groq API key
- User source files and uncommitted changes
- Files outside the current project root
- Build and configuration scripts

## Controls in 0.4.0

- Secret stored separately under the user configuration directory with owner-only permissions.
- Process environment `GROQ_API_KEY` takes precedence; otherwise ACC reads only the `GROQ_API_KEY` assignment from an owned regular `.env` with no group/other permissions, then falls back to the private user secret file. The file is parsed as data; shell expansions and commands are never evaluated. The key is never printed.
- Compiler arguments are passed through execvp, not a shell.
- Model output is parsed as JSON and rejected on schema errors.
- Patches are limited to existing C/C++ source/header files under the project root and to the exact source-file allow-list sent in the request.
- Absolute paths, parent traversal, symlink targets, non-source files, oversized files, excessive patch counts, and files outside the request's source allow-list are rejected.
- Proposed changes are rendered as a local diff preview before dry-run completion or interactive approval.
- Source backups are created before patch application by default; -A.bak forces this policy even if the user configuration disables default backups.
- New backup manifests store SHA-256 fingerprints for pre-patch and post-patch files. Rollback preflights every file and refuses to overwrite a file whose current contents differ from the recorded post-patch state.
- `--rollback-force` can override drift checks or restore older backups without fingerprint metadata; it must be used only after reviewing the conflict. File restores are preflighted as a set and attempted transactionally, with best-effort recovery if a write fails.
- Before sending context, ACC applies heuristic redaction to common Groq/OpenAI/GitHub/AWS token shapes, bearer tokens, and key-like assignments. This is best-effort only and cannot detect every secret format.
- File replacement uses a temporary file and rename.
- Model-proposed shell commands are never executed.
- AI-generated source is never executed automatically. Existing project test targets run only after explicit `--test`; those targets are project-controlled code.

## User responsibilities

Review project content before sending it to an AI provider. Do not use AI modes on repositories containing secrets or source that must not leave the device. Test any applied changes. A successful compile does not prove correctness.

## Known gaps

ACC does not sandbox user-requested compiler execution or cryptographically sign backups. SHA-256 fingerprints detect accidental or ordinary local edits, but a malicious local user able to alter both manifest and backup can forge the expected state. `--rollback-force` deliberately bypasses drift checks. Optional timeouts terminate the spawned process group, but this is not a security sandbox. Captured stdout/stderr is limited to the last 2 MiB per stream while live terminal output remains streamed. Diagnostic parsing is not a complete parser for every GCC diagnostic format. Do not treat ACC as a security boundary against hostile native source code.
