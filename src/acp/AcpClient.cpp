// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AcpClient.h"

#include "lsp/JsonRpcTransport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMimeDatabase>
#include <QStandardPaths>

namespace loom {

QVector<AcpAgentConfig> builtinAcpAgents()
{
    return {
        {QStringLiteral("opencode"),
         QStringLiteral("OpenCode"),
         QStringLiteral("opencode"),
         {QStringLiteral("acp")},
         {}},
        {QStringLiteral("claude"), QStringLiteral("Claude Code"), QStringLiteral("claude-code-acp"), {}, {}},
        {QStringLiteral("gemini"),
         QStringLiteral("Gemini CLI"),
         QStringLiteral("gemini"),
         {QStringLiteral("--experimental-acp")},
         {}},
        {QStringLiteral("copilot"),
         QStringLiteral("GitHub Copilot"),
         QStringLiteral("copilot"),
         {QStringLiteral("--acp")},
         {}},
        {QStringLiteral("cursor"),
         QStringLiteral("Cursor"),
         QStringLiteral("cursor-agent"),
         {QStringLiteral("acp")},
         {}},
        {QStringLiteral("qwen"),
         QStringLiteral("Qwen Code"),
         QStringLiteral("qwen"),
         {QStringLiteral("--experimental-acp")},
         {}},
        {QStringLiteral("goose"), QStringLiteral("Goose"), QStringLiteral("goose"), {QStringLiteral("acp")}, {}},
        {QStringLiteral("kimi"), QStringLiteral("Kimi CLI"), QStringLiteral("kimi"), {QStringLiteral("acp")}, {}},
    };
}

QString resolveAcpExecutable(const QString& program)
{
    if (program.isEmpty()) {
        return {};
    }

    const QFileInfo direct(program);
    if (direct.isFile() && direct.isExecutable()) {
        return direct.absoluteFilePath();
    }

    const QString fromPath = QStandardPaths::findExecutable(program);
    if (!fromPath.isEmpty()) {
        return fromPath;
    }

    const QString home = QDir::homePath();
    const QStringList directories{
        home + QStringLiteral("/.local/bin"),
        home + QStringLiteral("/.volta/bin"),
        home + QStringLiteral("/.fnm/aliases/default/bin"),
        home + QStringLiteral("/.npm-global/bin"),
        home + QStringLiteral("/.bun/bin"),
        QStringLiteral("/usr/local/bin"),
        QStringLiteral("/opt/homebrew/bin"),
        QStringLiteral("/usr/bin"),
    };
    for (const QString& directory : directories) {
        const QString candidate = directory + QLatin1Char('/') + program;
        if (QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }

    const QDir nvm(home + QStringLiteral("/.nvm/versions/node"));
    const QFileInfoList versions = nvm.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (const QFileInfo& version : versions) {
        const QString candidate = version.absoluteFilePath() + QStringLiteral("/bin/") + program;
        if (QFileInfo(candidate).isExecutable()) {
            return candidate;
        }
    }

#ifdef Q_OS_WIN
    const QString appData = qEnvironmentVariable("APPDATA");
    if (!appData.isEmpty()) {
        for (const QString& suffix : {QString(), QStringLiteral(".cmd"), QStringLiteral(".exe")}) {
            const QString candidate = appData + QStringLiteral("/npm/") + program + suffix;
            if (QFileInfo(candidate).isExecutable()) {
                return candidate;
            }
        }
    }
#endif

    return {};
}

AcpClient::AcpClient(QObject* parent) : QObject(parent), m_transport(new JsonRpcTransport(this))
{
    m_transport->setFraming(JsonRpcTransport::Framing::NewlineDelimited);

    connect(m_transport, &JsonRpcTransport::started, this, &AcpClient::onStarted);
    connect(m_transport, &JsonRpcTransport::messageReceived, this, &AcpClient::onMessage);
    connect(m_transport, &JsonRpcTransport::errorOccurred, this, [this](const QString& message) {
        emit logMessage(message);
        if (!m_ready && !m_transport->isRunning()) {
            emit stateChanged(QStringLiteral("error"));
        }
    });
    connect(m_transport, &JsonRpcTransport::finished, this, [this] {
        m_ready = false;
        m_initialized = false;
        emit stateChanged(QStringLiteral("stopped"));
    });
}

AcpClient::~AcpClient() = default;

bool AcpClient::start(const AcpAgentConfig& config, QString* errorMessage)
{
    const QString program = resolveAcpExecutable(config.program);
    if (program.isEmpty()) {
        if (errorMessage) {
            *errorMessage =
                QStringLiteral("Agent executable not found: %1. Set an absolute command in Settings > Agents.")
                    .arg(config.program);
        }
        return false;
    }

    m_config = config;
    m_sessionId.clear();
    m_loadingSessionId.clear();
    m_availableModels = {};
    m_availableModes = {};
    m_availableThoughtLevels = {};
    m_configOptions = {};
    m_currentModelId.clear();
    m_currentModeId.clear();
    m_currentThoughtLevelId.clear();
    m_canLoadSession = false;
    m_canListSessions = false;
    m_initialized = false;
    m_pendingSessionListCwd.clear();
    m_ready = false;
    emit stateChanged(QStringLiteral("starting"));
    // A GUI-launched IDE may not inherit the interactive shell's PATH. Add
    // the directory of the resolved agent executable (for example nvm's
    // node/npx directory for opencode) so MCP servers it spawns can run.
    m_transport->setExtraSearchPaths({QFileInfo(program).absolutePath()});
    return m_transport->start(program, config.arguments, config.workingDirectory, errorMessage);
}

void AcpClient::stop()
{
    if (m_ready && !m_sessionId.isEmpty()) {
        cancelTurn();
    }
    m_transport->stop();
    m_ready = false;
    m_initialized = false;
}

bool AcpClient::isReady() const { return m_ready; }

bool AcpClient::isInitialized() const { return m_initialized; }

void AcpClient::startNewSession(const QString& workingDirectory)
{
    if (!m_initialized) {
        return;
    }
    m_resumeSessionId.clear();
    m_resumeWorkingDirectory.clear();
    createSession(workingDirectory.isEmpty() ? m_config.workingDirectory : workingDirectory);
}

void AcpClient::clearSession()
{
    m_sessionId.clear();
    m_loadingSessionId.clear();
    m_resumeSessionId.clear();
    m_resumeWorkingDirectory.clear();
    m_ready = false;
}

QString AcpClient::sessionId() const { return m_sessionId; }

QJsonArray AcpClient::availableModels() const { return m_availableModels; }

QJsonArray AcpClient::availableModes() const { return m_availableModes; }

QJsonArray AcpClient::availableThoughtLevels() const { return m_availableThoughtLevels; }

QString AcpClient::currentModelId() const { return m_currentModelId; }

QString AcpClient::currentModeId() const { return m_currentModeId; }

QString AcpClient::currentThoughtLevelId() const { return m_currentThoughtLevelId; }

bool AcpClient::canLoadSession() const { return m_canLoadSession; }

bool AcpClient::canListSessions() const { return m_canListSessions; }

void AcpClient::setResumeSessionId(const QString& sessionId, const QString& workingDirectory)
{
    m_resumeSessionId = sessionId;
    m_resumeWorkingDirectory = workingDirectory;
}

void AcpClient::setModel(const QString& modelId)
{
    if (!m_ready || modelId.isEmpty() || modelId == m_currentModelId) {
        return;
    }

    const QString configId = configIdForCategory(QStringLiteral("model"));
    if (!configId.isEmpty()) {
        setConfigOption(configId, modelId);
        return;
    }

    sendRequest(QStringLiteral("session/set_model"),
                QJsonObject{{QStringLiteral("sessionId"), m_sessionId}, {QStringLiteral("modelId"), modelId}},
                [this, modelId](const QJsonValue&, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                        return;
                    }
                    m_currentModelId = modelId;
                    emit modelsChanged();
                });
}

void AcpClient::setMode(const QString& modeId)
{
    if (!m_ready || modeId.isEmpty() || modeId == m_currentModeId) {
        return;
    }

    const QString configId = configIdForCategory(QStringLiteral("mode"));
    if (!configId.isEmpty()) {
        setConfigOption(configId, modeId);
        return;
    }

    sendRequest(QStringLiteral("session/set_mode"),
                QJsonObject{{QStringLiteral("sessionId"), m_sessionId}, {QStringLiteral("modeId"), modeId}},
                [this, modeId](const QJsonValue&, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                        return;
                    }
                    m_currentModeId = modeId;
                    emit modesChanged();
                });
}

