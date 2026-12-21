// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "mcp/McpService.h"

#include "mcp/McpHttpServer.h"
#include "mcp/McpServer.h"

#include <QHostAddress>
#include <QtGlobal>

namespace loom {

McpService::McpService(QObject* parent) : QObject(parent), m_server(new McpServer(this)) {}

McpService::~McpService()
{
    if (m_httpServer) {
        delete m_httpServer;
        m_httpServer = nullptr;
    }
}

bool McpService::start(const QString& workspaceRoot, quint16 preferredPort, QString* errorMessage)
{
    if (m_httpServer) {
        return true;
    }

    m_server->setWorkspaceRoot(workspaceRoot);
    auto* httpServer = new McpHttpServer(m_server, this);
    QString error;
    bool listening = false;

    if (preferredPort == 0) {
        listening = httpServer->listen(QHostAddress::LocalHost, 0, &error);
    } else {
        const int startPort = qBound(1024, int(preferredPort), 65535);
        for (int port = startPort; port < startPort + 10 && port <= 65535 && !listening; ++port) {
            error.clear();
            listening = httpServer->listen(QHostAddress::LocalHost, quint16(port), &error);
        }
        if (!listening) {
            error.clear();
            listening = httpServer->listen(QHostAddress::LocalHost, 0, &error);
        }
    }

    if (!listening) {
        if (errorMessage) {
            *errorMessage = error;
        }
        delete httpServer;
        return false;
    }

    QString discoveryError;
    if (!httpServer->publishDiscovery(&discoveryError)) {
        qWarning() << "MCP discovery failed:" << discoveryError;
    }

    m_httpServer = httpServer;
    emit runningChanged(true);
    return true;
}

void McpService::stop()
{
    if (!m_httpServer) {
        return;
    }

    delete m_httpServer;
    m_httpServer = nullptr;
    emit runningChanged(false);
}

bool McpService::isRunning() const { return m_httpServer != nullptr; }

quint16 McpService::port() const { return m_httpServer ? m_httpServer->port() : 0; }

McpServer* McpService::server() const { return m_server; }

McpHttpServer* McpService::httpServer() const { return m_httpServer; }

} // namespace loom
