# Third-party sources

All vendored code is unmodified except where noted. Keep this file in sync when updating.

| Directory | Version | License | Source |
|---|---|---|---|
| `tree-sitter/` | 0.25.2 | MIT | PyPI sdist `tree-sitter==0.25.2` |
| `tree-sitter-cpp/` | 0.23.4 | MIT | PyPI sdist `tree-sitter-cpp==0.23.4` |
| `tree-sitter-python/` | 0.25.0 | MIT | npm `tree-sitter-python@0.25.0` (the PyPI sdist omits `scanner.c`) |
| `tree-sitter-javascript/` | 0.25.0 | MIT | PyPI sdist `tree-sitter-javascript==0.25.0` |
| `tree-sitter-java/` | 0.23.5 | MIT | GitHub tarball `tree-sitter-java` v0.23.5 |
| `tree-sitter-grammars/include/` | ABI headers | MIT | `tree-sitter-python` 0.25.0 |

## C++ grammar compatibility header

`tree-sitter-cpp/include/tree_sitter/parser.h` is a copy of the ABI-15 grammar
header with two compatibility changes:

1. `abi_version` is named `version` again (same offset and type).
2. `typedef TSMapSlice TSFieldMapSlice;` restores the old type name.

The C++ grammar is ABI 14 and its generated `parser.c` uses the old names. The
struct layout is otherwise the current one, so the older grammar can be linked
against the current Tree-sitter runtime. No generated parser code is modified.

`tree-sitter-java/include/tree_sitter/parser.h` is the same compatibility header,
because the Java grammar is also ABI 14.

## Highlight queries

`resources/syntax/{python,javascript,java}/highlights.scm` come from the matching
grammar packages. `resources/syntax/cpp/highlights.scm` is written for Loom and
is licensed with the project (GPL-3.0-or-later).

## Updating

1. Download the sdist/tarball for the new version.
2. Replace `src/`, `queries/` and `LICENSE` in the matching directory.
3. Re-apply the C++ compatibility header if the grammar still targets ABI 14.
4. Rebuild and run `--syntax-smoke` plus `ctest`.
