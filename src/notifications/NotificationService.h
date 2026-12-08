// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QVector>

#include <functional>

namespace loom {

struct Notification
{
    QString id;
    QString severity;
    QString title;
    QString message;
    QDateTime timestamp;
    QString actionText;
    std::function<void()> action;
};

class NotificationService : public QObject
{
    Q_OBJECT

public:
    static NotificationService& instance();

    void notify(const QString& severity, const QString& title, const QString& message, const QString& actionText = {},
                std::function<void()> action = {});
    QVector<Notification> history() const;
    void clear();
    void activate(const QString& id);

signals:
    void changed();

private:
    NotificationService() = default;

    QVector<Notification> m_history;
    int m_nextId = 1;
};

} // namespace loom
