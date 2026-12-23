// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace loom {

struct GitCredentials
{
    QString username;
    QString password;

    bool isValid() const { return !username.trimmed().isEmpty() && !password.isEmpty(); }
    bool operator==(const GitCredentials& other) const = default;
};

struct ProjectSession
{
    QStringList openFiles;
    QString activeFile;
};

/// A run configuration persisted across sessions (file runs and edited ones).
struct StoredRunConfiguration
{
    QString id;
    QString name;
    QString type;
    QString program;
    QStringList arguments;
    QString workingDirectory;
};

struct Settings
{
    QString theme = QStringLiteral("dark");
    QString language = QStringLiteral("en");
    bool reducedMotion = false;
    QString keymap = QStringLiteral("idea");
    QHash<QString, QString> keyOverrides;
    QHash<QString, QString> themeOverrides;
    QString importedThemeName;
    QString editorFontFamily;
    int editorFontSize = 11;
    int tabSize = 4;
    int terminalFontSize = 11;
    QHash<QString, QString> lspServerOverrides;
    QStringList disabledLspLanguages;
    bool agentUseWorktree = false;
    bool mcpEnabled = false;
    int mcpPort = 26371;
    QString updateUrl;
    QString lastProject;
    QString lastFile;
    bool showHiddenFiles = false;
    QString customAgentCommand;
    QString commitMessageAgent;
    QString commitMessageModel;
    QString commitMessageModelName;
    QString commitMessagePrompt;
    QStringList recentProjects;
    QStringList enabledPlugins;
    QHash<QString, GitCredentials> projectGitCredentials;
    QHash<QString, QString> projectTrust;
    QHash<QString, QString> projectInterpreters;
    QHash<QString, QString> projectNodeVersions;
    QHash<QString, QString> projectPackageManagers;
    QHash<QString, QString> projectJdkPaths;
    QHash<QString, QString> projectMavenExecutables;
    QHash<QString, QString> projectSpringMainClasses;
    QHash<QString, QString> toolWindowAnchors;
    QHash<QString, QHash<QString, QString>> toolWindowLayouts;
    QString activeToolWindowLayout;
    int leftStripeWidth = 40;
    int rightStripeWidth = 40;
    QVector<StoredRunConfiguration> runConfigurations;
    QString lastRunConfigurationId;
    QHash<QString, ProjectSession> projectSessions;
};

/// The Node.js executable configured for a project, if it still exists.
QString projectNodeExecutable(const Settings& settings, const QString& projectRoot);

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
