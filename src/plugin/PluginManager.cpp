// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "plugin/PluginManager.h"

#include "settings/Settings.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

#include <toml++/toml.hpp>

#include <algorithm>

namespace loom {

PluginManager::PluginManager(QObject* parent) : QObject(parent) {}

void PluginManager::setProjectRoot(const QString& root)
{
    m_projectRoot = root;
    reload();
}

void PluginManager::setSearchPaths(const QStringList& paths)
{
    m_searchPathsOverride = paths;
    m_hasSearchOverride = true;
    reload();
}

void PluginManager::reload()
{
    QHash<QString, PluginInfo> byId;
    static const QRegularExpression validId(QStringLiteral("^[a-z0-9][a-z0-9._-]*$"));

    const QStringList searchPaths = m_hasSearchOverride ? m_searchPathsOverride : defaultSearchPaths();
    for (const QString& basePath : searchPaths) {
        const QFileInfoList entries = QDir(basePath).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo& entry : entries) {
            const QString manifestPath = entry.absoluteFilePath() + QStringLiteral("/plugin.toml");
            if (!QFileInfo::exists(manifestPath)) {
                continue;
            }

            try {
                const toml::table table = toml::parse_file(manifestPath.toStdString());
                PluginInfo info;
                info.id = QString::fromStdString(table["id"].value<std::string>().value_or(""));
                if (!validId.match(info.id).hasMatch()) {
                    continue;
                }

                info.name = QString::fromStdString(table["name"].value<std::string>().value_or(""));
                info.version = QString::fromStdString(table["version"].value<std::string>().value_or(""));
                info.description = QString::fromStdString(table["description"].value<std::string>().value_or(""));
                info.author = QString::fromStdString(table["author"].value<std::string>().value_or(""));
                info.type = QString::fromStdString(table["type"].value<std::string>().value_or(""));
                info.path = entry.absoluteFilePath();

                if (const toml::table* theme = table["theme"].as_table()) {
                    for (const auto& [key, value] : *theme) {
                        if (key.str() == "base") {
                            continue;
                        }
                        if (auto text = value.value<std::string>()) {
                            const QColor color(QString::fromStdString(*text));
                            if (color.isValid()) {
                                info.themeOverrides.insert(QString::fromStdString(std::string(key.str())), color);
                            }
                        }
                    }
                }

                byId.insert(info.id, info);
            } catch (const toml::parse_error&) {
                continue;
            }
        }
    }

    const Settings& settings = SettingsService::instance().settings();
    m_plugins.clear();
    for (auto it = byId.begin(); it != byId.end(); ++it) {
        it->enabled = settings.enabledPlugins.contains(it->id);
        m_plugins.append(it.value());
    }

    std::sort(m_plugins.begin(), m_plugins.end(), [](const PluginInfo& left, const PluginInfo& right) {
        return left.name.localeAwareCompare(right.name) < 0;
    });

    emit pluginsChanged();
}

QVector<PluginInfo> PluginManager::plugins() const { return m_plugins; }

void PluginManager::setEnabled(const QString& id, bool enabled)
{
    Settings settings = SettingsService::instance().settings();
    if (enabled) {
        if (!settings.enabledPlugins.contains(id)) {
            settings.enabledPlugins.append(id);
        }
    } else {
        settings.enabledPlugins.removeAll(id);
    }
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();

    for (PluginInfo& plugin : m_plugins) {
        if (plugin.id == id) {
            plugin.enabled = enabled;
        }
    }

    emit pluginsChanged();
    emit themeOverridesChanged(activeThemeOverrides());
}

QHash<QString, QColor> PluginManager::activeThemeOverrides() const
{
    QHash<QString, QColor> overrides;
    for (const PluginInfo& plugin : m_plugins) {
        if (!plugin.enabled) {
            continue;
        }
        for (auto it = plugin.themeOverrides.cbegin(); it != plugin.themeOverrides.cend(); ++it) {
            overrides.insert(it.key(), it.value());
        }
    }
    return overrides;
}

QStringList PluginManager::defaultSearchPaths() const
{
    QStringList paths;
    paths.append(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
                 QStringLiteral("/loom/plugins"));
    if (!m_projectRoot.isEmpty()) {
        paths.append(m_projectRoot + QStringLiteral("/.loom/plugins"));
    }
    return paths;
}

} // namespace loom
