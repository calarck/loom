// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QColor>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVector>

namespace loom {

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

signals:
    void pluginsChanged();
    void themeOverridesChanged(const QHash<QString, QColor>& overrides);

private:
    QStringList defaultSearchPaths() const;

    QVector<PluginInfo> m_plugins;
    QString m_projectRoot;
    QStringList m_searchPathsOverride;
    bool m_hasSearchOverride = false;
};

} // namespace loom
