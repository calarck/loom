// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/SettingsDialog.h"

#include "core/NodeRuntime.h"
#include "keymap/ActionRegistry.h"
#include "lsp/LanguageServerInstaller.h"
#include "plugin/PluginManager.h"
#include "workbench/ThemeImporter.h"
#include "workbench/components/Ui.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTextCursor>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <utility>

namespace loom {

SettingsDialog::SettingsDialog(ActionRegistry* registry, PluginManager* pluginManager, const QString& projectRoot,
                               QWidget* parent)
    : QDialog(parent), m_registry(registry), m_pluginManager(pluginManager), m_projectRoot(projectRoot),
      m_originalSettings(SettingsService::instance().settings()), m_overrides(m_originalSettings.keyOverrides),
      m_themeOverrides(m_originalSettings.themeOverrides), m_importedThemeName(m_originalSettings.importedThemeName)
{
    setWindowTitle(tr("Settings"));
    resize(900, 600);

    auto* root = new QVBoxLayout(this);

    auto* body = new QHBoxLayout;
    m_categories = new QListWidget(this);
    m_categories->setFixedWidth(180);
    m_categories->addItem(tr("Appearance"));
    m_categories->addItem(tr("Editor"));
    m_categories->addItem(tr("Terminal"));
    m_categories->addItem(tr("Languages"));
    m_categories->addItem(tr("Agents"));
    m_categories->addItem(tr("MCP"));
    m_categories->addItem(tr("Updates"));
    m_categories->addItem(tr("Keymap"));
    m_categories->addItem(tr("Plugins"));
    body->addWidget(m_categories);

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(buildAppearancePage());
    m_pages->addWidget(buildEditorPage());
    m_pages->addWidget(buildTerminalPage());
    m_pages->addWidget(buildLanguagesPage());
    m_pages->addWidget(buildAgentsPage());
    m_pages->addWidget(buildMcpPage());
    m_pages->addWidget(buildUpdatesPage());
    m_pages->addWidget(buildKeymapPage());
    m_pages->addWidget(buildPluginsPage());
    body->addWidget(m_pages, 1);

    root->addLayout(body, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    root->addWidget(buttons);

    connect(m_categories, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);

    m_categories->setCurrentRow(0);
    refreshShortcutTree();
}

void SettingsDialog::selectCategory(int index)
{
    if (index >= 0 && index < m_categories->count()) {
        m_categories->setCurrentRow(index);
    }
}

QWidget* SettingsDialog::buildAppearancePage()
{
    auto* page = new QWidget(this);
    auto* layout = new QFormLayout(page);

    m_theme = ui::comboBox({}, page);
    m_theme->addItem(tr("Dark"), QStringLiteral("dark"));
    m_theme->addItem(tr("Light"), QStringLiteral("light"));
    m_theme->addItem(tr("High Contrast"), QStringLiteral("high-contrast"));
    m_theme->setCurrentIndex(qMax(0, m_theme->findData(m_originalSettings.theme)));
    layout->addRow(tr("Theme"), m_theme);

    m_reduceMotion = ui::checkBox(tr("Reduce motion"), m_originalSettings.reducedMotion, page);
    layout->addRow(QString(), m_reduceMotion);

    auto* importRow = new QWidget(page);
    auto* importLayout = new QHBoxLayout(importRow);
    importLayout->setContentsMargins(0, 0, 0, 0);
    importLayout->setSpacing(6);

    m_importedThemeLabel = ui::label({}, ui::LabelRole::Hint, importRow);
    importLayout->addWidget(m_importedThemeLabel, 1);

    auto* importButton = ui::button(tr("Import IntelliJ Theme..."), ui::ButtonVariant::Secondary, importRow);
    importLayout->addWidget(importButton);

    auto* resetThemeButton = ui::button(tr("Reset"), ui::ButtonVariant::Ghost, importRow);
    importLayout->addWidget(resetThemeButton);
    layout->addRow(tr("Color scheme"), importRow);

    const auto refreshImportedThemeLabel = [this] {
        if (!m_importedThemeLabel) {
            return;
        }
        m_importedThemeLabel->setText(
            m_importedThemeName.isEmpty()
                ? tr("Built-in colors")
                : tr("Imported: %1 (%2 overrides)").arg(m_importedThemeName).arg(m_themeOverrides.size()));
    };
    refreshImportedThemeLabel();

    connect(importButton, &QPushButton::clicked, this, [this, refreshImportedThemeLabel] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Import IntelliJ Theme"), {},
                                                          tr("IntelliJ themes (*.icls *.xml *.json);;All files (*)"));
        if (path.isEmpty()) {
            return;
        }

        QString error;
        const ImportedTheme imported = ThemeImporter::fromFile(path, &error);
        if (imported.isEmpty()) {
            QMessageBox::warning(this, tr("Import Theme"),
                                 error.isEmpty() ? tr("No supported colors found in this theme.")
                                                 : tr("Could not read theme: %1").arg(error));
            return;
        }

        m_themeOverrides.clear();
        for (auto it = imported.overrides.cbegin(); it != imported.overrides.cend(); ++it) {
            m_themeOverrides.insert(it.key(), it.value().name(QColor::HexArgb));
        }
        m_importedThemeName = imported.name.isEmpty() ? QFileInfo(path).completeBaseName() : imported.name;
        refreshImportedThemeLabel();
    });

