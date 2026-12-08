// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "settings/Settings.h"

#include <QDialog>
#include <QHash>

class QComboBox;
class QFontComboBox;
class QListWidget;
class QSpinBox;
class QStackedWidget;
class QTreeWidget;

namespace loom {

class ActionRegistry;
class PluginManager;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(ActionRegistry* registry, PluginManager* pluginManager, QWidget* parent = nullptr);

protected:
    void accept() override;
    void reject() override;

private:
    QWidget* buildAppearancePage();
    QWidget* buildEditorPage();
    QWidget* buildKeymapPage();
    QWidget* buildPluginsPage();
    void refreshShortcutTree();
    void changeShortcut();

    ActionRegistry* m_registry = nullptr;
    PluginManager* m_pluginManager = nullptr;
    Settings m_originalSettings;
    QHash<QString, QString> m_overrides;

    QListWidget* m_categories = nullptr;
    QStackedWidget* m_pages = nullptr;
    QComboBox* m_theme = nullptr;
    QComboBox* m_language = nullptr;
    QFontComboBox* m_fontFamily = nullptr;
    QSpinBox* m_fontSize = nullptr;
    QSpinBox* m_tabSize = nullptr;
    QComboBox* m_keymapPreset = nullptr;
    QTreeWidget* m_shortcutTree = nullptr;
    QListWidget* m_pluginList = nullptr;
};

} // namespace loom
