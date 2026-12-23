// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "settings/Settings.h"

#include <QDebug>
#include <QDir>
#include <QFile>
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
        if (auto value = table["appearance"]["reduce_motion"].value<bool>()) {
            m_settings.reducedMotion = *value;
        }
        if (auto value = table["appearance"]["imported_theme"].value<std::string>()) {
            m_settings.importedThemeName = QString::fromStdString(*value);
        }
        if (const toml::table* overrides = table["appearance"]["theme_overrides"].as_table()) {
            for (const auto& [key, value] : *overrides) {
                if (auto text = value.value<std::string>()) {
                    m_settings.themeOverrides.insert(QString::fromStdString(std::string(key.str())),
                                                     QString::fromStdString(*text));
                }
            }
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
        if (const toml::array* disabled = table["lsp"]["disabled"].as_array()) {
            for (const auto& item : *disabled) {
                if (auto text = item.value<std::string>()) {
                    m_settings.disabledLspLanguages.append(QString::fromStdString(*text));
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
        if (auto value = table["workspace"]["show_hidden_files"].value<bool>()) {
            m_settings.showHiddenFiles = *value;
        }
        if (auto value = table["agents"]["custom_command"].value<std::string>()) {
            m_settings.customAgentCommand = QString::fromStdString(*value);
        }
        if (auto value = table["commit_message"]["agent"].value<std::string>()) {
            m_settings.commitMessageAgent = QString::fromStdString(*value);
        }
        if (auto value = table["commit_message"]["model"].value<std::string>()) {
            m_settings.commitMessageModel = QString::fromStdString(*value);
        }
        if (auto value = table["commit_message"]["model_name"].value<std::string>()) {
            m_settings.commitMessageModelName = QString::fromStdString(*value);
        }
        if (auto value = table["commit_message"]["prompt"].value<std::string>()) {
            m_settings.commitMessagePrompt = QString::fromStdString(*value);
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
        if (const toml::table* credentials = table["project_git_credentials"].as_table()) {
            for (const auto& [key, value] : *credentials) {
                const toml::table* entry = value.as_table();
                if (!entry) {
                    continue;
                }
                GitCredentials gitCredentials;
                gitCredentials.username =
                    QString::fromStdString((*entry)["username"].value<std::string>().value_or(""));
                gitCredentials.password =
                    QString::fromStdString((*entry)["password"].value<std::string>().value_or(""));
                if (!gitCredentials.username.isEmpty()) {
                    m_settings.projectGitCredentials.insert(QString::fromStdString(std::string(key.str())),
                                                            gitCredentials);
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
        if (const toml::table* interpreters = table["project_interpreters"].as_table()) {
            for (const auto& [key, value] : *interpreters) {
                if (auto text = value.value<std::string>()) {
                    m_settings.projectInterpreters.insert(QString::fromStdString(std::string(key.str())),
                                                          QString::fromStdString(*text));
                }
            }
        }
        if (const toml::table* nodeVersions = table["project_node_versions"].as_table()) {
            for (const auto& [key, value] : *nodeVersions) {
                if (auto text = value.value<std::string>()) {
                    m_settings.projectNodeVersions.insert(QString::fromStdString(std::string(key.str())),
                                                          QString::fromStdString(*text));
                }
            }
        }
        if (const toml::table* managers = table["project_package_managers"].as_table()) {
            for (const auto& [key, value] : *managers) {
                if (auto text = value.value<std::string>()) {
                    m_settings.projectPackageManagers.insert(QString::fromStdString(std::string(key.str())),
                                                             QString::fromStdString(*text));
                }
            }
        }
        if (const toml::table* jdkPaths = table["project_jdk_paths"].as_table()) {
            for (const auto& [key, value] : *jdkPaths) {
                if (auto text = value.value<std::string>()) {
                    m_settings.projectJdkPaths.insert(QString::fromStdString(std::string(key.str())),
                                                      QString::fromStdString(*text));
                }
            }
        }
        if (const toml::table* mavenExecutables = table["project_maven_executables"].as_table()) {
            for (const auto& [key, value] : *mavenExecutables) {
                if (auto text = value.value<std::string>()) {
                    m_settings.projectMavenExecutables.insert(QString::fromStdString(std::string(key.str())),
                                                              QString::fromStdString(*text));
                }
            }
        }
        if (const toml::table* mainClasses = table["project_spring_main_classes"].as_table()) {
            for (const auto& [key, value] : *mainClasses) {
                if (auto text = value.value<std::string>()) {
                    m_settings.projectSpringMainClasses.insert(QString::fromStdString(std::string(key.str())),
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
        if (const toml::array* runs = table["run_configurations"].as_array()) {
            for (const auto& item : *runs) {
                const toml::table* entry = item.as_table();
                if (!entry) {
                    continue;
                }
                StoredRunConfiguration configuration;
                configuration.id = QString::fromStdString((*entry)["id"].value<std::string>().value_or(""));
                configuration.name = QString::fromStdString((*entry)["name"].value<std::string>().value_or(""));
                configuration.type = QString::fromStdString((*entry)["type"].value<std::string>().value_or(""));
                configuration.program = QString::fromStdString((*entry)["program"].value<std::string>().value_or(""));
                configuration.workingDirectory =
                    QString::fromStdString((*entry)["working_directory"].value<std::string>().value_or(""));
                if (const toml::array* arguments = (*entry)["arguments"].as_array()) {
                    for (const auto& argument : *arguments) {
                        if (auto text = argument.value<std::string>()) {
                            configuration.arguments.append(QString::fromStdString(*text));
                        }
                    }
                }
                if (!configuration.id.isEmpty()) {
                    m_settings.runConfigurations.append(configuration);
                }
            }
        }
        if (auto value = table["last_run_configuration"].value<std::string>()) {
            m_settings.lastRunConfigurationId = QString::fromStdString(*value);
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

    toml::table themeOverrides;
    for (auto it = m_settings.themeOverrides.cbegin(); it != m_settings.themeOverrides.cend(); ++it) {
        themeOverrides.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::array recent;
    for (const QString& project : m_settings.recentProjects) {
        recent.push_back(project.toStdString());
    }

    toml::array enabledPlugins;
    for (const QString& plugin : m_settings.enabledPlugins) {
        enabledPlugins.push_back(plugin.toStdString());
    }

    toml::table projectGitCredentials;
    for (auto it = m_settings.projectGitCredentials.cbegin(); it != m_settings.projectGitCredentials.cend(); ++it) {
        projectGitCredentials.insert(it.key().toStdString(),
                                     toml::table{
                                         {QStringLiteral("username").toStdString(), it.value().username.toStdString()},
                                         {QStringLiteral("password").toStdString(), it.value().password.toStdString()},
                                     });
    }

    toml::table projectTrust;
    for (auto it = m_settings.projectTrust.cbegin(); it != m_settings.projectTrust.cend(); ++it) {
        projectTrust.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::table projectInterpreters;
    for (auto it = m_settings.projectInterpreters.cbegin(); it != m_settings.projectInterpreters.cend(); ++it) {
        projectInterpreters.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::table projectNodeVersions;
    for (auto it = m_settings.projectNodeVersions.cbegin(); it != m_settings.projectNodeVersions.cend(); ++it) {
        projectNodeVersions.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::table projectPackageManagers;
    for (auto it = m_settings.projectPackageManagers.cbegin(); it != m_settings.projectPackageManagers.cend(); ++it) {
        projectPackageManagers.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::table projectJdkPaths;
    for (auto it = m_settings.projectJdkPaths.cbegin(); it != m_settings.projectJdkPaths.cend(); ++it) {
        projectJdkPaths.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::table projectMavenExecutables;
    for (auto it = m_settings.projectMavenExecutables.cbegin(); it != m_settings.projectMavenExecutables.cend(); ++it) {
        projectMavenExecutables.insert(it.key().toStdString(), it.value().toStdString());
    }

    toml::table projectSpringMainClasses;
    for (auto it = m_settings.projectSpringMainClasses.cbegin(); it != m_settings.projectSpringMainClasses.cend();
         ++it) {
        projectSpringMainClasses.insert(it.key().toStdString(), it.value().toStdString());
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

    toml::array runConfigurations;
    for (const StoredRunConfiguration& configuration : m_settings.runConfigurations) {
        toml::array arguments;
        for (const QString& argument : configuration.arguments) {
            arguments.push_back(argument.toStdString());
        }
        runConfigurations.push_back(toml::table{
            {QStringLiteral("id").toStdString(), configuration.id.toStdString()},
            {QStringLiteral("name").toStdString(), configuration.name.toStdString()},
            {QStringLiteral("type").toStdString(), configuration.type.toStdString()},
            {QStringLiteral("program").toStdString(), configuration.program.toStdString()},
            {QStringLiteral("arguments").toStdString(), std::move(arguments)},
            {QStringLiteral("working_directory").toStdString(), configuration.workingDirectory.toStdString()},
        });
    }

    toml::array disabledLsp;
    for (const QString& languageId : m_settings.disabledLspLanguages) {
        disabledLsp.push_back(languageId.toStdString());
    }

    const toml::table table{
        {QStringLiteral("appearance").toStdString(),
         toml::table{
             {QStringLiteral("theme").toStdString(), m_settings.theme.toStdString()},
             {QStringLiteral("language").toStdString(), m_settings.language.toStdString()},
             {QStringLiteral("reduce_motion").toStdString(), m_settings.reducedMotion},
             {QStringLiteral("imported_theme").toStdString(), m_settings.importedThemeName.toStdString()},
             {QStringLiteral("theme_overrides").toStdString(), std::move(themeOverrides)},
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
             {QStringLiteral("disabled").toStdString(), std::move(disabledLsp)},
         }},
        {QStringLiteral("agents").toStdString(),
         toml::table{
             {QStringLiteral("use_worktree").toStdString(), m_settings.agentUseWorktree},
             {QStringLiteral("custom_command").toStdString(), m_settings.customAgentCommand.toStdString()},
         }},
        {QStringLiteral("commit_message").toStdString(),
         toml::table{
             {QStringLiteral("agent").toStdString(), m_settings.commitMessageAgent.toStdString()},
             {QStringLiteral("model").toStdString(), m_settings.commitMessageModel.toStdString()},
             {QStringLiteral("model_name").toStdString(), m_settings.commitMessageModelName.toStdString()},
             {QStringLiteral("prompt").toStdString(), m_settings.commitMessagePrompt.toStdString()},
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
             {QStringLiteral("show_hidden_files").toStdString(), m_settings.showHiddenFiles},
         }},
        {QStringLiteral("keymap").toStdString(),
         toml::table{
             {QStringLiteral("preset").toStdString(), m_settings.keymap.toStdString()},
             {QStringLiteral("overrides").toStdString(), std::move(overrides)},
         }},
        {QStringLiteral("recent_projects").toStdString(), std::move(recent)},
        {QStringLiteral("run_configurations").toStdString(), std::move(runConfigurations)},
        {QStringLiteral("last_run_configuration").toStdString(), m_settings.lastRunConfigurationId.toStdString()},
        {QStringLiteral("plugins").toStdString(),
         toml::table{
             {QStringLiteral("enabled").toStdString(), std::move(enabledPlugins)},
         }},
        {QStringLiteral("project_git_credentials").toStdString(), std::move(projectGitCredentials)},
        {QStringLiteral("project_trust").toStdString(), std::move(projectTrust)},
        {QStringLiteral("project_interpreters").toStdString(), std::move(projectInterpreters)},
        {QStringLiteral("project_node_versions").toStdString(), std::move(projectNodeVersions)},
        {QStringLiteral("project_package_managers").toStdString(), std::move(projectPackageManagers)},
        {QStringLiteral("project_jdk_paths").toStdString(), std::move(projectJdkPaths)},
        {QStringLiteral("project_maven_executables").toStdString(), std::move(projectMavenExecutables)},
        {QStringLiteral("project_spring_main_classes").toStdString(), std::move(projectSpringMainClasses)},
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
    stream.close();
    if (!m_settings.projectGitCredentials.isEmpty()) {
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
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

QString projectNodeExecutable(const Settings& settings, const QString& projectRoot)
{
    const QString configured = settings.projectNodeVersions.value(QFileInfo(projectRoot).canonicalFilePath());
    if (!configured.isEmpty() && QFileInfo(configured).isExecutable()) {
        return configured;
    }
    return {};
}

} // namespace loom