void AcpClient::setThoughtLevel(const QString& levelId, bool force)
{
    if (!m_ready || levelId.isEmpty() || (!force && levelId == m_currentThoughtLevelId)) {
        return;
    }

    const QString configId = configIdForCategory(QStringLiteral("thought_level"));
    if (!configId.isEmpty()) {
        setConfigOption(configId, levelId);
    }
}

void AcpClient::setConfigOption(const QString& configId, const QString& value)
{
    if (!m_ready || configId.isEmpty()) {
        return;
    }

    sendRequest(QStringLiteral("session/set_config_option"),
                QJsonObject{{QStringLiteral("sessionId"), m_sessionId},
                            {QStringLiteral("configId"), configId},
                            {QStringLiteral("value"), value}},
                [this](const QJsonValue& result, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                        return;
                    }

                    const QJsonArray options = result.toObject().value(QStringLiteral("configOptions")).toArray();
                    if (!options.isEmpty()) {
                        applyConfigOptions(options);
                    }
                    emit modelsChanged();
                    emit modesChanged();
                    emit thoughtLevelsChanged();
                });
}

void AcpClient::sendPrompt(const QString& text, const QStringList& imagePaths)
{
    if (!m_ready || m_sessionId.isEmpty()) {
        emit logMessage(tr("Agent is not ready"));
        return;
    }

    const QString promptSessionId = m_sessionId;
    QJsonArray prompt{QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("text"), text}}};

    QMimeDatabase mimeDatabase;
    for (const QString& path : imagePaths) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QString mimeType = mimeDatabase.mimeTypeForFile(path).name();
        prompt.append(QJsonObject{
            {QStringLiteral("type"), QStringLiteral("image")},
            {QStringLiteral("mimeType"), mimeType},
            {QStringLiteral("data"), QString::fromLatin1(file.readAll().toBase64())},
        });
    }

    const QJsonObject params{
        {QStringLiteral("sessionId"), promptSessionId},
        {QStringLiteral("prompt"), prompt},
    };

    sendRequest(QStringLiteral("session/prompt"), params,
                [this, promptSessionId](const QJsonValue& result, const QJsonObject& error) {
                    if (m_sessionId != promptSessionId) {
                        return;
                    }
                    if (!error.isEmpty()) {
                        emit logMessage(error.value(QStringLiteral("message")).toString());
                        emit promptFinished(QStringLiteral("error"));
                        return;
                    }
                    emit promptFinished(result.toObject().value(QStringLiteral("stopReason")).toString());
                });
}

