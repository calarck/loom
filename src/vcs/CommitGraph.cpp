// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/CommitGraph.h"

namespace loom {

QVector<GraphRow> computeGraphRows(const QVector<GitLogEntry>& entries)
{
    QVector<GraphRow> rows;
    rows.reserve(entries.size());

    // Each lane holds the hash of the commit expected on it next.
    QVector<QString> lanes;

    for (const GitLogEntry& entry : entries) {
        int lane = lanes.indexOf(entry.hash);
        if (lane < 0) {
            lanes.append(entry.hash);
            lane = lanes.size() - 1;
        }

        // Remove the commit from every lane, then continue on the first
        // parent's lane. Extra parents get their own lane.
        QVector<QString> next = lanes;
        const QString firstParent = entry.parents.value(0);
        for (int i = next.size() - 1; i >= 0; --i) {
            if (next.at(i) != entry.hash) {
                continue;
            }
            if (i == lane) {
                if (firstParent.isEmpty()) {
                    next.removeAt(i);
                } else {
                    next[i] = firstParent;
                }
            } else {
                next.removeAt(i);
            }
        }
        for (int i = 1; i < entry.parents.size(); ++i) {
            const QString& parent = entry.parents.at(i);
            if (!next.contains(parent)) {
                next.append(parent);
            }
        }

        GraphRow row;
        row.lane = lane;
        row.laneCount = std::max(lanes.size(), next.size());

        for (int i = 0; i < lanes.size(); ++i) {
            if (lanes.at(i) == entry.hash) {
                row.edges.append(GraphEdge{i, lane, 0, 1, i});
            } else {
                const int target = next.indexOf(lanes.at(i));
                row.edges.append(GraphEdge{i, target < 0 ? i : target, 0, 2, i});
            }
        }
        for (const QString& parent : entry.parents) {
            if (parent.isEmpty()) {
                continue;
            }
            const int target = next.indexOf(parent);
            if (target >= 0) {
                row.edges.append(GraphEdge{lane, target, 1, 2, target});
            }
        }

        rows.append(row);
        lanes = next;
    }

    return rows;
}

} // namespace loom
