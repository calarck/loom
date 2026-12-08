// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QStringList>

#include <functional>

namespace loom {

class JsonRpcTransport;

struct AcpAgentConfig
{
    QString id;
    QString name;
    QString program;
    QStringList arguments;
    QString workingDirectory;
};

class AcpClient : public QObject
{
    Q_OBJECT

public:
    explicit AcpClient(QObject* parent = nullptr);
    ~AcpClient() override;

    bool start(const AcpAgentConfig& config, QString* errorMessage);
    void stop();

    bool isReady() const;
    QString sessionId() const;
    bool canLoadSession() const;
    void setResumeSessionId(const QString& sessionId);
    QJsonArray availableModels() const;
    QJsonArray availableModes() const;
    QString currentModelId() const;
    QString currentModeId() const;

    void setModel(const QString& modelId);
    void setMode(const QString& modeId);

    void sendPrompt(const QString& text);
    void cancelTurn();
    void respondPermission(const QJsonValue& requestId, const QString& optionId);

signals:
    void ready(const QString& sessionId);
    void messageChunk(const QString& text);
    void thoughtChunk(const QString& text);
    void toolCallStarted(const QString& title, const QString& kind, const QString& status);
    void toolCallUpdated(const QString& title, const QString& status);
    void permissionRequested(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options);
    void promptFinished(const QString& stopReason);
    void modelsChanged();
    void modesChanged();
    void capabilitiesChanged();
    void subagentUpdate(const QJsonObject& update);
    void stateChanged(const QString& state);
    void logMessage(const QString& message);
    void fileRead(const QString& path);
    void fileWritten(const QString& path);

private:
    using ResponseHandler = std::function<void(const QJsonValue&, const QJsonObject&)>;

    void onStarted();
    void onMessage(const QJsonObject& message);
    void handleServerRequest(const QJsonObject& message);
    void handleNotification(const QString& method, const QJsonObject& params);
    void sendRequest(const QString& method, const QJsonObject& params, ResponseHandler handler);
    void sendNotification(const QString& method, const QJsonObject& params);
    void replyToServer(const QJsonValue& id, const QJsonValue& result);
    void replyError(const QJsonValue& id, int code, const QString& message);
    bool pathAllowed(const QString& path) const;
    void createSession();
    void loadSessionInternal(const QString& sessionId);
    void applySessionResult(const QJsonObject& sessionObject);

    JsonRpcTransport* m_transport = nullptr;
    AcpAgentConfig m_config;
    QHash<int, ResponseHandler> m_pending;
    int m_nextId = 1;
    QString m_sessionId;
    QJsonArray m_availableModels;
    QJsonArray m_availableModes;
    QString m_currentModelId;
    QString m_currentModeId;
    QString m_resumeSessionId;
    bool m_canLoadSession = false;
    bool m_ready = false;
};

} // namespace loom
