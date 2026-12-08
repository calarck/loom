// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "settings/Settings.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <toml++/toml.hpp>

#include <fstream>

namespace loom {

SettingsService& SettingsService::instance()
{
    static SettingsService service;
    return service;
}

const Settings& SettingsService::settings() const { return m_settings; }

void SettingsService::setSettings(const Settings& settings)
{
    m_settings = settings;
    emit changed();
}

void SettingsService::load()
{
    m_settings = Settings{};

    const QString path = configPath();
    if (!QFileInfo::exists(path)) {
        return;
    }

    try {
        const toml::table table = toml::parse_file(path.toStdString());

        if (auto value = table["appearance"]["theme"].value<std::string>()) {
            m_settings.theme = QString::fromStdString(*value);
        }
        if (auto value = table["appearance"]["language"].value<std::string>()) {
            m_settings.language = QString::fromStdString(*value);
        }
        if (auto value = table["editor"]["font_family"].value<std::string>()) {
            m_settings.editorFontFamily = QString::fromStdString(*value);
        }
        if (auto value = table["editor"]["font_size"].value<int64_t>()) {
            m_settings.editorFontSize = int(*value);
        }
        if (auto value = table["editor"]["tab_size"].value<int64_t>()) {
            m_settings.tabSize = int(*value);
        }
        if (auto value = table["terminal"]["font_size"].value<int64_t>()) {
            m_settings.terminalFontSize = int(*value);
        }
        if (auto value = table["keymap"]["preset"].value<std::string>()) {
            m_settings.keymap = QString::fromStdString(*value);
        }
        if (const toml::table* overrides = table["keymap"]["overrides"].as_table()) {
            for (const auto& [key, value] : *overrides) {
                if (auto text = value.value<std::string>()) {
                    m_settings.keyOverrides.insert(QString::fromStdString(std::string(key.str())),
                                                   QString::fromStdString(*text));
                }
            }
        }
        if (const toml::array* recent = table["recent_projects"].as_array()) {
            for (const auto& item : *recent) {
                if (auto text = item.value<std::string>()) {
                    m_settings.recentProjects.append(QString::fromStdString(*text));
                }
            }
        }
        if (const toml::array* enabled = table["plugins"]["enabled"].as_array()) {
            for (const auto& item : *enabled) {
                if (auto text = item.value<std::string>()) {
                    m_settings.enabledPlugins.append(QString::fromStdString(*text));
                }
            }
        }
    } catch (const toml::parse_error& error) {
        qWarning() << "Failed to parse settings:" << QString::fromStdString(std::string(error.description()));
    }
}

void SettingsService::save()
{
    const QString path = configPath();
    QDir().mkpath(QFileInfo(path).absolutePath());

    toml::table overrides;
    for (auto it = m_settings.keyOverrides.cbegin(); it != m_settings.keyOverrides.cend(); ++it) {
        overrides.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::array recent;
    for (const QString& project : m_settings.recentProjects) {
        recent.push_back(project.toStdString());
    }

    toml::array enabledPlugins;
    for (const QString& plugin : m_settings.enabledPlugins) {
        enabledPlugins.push_back(plugin.toStdString());
    }

    const toml::table table{
        {QStringLiteral("appearance").toStdString(),
         toml::table{
             {QStringLiteral("theme").toStdString(), m_settings.theme.toStdString()},
             {QStringLiteral("language").toStdString(), m_settings.language.toStdString()},
         }},
        {QStringLiteral("editor").toStdString(),
         toml::table{
             {QStringLiteral("font_family").toStdString(), m_settings.editorFontFamily.toStdString()},
             {QStringLiteral("font_size").toStdString(), m_settings.editorFontSize},
             {QStringLiteral("tab_size").toStdString(), m_settings.tabSize},
         }},
        {QStringLiteral("terminal").toStdString(),
         toml::table{
             {QStringLiteral("font_size").toStdString(), m_settings.terminalFontSize},
         }},
        {QStringLiteral("keymap").toStdString(),
         toml::table{
             {QStringLiteral("preset").toStdString(), m_settings.keymap.toStdString()},
             {QStringLiteral("overrides").toStdString(), std::move(overrides)},
         }},
        {QStringLiteral("recent_projects").toStdString(), std::move(recent)},
        {QStringLiteral("plugins").toStdString(),
         toml::table{
             {QStringLiteral("enabled").toStdString(), std::move(enabledPlugins)},
         }},
    };

    std::ofstream stream(path.toStdString());
    stream << table;
}

QString SettingsService::configPath() const
{
    if (!m_configPathOverride.isEmpty()) {
        return m_configPathOverride;
    }
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           QStringLiteral("/loom/settings.toml");
}

void SettingsService::setConfigPathForTests(const QString& path) { m_configPathOverride = path; }

} // namespace loom
