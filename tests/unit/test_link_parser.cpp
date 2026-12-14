// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/LinkParser.h"

#include <catch2/catch_test_macros.hpp>

using namespace loom;

TEST_CASE("url is detected and trailing punctuation trimmed")
{
    const QString line = QStringLiteral("Server running at http://127.0.0.1:8000/api.");
    const QVector<LinkRange> links = findLinks(line);
    REQUIRE(links.size() == 1);
    CHECK(links.first().target == QStringLiteral("http://127.0.0.1:8000/api"));
    CHECK(line.mid(links.first().start, links.first().length) == links.first().target);
}

TEST_CASE("python traceback path is a link")
{
    const QString line = QStringLiteral("  File \"/tmp/demo/app.py\", line 12, in main");
    const QVector<LinkRange> links = findLinks(line);
    REQUIRE(links.size() == 1);
    CHECK(links.first().target == QStringLiteral("/tmp/demo/app.py:12"));
}

TEST_CASE("compiler location includes line and column")
{
    const QString line = QStringLiteral("/home/me/src/main.cpp:42:10: error: expected ';'");
    const QVector<LinkRange> links = findLinks(line);
    REQUIRE(links.size() == 1);
    CHECK(links.first().target == QStringLiteral("/home/me/src/main.cpp:42:10"));
}

TEST_CASE("host and port is not treated as a file")
{
    const QString line = QStringLiteral("listening on 192.168.1.10:8080");
    const QVector<LinkRange> links = findLinks(line);
    REQUIRE(links.size() == 1);
    CHECK(links.first().target == QStringLiteral("192.168.1.10:8080"));
}

TEST_CASE("link lookup by column")
{
    const QString line = QStringLiteral("error in app.py:7");
    REQUIRE(linkAt(line, 10).target == QStringLiteral("app.py:7"));
    REQUIRE(linkAt(line, 2).target.isEmpty());
}
