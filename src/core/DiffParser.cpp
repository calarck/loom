// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/DiffParser.h"

#include <QRegularExpression>

namespace {

QString cleanPath(const QString& raw)
{
    QString path = raw.trimmed();
    if (path.startsWith(QLatin1Char('"')) && path.endsWith(QLatin1Char('"'))) {
        path = path.mid(1, path.size() - 2);
    }
    if (path.startsWith(QStringLiteral("a/")) || path.startsWith(QStringLiteral("b/"))) {
        path = path.mid(2);
    }
    return path;
}

} // namespace

namespace loom {

QVector<FileDiff> parseUnifiedDiff(const QString& diffText)
{
    QVector<FileDiff> files;
    FileDiff current;
    DiffHunk hunk;
    bool inFile = false;
    bool inHunk = false;

    const auto finishHunk = [&] {
        if (inHunk) {
            current.hunks.append(hunk);
            hunk = DiffHunk{};
            inHunk = false;
        }
    };

    const auto finishFile = [&] {
        finishHunk();
        if (inFile) {
            files.append(current);
            current = FileDiff{};
            inFile = false;
        }
    };

    const QRegularExpression hunkHeader(QStringLiteral("^@@ -(\\d+)(?:,(\\d+))? \\+(\\d+)(?:,(\\d+))? @@"));

    for (const QString& line : diffText.split(QLatin1Char('\n'))) {
        if (line.startsWith(QStringLiteral("diff --git "))) {
            finishFile();
            inFile = true;
            current.headerLines.append(line);
            continue;
        }

        if (!inFile) {
            continue;
        }

        if (line.startsWith(QStringLiteral("@@"))) {
            finishHunk();
            const QRegularExpressionMatch match = hunkHeader.match(line);
            if (!match.hasMatch()) {
                continue;
            }

            hunk.header = line;
            hunk.oldStart = match.captured(1).toInt();
            hunk.oldCount = match.captured(2).isEmpty() ? 1 : match.captured(2).toInt();
            hunk.newStart = match.captured(3).toInt();
            hunk.newCount = match.captured(4).isEmpty() ? 1 : match.captured(4).toInt();
            inHunk = true;
            continue;
        }

        if (inHunk) {
            hunk.lines.append(line);
            continue;
        }

        current.headerLines.append(line);
        if (line.startsWith(QStringLiteral("+++ "))) {
            current.path = cleanPath(line.mid(4));
        } else if (current.path.isEmpty() && line.startsWith(QStringLiteral("--- "))) {
            current.path = cleanPath(line.mid(4));
        }
    }

    finishFile();
    return files;
}

QString buildHunkPatch(const FileDiff& file, const QVector<int>& hunkIndices)
{
    QStringList lines = file.headerLines;
    for (int index : hunkIndices) {
        if (index < 0 || index >= file.hunks.size()) {
            continue;
        }
        const DiffHunk& hunk = file.hunks.at(index);
        lines.append(hunk.header);
        lines.append(hunk.lines);
    }

    if (lines.isEmpty()) {
        return {};
    }
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

} // namespace loom
