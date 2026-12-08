// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

namespace loom {

struct ProjectSession
{
    QStringList openFiles;
    QString activeFile;
};

struct Settings
{
    QString theme = QStringLiteral("dark");
    QString language = QStringLiteral("en");
    QString keymap = QStringLiteral("idea");
    QHash<QString, QString> keyOverrides;
    QString editorFontFamily;
    int editorFontSize = 11;
    int tabSize = 4;
    int terminalFontSize = 11;
    QHash<QString, QString> lspServerOverrides;
    bool agentUseWorktree = true;
    bool mcpEnabled = true;
    int mcpPort = 26371;
    QString updateUrl;
    QString lastProject;
    QString lastFile;
    QString customAgentCommand;
    QStringList recentProjects;
    QStringList enabledPlugins;
    QHash<QString, QString> projectTrust;
    QHash<QString, QString> toolWindowAnchors;
    QHash<QString, QHash<QString, QString>> toolWindowLayouts;
    QString activeToolWindowLayout;
    int leftStripeWidth = 58;
    int rightStripeWidth = 58;
    QHash<QString, ProjectSession> projectSessions;
};

class SettingsService : public QObject
{
    Q_OBJECT

public:
    static SettingsService& instance();

    const Settings& settings() const;
    void setSettings(const Settings& settings);

    void load();
    void save();
    QString configPath() const;
    void setConfigPathForTests(const QString& path);

signals:
    void changed();

private:
    SettingsService() = default;

    Settings m_settings;
    QString m_configPathOverride;
};

} // namespace loom