    connect(resetThemeButton, &QPushButton::clicked, this, [this, refreshImportedThemeLabel] {
        m_themeOverrides.clear();
        m_importedThemeName.clear();
        refreshImportedThemeLabel();
    });

    m_language = ui::comboBox({}, page);
    m_language->addItem(QStringLiteral("English"), QStringLiteral("en"));
    m_language->addItem(QStringLiteral("简体中文"), QStringLiteral("zh_CN"));
    m_language->setCurrentIndex(m_originalSettings.language == QStringLiteral("zh_CN") ? 1 : 0);
    layout->addRow(tr("Language"), m_language);

    auto* note = new QLabel(tr("Language changes take effect after a restart."), page);
    note->setWordWrap(true);
    layout->addRow(QString(), note);

    return page;
}

QWidget* SettingsDialog::buildEditorPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QFormLayout(page);

    m_fontFamily = new QFontComboBox(page);
    if (!m_originalSettings.editorFontFamily.isEmpty()) {
        m_fontFamily->setCurrentFont(QFont(m_originalSettings.editorFontFamily));
    }
    layout->addRow(tr("Font"), m_fontFamily);

    m_fontSize = ui::spinBox(6, 32, m_originalSettings.editorFontSize, page);
    layout->addRow(tr("Font size"), m_fontSize);

    m_tabSize = ui::spinBox(1, 16, m_originalSettings.tabSize, page);
    layout->addRow(tr("Tab size"), m_tabSize);

    return page;
}

QWidget* SettingsDialog::buildTerminalPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QFormLayout(page);

    m_terminalFontSize = ui::spinBox(6, 32, m_originalSettings.terminalFontSize, page);
    layout->addRow(tr("Font size"), m_terminalFontSize);

    return page;
}

