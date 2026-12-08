// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace loom {

class McpWorkspace
{
public:
    explicit McpWorkspace(QString root = {});

    void setRoot(const QString& root);
    QString root() const;

    QJsonArray toolDefinitions() const;
    QJsonObject callTool(const QString& name, const QJsonObject& arguments, bool* isError) const;

private:
    QString resolvePath(const QString& path) const;
    QStringList listFiles() const;

    QString m_root;
};

} // namespace loom
