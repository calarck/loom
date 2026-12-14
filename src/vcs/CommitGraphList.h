// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/CommitGraph.h"
#include "vcs/GitService.h"

#include <QAbstractScrollArea>
#include <QHash>
#include <QVector>

namespace loom {

/// Commit list that paints the branch graph (lanes), decorations and subject
/// for each commit, IntelliJ log style.
class CommitGraphList : public QAbstractScrollArea
{
    Q_OBJECT

public:
    explicit CommitGraphList(QWidget* parent = nullptr);

    void setEntries(const QVector<GitLogEntry>& entries);
    void setRefs(const QHash<QString, QVector<GitBranchRef>>& refs);

    QString currentHash() const;
    int currentRow() const;
    int entryCount() const;

signals:
    void commitSelected(const QString& hash);
    void commitActivated(const QString& hash);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    int rowAt(const QPoint& position) const;
    void selectRow(int row);
    void updateScrollRange();
    int graphWidth() const;
    QColor laneColor(int lane) const;

    QVector<GitLogEntry> m_entries;
    QHash<QString, QVector<GitBranchRef>> m_refs;
    QVector<GraphRow> m_rows;
    int m_current = -1;
    int m_rowHeight = 24;
    int m_laneWidth = 14;
    int m_graphPadding = 6;
};

} // namespace loom