QWidget* SettingsDialog::buildLanguagesPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    if (!m_lspInstaller) {
        m_lspInstaller = new LanguageServerInstaller(this);

        connect(m_lspInstaller, &LanguageServerInstaller::output, this, [this](const QString& text) {
            if (!m_lspInstallOutput) {
                return;
            }
            m_lspInstallOutput->moveCursor(QTextCursor::End);
            m_lspInstallOutput->insertPlainText(text);
        });
    }

    const auto refreshStatus = [this](const QString& languageId) {
        QLabel* label = m_lspStatusLabels.value(languageId);
        if (!label) {
            return;
        }
        const QString executable = LanguageServerInstaller::detectedExecutable(languageId);
        label->setText(executable.isEmpty() ? tr("Not installed") : tr("Found: %1").arg(executable));
    };

    connect(m_lspInstaller, &LanguageServerInstaller::finished, this,
            [this, refreshStatus](const QString& languageId, bool, const QString& message) {
                for (QPushButton* button : m_lspInstallButtons) {
                    button->setEnabled(true);
                }
                if (m_lspInstallOutput) {
                    m_lspInstallOutput->appendPlainText(message);
                }
                refreshStatus(languageId);
            });

    layout->addWidget(ui::label(tr("Language servers"), ui::LabelRole::Section, page));

    for (const LanguageServerInstaller::Target& target : LanguageServerInstaller::targets()) {
        auto* row = new QWidget(page);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(8);

        auto* text = new QWidget(row);
        auto* textLayout = new QVBoxLayout(text);
        textLayout->setContentsMargins(0, 0, 0, 0);
        textLayout->setSpacing(2);
        textLayout->addWidget(new QLabel(target.displayName, text));
        QLabel* status = ui::label({}, ui::LabelRole::Hint, text);
        m_lspStatusLabels.insert(target.languageId, status);
        textLayout->addWidget(status);
        rowLayout->addWidget(text, 1);

        QPushButton* button = nullptr;
        if (target.installable) {
            button = ui::button(tr("Download"), ui::ButtonVariant::Secondary, row);
            m_lspInstallButtons.insert(target.languageId, button);
            rowLayout->addWidget(button);
        }

        if (button) {
            connect(button, &QPushButton::clicked, this, [this, languageId = target.languageId] {
                if (!m_lspInstaller || m_lspInstaller->isRunning()) {
                    return;
                }
                if (m_lspInstallOutput) {
                    m_lspInstallOutput->clear();
                    m_lspInstallOutput->setVisible(true);
                }
                for (QPushButton* installButton : m_lspInstallButtons) {
                    installButton->setEnabled(false);
                }
                if (QLabel* statusLabel = m_lspStatusLabels.value(languageId)) {
                    statusLabel->setText(tr("Downloading..."));
                }
                m_lspInstaller->install(languageId);
            });
        }

        layout->addWidget(row);
        refreshStatus(target.languageId);
    }

    m_lspInstallOutput = new QPlainTextEdit(page);
    m_lspInstallOutput->setReadOnly(true);
    m_lspInstallOutput->setMaximumHeight(120);
    m_lspInstallOutput->setVisible(false);
    layout->addWidget(m_lspInstallOutput);

    auto* installHint =
        new QLabel(tr("Downloads are managed by Loom itself: a portable Node.js runtime and the language server "
                      "are installed into Loom's data directory. No system Python or Node.js is required."),
                   page);
    installHint->setWordWrap(true);
    layout->addWidget(installHint);

    auto* overrides = new QFormLayout;

    m_pythonServer = ui::lineEdit({}, page);
    m_pythonServer->setPlaceholderText(tr("auto (basedpyright-langserver)"));
    m_pythonServer->setText(m_originalSettings.lspServerOverrides.value(QStringLiteral("python")));
    overrides->addRow(tr("Python server"), m_pythonServer);

    auto* interpreterRow = new QWidget(page);
    auto* interpreterLayout = new QHBoxLayout(interpreterRow);
    interpreterLayout->setContentsMargins(0, 0, 0, 0);
    interpreterLayout->setSpacing(8);

    const QString projectRoot = QFileInfo(m_projectRoot).canonicalFilePath();
    m_pythonInterpreter = ui::lineEdit({}, interpreterRow);
    m_pythonInterpreter->setPlaceholderText(tr("auto (.venv / venv / python3)"));
    m_pythonInterpreter->setText(m_originalSettings.projectInterpreters.value(projectRoot));
    m_pythonInterpreter->setEnabled(!projectRoot.isEmpty());
    interpreterLayout->addWidget(m_pythonInterpreter, 1);

    auto* browseInterpreter = ui::button(tr("Browse..."), ui::ButtonVariant::Secondary, interpreterRow);
    browseInterpreter->setEnabled(!projectRoot.isEmpty());
    interpreterLayout->addWidget(browseInterpreter);
    overrides->addRow(tr("Python interpreter"), interpreterRow);

    connect(browseInterpreter, &QPushButton::clicked, this, [this, projectRoot] {
        const QString path =
            QFileDialog::getOpenFileName(this, tr("Select Python Interpreter"), projectRoot, tr("All Files (*)"));
        if (!path.isEmpty() && m_pythonInterpreter) {
            m_pythonInterpreter->setText(path);
        }
    });

    m_nodeServer = ui::lineEdit({}, page);
    m_nodeServer->setPlaceholderText(tr("auto (vtsls)"));
    m_nodeServer->setText(m_originalSettings.lspServerOverrides.value(QStringLiteral("javascript")));
    overrides->addRow(tr("JavaScript/TypeScript server"), m_nodeServer);

    m_nodeRuntime = new QComboBox(page);
    m_nodeRuntime->addItem(tr("Auto (system / Loom runtime)"), QString());
    const QString configuredNode = m_originalSettings.projectNodeVersions.value(projectRoot);
    bool configuredNodeFound = false;
    for (const NodeInstallation& installation : detectNodeInstallations(QDir::homePath())) {
        m_nodeRuntime->addItem(installation.version, installation.executable);
        m_nodeRuntime->setItemData(m_nodeRuntime->count() - 1, installation.executable, Qt::ToolTipRole);
        if (installation.executable == configuredNode) {
            configuredNodeFound = true;
        }
    }
    if (!configuredNode.isEmpty() && !configuredNodeFound) {
        m_nodeRuntime->addItem(tr("%1 (configured)").arg(QFileInfo(configuredNode).fileName()), configuredNode);
    }
    const int nodeIndex = m_nodeRuntime->findData(configuredNode);
    m_nodeRuntime->setCurrentIndex(nodeIndex < 0 ? 0 : nodeIndex);
    m_nodeRuntime->setEnabled(!projectRoot.isEmpty());
    overrides->addRow(tr("Node.js runtime"), m_nodeRuntime);

    m_javaServer = ui::lineEdit({}, page);
    m_javaServer->setPlaceholderText(tr("auto (jdtls on PATH)"));
    m_javaServer->setText(m_originalSettings.lspServerOverrides.value(QStringLiteral("java")));
    overrides->addRow(tr("Java server"), m_javaServer);

    layout->addLayout(overrides);

    auto* hint = new QLabel(tr("Leave empty to auto-detect. Changes apply to new language server sessions. "
                               "When the Java server (jdtls) is enabled, Loom's built-in Java navigation is "
                               "turned off for Java files."),
                            page);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    layout->addStretch(1);
    return page;
}

