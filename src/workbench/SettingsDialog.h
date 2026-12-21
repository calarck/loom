// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "settings/Settings.h"

#include <QDialog>
#include <QHash>

#include <functional>

class QComboBox;
class QCheckBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTreeWidget;

namespace loom {

class ActionRegistry;
class LanguageServerInstaller;
class PluginManager;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(ActionRegistry* registry, PluginManager* pluginManager, const QString& projectRoot = {},
                            QWidget* parent = nullptr);

    enum Category
    {
        AppearanceCategory,
        EditorCategory,
        TerminalCategory,
        LanguagesCategory,
        AgentsCategory,
        McpCategory,
        UpdatesCategory,
        KeymapCategory,
        PluginsCategory,
    };

    struct McpServerStatus
    {
        bool running = false;
        quint16 port = 0;
    };

    using McpStatusProvider = std::function<McpServerStatus()>;
    using McpToggleHandler = std::function<bool(bool start, int port, QString* errorMessage)>;

    void selectCategory(int index);
    void setMcpController(McpStatusProvider statusProvider, McpToggleHandler toggleHandler);

protected:
    void accept() override;
    void reject() override;

private:
    QWidget* buildAppearancePage();
    QWidget* buildEditorPage();
    QWidget* buildTerminalPage();
    QWidget* buildLanguagesPage();
    QWidget* buildAgentsPage();
    QWidget* buildMcpPage();
    QWidget* buildUpdatesPage();
    QWidget* buildKeymapPage();
    QWidget* buildPluginsPage();
    void refreshShortcutTree();
    void changeShortcut();
    void refreshMcpState();
    void toggleMcpServer();

    ActionRegistry* m_registry = nullptr;
    PluginManager* m_pluginManager = nullptr;
    QString m_projectRoot;
    Settings m_originalSettings;
    QHash<QString, QString> m_overrides;

    QListWidget* m_categories = nullptr;
    QStackedWidget* m_pages = nullptr;
    QComboBox* m_theme = nullptr;
    QComboBox* m_language = nullptr;
    QCheckBox* m_reduceMotion = nullptr;
    QLabel* m_importedThemeLabel = nullptr;
    QHash<QString, QString> m_themeOverrides;
    QString m_importedThemeName;
    QFontComboBox* m_fontFamily = nullptr;
    QSpinBox* m_fontSize = nullptr;
    QSpinBox* m_tabSize = nullptr;
    QSpinBox* m_terminalFontSize = nullptr;
    QLineEdit* m_pythonServer = nullptr;
    QLineEdit* m_pythonInterpreter = nullptr;
    QLineEdit* m_nodeServer = nullptr;
    QLineEdit* m_javaServer = nullptr;
    QComboBox* m_nodeRuntime = nullptr;
    LanguageServerInstaller* m_lspInstaller = nullptr;
    QHash<QString, QLabel*> m_lspStatusLabels;
    QHash<QString, QPushButton*> m_lspInstallButtons;
    QPlainTextEdit* m_lspInstallOutput = nullptr;
    QCheckBox* m_agentWorktree = nullptr;
    QLineEdit* m_customAgent = nullptr;
    QLabel* m_mcpStatus = nullptr;
    QSpinBox* m_mcpPort = nullptr;
    QPushButton* m_mcpToggle = nullptr;
    McpStatusProvider m_mcpStatusProvider;
    McpToggleHandler m_mcpToggleHandler;
    bool m_mcpRunning = false;
    bool m_mcpOpenRunning = false;
    int m_mcpRunningPort = 0;
    int m_mcpOpenPort = 0;
    QLineEdit* m_updateUrl = nullptr;
    QComboBox* m_keymapPreset = nullptr;
    QTreeWidget* m_shortcutTree = nullptr;
    QListWidget* m_pluginList = nullptr;
};

} // namespace loom
