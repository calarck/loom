// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QColor>
#include <QHash>
#include <QIcon>
#include <QObject>
#include <QStringList>
#include <QVector>

#include <functional>

namespace loom {

class PluginHost;

struct PluginLanguage
{
    QStringList extensions;
    QString id;
    QString name;
    QString syntax;
};

struct PluginCommand
{
    QString id;
    QString title;
};

struct PluginToolWindow
{
    QString id;
    QString title;
    QString commandId;
};

struct PluginInfo
{
    QString id;
    QString name;
    QString version;
    QString description;
    QString author;
    QString type;
    QString path;
    bool enabled = false;
    QHash<QString, QColor> themeOverrides;
    QHash<QString, QString> icons;
    QVector<PluginLanguage> languages;
    QStringList capabilities;
    QString runtimeProgram;
    QStringList runtimeArguments;
    QString wasmModule;
    QVector<PluginCommand> commands;
    QVector<PluginToolWindow> toolWindows;
};

class PluginManager : public QObject
{
    Q_OBJECT

public:
    explicit PluginManager(QObject* parent = nullptr);

    void setProjectRoot(const QString& root);
    void setSearchPaths(const QStringList& paths);
    void reload();

    QVector<PluginInfo> plugins() const;
    void setEnabled(const QString& id, bool enabled);
    QHash<QString, QColor> activeThemeOverrides() const;
    QIcon icon(const QString& name) const;
    void executeCommand(const QString& commandId, std::function<void(bool, const QString&)> callback);

signals:
    void pluginsChanged();
    void themeOverridesChanged(const QHash<QString, QColor>& overrides);
    void commandOutput(const QString& text);

private:
    QStringList defaultSearchPaths() const;
    void applyLanguageContributions();

    QVector<PluginInfo> m_plugins;
    QHash<QString, PluginHost*> m_hosts;
    QString m_projectRoot;
    QStringList m_searchPathsOverride;
    bool m_hasSearchOverride = false;
};

} // namespace loom
