// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/LineChanges.h"

#include <catch2/catch_test_macros.hpp>

using namespace loom;

namespace {

bool hasChange(const QVector<LineChange>& changes, int line, LineChangeKind kind)
{
    for (const LineChange& change : changes) {
        if (change.line == line && change.kind == kind) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("unchanged content has no line markers")
{
    REQUIRE(computeLineChanges(QStringLiteral("a\nb\n"), QStringLiteral("a\nb\n")).isEmpty());
    REQUIRE(computeLineChanges(QString(), QString()).isEmpty());
}

TEST_CASE("added lines are marked green at their current line")
{
    QVector<LineChange> changes = computeLineChanges(QStringLiteral("a\nb\n"), QStringLiteral("a\nnew\nb\n"));
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 1, LineChangeKind::Added));

    changes = computeLineChanges(QStringLiteral("a\n"), QStringLiteral("x\na\n"));
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 0, LineChangeKind::Added));

    changes = computeLineChanges(QStringLiteral("a\n"), QStringLiteral("a\nx\n"));
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 1, LineChangeKind::Added));

    // A new/untracked file has an empty base: every current line is added.
    changes = computeLineChanges(QString(), QStringLiteral("a\nb\n"));
    REQUIRE(changes.size() == 2);
    REQUIRE(hasChange(changes, 0, LineChangeKind::Added));
    REQUIRE(hasChange(changes, 1, LineChangeKind::Added));
}

TEST_CASE("modified lines are marked blue")
{
    const QVector<LineChange> changes = computeLineChanges(QStringLiteral("a\nb\nc\n"), QStringLiteral("a\nB\nc\n"));
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 1, LineChangeKind::Modified));
}

TEST_CASE("deleted blocks produce a fold marker at the following line")
{
    QVector<LineChange> changes = computeLineChanges(QStringLiteral("a\nb\nc\n"), QStringLiteral("a\nc\n"));
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 1, LineChangeKind::Deleted));

    changes = computeLineChanges(QStringLiteral("a\nb\n"), QStringLiteral("b\n"));
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 0, LineChangeKind::Deleted));

    // Deleting the last line puts the marker after the last remaining line.
    changes = computeLineChanges(QStringLiteral("a\nb\n"), QStringLiteral("a\n"));
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 1, LineChangeKind::Deleted));

    changes = computeLineChanges(QStringLiteral("a\n"), QString());
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 0, LineChangeKind::Deleted));
}

TEST_CASE("replacement blocks pair modifications and keep extra lines")
{
    // One old line replaced by two new lines: one modified plus one added.
    QVector<LineChange> changes = computeLineChanges(QStringLiteral("a\nb\nc\n"), QStringLiteral("a\nX\nY\nc\n"));
    REQUIRE(changes.size() == 2);
    REQUIRE(hasChange(changes, 1, LineChangeKind::Modified));
    REQUIRE(hasChange(changes, 2, LineChangeKind::Added));

    // Two old lines replaced by one new line: one modified plus a deletion marker.
    changes = computeLineChanges(QStringLiteral("a\nb\nb2\nc\n"), QStringLiteral("a\nB\nc\n"));
    REQUIRE(changes.size() == 2);
    REQUIRE(hasChange(changes, 1, LineChangeKind::Modified));
    REQUIRE(hasChange(changes, 2, LineChangeKind::Deleted));
}

TEST_CASE("separate hunks combine added modified and deleted markers")
{
    const QString base = QStringLiteral("one\ntwo\nthree\nfour\nfive\n");
    const QString current = QStringLiteral("one\nTWO\nthree\nFIVE\n");
    const QVector<LineChange> changes = computeLineChanges(base, current);
    REQUIRE(hasChange(changes, 1, LineChangeKind::Modified));
    REQUIRE(hasChange(changes, 3, LineChangeKind::Modified));
    REQUIRE(hasChange(changes, 4, LineChangeKind::Deleted));
}

TEST_CASE("CRLF base text compares equal to LF editor text")
{
    REQUIRE(computeLineChanges(QStringLiteral("a\r\nb\r\n"), QStringLiteral("a\nb\n")).isEmpty());

    const QVector<LineChange> changes =
        computeLineChanges(QStringLiteral("a\r\nb\r\nc\r\n"), QStringLiteral("a\nB\nc\n"));
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 1, LineChangeKind::Modified));
}

TEST_CASE("trailing inserted blank lines count as added lines")
{
    const QVector<LineChange> changes = computeLineChanges(QStringLiteral("a\nb\n"), QStringLiteral("a\nb\n\n"));
    REQUIRE(changes.size() == 1);
    REQUIRE(hasChange(changes, 2, LineChangeKind::Added));
}

TEST_CASE("very large rewrites fall back without failing")
{
    QStringList baseLines;
    QStringList currentLines;
    for (int i = 0; i < 2100; ++i) {
        baseLines.append(QStringLiteral("old-%1").arg(i));
        currentLines.append(QStringLiteral("new-%1").arg(i));
    }
    const QVector<LineChange> changes =
        computeLineChanges(baseLines.join(QLatin1Char('\n')), currentLines.join(QLatin1Char('\n')));
    REQUIRE(changes.size() == 2100);
    for (int i = 0; i < 2100; ++i) {
        REQUIRE(hasChange(changes, i, LineChangeKind::Modified));
    }
}
