// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace loom {

struct ConflictBlock
{
    QStringList ours;
    QStringList base;
    QStringList theirs;
    bool hasBase = false;
};

struct ConflictDocument
{
    QVector<QStringList> segments;
    QVector<ConflictBlock> conflicts;
};

ConflictDocument parseConflicts(const QString& text);
QString resolveConflicts(const ConflictDocument& document, const QVector<int>& choices);

} // namespace loom
