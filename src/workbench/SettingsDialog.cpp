// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/SettingsDialog.h"

#include "keymap/ActionRegistry.h"
#include "plugin/PluginManager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace loom {

SettingsDialog::SettingsDialog(ActionRegistry* registry, PluginManager* pluginManager, QWidget* parent)
    : QDialog(parent), m_registry(registry), m_pluginManager(pluginManager),
      m_originalSettings(SettingsService::instance().settings()), m_overrides(m_originalSettings.keyOverrides)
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

QWidget* SettingsDialog::buildAppearancePage()
{
    auto* page = new QWidget(this);
    auto* layout = new QFormLayout(page);

    m_theme = new QComboBox(page);
    m_theme->addItem(tr("Dark"), QStringLiteral("dark"));
    m_theme->addItem(tr("Light"), QStringLiteral("light"));
    m_theme->addItem(tr("High Contrast"), QStringLiteral("high-contrast"));
    m_theme->setCurrentIndex(qMax(0, m_theme->findData(m_originalSettings.theme)));
    layout->addRow(tr("Theme"), m_theme);

    m_language = new QComboBox(page);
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

    m_fontSize = new QSpinBox(page);
    m_fontSize->setRange(6, 32);
    m_fontSize->setValue(m_originalSettings.editorFontSize);
    layout->addRow(tr("Font size"), m_fontSize);

    m_tabSize = new QSpinBox(page);
    m_tabSize->setRange(1, 16);
    m_tabSize->setValue(m_originalSettings.tabSize);
    layout->addRow(tr("Tab size"), m_tabSize);

    return page;
}

QWidget* SettingsDialog::buildTerminalPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QFormLayout(page);

    m_terminalFontSize = new QSpinBox(page);
    m_terminalFontSize->setRange(6, 32);
    m_terminalFontSize->setValue(m_originalSettings.terminalFontSize);
    layout->addRow(tr("Font size"), m_terminalFontSize);

    return page;
}

QWidget* SettingsDialog::buildLanguagesPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QFormLayout(page);

    m_pythonServer = new QLineEdit(page);
    m_pythonServer->setPlaceholderText(tr("auto (basedpyright-langserver)"));
    m_pythonServer->setText(m_originalSettings.lspServerOverrides.value(QStringLiteral("python")));
    layout->addRow(tr("Python server"), m_pythonServer);

    m_nodeServer = new QLineEdit(page);
    m_nodeServer->setPlaceholderText(tr("auto (vtsls)"));
    m_nodeServer->setText(m_originalSettings.lspServerOverrides.value(QStringLiteral("javascript")));
    layout->addRow(tr("JavaScript/TypeScript server"), m_nodeServer);

    auto* hint = new QLabel(tr("Leave empty to auto-detect. Changes apply to new language server sessions."), page);
    hint->setWordWrap(true);
    layout->addRow(QString(), hint);

    return page;
}

QWidget* SettingsDialog::buildAgentsPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    m_agentWorktree = new QCheckBox(tr("Use a Git worktree for new agent tasks by default"), page);
    m_agentWorktree->setChecked(m_originalSettings.agentUseWorktree);
    layout->addWidget(m_agentWorktree);

    auto* customLabel = new QLabel(tr("Custom ACP agent command:"), page);
    layout->addWidget(customLabel);

    m_customAgent = new QLineEdit(page);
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

    m_mcpEnabled = new QCheckBox(tr("Enable MCP server"), page);
    m_mcpEnabled->setChecked(m_originalSettings.mcpEnabled);
    layout->addRow(m_mcpEnabled);

    m_mcpPort = new QSpinBox(page);
    m_mcpPort->setRange(1024, 65535);
    m_mcpPort->setValue(m_originalSettings.mcpPort);
    layout->addRow(tr("Port"), m_mcpPort);

    auto* hint = new QLabel(tr("Restart Loom to apply MCP changes."), page);
    hint->setWordWrap(true);
    layout->addRow(QString(), hint);

    return page;
}

QWidget* SettingsDialog::buildUpdatesPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QFormLayout(page);

    m_updateUrl = new QLineEdit(page);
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

    m_keymapPreset = new QComboBox(page);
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

    m_shortcutTree = new QTreeWidget(page);
    m_shortcutTree->setColumnCount(2);
    m_shortcutTree->setHeaderLabels({tr("Action"), tr("Shortcut")});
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

    m_pluginList = new QListWidget(page);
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

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Change Shortcut"));
    auto* layout = new QVBoxLayout(&dialog);

    auto* edit = new QKeySequenceEdit(shortcuts.value(0), &dialog);
    layout->addWidget(edit);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    m_overrides.insert(id, ActionRegistry::shortcutsToString({edit->keySequence()}));
    m_registry->applyKeymap(preset, m_overrides);
    refreshShortcutTree();
}

void SettingsDialog::accept()
{
    Settings settings = m_originalSettings;
    settings.theme = m_theme->currentData().toString();
    settings.language = m_language->currentData().toString();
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
    settings.agentUseWorktree = m_agentWorktree->isChecked();
    settings.customAgentCommand = m_customAgent->text().trimmed();
    settings.mcpEnabled = m_mcpEnabled->isChecked();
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
    QDialog::reject();
}

} // namespace loom