QWidget* SettingsDialog::buildAgentsPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    m_agentWorktree = ui::checkBox(tr("Use a Git worktree for new agent tasks by default"),
                                   m_originalSettings.agentUseWorktree, page);
    layout->addWidget(m_agentWorktree);

    auto* customLabel = new QLabel(tr("Custom ACP agent command:"), page);
    layout->addWidget(customLabel);

    m_customAgent = ui::lineEdit({}, page);
    m_customAgent->setPlaceholderText(QStringLiteral("opencode acp"));
    m_customAgent->setText(m_originalSettings.customAgentCommand);
    layout->addWidget(m_customAgent);

    auto* hint = new QLabel(tr("Example: opencode acp, gemini --experimental-acp, goose acp."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    layout->addStretch(1);

    return page;
}

QWidget* SettingsDialog::buildMcpPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QFormLayout(page);

    m_mcpStatus = ui::label(tr("Stopped"), ui::LabelRole::Body, page);
    layout->addRow(tr("Status"), m_mcpStatus);

    m_mcpPort = ui::spinBox(1024, 65535, m_originalSettings.mcpPort, page);
    layout->addRow(tr("Port"), m_mcpPort);

    m_mcpToggle = ui::button(tr("Start MCP server"), ui::ButtonVariant::Primary, page);
    m_mcpToggle->setEnabled(false);
    layout->addRow(QString(), m_mcpToggle);

    auto* hint =
        new QLabel(tr("The server listens on 127.0.0.1 only. Port changes apply the next time it starts."), page);
    hint->setWordWrap(true);
    layout->addRow(QString(), hint);

    connect(m_mcpToggle, &QPushButton::clicked, this, &SettingsDialog::toggleMcpServer);

    return page;
}

