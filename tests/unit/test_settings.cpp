// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentTaskStore.h"
#include "core/ConflictParser.h"
#include "core/DiffParser.h"
#include "core/LanguageDetector.h"
#include "keymap/ActionRegistry.h"
#include "notifications/NotificationService.h"
#include "plugin/PluginManager.h"
#include "settings/Settings.h"
#include "update/UpdateChecker.h"
#include "workbench/Theme.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>

using namespace loom;

TEST_CASE("settings survive a TOML round trip")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(dir.filePath(QStringLiteral("settings.toml")));

    Settings settings;
    settings.theme = QStringLiteral("light");
    settings.language = QStringLiteral("zh_CN");
    settings.keymap = QStringLiteral("vscode");
    settings.editorFontSize = 14;
    settings.tabSize = 2;
    settings.keyOverrides.insert(QStringLiteral("edit.find"), QStringLiteral("Ctrl+Shift+F"));
    settings.lspServerOverrides.insert(QStringLiteral("python"), QStringLiteral("/opt/pyright"));
    settings.mcpEnabled = false;
    settings.mcpPort = 30000;
    settings.updateUrl = QStringLiteral("https://example.com/latest.json");
    settings.lastProject = QStringLiteral("/tmp/project");
    settings.lastFile = QStringLiteral("/tmp/project/a.py");
    settings.customAgentCommand = QStringLiteral("opencode acp");
    settings.leftStripeWidth = 80;
    settings.rightStripeWidth = 72;
    settings.projectTrust.insert(QStringLiteral("/tmp/demo"), QStringLiteral("trusted"));
    settings.projectSessions.insert(QStringLiteral("/tmp/demo"),
                                    ProjectSession{{QStringLiteral("a.py")}, QStringLiteral("a.py")});
    settings.toolWindowAnchors.insert(QStringLiteral("structure"), QStringLiteral("right"));
    settings.toolWindowLayouts.insert(QStringLiteral("Default"),
                                      QHash<QString, QString>{{QStringLiteral("structure"), QStringLiteral("right")}});
    settings.activeToolWindowLayout = QStringLiteral("Default");

    service.setSettings(settings);
    service.save();

    service.setSettings(Settings{});
    service.load();

    const Settings& loaded = service.settings();
    REQUIRE(loaded.theme == QStringLiteral("light"));
    REQUIRE(loaded.language == QStringLiteral("zh_CN"));
    REQUIRE(loaded.keymap == QStringLiteral("vscode"));
    REQUIRE(loaded.editorFontSize == 14);
    REQUIRE(loaded.tabSize == 2);
    REQUIRE(loaded.keyOverrides.value(QStringLiteral("edit.find")) == QStringLiteral("Ctrl+Shift+F"));
    REQUIRE(loaded.lspServerOverrides.value(QStringLiteral("python")) == QStringLiteral("/opt/pyright"));
    REQUIRE(!loaded.mcpEnabled);
    REQUIRE(loaded.mcpPort == 30000);
    REQUIRE(loaded.updateUrl == QStringLiteral("https://example.com/latest.json"));
    REQUIRE(loaded.lastProject == QStringLiteral("/tmp/project"));
    REQUIRE(loaded.lastFile == QStringLiteral("/tmp/project/a.py"));
    REQUIRE(loaded.customAgentCommand == QStringLiteral("opencode acp"));
    REQUIRE(loaded.leftStripeWidth == 80);
    REQUIRE(loaded.rightStripeWidth == 72);
    REQUIRE(loaded.projectTrust.value(QStringLiteral("/tmp/demo")) == QStringLiteral("trusted"));
    REQUIRE(loaded.projectSessions.value(QStringLiteral("/tmp/demo")).openFiles == QStringList{QStringLiteral("a.py")});
    REQUIRE(loaded.toolWindowAnchors.value(QStringLiteral("structure")) == QStringLiteral("right"));
    REQUIRE(loaded.toolWindowLayouts.value(QStringLiteral("Default")).value(QStringLiteral("structure")) ==
            QStringLiteral("right"));
    REQUIRE(loaded.activeToolWindowLayout == QStringLiteral("Default"));

    service.setConfigPathForTests({});
}