void AcpClient::cancelTurn()
{
    if (!m_sessionId.isEmpty()) {
        sendNotification(QStringLiteral("session/cancel"), QJsonObject{{QStringLiteral("sessionId"), m_sessionId}});
    }
}

void AcpClient::respondPermission(const QJsonValue& requestId, const QString& optionId)
{
    replyToServer(requestId, QJsonObject{{QStringLiteral("outcome"),
                                          QJsonObject{{QStringLiteral("outcome"), QStringLiteral("selected")},
                                                      {QStringLiteral("optionId"), optionId}}}});
}

void AcpClient::onStarted()
{
    emit stateChanged(QStringLiteral("initializing"));

    const QJsonObject params{
        {QStringLiteral("protocolVersion"), 1},
        {QStringLiteral("clientInfo"), QJsonObject{{QStringLiteral("name"), QStringLiteral("Loom")},
                                                   {QStringLiteral("version"), QStringLiteral("0.1.1")}}},
        {QStringLiteral("clientCapabilities"),
         QJsonObject{
             {QStringLiteral("fs"),
              QJsonObject{{QStringLiteral("readTextFile"), true}, {QStringLiteral("writeTextFile"), true}}},
             {QStringLiteral("terminal"), false},
             {QStringLiteral("subagents"), QJsonObject{}},
         }},
    };

    sendRequest(QStringLiteral("initialize"), params, [this](const QJsonValue& result, const QJsonObject& error) {
        if (!error.isEmpty()) {
            emit logMessage(error.value(QStringLiteral("message")).toString());
            emit stateChanged(QStringLiteral("error"));
            return;
        }

        const QJsonObject agentCapabilities = result.toObject().value(QStringLiteral("agentCapabilities")).toObject();
        m_canLoadSession = agentCapabilities.value(QStringLiteral("loadSession")).toBool();
        m_canListSessions =
            agentCapabilities.value(QStringLiteral("sessionCapabilities")).toObject().contains(QStringLiteral("list"));
        m_initialized = true;
        emit capabilitiesChanged();

        if (!m_pendingSessionListCwd.isEmpty()) {
            const QString cwd = m_pendingSessionListCwd;
            m_pendingSessionListCwd.clear();
            listSessionsInternal(cwd);
            return;
        }

        if (!m_resumeSessionId.isEmpty()) {
            if (!m_canLoadSession) {
                emit logMessage(tr("Agent does not support session/load"));
                emit stateChanged(QStringLiteral("error"));
                return;
            }
            const QString cwd =
                m_resumeWorkingDirectory.isEmpty() ? m_config.workingDirectory : m_resumeWorkingDirectory;
            loadSessionInternal(m_resumeSessionId, cwd);
            return;
        }

        createSession(m_config.workingDirectory);
    });
}

