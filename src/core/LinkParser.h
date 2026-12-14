// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QVector>

namespace loom {

/// A clickable span inside one line of plain text output.
struct LinkRange
{
    int start = 0;
    int length = 0;
    QString target;
};

/// Finds URLs, file locations and host:port addresses in a line of console
/// output. Ranges never overlap; earlier patterns win.
QVector<LinkRange> findLinks(const QString& line);

/// The link containing `column` (0-based, in QString code units), if any.
LinkRange linkAt(const QString& line, int column);

} // namespace loom
