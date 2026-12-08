// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "mcp/McpHttpServer.h"

#include "mcp/McpServer.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUuid>

#include <utility>

namespace loom {

McpHttpServer::McpHttpServer(McpServer* mcp, QObject* parent)
    : QObject(parent), m_server(new QTcpServer(this)), m_mcp(mcp),
      m_token(QUuid::createUuid().toString(QUuid::WithoutBraces))
{
    connect(m_server, &QTcpServer::newConnection, this, &McpHttpServer::onNewConnection);
}

McpHttpServer::~McpHttpServer() { unpublishDiscovery(); }

bool McpHttpServer::listen(const QHostAddress& address, quint16 port, QString* errorMessage)
{
    if (!m_server->listen(address, port)) {
        if (errorMessage) {
            *errorMessage = m_server->errorString();
        }
        return false;
    }
    return true;
}

void McpHttpServer::close()
{
    unpublishDiscovery();
    m_server->close();
}

quint16 McpHttpServer::port() const { return m_server->serverPort(); }

QString McpHttpServer::token() const { return m_token; }

void McpHttpServer::setToken(const QString& token) { m_token = token; }

bool McpHttpServer::publishDiscovery(QString* errorMessage) const
{
    if (!m_server->isListening()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("MCP server is not listening");
        }
        return false;
    }

    const QString path = discoveryFilePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Cannot create %1").arg(QFileInfo(path).absolutePath());
        }
        return false;
    }

    const QJsonObject data{
        {QStringLiteral("port"), m_server->serverPort()},
        {QStringLiteral("token"), m_token},
        {QStringLiteral("pid"), double(QCoreApplication::applicationPid())},
        {QStringLiteral("url"), QStringLiteral("http://127.0.0.1:%1/mcp").arg(m_server->serverPort())},
    };

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }
    file.write(QJsonDocument(data).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (errorMessage) {
            *errorMessage = file.errorString();
        }
        return false;
    }
    return true;
}

void McpHttpServer::unpublishDiscovery() const
{
    const QString path = discoveryFilePath();
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }

    const QJsonObject data = QJsonDocument::fromJson(file.readAll()).object();
    file.close();

    if (data.value(QStringLiteral("pid")).toInt() == int(QCoreApplication::applicationPid())) {
        QFile::remove(path);
    }
}

QString McpHttpServer::discoveryFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           QStringLiteral("/loom/mcp/server.json");
}

void McpHttpServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket* socket = m_server->nextPendingConnection();
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { readClient(socket); });
        connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
    }
}

void McpHttpServer::readClient(QTcpSocket* socket)
{
    QByteArray buffer = socket->property("httpBuffer").toByteArray();
    buffer.append(socket->readAll());

    const int headerEnd = buffer.indexOf("\r\n\r\n");
    if (headerEnd < 0) {
        socket->setProperty("httpBuffer", buffer);
        return;
    }

    const QByteArray header = buffer.left(headerEnd);
    const QList<QByteArray> lines = header.split('\n');
    if (lines.isEmpty()) {
        sendResponse(socket, 400, "Bad Request", QByteArrayLiteral("{\"error\":\"bad request\"}"));
        return;
    }

    const QList<QByteArray> requestLine = lines.first().trimmed().split(' ');
    if (requestLine.size() < 2) {
        sendResponse(socket, 400, "Bad Request", QByteArrayLiteral("{\"error\":\"bad request\"}"));
        return;
    }

    QHash<QByteArray, QByteArray> headers;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const int separator = line.indexOf(':');
        if (separator > 0) {
            headers.insert(line.left(separator).trimmed().toLower(), line.mid(separator + 1).trimmed());
        }
    }

    const int contentLength = headers.value("content-length").toInt();
    if (buffer.size() < headerEnd + 4 + contentLength) {
        socket->setProperty("httpBuffer", buffer);
        return;
    }

    const QByteArray body = buffer.mid(headerEnd + 4, contentLength);
    socket->setProperty("httpBuffer", QByteArray());
    handleRequest(socket, requestLine.at(0), requestLine.at(1), headers, body);
}