void AcpClient::createSession(const QString& workingDirectory)
{
    emit stateChanged(QStringLiteral("creating-session"));

    m_sessionId.clear();
    m_loadingSessionId.clear();
    m_ready = false;
    const QJsonObject sessionParams{
        {QStringLiteral("cwd"), workingDirectory.isEmpty() ? m_config.workingDirectory : workingDirectory},
        {QStringLiteral("mcpServers"), QJsonArray{}},
    };

    sendRequest(QStringLiteral("session/new"), sessionParams,
                [this](const QJsonValue& sessionResult, const QJsonObject& sessionError) {
                    if (!sessionError.isEmpty()) {
                        emit logMessage(sessionError.value(QStringLiteral("message")).toString());
                        emit stateChanged(QStringLiteral("error"));
                        return;
                    }
                    applySessionResult(sessionResult.toObject());
                });
}

void AcpClient::loadSessionInternal(const QString& sessionId, const QString& workingDirectory)
{
    emit stateChanged(QStringLiteral("loading-session"));

    m_sessionId.clear();
    m_loadingSessionId = sessionId;
    m_ready = false;
    const QJsonObject params{
        {QStringLiteral("sessionId"), sessionId},
        {QStringLiteral("cwd"), workingDirectory.isEmpty() ? m_config.workingDirectory : workingDirectory},
        {QStringLiteral("mcpServers"), QJsonArray{}},
    };

    sendRequest(QStringLiteral("session/load"), params, [this](const QJsonValue& result, const QJsonObject& error) {
        if (!error.isEmpty()) {
            m_loadingSessionId.clear();
            emit logMessage(error.value(QStringLiteral("message")).toString());
            emit stateChanged(QStringLiteral("error"));
            return;
        }
        applySessionResult(result.toObject());
    });
}

void AcpClient::requestSessionList(const QString& cwd)
{
    if (!m_initialized) {
        m_pendingSessionListCwd = cwd;
        return;
    }
    if (!m_canListSessions) {
        emit sessionListFailed(tr("Agent does not support session listing"));
        return;
    }
    listSessionsInternal(cwd);
}

void AcpClient::listSessionsInternal(const QString& cwd)
{
    sendRequest(QStringLiteral("session/list"), QJsonObject{{QStringLiteral("cwd"), cwd}},
                [this](const QJsonValue& result, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        emit sessionListFailed(error.value(QStringLiteral("message")).toString());
                        return;
                    }
                    emit sessionsListed(result.toObject().value(QStringLiteral("sessions")).toArray());
                });
}

void AcpClient::loadSessionById(const QString& sessionId, const QString& workingDirectory)
{
    if (!m_initialized || sessionId.isEmpty()) {
        return;
    }
    if (!m_canLoadSession) {
        emit logMessage(tr("Agent does not support session/load"));
        emit stateChanged(QStringLiteral("error"));
        return;
    }
    m_resumeSessionId = sessionId;
    m_resumeWorkingDirectory = workingDirectory;
    loadSessionInternal(sessionId, workingDirectory);
}

void AcpClient::applySessionResult(const QJsonObject& sessionObject)
{
    m_sessionId = sessionObject.value(QStringLiteral("sessionId")).toString();
    m_loadingSessionId.clear();
    m_resumeWorkingDirectory.clear();

    const QJsonArray configOptions = sessionObject.value(QStringLiteral("configOptions")).toArray();
    if (!configOptions.isEmpty()) {
        applyConfigOptions(configOptions);
    } else {
        const QJsonObject models = sessionObject.value(QStringLiteral("models")).toObject();
        if (!models.isEmpty()) {
            m_availableModels = models.value(QStringLiteral("availableModels")).toArray();
            m_currentModelId = models.value(QStringLiteral("currentModelId")).toString();
        }
        const QJsonObject modes = sessionObject.value(QStringLiteral("modes")).toObject();
        if (!modes.isEmpty()) {
            m_availableModes = modes.value(QStringLiteral("availableModes")).toArray();
            m_currentModeId = modes.value(QStringLiteral("currentModeId")).toString();
        }
    }

    m_ready = true;
    emit ready(m_sessionId);
    emit modelsChanged();
    emit modesChanged();
    emit thoughtLevelsChanged();
    emit stateChanged(QStringLiteral("ready"));
}