TEST_CASE("shortcut lists serialize")
{
    const QList<QKeySequence> shortcuts{QKeySequence(QStringLiteral("Ctrl+B")), QKeySequence(Qt::Key_F12)};
    const QString text = ActionRegistry::shortcutsToString(shortcuts);
    REQUIRE(ActionRegistry::shortcutsFromString(text) == shortcuts);
}

TEST_CASE("unified diff parsing")
{
    const QString diff = QStringLiteral("diff --git a/a.py b/a.py\n"
                                        "--- a/a.py\n"
                                        "+++ b/a.py\n"
                                        "@@ -1,2 +1,3 @@\n"
                                        " line1\n"
                                        "-old\n"
                                        "+new\n"
                                        "+extra\n"
                                        "@@ -10,1 +11,1 @@\n"
                                        "-x\n"
                                        "+y\n");

    const QVector<FileDiff> files = parseUnifiedDiff(diff);
    REQUIRE(files.size() == 1);
    REQUIRE(files.first().path == QStringLiteral("a.py"));
    REQUIRE(files.first().hunks.size() == 2);
    REQUIRE(files.first().hunks.first().oldStart == 1);
    REQUIRE(files.first().hunks.last().newStart == 11);

    const QString patch = buildHunkPatch(files.first(), {1});
    REQUIRE(patch.contains(QStringLiteral("@@ -10,1 +11,1 @@")));
    REQUIRE(!patch.contains(QStringLiteral("@@ -1,2 +1,3 @@")));
}

TEST_CASE("conflict markers parse and resolve")
{
    const QString text = QStringLiteral("before\n"
                                        "<<<<<<< HEAD\n"
                                        "ours\n"
                                        "=======\n"
                                        "theirs\n"
                                        ">>>>>>> branch\n"
                                        "after\n");

    const ConflictDocument document = parseConflicts(text);
    REQUIRE(document.conflicts.size() == 1);
    REQUIRE(document.conflicts.first().ours == QStringList{QStringLiteral("ours")});
    REQUIRE(document.conflicts.first().theirs == QStringList{QStringLiteral("theirs")});

    REQUIRE(resolveConflicts(document, {0}) == QStringLiteral("before\nours\nafter\n"));
    REQUIRE(resolveConflicts(document, {1}) == QStringLiteral("before\ntheirs\nafter\n"));
    REQUIRE(resolveConflicts(document, {2}) == QStringLiteral("before\nours\ntheirs\nafter\n"));
}

TEST_CASE("update version comparison")
{
    REQUIRE(UpdateChecker::isNewerVersion(QStringLiteral("0.1.0"), QStringLiteral("0.2.0")));
    REQUIRE(!UpdateChecker::isNewerVersion(QStringLiteral("0.2.0"), QStringLiteral("0.2.0")));
    REQUIRE(!UpdateChecker::isNewerVersion(QStringLiteral("0.3.0"), QStringLiteral("0.2.9")));
    REQUIRE(UpdateChecker::isNewerVersion(QStringLiteral("1.0.0"), QStringLiteral("1.0.1")));
}

TEST_CASE("theme metrics match the design contract")
{
    const ThemeMetrics metrics = Theme::metrics();
    REQUIRE(metrics.islandGap == 6);
    REQUIRE(metrics.islandRadius == 10);
    REQUIRE(metrics.stripeWidth == 58);
    REQUIRE(metrics.titleBarHeight == 40);
    REQUIRE(metrics.statusBarHeight == 32);
    REQUIRE(metrics.rowHeight == 24);
    REQUIRE(metrics.controlHeight == 28);
    REQUIRE(metrics.tabHeight == 28);
    REQUIRE(metrics.tabBarHeight == 38);
    REQUIRE(metrics.fontSizeUi == 13);
    REQUIRE(metrics.fontSizeCode == 13);
}

TEST_CASE("theme variants include high contrast")
{
    const ThemeTokens highContrast = Theme::tokens(Theme::Variant::HighContrast);
    REQUIRE(highContrast.frame == QColor(QStringLiteral("#000000")));
    REQUIRE(highContrast.text == QColor(QStringLiteral("#ffffff")));
    REQUIRE(Theme::fromName(QStringLiteral("high-contrast")) == Theme::Variant::HighContrast);
    REQUIRE(Theme::name(Theme::Variant::Light) == QStringLiteral("light"));
}