void McpHttpServer::handleRequest(QTcpSocket* socket, const QByteArray& method, const QByteArray& path,
                                  const QHash<QByteArray, QByteArray>& headers, const QByteArray& body)
{
    const QByteArray cleanPath = path.split('?').first();

    if (method == "OPTIONS") {
        sendResponse(socket, 204, "No Content", QByteArray(), QByteArrayLiteral("text/plain"));
        return;
    }

    if (cleanPath != "/mcp") {
        sendResponse(socket, 404, "Not Found", QByteArrayLiteral("{\"error\":\"not found\"}"));
        return;
    }

    if (method == "GET") {
        const QByteArray authorization = headers.value("authorization");
        if (authorization != "Bearer " + m_token.toUtf8()) {
            sendResponse(socket, 401, "Unauthorized", QByteArrayLiteral("{\"error\":\"unauthorized\"}"));
            return;
        }
        if (!headers.value("accept").contains("text/event-stream")) {
            sendResponse(socket, 406, "Not Acceptable", QByteArrayLiteral("{\"error\":\"use text/event-stream\"}"));
            return;
        }
        startSse(socket);
        return;
    }

    if (method != "POST") {
        sendResponse(socket, 405, "Method Not Allowed", QByteArrayLiteral("{\"error\":\"use POST\"}"));
        return;
    }

    const QByteArray authorization = headers.value("authorization");
    if (authorization != "Bearer " + m_token.toUtf8()) {
        sendResponse(socket, 401, "Unauthorized", QByteArrayLiteral("{\"error\":\"unauthorized\"}"));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || (!document.isObject() && !document.isArray())) {
        sendResponse(socket, 400, "Bad Request", QByteArrayLiteral("{\"error\":\"invalid json\"}"));
        return;
    }

    QJsonArray messages;
    if (document.isArray()) {
        messages = document.array();
    } else {
        messages.append(document.object());
    }

    QJsonArray responses;
    for (const QJsonValue& value : messages) {
        if (!value.isObject()) {
            continue;
        }
        bool hasResponse = false;
        const QJsonObject response = m_mcp->handleMessage(value.toObject(), &hasResponse);
        if (hasResponse) {
            responses.append(response);
        }
    }

    if (responses.isEmpty()) {
        sendResponse(socket, 202, "Accepted", QByteArray());
        return;
    }

    const QJsonDocument responseDocument =
        responses.size() == 1 ? QJsonDocument(responses.first().toObject()) : QJsonDocument(responses);
    sendResponse(socket, 200, "OK", responseDocument.toJson(QJsonDocument::Compact));
}

void McpHttpServer::broadcastNotification(const QJsonObject& message)
{
    const QByteArray payload = QJsonDocument(message).toJson(QJsonDocument::Compact);
    const QByteArray event = "event: message\ndata: " + payload + "\n\n";

    for (QTcpSocket* socket : std::as_const(m_sseClients)) {
        if (socket->state() == QAbstractSocket::ConnectedState) {
            socket->write(event);
        }
    }
}

void McpHttpServer::startSse(QTcpSocket* socket)
{
    socket->write("HTTP/1.1 200 OK\r\n"
                  "Content-Type: text/event-stream\r\n"
                  "Cache-Control: no-cache\r\n"
                  "Connection: keep-alive\r\n"
                  "\r\n");
    m_sseClients.append(socket);
    connect(socket, &QTcpSocket::disconnected, this, [this, socket] { m_sseClients.removeAll(socket); });
}

void McpHttpServer::sendResponse(QTcpSocket* socket, int status, const QByteArray& reason, const QByteArray& body,
                                 const QByteArray& contentType)
{
    QByteArray response;
    response.append("HTTP/1.1 ").append(QByteArray::number(status)).append(' ').append(reason).append("\r\n");
    response.append("Content-Type: ").append(contentType).append("\r\n");
    response.append("Content-Length: ").append(QByteArray::number(body.size())).append("\r\n");
    response.append("Connection: close\r\n");
    if (status == 401) {
        response.append("WWW-Authenticate: Bearer\r\n");
    }
    response.append("\r\n");
    response.append(body);

    socket->write(response);
    socket->disconnectFromHost();
}

} // namespace loom
