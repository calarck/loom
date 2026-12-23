// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentTask.h"
#include "core/ConflictParser.h"
#include "core/DiffParser.h"
#include "core/LanguageDetector.h"
#include "core/LargeFileBuffer.h"
#include "keymap/ActionRegistry.h"
#include "notifications/NotificationService.h"
#include "plugin/PluginManager.h"
#include "run/RunService.h"
#include "settings/Settings.h"
#include "update/UpdateChecker.h"
#include "vcs/GitCredentials.h"
#include "workbench/Motion.h"
#include "workbench/Theme.h"
#include "workbench/ThemeImporter.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace loom;

TEST_CASE("MCP is opt-in") { REQUIRE_FALSE(Settings{}.mcpEnabled); }

TEST_CASE("settings survive a TOML round trip")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(dir.filePath(QStringLiteral("settings.toml")));

    Settings settings;
    settings.theme = QStringLiteral("light");
    settings.language = QStringLiteral("zh_CN");
    settings.reducedMotion = true;
    settings.importedThemeName = QStringLiteral("Darcula");
    settings.themeOverrides.insert(QStringLiteral("accent"), QStringLiteral("#123456"));
    settings.keymap = QStringLiteral("vscode");
    settings.editorFontSize = 14;
    settings.tabSize = 2;
    settings.keyOverrides.insert(QStringLiteral("edit.find"), QStringLiteral("Ctrl+Shift+F"));
    settings.lspServerOverrides.insert(QStringLiteral("python"), QStringLiteral("/opt/pyright"));
    settings.disabledLspLanguages = {QStringLiteral("javascript")};
    settings.mcpEnabled = false;
    settings.mcpPort = 30000;
    settings.updateUrl = QStringLiteral("https://example.com/latest.json");
    settings.lastProject = QStringLiteral("/tmp/project");
    settings.lastFile = QStringLiteral("/tmp/project/a.py");
    settings.showHiddenFiles = true;
    settings.customAgentCommand = QStringLiteral("opencode acp");
    settings.commitMessageAgent = QStringLiteral("opencode");
    settings.commitMessageModel = QStringLiteral("anthropic/claude-sonnet");
    settings.commitMessageModelName = QStringLiteral("Claude Sonnet");
    settings.commitMessagePrompt = QStringLiteral("Summarize the diff.");
    settings.leftStripeWidth = 80;
    settings.rightStripeWidth = 72;
    settings.projectTrust.insert(QStringLiteral("/tmp/demo"), QStringLiteral("trusted"));
    settings.projectInterpreters.insert(QStringLiteral("/tmp/demo"), QStringLiteral("/tmp/demo/.venv/bin/python"));
    settings.projectNodeVersions.insert(QStringLiteral("/tmp/demo"), QStringLiteral("/opt/node/v20/bin/node"));
    settings.projectPackageManagers.insert(QStringLiteral("/tmp/demo"), QStringLiteral("yarn"));
    settings.projectJdkPaths.insert(QStringLiteral("/tmp/demo"), QStringLiteral("/opt/jdk-21"));
    settings.projectMavenExecutables.insert(QStringLiteral("/tmp/demo"), QStringLiteral("/opt/maven/bin/mvn"));
    settings.projectSpringMainClasses.insert(QStringLiteral("/tmp/demo"),
                                             QStringLiteral("com.example.DemoApplication"));
    settings.projectGitCredentials.insert(QStringLiteral("/tmp/demo"),
                                          GitCredentials{QStringLiteral("alice"), QStringLiteral("secret")});
    settings.projectSessions.insert(QStringLiteral("/tmp/demo"),
                                    ProjectSession{{QStringLiteral("a.py")}, QStringLiteral("a.py")});
    settings.toolWindowAnchors.insert(QStringLiteral("structure"), QStringLiteral("right"));
    settings.toolWindowLayouts.insert(QStringLiteral("Default"),
                                      QHash<QString, QString>{{QStringLiteral("structure"), QStringLiteral("right")}});
    settings.activeToolWindowLayout = QStringLiteral("Default");
    settings.runConfigurations.append(StoredRunConfiguration{QStringLiteral("file:/tmp/project/a.py"),
                                                             QStringLiteral("a.py"),
                                                             QStringLiteral("file"),
                                                             QStringLiteral("python3"),
                                                             {QStringLiteral("a.py")},
                                                             QStringLiteral("/tmp/project")});
    settings.lastRunConfigurationId = QStringLiteral("file:/tmp/project/a.py");

    service.setSettings(settings);
    service.save();

    service.setSettings(Settings{});
    service.load();

    const Settings& loaded = service.settings();
    REQUIRE(loaded.theme == QStringLiteral("light"));
    REQUIRE(loaded.language == QStringLiteral("zh_CN"));
    REQUIRE(loaded.reducedMotion);
    REQUIRE(loaded.importedThemeName == QStringLiteral("Darcula"));
    REQUIRE(loaded.themeOverrides.value(QStringLiteral("accent")) == QStringLiteral("#123456"));
    REQUIRE(loaded.keymap == QStringLiteral("vscode"));
    REQUIRE(loaded.editorFontSize == 14);
    REQUIRE(loaded.tabSize == 2);
    REQUIRE(loaded.keyOverrides.value(QStringLiteral("edit.find")) == QStringLiteral("Ctrl+Shift+F"));
    REQUIRE(loaded.lspServerOverrides.value(QStringLiteral("python")) == QStringLiteral("/opt/pyright"));
    REQUIRE(loaded.disabledLspLanguages == QStringList{QStringLiteral("javascript")});
    REQUIRE(!loaded.mcpEnabled);
    REQUIRE(loaded.mcpPort == 30000);
    REQUIRE(loaded.updateUrl == QStringLiteral("https://example.com/latest.json"));
    REQUIRE(loaded.lastProject == QStringLiteral("/tmp/project"));
    REQUIRE(loaded.lastFile == QStringLiteral("/tmp/project/a.py"));
    REQUIRE(loaded.showHiddenFiles);
    REQUIRE(loaded.customAgentCommand == QStringLiteral("opencode acp"));
    REQUIRE(loaded.commitMessageAgent == QStringLiteral("opencode"));
    REQUIRE(loaded.commitMessageModel == QStringLiteral("anthropic/claude-sonnet"));
    REQUIRE(loaded.commitMessageModelName == QStringLiteral("Claude Sonnet"));
    REQUIRE(loaded.commitMessagePrompt == QStringLiteral("Summarize the diff."));
    REQUIRE(loaded.leftStripeWidth == 80);
    REQUIRE(loaded.rightStripeWidth == 72);
    REQUIRE(loaded.projectTrust.value(QStringLiteral("/tmp/demo")) == QStringLiteral("trusted"));
    REQUIRE(loaded.projectInterpreters.value(QStringLiteral("/tmp/demo")) ==
            QStringLiteral("/tmp/demo/.venv/bin/python"));
    REQUIRE(loaded.projectNodeVersions.value(QStringLiteral("/tmp/demo")) == QStringLiteral("/opt/node/v20/bin/node"));
    REQUIRE(loaded.projectPackageManagers.value(QStringLiteral("/tmp/demo")) == QStringLiteral("yarn"));
    REQUIRE(loaded.projectJdkPaths.value(QStringLiteral("/tmp/demo")) == QStringLiteral("/opt/jdk-21"));
    REQUIRE(loaded.projectMavenExecutables.value(QStringLiteral("/tmp/demo")) == QStringLiteral("/opt/maven/bin/mvn"));
    REQUIRE(loaded.projectSpringMainClasses.value(QStringLiteral("/tmp/demo")) ==
            QStringLiteral("com.example.DemoApplication"));
    REQUIRE(loaded.projectGitCredentials.value(QStringLiteral("/tmp/demo")).username == QStringLiteral("alice"));
    REQUIRE(loaded.projectGitCredentials.value(QStringLiteral("/tmp/demo")).password == QStringLiteral("secret"));
    REQUIRE(loaded.projectSessions.value(QStringLiteral("/tmp/demo")).openFiles == QStringList{QStringLiteral("a.py")});
    REQUIRE(loaded.toolWindowAnchors.value(QStringLiteral("structure")) == QStringLiteral("right"));
    REQUIRE(loaded.toolWindowLayouts.value(QStringLiteral("Default")).value(QStringLiteral("structure")) ==
            QStringLiteral("right"));
    REQUIRE(loaded.activeToolWindowLayout == QStringLiteral("Default"));
    REQUIRE(loaded.runConfigurations.size() == 1);
    REQUIRE(loaded.runConfigurations.first().id == QStringLiteral("file:/tmp/project/a.py"));
    REQUIRE(loaded.runConfigurations.first().program == QStringLiteral("python3"));
    REQUIRE(loaded.runConfigurations.first().arguments == QStringList{QStringLiteral("a.py")});
    REQUIRE(loaded.runConfigurations.first().workingDirectory == QStringLiteral("/tmp/project"));
    REQUIRE(loaded.lastRunConfigurationId == QStringLiteral("file:/tmp/project/a.py"));

    service.setConfigPathForTests({});
}

