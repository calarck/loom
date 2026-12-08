# ADR-0003: Editor core for v0.5

- **Status:** Accepted
- **Date:** 2026-12-08
- **Deciders:** Loom IDE contributors
- **Related:** `loom-ide-plan-v2-qt.md` §5.2, requirements ED-017 / ED-018

## Context

The editor must support multi-tab editing, Tree-sitter highlighting, LSP diagnostics,
completion, workspace edits and eventually multi-cursor, folding, inlay hints and very
large files. Three implementations are on the table:

1. `QPlainTextEdit` plus overlays (current).
2. `QScintilla` (GPL-3.0 or commercial; only usable while Loom stays GPL).
3. A custom `EditorView` on `QAbstractScrollArea` and `QTextLayout`.

The plan defines a decision gate at v0.5: switch if typing P95 exceeds 8 ms on a 10k-line
file, or if multi-cursor / inlay hints / diff integration cannot be implemented cleanly.

## Evidence

Benchmark command:

```bash
QT_QPA_PLATFORM=offscreen ./build/dev/loom_editor_bench
```

Result on 2026-12-08 (Qt 6.12.1, GCC 13.4, Ubuntu 22.04, 16-core machine):

```json
{"open10kLinesMs": 25.13, "keyMedianMs": 0.29, "keyP95Ms": 0.54, "keyMaxMs": 1.15, "largeOpenMs": 1906.40, "largeSizeMb": 20.0}
```

The benchmark opens a 10,000-line C++-like document and measures 200 single-character
insertions including event processing. The large-file number opens a 20 MB document in
read-only mode.

The 20 MB result is about 1.9 s, so the plan's 100 MB < 2 s target is **not** met by
`QPlainTextEdit`: loading still creates one text block per line. Large-file mode currently
only disables LSP, syntax highlighting and undo. Meeting the 100 MB target requires a
virtualised read-only viewer (mmap + visible-line rendering), which is tracked as future
work.

## Decision

Keep `QPlainTextEdit` as the primary editor through v1.0.

- `QScintilla` remains the licensed fallback if a blocking capability appears
  (multi-cursor, folding, huge files).
- A custom `EditorView` remains the long-term escape hatch if both fail.
- All editor consumers use `CodeEditor`'s public API (`setDiagnostics`, `showCompletion`,
  `applyTextEdits`, `jumpTo`, `toggleBreakpoint`) so the implementation can be swapped.

## Consequences

- Fastest path to a working IDE; Qt-native input methods, accessibility and high DPI.
- Known limits: multi-cursor, inlay hints, code vision and very large files are not
  solved by `QPlainTextEdit`.
- Re-open this ADR when any of these becomes a v1 requirement, or when P95 exceeds 8 ms
  on the reference benchmark.
- `QScintilla` must not be adopted while the project is Apache-2.0 licensed.

## Re-evaluation triggers

1. Typing P95 > 8 ms on the benchmark.
2. A required feature cannot be implemented cleanly with overlays.
3. 100 MB file mode fails its memory or latency target.
4. A maintainer proposes changing the project license.