void SettingsDialog::setMcpController(McpStatusProvider statusProvider, McpToggleHandler toggleHandler)
{
    m_mcpStatusProvider = std::move(statusProvider);
    m_mcpToggleHandler = std::move(toggleHandler);

    if (m_mcpStatusProvider) {
        const McpServerStatus status = m_mcpStatusProvider();
        m_mcpOpenRunning = status.running;
        m_mcpOpenPort = status.running ? int(status.port) : m_originalSettings.mcpPort;
    } else {
        m_mcpOpenRunning = m_originalSettings.mcpEnabled;
        m_mcpOpenPort = m_originalSettings.mcpPort;
    }
    refreshMcpState();
}

void SettingsDialog::refreshMcpState()
{
    if (m_mcpStatusProvider) {
        const McpServerStatus status = m_mcpStatusProvider();
        m_mcpRunning = status.running;
        m_mcpRunningPort = int(status.port);
        if (m_mcpStatus) {
            m_mcpStatus->setText(status.running ? tr("Running on 127.0.0.1:%1").arg(status.port) : tr("Stopped"));
        }
    } else {
        m_mcpRunning = false;
        m_mcpRunningPort = 0;
        if (m_mcpStatus) {
            m_mcpStatus->setText(tr("Stopped"));
        }
    }

    if (m_mcpToggle) {
        m_mcpToggle->setText(m_mcpRunning ? tr("Stop MCP server") : tr("Start MCP server"));
        m_mcpToggle->setEnabled(static_cast<bool>(m_mcpToggleHandler));
    }
    if (m_mcpPort) {
        m_mcpPort->setEnabled(!m_mcpRunning);
    }
}

void SettingsDialog::toggleMcpServer()
{
    if (!m_mcpToggleHandler) {
        return;
    }

    const bool start = !m_mcpRunning;
    const int port = m_mcpPort ? m_mcpPort->value() : m_originalSettings.mcpPort;
    QString error;
    if (!m_mcpToggleHandler(start, port, &error)) {
        QMessageBox::warning(this, tr("MCP Server"), error.isEmpty() ? tr("Could not start the MCP server.") : error);
    }
    refreshMcpState();
}

QWidget* SettingsDialog::buildUpdatesPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QFormLayout(page);

    m_updateUrl = ui::lineEdit({}, page);
    m_updateUrl->setPlaceholderText(QStringLiteral("https://example.com/loom/latest.json"));
    m_updateUrl->setText(m_originalSettings.updateUrl);
    layout->addRow(tr("Update manifest URL"), m_updateUrl);

    auto* hint = new QLabel(tr("Used by Help > Check for Updates. The manifest is a JSON object with "
                               "version, url and notes fields."),
                            page);
    hint->setWordWrap(true);
    layout->addRow(QString(), hint);

    return page;
}

QWidget* SettingsDialog::buildKeymapPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel(tr("Preset:"), page));

    m_keymapPreset = ui::comboBox({}, page);
    for (const QString& id : ActionRegistry::presetIds()) {
        m_keymapPreset->addItem(ActionRegistry::presetName(id), id);
    }
    const int presetIndex = m_keymapPreset->findData(m_originalSettings.keymap);
    if (presetIndex >= 0) {
        m_keymapPreset->setCurrentIndex(presetIndex);
    }
    top->addWidget(m_keymapPreset);
    top->addStretch(1);

    auto* changeButton = new QPushButton(tr("Change Shortcut..."), page);
    top->addWidget(changeButton);

    auto* resetButton = new QPushButton(tr("Reset Overrides"), page);
    top->addWidget(resetButton);

    layout->addLayout(top);

    m_shortcutTree = ui::tree({tr("Action"), tr("Shortcut")}, page);
    m_shortcutTree->setRootIsDecorated(true);
    m_shortcutTree->setUniformRowHeights(true);
    layout->addWidget(m_shortcutTree, 1);

    connect(m_keymapPreset, &QComboBox::currentIndexChanged, this, [this](int) {
        m_registry->applyKeymap(m_keymapPreset->currentData().toString(), m_overrides);
        refreshShortcutTree();
    });
    connect(changeButton, &QPushButton::clicked, this, &SettingsDialog::changeShortcut);
    connect(resetButton, &QPushButton::clicked, this, [this] {
        m_overrides.clear();
        m_registry->applyKeymap(m_keymapPreset->currentData().toString(), m_overrides);
        refreshShortcutTree();
    });
    connect(m_shortcutTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (item && item->childCount() == 0) {
            changeShortcut();
        }
    });

    return page;
}