TEST_CASE("git credentials are stored per project and answered by the helper")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    Settings settings;
    storeGitCredentials(settings, dir.path(), GitCredentials{QStringLiteral("alice"), QStringLiteral("s3cret")});
    REQUIRE(storedGitCredentials(settings, dir.path()).username == QStringLiteral("alice"));
    REQUIRE(storedGitCredentials(settings, dir.path()).password == QStringLiteral("s3cret"));

    storeGitCredentials(settings, dir.path(), GitCredentials{});
    REQUIRE(!storedGitCredentials(settings, dir.path()).isValid());

    REQUIRE(isHttpGitUrl(QStringLiteral("https://example.com/repo.git")));
    REQUIRE(isHttpGitUrl(QStringLiteral("HTTP://example.com/repo.git")));
    REQUIRE(!isHttpGitUrl(QStringLiteral("git@example.com:owner/repo.git")));
    REQUIRE(!isHttpGitUrl(QStringLiteral("ssh://git@example.com/repo.git")));
    REQUIRE(!isHttpGitUrl(QStringLiteral("/srv/git/repo.git")));

    REQUIRE(gitCredentialUsernameFromUrl(QStringLiteral("https://alice@example.com/repo.git")) ==
            QStringLiteral("alice"));
    REQUIRE(gitCredentialUsernameFromUrl(QStringLiteral("https://example.com/repo.git")).isEmpty());

    const QByteArray reply =
        gitCredentialHelperResponse("get", GitCredentials{QStringLiteral("bob"), QStringLiteral("pw\nline")});
    REQUIRE(reply == QByteArrayLiteral("username=bob\npassword=pwline\n"));
    REQUIRE(
        gitCredentialHelperResponse("store", GitCredentials{QStringLiteral("bob"), QStringLiteral("pw")}).isEmpty());
    REQUIRE(
        gitCredentialHelperResponse("erase", GitCredentials{QStringLiteral("bob"), QStringLiteral("pw")}).isEmpty());

    REQUIRE(isGitAuthenticationError("fatal: Authentication failed for 'https://example.com/repo.git/'"));
    REQUIRE(isGitAuthenticationError("remote: Invalid username or password."));
    REQUIRE(isGitAuthenticationError(
        "fatal: could not read Username for 'https://example.com': terminal prompts disabled"));
    REQUIRE(!isGitAuthenticationError("fatal: not a git repository"));
}

