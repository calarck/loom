// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "plugin/PluginManager.h"

#include "core/LanguageDetector.h"
#include "plugin/PluginHost.h"
#include "plugin/WasmPluginHost.h"
#include "settings/Settings.h"

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QIcon>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>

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

                if (const toml::table* icons = table["icons"].as_table()) {
                    for (const auto& [key, value] : *icons) {
                        if (auto text = value.value<std::string>()) {
                            info.icons.insert(QString::fromStdString(std::string(key.str())),
                                              QDir(entry.absoluteFilePath()).filePath(QString::fromStdString(*text)));
                        }
                    }
                }

                if (const toml::array* languages = table["languages"].as_array()) {
                    for (const auto& node : *languages) {
                        const toml::table* language = node.as_table();
                        if (!language) {
                            continue;
                        }
                        PluginLanguage contribution;
                        contribution.id = QString::fromStdString((*language)["id"].value<std::string>().value_or(""));
                        contribution.name =
                            QString::fromStdString((*language)["name"].value<std::string>().value_or(""));
                        contribution.syntax =
                            QString::fromStdString((*language)["syntax"].value<std::string>().value_or(""));
                        if (const toml::array* extensions = (*language)["extensions"].as_array()) {
                            for (const auto& extension : *extensions) {
                                if (auto text = extension.value<std::string>()) {
                                    contribution.extensions.append(QString::fromStdString(*text));
                                }
                            }
                        }
                        if (!contribution.extensions.isEmpty()) {
                            info.languages.append(contribution);
                        }
                    }
                }

                if (const toml::table* runtime = table["runtime"].as_table()) {
                    info.runtimeProgram =
                        QString::fromStdString((*runtime)["program"].value<std::string>().value_or(""));
                    if (const toml::array* arguments = (*runtime)["args"].as_array()) {
                        for (const auto& argument : *arguments) {
                            if (auto text = argument.value<std::string>()) {
                                info.runtimeArguments.append(QString::fromStdString(*text));
                            }
                        }
                    }
                }

                if (const toml::table* wasm = table["wasm"].as_table()) {
                    const QString module = QString::fromStdString((*wasm)["module"].value<std::string>().value_or(""));
                    if (!module.isEmpty()) {
                        info.wasmModule = QDir(entry.absoluteFilePath()).filePath(module);
                    }
                }

                if (const toml::array* capabilities = table["capabilities"].as_array()) {
                    for (const auto& capability : *capabilities) {
                        if (auto text = capability.value<std::string>()) {
                            info.capabilities.append(QString::fromStdString(*text));
                        }
                    }
                }
                const auto addCapability = [&info](const QString& capability) {
                    if (!info.capabilities.contains(capability)) {
                        info.capabilities.append(capability);
                    }
                };
                if (!info.runtimeProgram.isEmpty()) {
                    addCapability(QStringLiteral("runtime"));
                }
                if (!info.wasmModule.isEmpty()) {
                    addCapability(QStringLiteral("wasm"));
                }
                if (!info.icons.isEmpty()) {
                    addCapability(QStringLiteral("icons"));
                }
                if (!info.languages.isEmpty()) {
                    addCapability(QStringLiteral("languages"));
                }
                if (!info.themeOverrides.isEmpty()) {
                    addCapability(QStringLiteral("theme"));
                }

                if (const toml::array* commands = table["commands"].as_array()) {
                    for (const auto& node : *commands) {
                        const toml::table* command = node.as_table();
                        if (!command) {
                            continue;
                        }
                        const QString id = QString::fromStdString((*command)["id"].value<std::string>().value_or(""));
                        const QString title =
                            QString::fromStdString((*command)["title"].value<std::string>().value_or(""));
                        if (!id.isEmpty()) {
                            info.commands.append(PluginCommand{id, title});
                        }
                    }
                }

                if (const toml::array* toolWindows = table["tool_windows"].as_array()) {
                    for (const auto& node : *toolWindows) {
                        const toml::table* toolWindow = node.as_table();
                        if (!toolWindow) {
                            continue;
                        }
                        PluginToolWindow window;
                        window.id = QString::fromStdString((*toolWindow)["id"].value<std::string>().value_or(""));
                        window.title = QString::fromStdString((*toolWindow)["title"].value<std::string>().value_or(""));
                        window.commandId =
                            QString::fromStdString((*toolWindow)["command"].value<std::string>().value_or(""));
                        if (!window.id.isEmpty() && !window.commandId.isEmpty()) {
                            info.toolWindows.append(window);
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

    applyLanguageContributions();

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

    applyLanguageContributions();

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

QIcon PluginManager::icon(const QString& name) const
{
    for (const PluginInfo& plugin : m_plugins) {
        if (!plugin.enabled) {
            continue;
        }
        const QString path = plugin.icons.value(name);
        if (!path.isEmpty()) {
            const QIcon icon(path);
            if (!icon.isNull()) {
                return icon;
            }
        }
    }
    return {};
}

void PluginManager::executeCommand(const QString& commandId, std::function<void(bool, const QString&)> callback)
{
    for (const PluginInfo& plugin : m_plugins) {
        if (!plugin.enabled) {
            continue;
        }
        for (const PluginCommand& command : plugin.commands) {
            if (command.id != commandId) {
                continue;
            }
            if (!plugin.wasmModule.isEmpty()) {
                const QString wasmPath = plugin.wasmModule;
                const QByteArray request = QJsonDocument(QJsonObject{{QStringLiteral("command"), command.id},
                                                                     {QStringLiteral("arguments"), QJsonObject{}}})
                                               .toJson(QJsonDocument::Compact);

                auto* watcher = new QFutureWatcher<QPair<bool, QString>>(this);
                connect(watcher, &QFutureWatcherBase::finished, this, [watcher, callback = std::move(callback)] {
                    const auto result = watcher->result();
                    watcher->deleteLater();
                    callback(result.first, result.second);
                });
                watcher->setFuture(QtConcurrent::run([wasmPath, request]() -> QPair<bool, QString> {
                    QString error;
                    const QByteArray response = WasmPluginHost::execute(wasmPath, request, &error);
                    if (!error.isEmpty()) {
                        return {false, error};
                    }
                    return {true, QString::fromUtf8(response)};
                }));
                return;
            }

            if (plugin.runtimeProgram.isEmpty()) {
                callback(false, tr("Plugin has no runtime"));
                return;
            }

            PluginHost* host = m_hosts.value(plugin.id);
            if (!host) {
                host = new PluginHost(plugin.runtimeProgram, plugin.runtimeArguments, plugin.path, this);
                connect(host, &PluginHost::message, this, &PluginManager::commandOutput);
                QString error;
                if (!host->start(plugin.id, &error)) {
                    delete host;
                    callback(false, error);
                    return;
                }
                m_hosts.insert(plugin.id, host);
            }

            host->execute(command.id, std::move(callback));
            return;
        }
    }

    callback(false, tr("Unknown plugin command"));
}

void PluginManager::applyLanguageContributions()
{
    clearExtraLanguages();
    for (const PluginInfo& plugin : m_plugins) {
        if (!plugin.enabled) {
            continue;
        }
        for (const PluginLanguage& language : plugin.languages) {
            for (const QString& extension : language.extensions) {
                registerExtraLanguage(extension, language.id, language.name, language.syntax);
            }
        }
    }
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