void AcpClient::applyConfigOptions(const QJsonArray& options)
{
    m_configOptions = options;
    m_availableModels = {};
    m_availableModes = {};
    m_availableThoughtLevels = {};
    m_currentModelId.clear();
    m_currentModeId.clear();
    m_currentThoughtLevelId.clear();

    for (const QJsonValue& value : options) {
        const QJsonObject option = value.toObject();
        const QString id = option.value(QStringLiteral("id")).toString();
        const QString category = option.value(QStringLiteral("category")).toString();
        const QString current = option.value(QStringLiteral("currentValue")).toString();

        QJsonArray entries;
        for (const QJsonValue& choice : option.value(QStringLiteral("options")).toArray()) {
            const QJsonObject object = choice.toObject();
            entries.append(QJsonObject{{QStringLiteral("id"), object.value(QStringLiteral("value"))},
                                       {QStringLiteral("name"), object.value(QStringLiteral("name"))}});
        }

        if (category == QStringLiteral("model") || id == QStringLiteral("model")) {
            m_currentModelId = current;
            for (const QJsonValue& entry : entries) {
                m_availableModels.append(QJsonObject{
                    {QStringLiteral("modelId"), entry.toObject().value(QStringLiteral("id"))},
                    {QStringLiteral("name"), entry.toObject().value(QStringLiteral("name"))},
                });
            }
        } else if (category == QStringLiteral("mode") || id == QStringLiteral("mode")) {
            m_currentModeId = current;
            for (const QJsonValue& entry : entries) {
                m_availableModes.append(QJsonObject{
                    {QStringLiteral("modeId"), entry.toObject().value(QStringLiteral("id"))},
                    {QStringLiteral("name"), entry.toObject().value(QStringLiteral("name"))},
                });
            }
        } else if (category == QStringLiteral("thought_level") || id == QStringLiteral("effort")) {
            m_currentThoughtLevelId = current;
            for (const QJsonValue& entry : entries) {
                m_availableThoughtLevels.append(QJsonObject{
                    {QStringLiteral("levelId"), entry.toObject().value(QStringLiteral("id"))},
                    {QStringLiteral("name"), entry.toObject().value(QStringLiteral("name"))},
                });
            }
        }
    }
}

QString AcpClient::configIdForCategory(const QString& category) const
{
    for (const QJsonValue& value : m_configOptions) {
        const QJsonObject option = value.toObject();
        if (option.value(QStringLiteral("category")).toString() == category) {
            return option.value(QStringLiteral("id")).toString();
        }
    }
    return {};
}

void AcpClient::onMessage(const QJsonObject& message)
{
    if (message.contains(QStringLiteral("method"))) {
        if (message.contains(QStringLiteral("id"))) {
            handleServerRequest(message);
        } else {
            handleNotification(message.value(QStringLiteral("method")).toString(),
                               message.value(QStringLiteral("params")).toObject());
        }
        return;
    }

    if (!message.contains(QStringLiteral("id"))) {
        return;
    }

    const int id = message.value(QStringLiteral("id")).toInt(-1);
    auto it = m_pending.find(id);
    if (it == m_pending.end()) {
        return;
    }

    ResponseHandler handler = std::move(it.value());
    m_pending.erase(it);
    handler(message.value(QStringLiteral("result")), message.value(QStringLiteral("error")).toObject());
}

void AcpClient::handleServerRequest(const QJsonObject& message)
{
    const QJsonValue id = message.value(QStringLiteral("id"));
    const QString method = message.value(QStringLiteral("method")).toString();
    const QJsonObject params = message.value(QStringLiteral("params")).toObject();

    if (method == QStringLiteral("session/request_permission")) {
        emit permissionRequested(id, params.value(QStringLiteral("toolCall")).toObject(),
                                 params.value(QStringLiteral("options")).toArray());
        return;
    }

    if (method == QStringLiteral("fs/read_text_file")) {
        const QString path = params.value(QStringLiteral("path")).toString();
        if (!pathAllowed(path)) {
            replyError(id, -32602, tr("Path outside the workspace"));
            return;
        }

        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            replyError(id, -32603, tr("Cannot read file"));
            return;
        }

        emit fileRead(path);
        replyToServer(id, QJsonObject{{QStringLiteral("content"), QString::fromUtf8(file.readAll())}});
        return;
    }

    if (method == QStringLiteral("fs/write_text_file")) {
        const QString path = params.value(QStringLiteral("path")).toString();
        if (!pathAllowed(path)) {
            replyError(id, -32602, tr("Path outside the workspace"));
            return;
        }

        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            replyError(id, -32603, tr("Cannot write file"));
            return;
        }

        file.write(params.value(QStringLiteral("content")).toString().toUtf8());
        emit fileWritten(path);
        replyToServer(id, QJsonValue::Null);
        return;
    }

    if (method.startsWith(QStringLiteral("terminal/"))) {
        replyError(id, -32601, tr("Terminal is not supported by this client"));
        return;
    }

    replyToServer(id, QJsonValue::Null);
}

