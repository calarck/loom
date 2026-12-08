// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "mcp/McpWorkspace.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>

#include <functional>

class QThread;

namespace loom {

class McpServer : public QObject
{
    Q_OBJECT

public:
    using ToolHandler = std::function<QString(const QJsonObject& arguments, bool* isError)>;

    explicit McpServer(QObject* parent = nullptr);
    ~McpServer() override;

    void setWorkspaceRoot(const QString& root);
    void registerTool(const QString& name, const QString& description, const QJsonObject& inputSchema,
                      ToolHandler handler);
    void serveStdio();

    QJsonObject handleMessage(const QJsonObject& message, bool* hasResponse);

private:
    struct CustomTool
    {
        QString description;
        QJsonObject inputSchema;
        ToolHandler handler;
    };

    void processLine(const QByteArray& line);
    void writeMessage(const QJsonObject& message);
    QJsonObject toolResult(const QString& text, bool isError) const;

    McpWorkspace m_workspace;
    QHash<QString, CustomTool> m_customTools;
    QStringList m_customToolOrder;
    QThread* m_readerThread = nullptr;
};

} // namespace loom
