// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QQueue>
#include <QStringList>

#include <functional>

namespace loom {

class JsonRpcTransport;

class PluginHost : public QObject
{
    Q_OBJECT

public:
    explicit PluginHost(QString program, QStringList arguments, QString workingDirectory, QObject* parent = nullptr);
    ~PluginHost() override;

    bool start(const QString& pluginId, QString* errorMessage);
    bool isReady() const;
    void execute(const QString& commandId, std::function<void(bool, const QString&)> callback);

signals:
    void message(const QString& text);

private:
    using ResponseHandler = std::function<void(const QJsonValue&, const QJsonObject&)>;
    struct PendingCommand
    {
        QString commandId;
        std::function<void(bool, const QString&)> callback;
    };

    void onStarted();
    void onMessage(const QJsonObject& message);
    void sendRequest(const QString& method, const QJsonObject& params, ResponseHandler handler);
    void replyToServer(const QJsonValue& id, const QJsonValue& result);
    void flushPending();

    JsonRpcTransport* m_transport = nullptr;
    QString m_program;
    QStringList m_arguments;
    QString m_workingDirectory;
    QString m_pluginId;
    QHash<int, ResponseHandler> m_pending;
    QQueue<PendingCommand> m_pendingCommands;
    int m_nextId = 1;
    bool m_ready = false;
};

} // namespace loom
