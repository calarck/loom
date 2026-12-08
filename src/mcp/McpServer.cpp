// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "mcp/McpServer.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QThread>

#include <cstdio>
#include <iostream>
#include <string>

namespace loom {

McpServer::McpServer(QObject* parent) : QObject(parent) {}

McpServer::~McpServer()
{
    if (m_readerThread) {
        if (m_readerThread->isRunning()) {
            m_readerThread->wait(1000);
        }
        delete m_readerThread;
        m_readerThread = nullptr;
    }
}

void McpServer::setWorkspaceRoot(const QString& root) { m_workspace.setRoot(root); }

void McpServer::serveStdio()
{
    m_readerThread = QThread::create([this] {
        std::string line;
        while (std::getline(std::cin, line)) {
            const QByteArray bytes = QByteArray::fromStdString(line);
            QMetaObject::invokeMethod(this, [this, bytes] { processLine(bytes); }, Qt::QueuedConnection);
        }
        QMetaObject::invokeMethod(QCoreApplication::instance(), &QCoreApplication::quit, Qt::QueuedConnection);
    });
    m_readerThread->start();
}

QJsonObject McpServer::handleMessage(const QJsonObject& message, bool* hasResponse)
{
    *hasResponse = false;

    const QJsonValue id = message.value(QStringLiteral("id"));
    const QString method = message.value(QStringLiteral("method")).toString();
    if (method.isEmpty()) {
        return {};
    }

    const QJsonObject params = message.value(QStringLiteral("params")).toObject();
    QJsonObject result;
    QJsonObject error;

    if (method == QStringLiteral("initialize")) {
        result = QJsonObject{
            {QStringLiteral("protocolVersion"),
             params.value(QStringLiteral("protocolVersion")).toString(QStringLiteral("2025-03-26"))},
            {QStringLiteral("capabilities"), QJsonObject{{QStringLiteral("tools"), QJsonObject{}}}},
            {QStringLiteral("serverInfo"), QJsonObject{{QStringLiteral("name"), QStringLiteral("loom")},
                                                       {QStringLiteral("version"), QStringLiteral("0.1.0")}}},
        };
    } else if (method == QStringLiteral("notifications/initialized")) {
        return {};
    } else if (method == QStringLiteral("tools/list")) {
        result = QJsonObject{{QStringLiteral("tools"), m_workspace.toolDefinitions()}};
    } else if (method == QStringLiteral("tools/call")) {
        bool isError = false;
        result = m_workspace.callTool(params.value(QStringLiteral("name")).toString(),
                                      params.value(QStringLiteral("arguments")).toObject(), &isError);
    } else if (method == QStringLiteral("ping") || method == QStringLiteral("logging/setLevel")) {
        result = {};
    } else if (method == QStringLiteral("resources/list")) {
        result = QJsonObject{{QStringLiteral("resources"), QJsonArray{}}};
    } else if (method == QStringLiteral("prompts/list")) {
        result = QJsonObject{{QStringLiteral("prompts"), QJsonArray{}}};
    } else {
        error = QJsonObject{{QStringLiteral("code"), -32601},
                            {QStringLiteral("message"), QStringLiteral("Method not found: %1").arg(method)}};
    }

    if (id.isUndefined() || id.isNull()) {
        return {};
    }

    QJsonObject response{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
    };
    if (error.isEmpty()) {
        response.insert(QStringLiteral("result"), result);
    } else {
        response.insert(QStringLiteral("error"), error);
    }

    *hasResponse = true;
    return response;
}

void McpServer::processLine(const QByteArray& line)
{
    if (line.trimmed().isEmpty()) {
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        return;
    }

    bool hasResponse = false;
    const QJsonObject response = handleMessage(document.object(), &hasResponse);
    if (hasResponse) {
        writeMessage(response);
    }
}

void McpServer::writeMessage(const QJsonObject& message)
{
    const QByteArray payload = QJsonDocument(message).toJson(QJsonDocument::Compact);
    std::fwrite(payload.constData(), 1, size_t(payload.size()), stdout);
    std::fwrite("\n", 1, 1, stdout);
    std::fflush(stdout);
}

} // namespace loom
