// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/EditorTabBar.h"

#include <QWheelEvent>

namespace loom {

void WheelSafeTabBar::wheelEvent(QWheelEvent* event)
{
    // QTabBar switches tabs on wheel events by default, which causes accidental
    // tab changes while scrolling near a dock or the editor.
    event->accept();
}

WheelSafeTabWidget::WheelSafeTabWidget(QWidget* parent) : QTabWidget(parent) { setTabBar(new WheelSafeTabBar(this)); }

EditorTabBar::EditorTabBar(int tabHeight, int barHeight, QWidget* parent)
    : WheelSafeTabBar(parent), m_tabHeight(tabHeight)
{
    setExpanding(false);
    setDrawBase(false);
    setElideMode(Qt::ElideRight);
    setUsesScrollButtons(true);
    setMinimumHeight(barHeight);
}

QSize EditorTabBar::tabSizeHint(int index) const
{
    QSize size = QTabBar::tabSizeHint(index);
    size.setHeight(m_tabHeight);
    return size;
}

QSize EditorTabBar::minimumTabSizeHint(int index) const
{
    QSize size = QTabBar::minimumTabSizeHint(index);
    size.setHeight(m_tabHeight);
    return size;
}

LoomTabWidget::LoomTabWidget(QWidget* parent) : QTabWidget(parent)
{
    setDocumentMode(true);
    setTabBar(new EditorTabBar());
    tabBar()->setObjectName(QStringLiteral("toolTabBar"));
}

} // namespace loom