TEST_CASE("notification history and activation")
{
    NotificationService& service = NotificationService::instance();
    service.clear();

    bool activated = false;
    service.notify(QStringLiteral("info"), QStringLiteral("Title"), QStringLiteral("Message"), QStringLiteral("Open"),
                   [&activated] { activated = true; });

    REQUIRE(service.history().size() == 1);
    service.activate(service.history().first().id);
    REQUIRE(activated);

    service.clear();
    REQUIRE(service.history().isEmpty());
}

TEST_CASE("agent tasks persist to disk")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    AgentTaskStore store(dir.filePath(QStringLiteral("tasks")));

    AgentTask task;
    task.id = QStringLiteral("task-1");
    task.name = QStringLiteral("Test task");
    task.agentName = QStringLiteral("Mock Agent");
    task.workingDirectory = dir.path();
    task.sessionId = QStringLiteral("session-1");
    task.status = QStringLiteral("ready");
    task.createdAt = QDateTime::currentDateTimeUtc();
    task.updatedAt = task.createdAt;
    task.messages.append(AgentTaskMessage{QStringLiteral("user"), QStringLiteral("hello"), task.createdAt});

    REQUIRE(store.save(task));

    const QVector<AgentTask> loaded = store.loadAll();
    REQUIRE(loaded.size() == 1);
    REQUIRE(loaded.first().id == QStringLiteral("task-1"));
    REQUIRE(loaded.first().messages.size() == 1);
    REQUIRE(loaded.first().messages.first().text == QStringLiteral("hello"));

    REQUIRE(store.remove(QStringLiteral("task-1")));
    REQUIRE(store.loadAll().isEmpty());
}

TEST_CASE("plugins load and contribute theme overrides")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    const QString pluginDir = dir.filePath(QStringLiteral("plugins/sample"));
    REQUIRE(QDir().mkpath(pluginDir));

    QFile manifest(pluginDir + QStringLiteral("/plugin.toml"));
    REQUIRE(manifest.open(QIODevice::WriteOnly));
    manifest.write("id = \"sample.theme\"\n"
                   "name = \"Sample Theme\"\n"
                   "version = \"1.0.0\"\n"
                   "description = \"test theme\"\n"
                   "type = \"theme\"\n"
                   "\n"
                   "[theme]\n"
                   "frame = \"#112233\"\n"
                   "accent = \"#445566\"\n"
                   "\n"
                   "[icons]\n"
                   "file = \"icons/file.svg\"\n"
                   "\n"
                   "[[languages]]\n"
                   "extensions = [\"sample\"]\n"
                   "id = \"sample\"\n"
                   "name = \"Sample Lang\"\n"
                   "syntax = \"python\"\n");
    manifest.close();

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(dir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    PluginManager manager;
    manager.setSearchPaths({dir.filePath(QStringLiteral("plugins"))});
    REQUIRE(manager.plugins().size() == 1);
    REQUIRE(!manager.plugins().first().enabled);

    manager.setEnabled(QStringLiteral("sample.theme"), true);
    const QHash<QString, QColor> overrides = manager.activeThemeOverrides();
    REQUIRE(overrides.value(QStringLiteral("frame")) == QColor(QStringLiteral("#112233")));
    REQUIRE(overrides.value(QStringLiteral("accent")) == QColor(QStringLiteral("#445566")));
    REQUIRE(languageNameForPath(QStringLiteral("x.sample")) == QStringLiteral("Sample Lang"));
    REQUIRE(syntaxLanguageIdForPath(QStringLiteral("x.sample")) == QStringLiteral("python"));
    REQUIRE(manager.plugins().first().icons.value(QStringLiteral("file")).endsWith(QStringLiteral("file.svg")));

    PluginManager reloaded;
    reloaded.setSearchPaths({dir.filePath(QStringLiteral("plugins"))});
    REQUIRE(reloaded.plugins().first().enabled);

    reloaded.setEnabled(QStringLiteral("sample.theme"), false);
    REQUIRE(languageNameForPath(QStringLiteral("x.sample")) == QStringLiteral("Plain Text"));

    service.setConfigPathForTests({});
}
