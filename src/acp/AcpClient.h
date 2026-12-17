// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QStringList>
#include <QVector>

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

/// ACP agents Loom can launch out of the box. The custom agent from the
/// settings is appended by the UI that owns it.
QVector<AcpAgentConfig> builtinAcpAgents();

/// Resolves an agent program name to an executable, searching PATH and common
/// package-manager locations (nvm, volta, bun, npm global, ...).
QString resolveAcpExecutable(const QString& program);

class AcpClient : public QObject
{
    Q_OBJECT

public:
    explicit AcpClient(QObject* parent = nullptr);
    ~AcpClient() override;

    bool start(const AcpAgentConfig& config, QString* errorMessage);
    void stop();

    bool isReady() const;
    bool isInitialized() const;
    QString sessionId() const;
    bool canLoadSession() const;
    bool canListSessions() const;
    /// Starts a fresh session on the already initialized agent process, so the
    /// process (and its MCP connections) stays alive. The session working
    /// directory may differ from the directory the process was started in.
    void startNewSession(const QString& workingDirectory = {});
    void setResumeSessionId(const QString& sessionId, const QString& workingDirectory = {});
    /// Drops the active session locally so late updates and the prompt result
    /// from it no longer reach the UI. The agent process stays alive.
    void clearSession();
    QJsonArray availableModels() const;
    QJsonArray availableModes() const;
    QJsonArray availableThoughtLevels() const;
    QString currentModelId() const;
    QString currentModeId() const;
    QString currentThoughtLevelId() const;

    void setModel(const QString& modelId);
    void setMode(const QString& modeId);
    /// Changes the thought level. With force, the request is sent even when the
    /// level looks unchanged locally, for example right after a model switch.
    void setThoughtLevel(const QString& levelId, bool force = false);
    void setConfigOption(const QString& configId, const QString& value);

    void sendPrompt(const QString& text, const QStringList& imagePaths = {});
    void cancelTurn();
    void respondPermission(const QJsonValue& requestId, const QString& optionId);

    /// Lists the agent's sessions for a directory. Can be called right after
    /// start(): the request is sent once initialize completes. The result
    /// arrives through sessionsListed().
    void requestSessionList(const QString& cwd);
    /// Loads an existing agent session. History is replayed as session/update
    /// notifications, so the usual chunk and tool-call signals fire.
    void loadSessionById(const QString& sessionId, const QString& workingDirectory = {});

signals:
    void ready(const QString& sessionId);
    void messageChunk(const QString& text);
    void thoughtChunk(const QString& text);
    void toolCallStarted(const QString& id, const QString& title, const QString& kind, const QString& status);
    void toolCallUpdated(const QString& id, const QString& title, const QString& status);
    void toolCallChanged(const QJsonObject& update);
    void permissionRequested(const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options);
    void promptFinished(const QString& stopReason);
    void modelsChanged();
    void modesChanged();
    void thoughtLevelsChanged();
    void capabilitiesChanged();
    void subagentUpdate(const QJsonObject& update);
    void stateChanged(const QString& state);
    void logMessage(const QString& message);
    void fileRead(const QString& path);
    void fileWritten(const QString& path);
    void sessionsListed(const QJsonArray& sessions);
    void sessionListFailed(const QString& message);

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
    void createSession(const QString& workingDirectory);
    void loadSessionInternal(const QString& sessionId, const QString& workingDirectory);
    void listSessionsInternal(const QString& cwd);
    void applySessionResult(const QJsonObject& sessionObject);
    void applyConfigOptions(const QJsonArray& options);
    QString configIdForCategory(const QString& category) const;

    JsonRpcTransport* m_transport = nullptr;
    AcpAgentConfig m_config;
    QHash<int, ResponseHandler> m_pending;
    int m_nextId = 1;
    QString m_sessionId;
    // Session being loaded; its replayed updates arrive before session/load's response.
    QString m_loadingSessionId;
    QJsonArray m_availableModels;
    QJsonArray m_availableModes;
    QJsonArray m_availableThoughtLevels;
    QJsonArray m_configOptions;
    QString m_currentModelId;
    QString m_currentModeId;
    QString m_currentThoughtLevelId;
    QString m_resumeSessionId;
    QString m_resumeWorkingDirectory;
    QString m_pendingSessionListCwd;
    bool m_canLoadSession = false;
    bool m_canListSessions = false;
    bool m_initialized = false;
    bool m_ready = false;
};

} // namespace loom
