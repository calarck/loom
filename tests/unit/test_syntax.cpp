// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/SyntaxLanguage.h"
#include "editor/TreeSitterHighlighter.h"

#include <catch2/catch_test_macros.hpp>

using namespace loom;

namespace {

int spanCount(const QVector<QVector<SyntaxSpan>>& lines)
{
    int count = 0;
    for (const auto& line : lines) {
        count += line.size();
    }
    return count;
}

bool hasKind(const QVector<QVector<SyntaxSpan>>& lines, TokenKind kind)
{
    for (const auto& line : lines) {
        for (const SyntaxSpan& span : line) {
            if (span.kind == kind) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

TEST_CASE("each bundled grammar produces highlight spans")
{
    const QHash<QString, QString> samples{
        {QStringLiteral("cpp"), QStringLiteral("#include <vector>\nclass Foo {\npublic:\n    int value = 42;\n};\n")},
        {QStringLiteral("python"),
         QStringLiteral("def greet(name: str) -> str:\n    # comment\n    return f\"hello {name}\"\n")},
        {QStringLiteral("javascript"),
         QStringLiteral("export function add(a, b) {\n  // comment\n  return a + b;\n}\n")},
        {QStringLiteral("java"),
         QStringLiteral("package demo;\n\n// comment\npublic class Greeter {\n    private String name = \"x\";\n"
                        "    public String greet() { return name; }\n}\n")},
    };

    for (auto it = samples.cbegin(); it != samples.cend(); ++it) {
        SyntaxLanguage* language = SyntaxRegistry::instance().languageById(it.key());
        REQUIRE(language != nullptr);

        const auto spans = TreeSitterHighlighter::computeSpans(language, it.value());
        REQUIRE(spanCount(spans) > 0);
        REQUIRE(hasKind(spans, TokenKind::Comment) == (it.key() != QStringLiteral("cpp")));
    }
}
