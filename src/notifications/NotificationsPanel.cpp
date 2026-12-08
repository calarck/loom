// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "notifications/NotificationsPanel.h"

#include "notifications/NotificationService.h"

#include <QHBoxLayout>
#include <QListWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace loom {

NotificationsPanel::NotificationsPanel(QWidget* parent) : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    m_list = new QListWidget(this);
    root->addWidget(m_list, 1);

    auto* controls = new QHBoxLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setSpacing(4);

    m_activateButton = new QToolButton(this);
    m_activateButton->setText(tr("Open"));
    controls->addWidget(m_activateButton);

    auto* clearButton = new QToolButton(this);
    clearButton->setText(tr("Clear"));
    controls->addWidget(clearButton);
    controls->addStretch(1);

    root->addLayout(controls);

    connect(&NotificationService::instance(), &NotificationService::changed, this, &NotificationsPanel::rebuild);
    connect(m_activateButton, &QToolButton::clicked, this, &NotificationsPanel::activateSelected);
    connect(clearButton, &QToolButton::clicked, &NotificationService::instance(), &NotificationService::clear);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { activateSelected(); });

    rebuild();
}

void NotificationsPanel::rebuild()
{
    m_list->clear();

    for (const Notification& notification : NotificationService::instance().history()) {
        auto* item = new QListWidgetItem(
            QStringLiteral("[%1] %2: %3").arg(notification.severity, notification.title, notification.message), m_list);
        item->setData(Qt::UserRole, notification.id);
        item->setToolTip(notification.timestamp.toString(Qt::TextDate));

        if (notification.severity == QStringLiteral("error")) {
            item->setForeground(QColor(QStringLiteral("#f14c4c")));
        } else if (notification.severity == QStringLiteral("warning")) {
            item->setForeground(QColor(QStringLiteral("#cca700")));
        } else {
            item->setForeground(QColor(QStringLiteral("#3794ff")));
        }
    }
}

void NotificationsPanel::activateSelected()
{
    QListWidgetItem* item = m_list->currentItem();
    if (item) {
        NotificationService::instance().activate(item->data(Qt::UserRole).toString());
    }
}

} // namespace loom