TEST_CASE("project interpreter is preferred for run and debug")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    const QString interpreter = dir.filePath(
#ifdef Q_OS_WIN
        QStringLiteral("python.exe")
#else
        QStringLiteral("python")
#endif
    );
    QFile file(interpreter);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("#!/bin/sh\n");
    file.close();
    REQUIRE(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(dir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.projectInterpreters.insert(QFileInfo(dir.path()).canonicalFilePath(), interpreter);
    service.setSettings(settings);

    REQUIRE(pythonInterpreterForProject(dir.path()) == interpreter);

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

TEST_CASE("java main class is derived from package and file name")
{
    const QString source = QStringLiteral("package com.example.app;\n"
                                          "public class Application {\n"
                                          "    public static void main(String[] args) {}\n"
                                          "}\n");
    REQUIRE(javaMainClassFromSource(source, QStringLiteral("/tmp/Application.java")) ==
            QStringLiteral("com.example.app.Application"));
    REQUIRE(javaMainClassFromSource(QStringLiteral("class Helper {}"), QStringLiteral("Helper.java")).isEmpty());
}

TEST_CASE("spring boot run configuration is detected")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    QFile pom(dir.filePath(QStringLiteral("pom.xml")));
    REQUIRE(pom.open(QIODevice::WriteOnly));
    pom.write("<project><artifactId>demo</artifactId>"
              "<build><plugins><plugin><artifactId>spring-boot-maven-plugin</artifactId>"
              "</plugin></plugins></build></project>");
    pom.close();

    const QString sourceDirectory = dir.filePath(QStringLiteral("src/main/java/com/example"));
    REQUIRE(QDir().mkpath(sourceDirectory));
    QFile application(sourceDirectory + QStringLiteral("/DemoApplication.java"));
    REQUIRE(application.open(QIODevice::WriteOnly));
    application.write("@SpringBootApplication\n"
                      "package com.example;\n"
                      "public class DemoApplication {\n"
                      "    public static void main(String[] args) {}\n"
                      "}\n");
    application.close();

    const QString maven = dir.filePath(QStringLiteral("mvn"));
    QFile mavenFile(maven);
    REQUIRE(mavenFile.open(QIODevice::WriteOnly));
    mavenFile.write("#!/bin/sh\n");
    mavenFile.close();
    REQUIRE(mavenFile.setPermissions(mavenFile.permissions() | QFileDevice::ExeOwner));

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(dir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.projectMavenExecutables.insert(QFileInfo(dir.path()).canonicalFilePath(), maven);
    service.setSettings(settings);

    const QVector<RunConfiguration> configurations = detectRunConfigurations(dir.path());
    const auto springBoot =
        std::find_if(configurations.cbegin(), configurations.cend(), [](const RunConfiguration& configuration) {
            return configuration.type == QStringLiteral("springboot");
        });
    REQUIRE(springBoot != configurations.cend());
    REQUIRE(springBoot->name.contains(QStringLiteral("DemoApplication")));
    REQUIRE(springBoot->arguments.contains(QStringLiteral("spring-boot:run")));
    REQUIRE(springBoot->arguments.contains(QStringLiteral("-Dspring-boot.run.main-class=com.example.DemoApplication")));

    service.setSettings(Settings{});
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
    REQUIRE(metrics.stripeWidth == 40);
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

TEST_CASE("task history titles summarize the first prompt")
{
    REQUIRE(summarizeTaskName(QStringLiteral("  修复\n paper trim 方向字段  ")) ==
            QStringLiteral("修复 paper trim 方向字段"));
    REQUIRE(summarizeTaskName(QString()).isEmpty());

    const QString exact = QString(20, QLatin1Char('a'));
    REQUIRE(summarizeTaskName(exact, 20) == exact);

    const QString title = summarizeTaskName(QString(80, QLatin1Char('a')), 20);
    REQUIRE(title.size() == 20);
    REQUIRE(title.endsWith(QChar(0x2026)));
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

TEST_CASE("theme overrides reach ui, syntax and ansi tokens")
{
    Theme::setTokenOverrides({
        {QStringLiteral("accent"), QColor(QStringLiteral("#112233"))},
        {QStringLiteral("syntax.keyword"), QColor(QStringLiteral("#445566"))},
        {QStringLiteral("ansi.red"), QColor(QStringLiteral("#778899"))},
    });

    const ThemeTokens tokens = Theme::tokens(Theme::Variant::Dark);
    REQUIRE(tokens.accent == QColor(QStringLiteral("#112233")));
    REQUIRE(tokens.terminal.red == QColor(QStringLiteral("#778899")));
    REQUIRE(Theme::syntaxColors(Theme::Variant::Dark).keyword == QColor(QStringLiteral("#445566")));

    Theme::setTokenOverrides({});
}

TEST_CASE("terminal palette exposes sixteen colors")
{
    for (auto variant : {Theme::Variant::Dark, Theme::Variant::Light, Theme::Variant::HighContrast}) {
        const TerminalColors terminal = Theme::tokens(variant).terminal;
        QSet<QRgb> unique;
        for (int index = 0; index < 16; ++index) {
            REQUIRE(terminal.ansi(index).isValid());
            unique.insert(terminal.ansi(index).rgb());
        }
        REQUIRE(unique.size() >= 8);
        REQUIRE(terminal.foreground != terminal.background);
    }
}

TEST_CASE("motion honors the duration scale and reduced motion")
{
    Motion::setReducedMotionOverride(false);
    REQUIRE(Motion::milliseconds(Motion::Duration::Fast) == 80);
    REQUIRE(Motion::milliseconds(Motion::Duration::Normal) == 140);
    REQUIRE(Motion::milliseconds(Motion::Duration::Slow) == 220);

    Motion::setReducedMotionOverride(true);
    REQUIRE(Motion::milliseconds(Motion::Duration::Fast) == 0);
    REQUIRE(Motion::milliseconds(Motion::Duration::Normal) == 0);
    REQUIRE(Motion::milliseconds(Motion::Duration::Slow) == 0);

    Motion::setReducedMotionOverride(std::nullopt);
}

TEST_CASE("intellij icls themes import into token overrides")
{
    const QByteArray xml = QByteArrayLiteral(
        "<scheme name=\"Sample\" parent_scheme=\"Darcula\">"
        "<colors><option name=\"CARET_ROW_COLOR\" value=\"2b2d30\"/></colors>"
        "<attributes>"
        "<option name=\"DEFAULT_KEYWORD\"><value><option name=\"FOREGROUND\" value=\"cc7832\"/></value></option>"
        "<option name=\"DIFF_INSERTED\"><value><option name=\"BACKGROUND\" value=\"1e3a1e\"/></value></option>"
        "</attributes></scheme>");

    QString error;
    const ImportedTheme imported = ThemeImporter::fromData(xml, QStringLiteral("icls"), &error);
    REQUIRE(error.isEmpty());
    REQUIRE(imported.name == QStringLiteral("Sample"));
    REQUIRE(imported.parentScheme == QStringLiteral("Darcula"));
    REQUIRE(imported.overrides.value(QStringLiteral("editorCurrentLine")) == QColor(QStringLiteral("#2b2d30")));
    REQUIRE(imported.overrides.value(QStringLiteral("syntax.keyword")) == QColor(QStringLiteral("#cc7832")));
    REQUIRE(imported.overrides.value(QStringLiteral("diffAdded")) == QColor(QStringLiteral("#1e3a1e")));
}

TEST_CASE("json editor schemes import into token overrides")
{
    const QByteArray json = QByteArrayLiteral("{\"name\":\"JsonScheme\",\"colors\":{\"Editor.background\":\"#101010\","
                                              "\"Terminal.ansiColor.red\":\"#ff0000\",\"Diff.modified\":\"#203040\"}}");

    QString error;
    const ImportedTheme imported = ThemeImporter::fromData(json, QStringLiteral("json"), &error);
    REQUIRE(error.isEmpty());
    REQUIRE(imported.name == QStringLiteral("JsonScheme"));
    REQUIRE(imported.overrides.value(QStringLiteral("editorBackground")) == QColor(QStringLiteral("#101010")));
    REQUIRE(imported.overrides.value(QStringLiteral("ansi.red")) == QColor(QStringLiteral("#ff0000")));
    REQUIRE(imported.overrides.value(QStringLiteral("diffModified")) == QColor(QStringLiteral("#203040")));
}

TEST_CASE("large file buffer pages lines by offset")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("large.txt"));

    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    for (int line = 0; line < 25; ++line) {
        file.write(QStringLiteral("line %1\r\n").arg(line).toUtf8());
    }
    file.close();

    LargeFileBuffer buffer;
    QString error;
    REQUIRE(buffer.open(path, &error));
    REQUIRE(error.isEmpty());
    REQUIRE(buffer.lineCount() == 25);
    REQUIRE(buffer.lineEnding() == QStringLiteral("CRLF"));
    REQUIRE(buffer.pageCount(10) == 3);

    const QStringList first = buffer.readLines(0, 10);
    REQUIRE(first.size() == 10);
    REQUIRE(first.first() == QStringLiteral("line 0"));
    REQUIRE(first.last() == QStringLiteral("line 9"));

    const QStringList last = buffer.readLines(20, 10);
    REQUIRE(last.size() == 5);
    REQUIRE(last.last() == QStringLiteral("line 24"));
    REQUIRE(buffer.readLines(25, 10).isEmpty());
}

TEST_CASE("project node executable must exist")
{
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString node = dir.filePath(
#ifdef Q_OS_WIN
        QStringLiteral("node.exe")
#else
        QStringLiteral("node")
#endif
    );
    QFile file(node);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.close();
    REQUIRE(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));

    const QString projectRoot = QFileInfo(dir.path()).canonicalFilePath();
    Settings settings;
    settings.projectNodeVersions.insert(projectRoot, node);
    REQUIRE(projectNodeExecutable(settings, projectRoot) == node);

    settings.projectNodeVersions.insert(projectRoot, dir.filePath(QStringLiteral("missing")));
    REQUIRE(projectNodeExecutable(settings, projectRoot).isEmpty());
}
