// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentTask.h"

#include <QJsonArray>

namespace loom {

QJsonObject AgentTask::toJson() const
{
    QJsonArray messageArray;
    for (const AgentTaskMessage& message : messages) {
        messageArray.append(QJsonObject{
            {QStringLiteral("role"), message.role},
            {QStringLiteral("text"), message.text},
            {QStringLiteral("timestamp"), message.timestamp.toString(Qt::ISODate)},
        });
    }

    return QJsonObject{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("agentName"), agentName},
        {QStringLiteral("workingDirectory"), workingDirectory},
        {QStringLiteral("sessionId"), sessionId},
        {QStringLiteral("status"), status},
        {QStringLiteral("modelId"), modelId},
        {QStringLiteral("modeId"), modeId},
        {QStringLiteral("thoughtLevelId"), thoughtLevelId},
        {QStringLiteral("availableModels"), availableModels},
        {QStringLiteral("availableModes"), availableModes},
        {QStringLiteral("availableThoughtLevels"), availableThoughtLevels},
        {QStringLiteral("agentOptionsCached"), agentOptionsCached},
        {QStringLiteral("createdAt"), createdAt.toString(Qt::ISODate)},
        {QStringLiteral("updatedAt"), updatedAt.toString(Qt::ISODate)},
        {QStringLiteral("messages"), messageArray},
    };
}

AgentTask AgentTask::fromJson(const QJsonObject& object)
{
    AgentTask task;
    task.id = object.value(QStringLiteral("id")).toString();
    task.name = object.value(QStringLiteral("name")).toString();
    task.agentName = object.value(QStringLiteral("agentName")).toString();
    task.workingDirectory = object.value(QStringLiteral("workingDirectory")).toString();
    task.sessionId = object.value(QStringLiteral("sessionId")).toString();
    task.status = object.value(QStringLiteral("status")).toString(QStringLiteral("running"));
    task.modelId = object.value(QStringLiteral("modelId")).toString();
    task.modeId = object.value(QStringLiteral("modeId")).toString();
    task.thoughtLevelId = object.value(QStringLiteral("thoughtLevelId")).toString();
    task.availableModels = object.value(QStringLiteral("availableModels")).toArray();
    task.availableModes = object.value(QStringLiteral("availableModes")).toArray();
    task.availableThoughtLevels = object.value(QStringLiteral("availableThoughtLevels")).toArray();
    task.agentOptionsCached = object.value(QStringLiteral("agentOptionsCached")).toBool();
    task.createdAt = QDateTime::fromString(object.value(QStringLiteral("createdAt")).toString(), Qt::ISODate);
    task.updatedAt = QDateTime::fromString(object.value(QStringLiteral("updatedAt")).toString(), Qt::ISODate);

    for (const QJsonValue& value : object.value(QStringLiteral("messages")).toArray()) {
        const QJsonObject message = value.toObject();
        task.messages.append(AgentTaskMessage{
            message.value(QStringLiteral("role")).toString(),
            message.value(QStringLiteral("text")).toString(),
            QDateTime::fromString(message.value(QStringLiteral("timestamp")).toString(), Qt::ISODate),
        });
    }

    return task;
}

QString summarizeTaskName(const QString& prompt, int maxLength)
{
    const QString title = prompt.simplified();
    if (maxLength <= 0 || title.size() <= maxLength) {
        return title;
    }
    return title.left(maxLength - 1).trimmed() + QChar(0x2026);
}

} // namespace loom
