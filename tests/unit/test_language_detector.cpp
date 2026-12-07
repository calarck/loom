// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/LanguageDetector.h"

#include <catch2/catch_test_macros.hpp>

using namespace loom;

TEST_CASE("syntax language ids follow file extensions")
{
    REQUIRE(syntaxLanguageIdForPath(QStringLiteral("/tmp/main.cpp")) == QStringLiteral("cpp"));
    REQUIRE(syntaxLanguageIdForPath(QStringLiteral("/tmp/widget.h")) == QStringLiteral("cpp"));
    REQUIRE(syntaxLanguageIdForPath(QStringLiteral("/tmp/app.py")) == QStringLiteral("python"));
    REQUIRE(syntaxLanguageIdForPath(QStringLiteral("/tmp/app.js")) == QStringLiteral("javascript"));
    REQUIRE(syntaxLanguageIdForPath(QStringLiteral("/tmp/readme.md")).isEmpty());
    REQUIRE(syntaxLanguageIdForPath(QStringLiteral("/tmp/Makefile")).isEmpty());
}

TEST_CASE("display language names")
{
    REQUIRE(languageNameForPath(QStringLiteral("main.hpp")) == QStringLiteral("C++"));
    REQUIRE(languageNameForPath(QStringLiteral("main.c")) == QStringLiteral("C"));
    REQUIRE(languageNameForPath(QStringLiteral("app.py")) == QStringLiteral("Python"));
    REQUIRE(languageNameForPath(QStringLiteral("app.tsx")) == QStringLiteral("TypeScript"));
    REQUIRE(languageNameForPath(QStringLiteral("unknown.xyz")) == QStringLiteral("Plain Text"));
}
