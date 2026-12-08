// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QHostAddress>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

class QTcpServer;
class QTcpSocket;

namespace loom {

class McpServer;

class McpHttpServer : public QObject
{
    Q_OBJECT

public:
    explicit McpHttpServer(McpServer* mcp, QObject* parent = nullptr);
    ~McpHttpServer() override;

    bool listen(const QHostAddress& address, quint16 port, QString* errorMessage);
    void close();

    quint16 port() const;
    QString token() const;
    void setToken(const QString& token);

    bool publishDiscovery(QString* errorMessage) const;
    void unpublishDiscovery() const;
    static QString discoveryFilePath();

    void broadcastNotification(const QJsonObject& message);

private:
    void onNewConnection();
    void readClient(QTcpSocket* socket);
    void startSse(QTcpSocket* socket);
    void handleRequest(QTcpSocket* socket, const QByteArray& method, const QByteArray& path,
                       const QHash<QByteArray, QByteArray>& headers, const QByteArray& body);
    void sendResponse(QTcpSocket* socket, int status, const QByteArray& reason, const QByteArray& body,
                      const QByteArray& contentType = QByteArrayLiteral("application/json"));

    QTcpServer* m_server = nullptr;
    McpServer* m_mcp = nullptr;
    QString m_token;
    QList<QTcpSocket*> m_sseClients;
};

} // namespace loom
