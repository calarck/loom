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
        if (const toml::table* servers = table["lsp"]["servers"].as_table()) {
            for (const auto& [key, value] : *servers) {
                if (auto text = value.value<std::string>()) {
                    m_settings.lspServerOverrides.insert(QString::fromStdString(std::string(key.str())),
                                                         QString::fromStdString(*text));
                }
            }
        }
        if (auto value = table["agents"]["use_worktree"].value<bool>()) {
            m_settings.agentUseWorktree = *value;
        }
        if (auto value = table["mcp"]["enabled"].value<bool>()) {
            m_settings.mcpEnabled = *value;
        }
        if (auto value = table["mcp"]["port"].value<int64_t>()) {
            m_settings.mcpPort = int(*value);
        }
        if (auto value = table["updates"]["url"].value<std::string>()) {
            m_settings.updateUrl = QString::fromStdString(*value);
        }
        if (auto value = table["workspace"]["last_project"].value<std::string>()) {
            m_settings.lastProject = QString::fromStdString(*value);
        }
        if (auto value = table["workspace"]["last_file"].value<std::string>()) {
            m_settings.lastFile = QString::fromStdString(*value);
        }
        if (auto value = table["agents"]["custom_command"].value<std::string>()) {
            m_settings.customAgentCommand = QString::fromStdString(*value);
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
        if (const toml::table* trust = table["project_trust"].as_table()) {
            for (const auto& [key, value] : *trust) {
                if (auto text = value.value<std::string>()) {
                    m_settings.projectTrust.insert(QString::fromStdString(std::string(key.str())),
                                                   QString::fromStdString(*text));
                }
            }
        }
        if (const toml::table* anchors = table["tool_windows"]["anchors"].as_table()) {
            for (const auto& [key, value] : *anchors) {
                if (auto text = value.value<std::string>()) {
                    m_settings.toolWindowAnchors.insert(QString::fromStdString(std::string(key.str())),
                                                        QString::fromStdString(*text));
                }
            }
        }
        if (auto value = table["tool_windows"]["active_layout"].value<std::string>()) {
            m_settings.activeToolWindowLayout = QString::fromStdString(*value);
        }
        if (auto value = table["tool_windows"]["left_stripe_width"].value<int64_t>()) {
            m_settings.leftStripeWidth = int(*value);
        }
        if (auto value = table["tool_windows"]["right_stripe_width"].value<int64_t>()) {
            m_settings.rightStripeWidth = int(*value);
        }
        if (const toml::table* layouts = table["tool_windows"]["layouts"].as_table()) {
            for (const auto& [name, value] : *layouts) {
                const toml::table* anchors = value.as_table();
                if (!anchors) {
                    continue;
                }
                QHash<QString, QString> layout;
                for (const auto& [id, anchor] : *anchors) {
                    if (auto text = anchor.value<std::string>()) {
                        layout.insert(QString::fromStdString(std::string(id.str())), QString::fromStdString(*text));
                    }
                }
                m_settings.toolWindowLayouts.insert(QString::fromStdString(std::string(name.str())), layout);
            }
        }
        if (const toml::table* sessions = table["project_sessions"].as_table()) {
            for (const auto& [key, value] : *sessions) {
                const toml::table* session = value.as_table();
                if (!session) {
                    continue;
                }

                ProjectSession data;
                data.activeFile = QString::fromStdString((*session)["active_file"].value<std::string>().value_or(""));
                if (const toml::array* files = (*session)["open_files"].as_array()) {
                    for (const auto& file : *files) {
                        if (auto text = file.value<std::string>()) {
                            data.openFiles.append(QString::fromStdString(*text));
                        }
                    }
                }
                m_settings.projectSessions.insert(QString::fromStdString(std::string(key.str())), data);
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

    toml::table projectTrust;
    for (auto it = m_settings.projectTrust.cbegin(); it != m_settings.projectTrust.cend(); ++it) {
        projectTrust.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::table toolWindowAnchors;
    for (auto it = m_settings.toolWindowAnchors.cbegin(); it != m_settings.toolWindowAnchors.cend(); ++it) {
        toolWindowAnchors.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::table toolWindowLayouts;
    for (auto it = m_settings.toolWindowLayouts.cbegin(); it != m_settings.toolWindowLayouts.cend(); ++it) {
        toml::table anchors;
        for (auto anchor = it.value().cbegin(); anchor != it.value().cend(); ++anchor) {
            anchors.insert(anchor.key().toStdString(), anchor.value().toStdString());
        }
        toolWindowLayouts.insert(it.key().toStdString(), std::move(anchors));
    }

    toml::table projectSessions;
    for (auto it = m_settings.projectSessions.cbegin(); it != m_settings.projectSessions.cend(); ++it) {
        toml::array files;
        for (const QString& file : it.value().openFiles) {
            files.push_back(file.toStdString());
        }
        projectSessions.insert(it.key().toStdString(),
                               toml::table{
                                   {QStringLiteral("open_files").toStdString(), std::move(files)},
                                   {QStringLiteral("active_file").toStdString(), it.value().activeFile.toStdString()},
                               });
    }

    toml::table lspServers;
    for (auto it = m_settings.lspServerOverrides.cbegin(); it != m_settings.lspServerOverrides.cend(); ++it) {
        lspServers.insert(it.key().toStdString(), it.value().toStdString());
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
        {QStringLiteral("lsp").toStdString(),
         toml::table{
             {QStringLiteral("servers").toStdString(), std::move(lspServers)},
         }},
        {QStringLiteral("agents").toStdString(),
         toml::table{
             {QStringLiteral("use_worktree").toStdString(), m_settings.agentUseWorktree},
             {QStringLiteral("custom_command").toStdString(), m_settings.customAgentCommand.toStdString()},
         }},
        {QStringLiteral("mcp").toStdString(),
         toml::table{
             {QStringLiteral("enabled").toStdString(), m_settings.mcpEnabled},
             {QStringLiteral("port").toStdString(), m_settings.mcpPort},
         }},
        {QStringLiteral("updates").toStdString(),
         toml::table{
             {QStringLiteral("url").toStdString(), m_settings.updateUrl.toStdString()},
         }},
        {QStringLiteral("workspace").toStdString(),
         toml::table{
             {QStringLiteral("last_project").toStdString(), m_settings.lastProject.toStdString()},
             {QStringLiteral("last_file").toStdString(), m_settings.lastFile.toStdString()},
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
        {QStringLiteral("project_trust").toStdString(), std::move(projectTrust)},
        {QStringLiteral("tool_windows").toStdString(),
         toml::table{
             {QStringLiteral("anchors").toStdString(), std::move(toolWindowAnchors)},
             {QStringLiteral("active_layout").toStdString(), m_settings.activeToolWindowLayout.toStdString()},
             {QStringLiteral("left_stripe_width").toStdString(), m_settings.leftStripeWidth},
             {QStringLiteral("right_stripe_width").toStdString(), m_settings.rightStripeWidth},
             {QStringLiteral("layouts").toStdString(), std::move(toolWindowLayouts)},
         }},
        {QStringLiteral("project_sessions").toStdString(), std::move(projectSessions)},
    };

    std::ofstream stream(path.toStdString());
    stream << table;
}

QString SettingsService::configPath() const
{
    if (!m_configPathOverride.isEmpty()) {
        return m_configPathOverride;
    }
    const QString environmentDirectory = qEnvironmentVariable("LOOM_CONFIG_DIR");
    if (!environmentDirectory.isEmpty()) {
        return environmentDirectory + QStringLiteral("/settings.toml");
    }
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           QStringLiteral("/loom/settings.toml");
}

void SettingsService::setConfigPathForTests(const QString& path) { m_configPathOverride = path; }

} // namespace loom
