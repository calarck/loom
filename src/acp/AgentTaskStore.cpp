// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentTaskStore.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>

namespace loom {

AgentTaskStore::AgentTaskStore(QString directory) : m_directory(std::move(directory)) {}

QVector<AgentTask> AgentTaskStore::loadAll() const
{
    QVector<AgentTask> tasks;

    QDirIterator iterator(m_directory, {QStringLiteral("*.json")}, QDir::Files);
    while (iterator.hasNext()) {
        QFile file(iterator.next());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }

        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        if (!document.isObject()) {
            continue;
        }

        AgentTask task = AgentTask::fromJson(document.object());
        if (!task.id.isEmpty()) {
            tasks.append(task);
        }
    }

    std::sort(tasks.begin(), tasks.end(),
              [](const AgentTask& left, const AgentTask& right) { return left.updatedAt > right.updatedAt; });
    return tasks;
}

bool AgentTaskStore::save(const AgentTask& task, QString* errorMessage) const
{
    static const QRegularExpression validId(QStringLiteral("^[A-Za-z0-9_-]+$"));
    if (!validId.match(task.id).hasMatch()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Invalid task id");
        }
        return false;
    }

    if (!QDir().mkpath(m_directory)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Cannot create %1").arg(m_directory);
        }
        return false;
    }

    QSaveFile file(pathFor(task.id));
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }

    file.write(QJsonDocument(task.toJson()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }
    return true;
}

bool AgentTaskStore::remove(const QString& id) const
{
    static const QRegularExpression validId(QStringLiteral("^[A-Za-z0-9_-]+$"));
    if (!validId.match(id).hasMatch()) {
        return false;
    }
    return QFile::remove(pathFor(id));
}

QString AgentTaskStore::directory() const { return m_directory; }

QString AgentTaskStore::pathFor(const QString& id) const
{
    return m_directory + QLatin1Char('/') + id + QStringLiteral(".json");
}

} // namespace loom
