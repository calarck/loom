// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "keymap/ActionRegistry.h"
#include "settings/Settings.h"

#include <QAction>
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

    service.setConfigPathForTests({});
}

TEST_CASE("shortcut lists serialize")
{
    const QList<QKeySequence> shortcuts{QKeySequence(QStringLiteral("Ctrl+B")), QKeySequence(Qt::Key_F12)};
    const QString text = ActionRegistry::shortcutsToString(shortcuts);
    REQUIRE(ActionRegistry::shortcutsFromString(text) == shortcuts);
}
