// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QObject>
#include <QString>

namespace loom {

class McpHttpServer;
class McpServer;

/// Owns the Loom MCP server and lets the workbench start and stop it at runtime.
class McpService : public QObject
{
    Q_OBJECT

public:
    explicit McpService(QObject* parent = nullptr);
    ~McpService() override;

    bool start(const QString& workspaceRoot, quint16 preferredPort, QString* errorMessage = nullptr);
    void stop();
    bool isRunning() const;
    quint16 port() const;

    McpServer* server() const;
    McpHttpServer* httpServer() const;

signals:
    void runningChanged(bool running);

private:
    McpServer* m_server = nullptr;
    McpHttpServer* m_httpServer = nullptr;
};

} // namespace loom
