// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace loom {

struct AgentTaskMessage
{
    QString role;
    QString text;
    QDateTime timestamp;
};

struct AgentTask
{
    QString id;
    QString name;
    QString agentName;
    QString workingDirectory;
    QString sessionId;
    QString status = QStringLiteral("running");
    QString modelId;
    QString modeId;
    QString thoughtLevelId;
    QJsonArray availableModels;
    QJsonArray availableModes;
    QJsonArray availableThoughtLevels;
    bool agentOptionsCached = false;
    QDateTime createdAt;
    QDateTime updatedAt;
    QVector<AgentTaskMessage> messages;

    QJsonObject toJson() const;
    static AgentTask fromJson(const QJsonObject& object);
};

/// Short human-readable title for history lists, derived from a prompt.
QString summarizeTaskName(const QString& prompt, int maxLength = 60);

} // namespace loom
