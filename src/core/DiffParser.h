// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace loom {

struct DiffHunk
{
    QString header;
    QStringList lines;
    int oldStart = 0;
    int oldCount = 0;
    int newStart = 0;
    int newCount = 0;
};

struct FileDiff
{
    QString path;
    QStringList headerLines;
    QVector<DiffHunk> hunks;
};

QVector<FileDiff> parseUnifiedDiff(const QString& diffText);
QString buildHunkPatch(const FileDiff& file, const QVector<int>& hunkIndices);

enum class DiffRowKind
{
    Context,
    Added,
    Removed,
    Modified,
    HunkHeader,
    FileHeader,
};

/// One aligned row of a side-by-side diff. A zero line number means the side
/// is empty for that row. Removed and added lines that follow each other are
/// paired into a single Modified row.
struct DiffSideBySideRow
{
    int leftLine = 0;
    int rightLine = 0;
    int hunkIndex = -1;
    QString leftText;
    QString rightText;
    DiffRowKind kind = DiffRowKind::Context;
};

QVector<DiffSideBySideRow> buildSideBySideRows(const QString& diffText);

} // namespace loom
