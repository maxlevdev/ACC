# CLI Reference — 0.1.0

## Driver aliases

- acc selects GCC.
- a++ selects G++.

ACC-owned options are consumed by ACC. Other arguments are forwarded. In particular, GCC's -v is passed through; use --verbose for ACC pipeline output.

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
