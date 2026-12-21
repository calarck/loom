// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QVector>

namespace loom {

enum class LineChangeKind
{
    Added,
    Modified,
    Deleted,
};

/// One gutter marker produced by comparing a file against its committed base.
/// `line` is a zero-based line index in the current document. A Deleted
/// marker sits on the line following the removed block and may equal the
/// document line count when the removal is at the end of the file.
struct LineChange
{
    int line = 0;
    LineChangeKind kind = LineChangeKind::Modified;
    bool operator==(const LineChange&) const = default;
};

/// Compare committed/base file text with the editor's current text. The
/// result is sorted by line, with at most one marker per line. A block that
/// replaces old lines with new ones marks the paired lines as Modified; extra
/// new lines are Added and extra old lines collapse to a Deleted marker.
QVector<LineChange> computeLineChanges(const QString& baseText, const QString& currentText);

} // namespace loom
