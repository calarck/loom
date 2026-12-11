// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/ToolWindowStripe.h"

#include "workbench/ToolWindowMime.h"

#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QVBoxLayout>

namespace loom {

ToolWindowStripe::ToolWindowStripe(const QString& side, QWidget* parent) : QFrame(parent), m_side(side)
{
    setObjectName(side == QStringLiteral("left") ? QStringLiteral("leftStripe") : QStringLiteral("rightStripe"));
    setMinimumWidth(40);
    setMaximumWidth(96);
    setAcceptDrops(true);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(4, 4, 4, 4);
    m_layout->setSpacing(2);
}

QVBoxLayout* ToolWindowStripe::buttonLayout() const { return m_layout; }

void ToolWindowStripe::dropToolWindow(const QString& toolWindowId, const QPoint& position, const QString& source)
{
    emit toolWindowDropped(toolWindowId, anchorAt(position), source);
}

void ToolWindowStripe::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasFormat(kToolWindowMimeType)) {
        event->acceptProposedAction();
        return;
    }
    QFrame::dragEnterEvent(event);
}

void ToolWindowStripe::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat(kToolWindowMimeType)) {
        event->acceptProposedAction();
        return;
    }
    QFrame::dragMoveEvent(event);
}

void ToolWindowStripe::dropEvent(QDropEvent* event)
{
    if (!event->mimeData()->hasFormat(kToolWindowMimeType)) {
        QFrame::dropEvent(event);
        return;
    }

    const QString id = QString::fromUtf8(event->mimeData()->data(kToolWindowMimeType));
    const QString source = QString::fromUtf8(event->mimeData()->data(kToolWindowSourceMimeType));
    dropToolWindow(id, event->position().toPoint(), source);
    event->acceptProposedAction();
}

QString ToolWindowStripe::anchorAt(const QPoint& position) const
{
    const bool top = position.y() < height() / 2;
    if (m_side == QStringLiteral("left")) {
        return top ? QStringLiteral("left") : QStringLiteral("left-split");
    }
    return top ? QStringLiteral("right") : QStringLiteral("right-split");
}

} // namespace loom
