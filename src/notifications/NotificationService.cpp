// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "notifications/NotificationService.h"

namespace loom {

NotificationService& NotificationService::instance()
{
    static NotificationService service;
    return service;
}

void NotificationService::notify(const QString& severity, const QString& title, const QString& message,
                                 const QString& actionText, std::function<void()> action)
{
    Notification notification;
    notification.id = QString::number(m_nextId++);
    notification.severity = severity;
    notification.title = title;
    notification.message = message;
    notification.timestamp = QDateTime::currentDateTime();
    notification.actionText = actionText;
    notification.action = std::move(action);

    m_history.prepend(notification);
    while (m_history.size() > 200) {
        m_history.removeLast();
    }

    emit changed();
}

QVector<Notification> NotificationService::history() const { return m_history; }

void NotificationService::clear()
{
    m_history.clear();
    emit changed();
}

void NotificationService::activate(const QString& id)
{
    for (const Notification& notification : m_history) {
        if (notification.id == id) {
            if (notification.action) {
                notification.action();
            }
            return;
        }
    }
}

} // namespace loom
