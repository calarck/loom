// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/ToolWindowHeader.h"

#include "workbench/Theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QToolButton>

namespace loom {

ToolWindowHeader::ToolWindowHeader(const QString& id, const QString& title, QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("ToolWindowHeader"));
    setFixedHeight(Theme::metrics().toolWindowHeaderHeight);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 0, 4, 0);
    layout->setSpacing(2);

    m_title = new QLabel(title, this);
    m_title->setObjectName(QStringLiteral("ToolWindowTitle"));
    layout->addWidget(m_title, 1);

    m_maximizeButton = new QToolButton(this);
    m_maximizeButton->setObjectName(QStringLiteral("maximize_") + id);
    m_maximizeButton->setAutoRaise(true);
    m_maximizeButton->setFixedSize(24, 24);
    m_maximizeButton->setIcon(style()->standardIcon(QStyle::SP_TitleBarMaxButton));
    m_maximizeButton->setToolTip(tr("Maximize Tool Window"));
    layout->addWidget(m_maximizeButton);

    auto* hideButton = new QToolButton(this);
    hideButton->setObjectName(QStringLiteral("hide_") + id);
    hideButton->setAutoRaise(true);
    hideButton->setFixedSize(24, 24);
    hideButton->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    hideButton->setToolTip(tr("Hide Tool Window"));
    layout->addWidget(hideButton);

    connect(m_maximizeButton, &QToolButton::clicked, this, &ToolWindowHeader::maximizeRequested);
    connect(hideButton, &QToolButton::clicked, this, &ToolWindowHeader::hideRequested);
}

void ToolWindowHeader::setMaximized(bool maximized)
{
    m_maximizeButton->setIcon(
        style()->standardIcon(maximized ? QStyle::SP_TitleBarNormalButton : QStyle::SP_TitleBarMaxButton));
    m_maximizeButton->setToolTip(maximized ? tr("Restore Tool Window") : tr("Maximize Tool Window"));
}

} // namespace loom
