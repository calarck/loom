// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "plugin/PluginHost.h"

#include "lsp/JsonRpcTransport.h"

#include <QJsonDocument>

namespace loom {

PluginHost::PluginHost(QString program, QStringList arguments, QString workingDirectory, QObject* parent)
    : QObject(parent), m_transport(new JsonRpcTransport(this)), m_program(std::move(program)),
      m_arguments(std::move(arguments)), m_workingDirectory(std::move(workingDirectory))
{
    m_transport->setFraming(JsonRpcTransport::Framing::NewlineDelimited);
    connect(m_transport, &JsonRpcTransport::started, this, &PluginHost::onStarted);
    connect(m_transport, &JsonRpcTransport::messageReceived, this, &PluginHost::onMessage);
    connect(m_transport, &JsonRpcTransport::errorOccurred, this, &PluginHost::message);
}

PluginHost::~PluginHost()
{
    if (m_transport) {
        m_transport->stop();
    }
}

bool PluginHost::start(const QString& pluginId, QString* errorMessage)
{
    m_pluginId = pluginId;
    return m_transport->start(m_program, m_arguments, m_workingDirectory, errorMessage);
}

bool PluginHost::isReady() const { return m_ready; }

void PluginHost::execute(const QString& commandId, std::function<void(bool, const QString&)> callback)
{
    if (!m_ready) {
        m_pendingCommands.enqueue(PendingCommand{commandId, std::move(callback)});
        return;
    }

    sendRequest(QStringLiteral("executeCommand"),
                QJsonObject{{QStringLiteral("command"), commandId}, {QStringLiteral("arguments"), QJsonObject{}}},
                [callback](const QJsonValue& result, const QJsonObject& error) {
                    if (!error.isEmpty()) {
                        callback(false, error.value(QStringLiteral("message")).toString());
                        return;
                    }
                    QString text;
                    if (result.isString()) {
                        text = result.toString();
                    } else if (result.isObject()) {
                        text = result.toObject().value(QStringLiteral("message")).toString();
                        if (text.isEmpty()) {
                            text = QString::fromUtf8(QJsonDocument(result.toObject()).toJson(QJsonDocument::Compact));
                        }
                    } else {
                        text = result.toVariant().toString();
                    }
                    callback(true, text);
                });
}

void PluginHost::onStarted()
{
    const QJsonObject params{
        {QStringLiteral("apiVersion"), 1},
        {QStringLiteral("pluginId"), m_pluginId},
    };

    sendRequest(QStringLiteral("initialize"), params, [this](const QJsonValue&, const QJsonObject& error) {
        if (!error.isEmpty()) {
            emit message(error.value(QStringLiteral("message")).toString());
            return;
        }
        m_ready = true;
        m_transport->send(QJsonObject{
            {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
            {QStringLiteral("method"), QStringLiteral("activate")},
            {QStringLiteral("params"), QJsonObject{}},
        });
        flushPending();
    });
}

void PluginHost::flushPending()
{
    while (!m_pendingCommands.isEmpty()) {
        const PendingCommand pending = m_pendingCommands.dequeue();
        execute(pending.commandId, pending.callback);
    }
}

void PluginHost::onMessage(const QJsonObject& message)
{
    if (message.contains(QStringLiteral("method"))) {
        const QString method = message.value(QStringLiteral("method")).toString();
        const QJsonObject params = message.value(QStringLiteral("params")).toObject();

        if (method == QStringLiteral("showMessage")) {
            emit this->message(params.value(QStringLiteral("text")).toString());
        }

        if (message.contains(QStringLiteral("id"))) {
            replyToServer(message.value(QStringLiteral("id")), QJsonValue::Null);
        }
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

void PluginHost::sendRequest(const QString& method, const QJsonObject& params, ResponseHandler handler)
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

void PluginHost::replyToServer(const QJsonValue& id, const QJsonValue& result)
{
    m_transport->send(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("result"), result},
    });
}

} // namespace loom
