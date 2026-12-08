// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "mcp/McpWorkspace.h"

#include <QJsonObject>
#include <QObject>

class QThread;

namespace loom {

class McpServer : public QObject
{
    Q_OBJECT

public:
    explicit McpServer(QObject* parent = nullptr);
    ~McpServer() override;

    void setWorkspaceRoot(const QString& root);
    void serveStdio();

    QJsonObject handleMessage(const QJsonObject& message, bool* hasResponse);

private:
    void processLine(const QByteArray& line);
    void writeMessage(const QJsonObject& message);

    McpWorkspace m_workspace;
    QThread* m_readerThread = nullptr;
};

} // namespace loom
