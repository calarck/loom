// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "editor/EditorTabBar.h"

#include <QPoint>
#include <QString>

class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
class QFrame;
class QMouseEvent;
class QResizeEvent;

namespace loom {

/** Tab bar that can drag a tool-window tab out to a stripe or another dock. */
class ToolTabBar : public EditorTabBar
{
    Q_OBJECT

public:
    explicit ToolTabBar(QWidget* parent = nullptr);

signals:
    void tabDragStarted(int index);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    QPoint m_pressPosition;
    int m_pressIndex = -1;
    bool m_dragging = false;
};

/** Bottom tool-window tab group and drop target for stripe drags. */
class ToolWindowTabWidget : public LoomTabWidget
{
    Q_OBJECT

public:
    explicit ToolWindowTabWidget(QString anchor, QWidget* parent = nullptr);

    QString anchor() const;
    void dropToolWindow(const QString& id, const QString& source = {});

signals:
    void toolWindowDropped(const QString& id, const QString& anchor, const QString& source);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    QString m_anchor;
    QFrame* m_topSeparator = nullptr;
};

} // namespace loom