QWidget* SettingsDialog::buildPluginsPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* hint = new QLabel(
        tr("Plugins are loaded from the user config directory and the project's .loom/plugins folder."), page);
    hint->setWordWrap(true);
    layout->addWidget(hint);

    m_pluginList = ui::list(page);
    if (m_pluginManager) {
        for (const PluginInfo& plugin : m_pluginManager->plugins()) {
            QString text = QStringLiteral("%1 %2\n%3").arg(plugin.name, plugin.version, plugin.description);
            if (!plugin.capabilities.isEmpty()) {
                text += QStringLiteral("\nCapabilities: ") + plugin.capabilities.join(QStringLiteral(", "));
            }

            auto* item = new QListWidgetItem(text, m_pluginList);
            item->setData(Qt::UserRole, plugin.id);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(plugin.enabled ? Qt::Checked : Qt::Unchecked);
        }
    }
    layout->addWidget(m_pluginList, 1);

    return page;
}

void SettingsDialog::refreshShortcutTree()
{
    if (!m_shortcutTree) {
        return;
    }

    m_shortcutTree->clear();
    const QString preset = m_keymapPreset ? m_keymapPreset->currentData().toString() : QStringLiteral("idea");

    QHash<QString, QTreeWidgetItem*> categories;
    for (const ActionEntry& entry : m_registry->entries()) {
        QTreeWidgetItem* category = categories.value(entry.category);
        if (!category) {
            category = new QTreeWidgetItem(m_shortcutTree);
            category->setText(0, entry.category);
            category->setExpanded(true);
            categories.insert(entry.category, category);
        }

        auto* item = new QTreeWidgetItem(category);
        item->setText(0, entry.action->text());
        item->setData(0, Qt::UserRole, entry.id);

        const QList<QKeySequence> shortcuts = m_registry->effectiveShortcuts(entry.id, preset, m_overrides);
        QStringList texts;
        for (const QKeySequence& shortcut : shortcuts) {
            texts.append(shortcut.toString(QKeySequence::NativeText));
        }
        item->setText(1, texts.join(QStringLiteral(", ")));
    }

    m_shortcutTree->resizeColumnToContents(0);
}

void SettingsDialog::changeShortcut()
{
    QTreeWidgetItem* item = m_shortcutTree->currentItem();
    if (!item || item->childCount() > 0) {
        return;
    }

    const QString id = item->data(0, Qt::UserRole).toString();
    if (id.isEmpty()) {
        return;
    }

    const QString preset = m_keymapPreset->currentData().toString();
    const QList<QKeySequence> shortcuts = m_registry->effectiveShortcuts(id, preset, m_overrides);

    QDialog* dialog = ui::dialog(tr("Change Shortcut"), this);
    auto* layout = static_cast<QVBoxLayout*>(dialog->layout());

    auto* edit = new QKeySequenceEdit(shortcuts.value(0), dialog);
    layout->addWidget(edit);
    layout->addWidget(ui::dialogButtons(dialog));

    if (dialog->exec() != QDialog::Accepted) {
        dialog->deleteLater();
        return;
    }

    m_overrides.insert(id, ActionRegistry::shortcutsToString({edit->keySequence()}));
    dialog->deleteLater();
    m_registry->applyKeymap(preset, m_overrides);
    refreshShortcutTree();
}

