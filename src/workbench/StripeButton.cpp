// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/StripeButton.h"

#include "workbench/ToolWindowMime.h"

#include <QApplication>
#include <QDrag>
#include <QMimeData>
#include <QMouseEvent>

namespace loom {

StripeButton::StripeButton(QString toolWindowId, QWidget* parent)
    : QToolButton(parent), m_toolWindowId(std::move(toolWindowId))
{
}

QString StripeButton::toolWindowId() const { return m_toolWindowId; }

void StripeButton::mousePressEvent(QMouseEvent* event)
{
    m_pressPosition = event->position().toPoint();
    m_suppressClick = false;
    QToolButton::mousePressEvent(event);
}

void StripeButton::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_dragging && (event->buttons() & Qt::LeftButton) &&
        (event->position().toPoint() - m_pressPosition).manhattanLength() >= QApplication::startDragDistance()) {
        m_dragging = true;

        auto* drag = new QDrag(this);
        auto* mime = new QMimeData;
        mime->setData(kToolWindowMimeType, m_toolWindowId.toUtf8());
        mime->setData(kToolWindowSourceMimeType, QByteArrayLiteral("side"));
        drag->setMimeData(mime);

        const QPixmap pixmap = grab();
        drag->setPixmap(pixmap);
        drag->setHotSpot(m_pressPosition);

        drag->exec(Qt::MoveAction);
        m_dragging = false;
        m_suppressClick = true;
        return;
    }

    QToolButton::mouseMoveEvent(event);
}

void StripeButton::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_suppressClick) {
        m_suppressClick = false;
        event->accept();
        return;
    }
    QToolButton::mouseReleaseEvent(event);
}

} // namespace loom
