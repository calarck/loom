// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QVector>

namespace loom {

/// One painted line segment inside a commit row. Rows are split into a top
/// edge (0), the commit dot (1) and a bottom edge (2).
struct GraphEdge
{
    int fromLane = 0;
    int toLane = 0;
    int fromRow = 0;
    int toRow = 0;
    int colorLane = 0;
};

struct GraphRow
{
    int lane = 0;
    int laneCount = 1;
    QVector<GraphEdge> edges;
};

/// Assign each commit to a lane and build the line segments that connect it
/// to its children above and its parents below. Entries must be in the order
/// git prints them (children before parents).
QVector<GraphRow> computeGraphRows(const QVector<GitLogEntry>& entries);

} // namespace loom