void SettingsDialog::accept()
{
    Settings settings = m_originalSettings;
    settings.theme = m_theme->currentData().toString();
    settings.language = m_language->currentData().toString();
    settings.reducedMotion = m_reduceMotion && m_reduceMotion->isChecked();
    settings.themeOverrides = m_themeOverrides;
    settings.importedThemeName = m_importedThemeName;
    settings.editorFontFamily = m_fontFamily->currentFont().family();
    settings.editorFontSize = m_fontSize->value();
    settings.tabSize = m_tabSize->value();
    settings.terminalFontSize = m_terminalFontSize->value();
    settings.lspServerOverrides.clear();
    if (!m_pythonServer->text().trimmed().isEmpty()) {
        settings.lspServerOverrides.insert(QStringLiteral("python"), m_pythonServer->text().trimmed());
    }
    if (!m_nodeServer->text().trimmed().isEmpty()) {
        settings.lspServerOverrides.insert(QStringLiteral("javascript"), m_nodeServer->text().trimmed());
    }
    if (!m_javaServer->text().trimmed().isEmpty()) {
        settings.lspServerOverrides.insert(QStringLiteral("java"), m_javaServer->text().trimmed());
    }
    const QString projectRoot = QFileInfo(m_projectRoot).canonicalFilePath();
    if (!projectRoot.isEmpty() && m_pythonInterpreter) {
        const QString interpreter = m_pythonInterpreter->text().trimmed();
        if (interpreter.isEmpty()) {
            settings.projectInterpreters.remove(projectRoot);
        } else {
            settings.projectInterpreters.insert(projectRoot, interpreter);
        }
    }
    if (!projectRoot.isEmpty() && m_nodeRuntime) {
        const QString node = m_nodeRuntime->currentData().toString();
        if (node.isEmpty()) {
            settings.projectNodeVersions.remove(projectRoot);
        } else {
            settings.projectNodeVersions.insert(projectRoot, node);
        }
    }
    settings.agentUseWorktree = m_agentWorktree->isChecked();
    settings.customAgentCommand = m_customAgent->text().trimmed();
    settings.mcpEnabled = m_mcpToggleHandler ? m_mcpRunning : m_originalSettings.mcpEnabled;
    settings.mcpPort = m_mcpPort->value();
    settings.updateUrl = m_updateUrl->text().trimmed();
    settings.keymap = m_keymapPreset->currentData().toString();
    settings.keyOverrides = m_overrides;

    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();

    if (m_pluginManager && m_pluginList) {
        QHash<QString, PluginInfo> pluginById;
        for (const PluginInfo& plugin : m_pluginManager->plugins()) {
            pluginById.insert(plugin.id, plugin);
        }

        for (int i = 0; i < m_pluginList->count(); ++i) {
            QListWidgetItem* item = m_pluginList->item(i);
            const QString id = item->data(Qt::UserRole).toString();
            const bool checked = item->checkState() == Qt::Checked;
            const PluginInfo info = pluginById.value(id);

            if (checked && !info.enabled &&
                (info.capabilities.contains(QStringLiteral("runtime")) ||
                 info.capabilities.contains(QStringLiteral("wasm")))) {
                const QMessageBox::StandardButton answer =
                    QMessageBox::warning(this, tr("Plugin Permissions"),
                                         tr("Enable '%1'?\n\nIt can run code with these capabilities:\n%2")
                                             .arg(info.name, info.capabilities.join(QStringLiteral(", "))),
                                         QMessageBox::Yes | QMessageBox::No);
                if (answer != QMessageBox::Yes) {
                    continue;
                }
            }

            m_pluginManager->setEnabled(id, checked);
        }
    }

    QDialog::accept();
}

void SettingsDialog::reject()
{
    m_registry->applyKeymap(m_originalSettings.keymap, m_originalSettings.keyOverrides);

    if (m_mcpToggleHandler) {
        const bool portChanged = m_mcpRunning && m_mcpRunningPort != m_mcpOpenPort;
        if (m_mcpRunning != m_mcpOpenRunning || portChanged) {
            if (!m_mcpOpenRunning) {
                QString error;
                m_mcpToggleHandler(false, m_mcpOpenPort, &error);
            } else {
                if (m_mcpRunning) {
                    QString error;
                    m_mcpToggleHandler(false, m_mcpOpenPort, &error);
                }
                QString error;
                m_mcpToggleHandler(true, m_mcpOpenPort, &error);
            }
        }
    }

    QDialog::reject();
}

} // namespace loom
