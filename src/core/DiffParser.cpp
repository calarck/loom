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

QVector<DiffSideBySideRow> buildSideBySideRows(const QString& diffText)
{
    QVector<DiffSideBySideRow> rows;
    for (const FileDiff& file : parseUnifiedDiff(diffText)) {
        DiffSideBySideRow fileHeader;
        fileHeader.kind = DiffRowKind::FileHeader;
        fileHeader.leftText = file.path;
        fileHeader.rightText = file.path;
        rows.append(fileHeader);

        for (int hunkIndex = 0; hunkIndex < file.hunks.size(); ++hunkIndex) {
            const int hunkFirstRow = rows.size();
            const DiffHunk& hunk = file.hunks.at(hunkIndex);
            DiffSideBySideRow hunkHeader;
            hunkHeader.kind = DiffRowKind::HunkHeader;
            hunkHeader.hunkIndex = hunkIndex;
            hunkHeader.leftText = hunk.header;
            hunkHeader.rightText = hunk.header;
            rows.append(hunkHeader);

            int oldLine = hunk.oldStart;
            int newLine = hunk.newStart;
            int oldUsed = 0;
            int newUsed = 0;
            QVector<QString> removedTexts;
            QVector<int> removedLines;

            const auto flushRemoved = [&rows, &removedTexts, &removedLines] {
                for (int i = 0; i < removedTexts.size(); ++i) {
                    DiffSideBySideRow row;
                    row.kind = DiffRowKind::Removed;
                    row.leftLine = removedLines.at(i);
                    row.leftText = removedTexts.at(i);
                    rows.append(row);
                }
                removedTexts.clear();
                removedLines.clear();
            };

            for (const QString& raw : hunk.lines) {
                if (oldUsed >= hunk.oldCount && newUsed >= hunk.newCount) {
                    break;
                }
                if (raw.isEmpty()) {
                    continue;
                }

                const QChar type = raw.at(0);
                const QString text = raw.mid(1);
                if (type == QLatin1Char('-')) {
                    removedTexts.append(text);
                    removedLines.append(oldLine);
                    ++oldLine;
                    ++oldUsed;
                } else if (type == QLatin1Char('+')) {
                    if (!removedTexts.isEmpty()) {
                        DiffSideBySideRow row;
                        row.kind = DiffRowKind::Modified;
                        row.leftLine = removedLines.takeFirst();
                        row.leftText = removedTexts.takeFirst();
                        row.rightLine = newLine;
                        row.rightText = text;
                        rows.append(row);
                    } else {
                        DiffSideBySideRow row;
                        row.kind = DiffRowKind::Added;
                        row.rightLine = newLine;
                        row.rightText = text;
                        rows.append(row);
                    }
                    ++newLine;
                    ++newUsed;
                } else if (type == QLatin1Char(' ')) {
                    flushRemoved();
                    DiffSideBySideRow row;
                    row.kind = DiffRowKind::Context;
                    row.leftLine = oldLine;
                    row.leftText = text;
                    row.rightLine = newLine;
                    row.rightText = text;
                    rows.append(row);
                    ++oldLine;
                    ++newLine;
                    ++oldUsed;
                    ++newUsed;
                } else if (type == QLatin1Char('\\') && !rows.isEmpty()) {
                    DiffSideBySideRow& last = rows.last();
                    const QString marker = raw;
                    if (last.kind == DiffRowKind::Removed) {
                        last.leftText += QLatin1Char('\n') + marker;
                    } else if (last.kind == DiffRowKind::Added) {
                        last.rightText += QLatin1Char('\n') + marker;
                    } else {
                        last.leftText += QLatin1Char('\n') + marker;
                        last.rightText += QLatin1Char('\n') + marker;
                    }
                }
            }
            flushRemoved();

            for (int i = hunkFirstRow; i < rows.size(); ++i) {
                rows[i].hunkIndex = hunkIndex;
            }
        }
    }
    return rows;
}

} // namespace loom
