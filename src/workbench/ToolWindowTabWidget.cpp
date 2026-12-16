// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/ToolWindowTabWidget.h"

#include "workbench/ToolWindowMime.h"

#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFrame>
#include <QMimeData>
#include <QMouseEvent>
#include <QResizeEvent>

namespace loom {

ToolTabBar::ToolTabBar(QWidget* parent) : EditorTabBar(28, 38, parent) {}

void ToolTabBar::mousePressEvent(QMouseEvent* event)
{
    m_pressPosition = event->position().toPoint();
    m_pressIndex = event->button() == Qt::LeftButton ? tabAt(m_pressPosition) : -1;
    m_dragging = false;
    EditorTabBar::mousePressEvent(event);
}

void ToolTabBar::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_dragging && m_pressIndex >= 0 && (event->buttons() & Qt::LeftButton) &&
        (event->position().toPoint() - m_pressPosition).manhattanLength() >= QApplication::startDragDistance()) {
        m_dragging = true;
        const int index = m_pressIndex;
        emit tabDragStarted(index);
        m_dragging = false;
        return;
    }
    EditorTabBar::mouseMoveEvent(event);
}

ToolWindowTabWidget::ToolWindowTabWidget(QString anchor, QWidget* parent)
    : LoomTabWidget(parent), m_anchor(std::move(anchor))
{
    setObjectName(m_anchor == QStringLiteral("bottom") ? QStringLiteral("bottomLeftTabs")
                                                       : QStringLiteral("bottomRightTabs"));
    setProperty("loomAnchor", m_anchor);
    setAcceptDrops(true);

    auto* bar = new ToolTabBar(this);
    bar->setObjectName(QStringLiteral("toolTabBar"));
    setTabBar(bar);

    // Boundary between the editor area and the bottom tool window. The tab bar
    // stops before the corner widget, so draw the line as a full-width overlay.
    if (m_anchor == QStringLiteral("bottom")) {
        m_topSeparator = new QFrame(this);
        m_topSeparator->setObjectName(QStringLiteral("DockSeparator"));
        m_topSeparator->setFixedHeight(1);
        m_topSeparator->raise();
    }

    connect(bar, &ToolTabBar::tabDragStarted, this, [this](int index) {
        QWidget* page = widget(index);
        if (!page) {
            return;
        }
        const QString id = page->property("loomToolWindowId").toString();
        if (id.isEmpty()) {
            return;
        }

        auto* drag = new QDrag(this);
        auto* mime = new QMimeData;
        mime->setData(kToolWindowMimeType, id.toUtf8());
        mime->setData(kToolWindowSourceMimeType, QByteArrayLiteral("bottom"));
        drag->setMimeData(mime);

        const QPixmap preview =
            page->grab().scaledToWidth(qMin(240, qMax(80, page->width())), Qt::SmoothTransformation);
        drag->setPixmap(preview);
        drag->setHotSpot(QPoint(preview.width() / 2, 12));
        drag->exec(Qt::MoveAction);
    });
}

QString ToolWindowTabWidget::anchor() const { return m_anchor; }

void ToolWindowTabWidget::resizeEvent(QResizeEvent* event)
{
    LoomTabWidget::resizeEvent(event);
    if (m_topSeparator) {
        m_topSeparator->setGeometry(0, 0, width(), 1);
        m_topSeparator->raise();
    }
}

void ToolWindowTabWidget::dropToolWindow(const QString& id, const QString& source)
{
    emit toolWindowDropped(id, m_anchor, source);
}

void ToolWindowTabWidget::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasFormat(kToolWindowMimeType)) {
        event->acceptProposedAction();
        return;
    }
    LoomTabWidget::dragEnterEvent(event);
}

void ToolWindowTabWidget::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat(kToolWindowMimeType)) {
        event->acceptProposedAction();
        return;
    }
    LoomTabWidget::dragMoveEvent(event);
}

void ToolWindowTabWidget::dropEvent(QDropEvent* event)
{
    if (!event->mimeData()->hasFormat(kToolWindowMimeType)) {
        LoomTabWidget::dropEvent(event);
        return;
    }

    const QString id = QString::fromUtf8(event->mimeData()->data(kToolWindowMimeType));
    const QString source = QString::fromUtf8(event->mimeData()->data(kToolWindowSourceMimeType));
    dropToolWindow(id, source);
    event->acceptProposedAction();
}

} // namespace loom
