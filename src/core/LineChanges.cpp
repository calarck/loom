// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/LineChanges.h"

#include <QStringList>

#include <algorithm>
#include <utility>

namespace {

enum class DiffOpType
{
    Equal,
    Delete,
    Insert,
};

struct DiffOp
{
    DiffOpType type = DiffOpType::Equal;
    int baseIndex = 0;
    int currentIndex = 0;
};

QStringList splitLines(const QString& text)
{
    if (text.isEmpty()) {
        return {};
    }
    QString normalized = text;
    if (normalized.contains(QLatin1Char('\r'))) {
        normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    }
    QStringList lines = normalized.split(QLatin1Char('\n'));
    // A trailing newline terminates the last line instead of adding an empty
    // line after it. A genuinely blank final line (two newlines) stays.
    if (!lines.isEmpty() && lines.last().isEmpty()) {
        lines.removeLast();
    }
    return lines;
}

// Myers shortest edit script on trimmed line ranges. The trace stores only the
// k range that was valid at each step, and caps the edit distance so a huge
// rewrite cannot consume unbounded memory. Returns false when the cap is hit.
bool diffLines(const QStringList& a, const QStringList& b, QVector<DiffOp>* output)
{
    const int n = a.size();
    const int m = b.size();
    output->clear();
    if (n == 0) {
        for (int i = 0; i < m; ++i) {
            output->append(DiffOp{DiffOpType::Insert, 0, i});
        }
        return true;
    }
    if (m == 0) {
        for (int i = 0; i < n; ++i) {
            output->append(DiffOp{DiffOpType::Delete, i, 0});
        }
        return true;
    }

    constexpr int kMaxEditDistance = 2000;
    const int limit = qMin(n + m, kMaxEditDistance);
    const int offset = limit + 1;
    QVector<int> v(2 * limit + 3, 0);
    QVector<QVector<int>> trace;
    trace.reserve(qMin(limit + 1, 64));

    int foundD = -1;
    for (int d = 0; d <= limit; ++d) {
        // Snapshot the previous frontier over [-d+1, d-1] for backtracking.
        QVector<int> snapshot;
        if (d > 0) {
            snapshot.resize(2 * d - 1);
            for (int k = -(d - 1); k <= d - 1; ++k) {
                snapshot[k + (d - 1)] = v[k + offset];
            }
        }
        trace.append(std::move(snapshot));

        for (int k = -d; k <= d; k += 2) {
            int x;
            if (k == -d || (k != d && v[k - 1 + offset] < v[k + 1 + offset])) {
                x = v[k + 1 + offset];
            } else {
                x = v[k - 1 + offset] + 1;
            }
            int y = x - k;
            while (x < n && y < m && a.at(x) == b.at(y)) {
                ++x;
                ++y;
            }
            v[k + offset] = x;
            if (x >= n && y >= m) {
                foundD = d;
                break;
            }
        }
        if (foundD >= 0) {
            break;
        }
    }

    if (foundD < 0) {
        return false;
    }

    const auto snapshotValue = [&trace](int d, int k) {
        if (d <= 0) {
            return 0;
        }
        const int range = d - 1;
        if (k < -range || k > range) {
            return 0;
        }
        return trace.at(d).at(k + range);
    };

    QVector<DiffOp> reversed;
    int x = n;
    int y = m;
    for (int d = foundD; d >= 0; --d) {
        const int k = x - y;
        int prevK;
        if (k == -d || (k != d && snapshotValue(d, k - 1) < snapshotValue(d, k + 1))) {
            prevK = k + 1;
        } else {
            prevK = k - 1;
        }
        const int prevX = snapshotValue(d, prevK);
        const int prevY = prevX - prevK;

        while (x > prevX && y > prevY) {
            --x;
            --y;
            reversed.append(DiffOp{DiffOpType::Equal, x, y});
        }

        if (d > 0) {
            if (x == prevX) {
                --y;
                reversed.append(DiffOp{DiffOpType::Insert, x, y});
            } else {
                --x;
                reversed.append(DiffOp{DiffOpType::Delete, x, y});
            }
        }
    }

    std::reverse(reversed.begin(), reversed.end());
    *output = std::move(reversed);
    return true;
}

} // namespace

namespace loom {

QVector<LineChange> computeLineChanges(const QString& baseText, const QString& currentText)
{
    const QStringList base = splitLines(baseText);
    const QStringList current = splitLines(currentText);
    if (base == current) {
        return {};
    }

    int prefix = 0;
    while (prefix < base.size() && prefix < current.size() && base.at(prefix) == current.at(prefix)) {
        ++prefix;
    }

    int suffix = 0;
    const int baseRemaining = base.size() - prefix;
    const int currentRemaining = current.size() - prefix;
    while (suffix < baseRemaining && suffix < currentRemaining &&
           base.at(base.size() - 1 - suffix) == current.at(current.size() - 1 - suffix)) {
        ++suffix;
    }

    const int baseMidCount = baseRemaining - suffix;
    const int currentMidCount = currentRemaining - suffix;

    QVector<DiffOp> ops;
    if (baseMidCount > 0 || currentMidCount > 0) {
        if (baseMidCount == 0) {
            for (int j = 0; j < currentMidCount; ++j) {
                ops.append(DiffOp{DiffOpType::Insert, prefix, prefix + j});
            }
        } else if (currentMidCount == 0) {
            for (int i = 0; i < baseMidCount; ++i) {
                ops.append(DiffOp{DiffOpType::Delete, prefix + i, prefix});
            }
        } else {
            const QStringList baseMid = base.mid(prefix, baseMidCount);
            const QStringList currentMid = current.mid(prefix, currentMidCount);
            if (diffLines(baseMid, currentMid, &ops)) {
                for (DiffOp& op : ops) {
                    op.baseIndex += prefix;
                    op.currentIndex += prefix;
                }
            } else {
                // Fallback for rewrites beyond the edit-distance cap: treat the
                // changed region as one replacement block.
                ops.clear();
                ops.reserve(baseMidCount + currentMidCount);
                for (int i = 0; i < baseMidCount; ++i) {
                    ops.append(DiffOp{DiffOpType::Delete, prefix + i, prefix});
                }
                for (int j = 0; j < currentMidCount; ++j) {
                    ops.append(DiffOp{DiffOpType::Insert, prefix, prefix + j});
                }
            }
        }
    }

    QVector<LineChange> changes;
    int index = 0;
    while (index < ops.size()) {
        if (ops.at(index).type == DiffOpType::Equal) {
            ++index;
            continue;
        }

        int deleted = 0;
        int inserted = 0;
        int currentStart = -1;
        while (index < ops.size() && ops.at(index).type != DiffOpType::Equal) {
            const DiffOp& op = ops.at(index);
            if (op.type == DiffOpType::Delete) {
                ++deleted;
            } else {
                ++inserted;
            }
            if (currentStart < 0 || op.currentIndex < currentStart) {
                currentStart = op.currentIndex;
            }
            ++index;
        }

        if (currentStart < 0) {
            continue;
        }

        const int paired = qMin(deleted, inserted);
        for (int i = 0; i < paired; ++i) {
            changes.append(LineChange{currentStart + i, LineChangeKind::Modified});
        }
        for (int i = paired; i < inserted; ++i) {
            changes.append(LineChange{currentStart + i, LineChangeKind::Added});
        }
        if (deleted > inserted) {
            changes.append(LineChange{currentStart + inserted, LineChangeKind::Deleted});
        }
    }

    return changes;
}

} // namespace loom
