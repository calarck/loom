// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "mcp/McpStdioBridge.h"

#include "mcp/McpHttpServer.h"

#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTcpSocket>
#include <QThread>

#include <cstdio>
#include <iostream>
#include <string>

namespace loom {

McpStdioBridge::McpStdioBridge(QObject* parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

McpStdioBridge::~McpStdioBridge()
{
    if (m_readerThread) {
        if (m_readerThread->isRunning()) {
            m_readerThread->wait(1000);
        }
        delete m_readerThread;
        m_readerThread = nullptr;
    }
}

bool McpStdioBridge::connectToRunningInstance(QString* errorMessage)
{
    QFile file(McpHttpServer::discoveryFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("No running Loom instance");
        }
        return false;
    }

    const QJsonObject data = QJsonDocument::fromJson(file.readAll()).object();
    const int port = data.value(QStringLiteral("port")).toInt();
    const QString token = data.value(QStringLiteral("token")).toString();
    if (port <= 0 || token.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Invalid MCP discovery file");
        }
        return false;
    }

    QTcpSocket probe;
    probe.connectToHost(QHostAddress::LocalHost, quint16(port));
    if (!probe.waitForConnected(300)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Running Loom instance is not reachable");
        }
        return false;
    }
    probe.disconnectFromHost();

    m_url = QUrl(QStringLiteral("http://127.0.0.1:%1/mcp").arg(port));
    m_token = token;
    return true;
}

void McpStdioBridge::start()
{
    m_readerThread = QThread::create([this] {
        std::string line;
        while (std::getline(std::cin, line)) {
            const QByteArray bytes = QByteArray::fromStdString(line);
            QMetaObject::invokeMethod(this, [this, bytes] { queueLine(bytes); }, Qt::QueuedConnection);
        }
        QMetaObject::invokeMethod(
            this,
            [this] {
                m_eof = true;
                if (!m_busy && m_queue.isEmpty()) {
                    emit finished();
                }
            },
            Qt::QueuedConnection);
    });
    m_readerThread->start();
}

void McpStdioBridge::queueLine(const QByteArray& line)
{
    if (line.trimmed().isEmpty()) {
        return;
    }
    m_queue.enqueue(line);
    sendNext();
}

void McpStdioBridge::sendNext()
{
    if (m_busy) {
        return;
    }
    if (m_queue.isEmpty()) {
        if (m_eof) {
            emit finished();
        }
        return;
    }

    m_busy = true;
    const QByteArray payload = m_queue.dequeue();

    QNetworkRequest request(m_url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());

    QNetworkReply* reply = m_network->post(request, payload);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const QByteArray body = reply->readAll();
        if (!body.isEmpty()) {
            std::fwrite(body.constData(), 1, size_t(body.size()), stdout);
            std::fwrite("\n", 1, 1, stdout);
            std::fflush(stdout);
        } else if (reply->error() != QNetworkReply::NoError) {
            const QByteArray error = reply->errorString().toUtf8();
            std::fwrite(error.constData(), 1, size_t(error.size()), stderr);
            std::fwrite("\n", 1, 1, stderr);
        }
        reply->deleteLater();
        m_busy = false;
        sendNext();
    });
}

} // namespace loom