void AcpClient::handleNotification(const QString& method, const QJsonObject& params)
{
    if (method != QStringLiteral("session/update")) {
        return;
    }

    // One agent process can host several sessions across tasks. Updates from
    // an older or cancelled session must not leak into the current chat.
    const QString sessionId = params.value(QStringLiteral("sessionId")).toString();
    if (!sessionId.isEmpty() && sessionId != m_sessionId && sessionId != m_loadingSessionId) {
        return;
    }

    const QJsonObject update = params.value(QStringLiteral("update")).toObject();
    const QString kind = update.value(QStringLiteral("sessionUpdate")).toString();

    if (kind == QStringLiteral("agent_message_chunk") || kind == QStringLiteral("agent_thought_chunk")) {
        const QJsonValue content = update.value(QStringLiteral("content"));
        QString text;
        if (content.isObject()) {
            text = content.toObject().value(QStringLiteral("text")).toString();
        } else if (content.isArray()) {
            for (const QJsonValue& value : content.toArray()) {
                text += value.toObject().value(QStringLiteral("text")).toString();
            }
        }

        if (!text.isEmpty()) {
            if (kind == QStringLiteral("agent_message_chunk")) {
                emit messageChunk(text);
            } else {
                emit thoughtChunk(text);
            }
        }
        return;
    }

    if (kind == QStringLiteral("tool_call")) {
        emit toolCallStarted(
            update.value(QStringLiteral("toolCallId")).toString(), update.value(QStringLiteral("title")).toString(),
            update.value(QStringLiteral("kind")).toString(), update.value(QStringLiteral("status")).toString());
        emit toolCallChanged(update);
        return;
    }

    if (kind == QStringLiteral("tool_call_update")) {
        emit toolCallUpdated(update.value(QStringLiteral("toolCallId")).toString(),
                             update.value(QStringLiteral("title")).toString(),
                             update.value(QStringLiteral("status")).toString());
        emit toolCallChanged(update);
        return;
    }

    if (kind.startsWith(QStringLiteral("subagent"))) {
        emit subagentUpdate(update);
        return;
    }

    if (kind == QStringLiteral("config_option_update")) {
        const QJsonArray options = update.value(QStringLiteral("configOptions")).toArray();
        if (!options.isEmpty()) {
            applyConfigOptions(options);
            emit modelsChanged();
            emit modesChanged();
            emit thoughtLevelsChanged();
        }
    }
}

void AcpClient::sendRequest(const QString& method, const QJsonObject& params, ResponseHandler handler)
{
    const int id = m_nextId++;
    m_pending.insert(id, std::move(handler));

    m_transport->send(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params},
    });
}

void AcpClient::sendNotification(const QString& method, const QJsonObject& params)
{
    m_transport->send(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params},
    });
}

void AcpClient::replyToServer(const QJsonValue& id, const QJsonValue& result)
{
    m_transport->send(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("result"), result},
    });
}

void AcpClient::replyError(const QJsonValue& id, int code, const QString& message)
{
    m_transport->send(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("error"), QJsonObject{{QStringLiteral("code"), code}, {QStringLiteral("message"), message}}},
    });
}

bool AcpClient::pathAllowed(const QString& path) const
{
    // Qt paths use '/' even on Windows, where canonical paths may also differ in drive-letter case.
    const QString root = QDir::fromNativeSeparators(QFileInfo(m_config.workingDirectory).canonicalFilePath());
    QString target = QDir::fromNativeSeparators(QFileInfo(path).canonicalFilePath());
    if (target.isEmpty()) {
        target = QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath());
    }
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

    return !root.isEmpty() &&
           (target.compare(root, kPathCase) == 0 || target.startsWith(root + QLatin1Char('/'), kPathCase));
}

} // namespace loom
