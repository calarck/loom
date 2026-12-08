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

} // namespace loom
