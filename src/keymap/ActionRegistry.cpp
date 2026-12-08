// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "keymap/ActionRegistry.h"

#include <QAction>

namespace loom {

ActionRegistry::ActionRegistry(QObject* parent) : QObject(parent) {}

void ActionRegistry::registerAction(const QString& id, QAction* action, const QString& category,
                                    const QList<QKeySequence>& defaultShortcuts)
{
    if (!action || m_entries.contains(id)) {
        return;
    }

    m_entries.insert(id, ActionEntry{id, category, action, defaultShortcuts});
    m_order.append(id);
}

QAction* ActionRegistry::action(const QString& id) const
{
    const auto it = m_entries.constFind(id);
    return it == m_entries.cend() ? nullptr : it->action;
}

QList<ActionEntry> ActionRegistry::entries() const
{
    QList<ActionEntry> result;
    result.reserve(m_order.size());
    for (const QString& id : m_order) {
        result.append(m_entries.value(id));
    }
    return result;
}

void ActionRegistry::applyKeymap(const QString& preset, const QHash<QString, QString>& overrides)
{
    const QHash<QString, QList<QKeySequence>> shortcuts = presetShortcuts(preset);

    for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
        QList<QKeySequence> effective;
        if (overrides.contains(it.key())) {
            effective = shortcutsFromString(overrides.value(it.key()));
        } else if (shortcuts.contains(it.key())) {
            effective = shortcuts.value(it.key());
        } else {
            effective = it->defaultShortcuts;
        }
        it->action->setShortcuts(effective);
    }
}

QList<QKeySequence> ActionRegistry::effectiveShortcuts(const QString& id, const QString& preset,
                                                       const QHash<QString, QString>& overrides) const
{
    if (overrides.contains(id)) {
        return shortcutsFromString(overrides.value(id));
    }

    const QHash<QString, QList<QKeySequence>> shortcuts = presetShortcuts(preset);
    if (shortcuts.contains(id)) {
        return shortcuts.value(id);
    }

    const auto it = m_entries.constFind(id);
    return it == m_entries.cend() ? QList<QKeySequence>{} : it->defaultShortcuts;
}

QStringList ActionRegistry::presetIds() { return {QStringLiteral("idea"), QStringLiteral("vscode")}; }

QString ActionRegistry::presetName(const QString& id)
{
    if (id == QStringLiteral("vscode")) {
        return QStringLiteral("VS Code");
    }
    return QStringLiteral("IntelliJ IDEA");
}

QHash<QString, QList<QKeySequence>> ActionRegistry::presetShortcuts(const QString& id)
{
    QHash<QString, QList<QKeySequence>> map;

    if (id == QStringLiteral("vscode")) {
        map.insert(QStringLiteral("file.new"), {QKeySequence(QKeySequence::New)});
        map.insert(QStringLiteral("file.open"), {QKeySequence(QKeySequence::Open)});
        map.insert(QStringLiteral("file.openFolder"), {QKeySequence(QStringLiteral("Ctrl+K, Ctrl+O"))});
        map.insert(QStringLiteral("file.save"), {QKeySequence(QKeySequence::Save)});
        map.insert(QStringLiteral("file.saveAs"), {QKeySequence(QKeySequence::SaveAs)});
        map.insert(QStringLiteral("edit.undo"), {QKeySequence(QKeySequence::Undo)});
        map.insert(QStringLiteral("edit.redo"), {QKeySequence(QStringLiteral("Ctrl+Y"))});
        map.insert(QStringLiteral("edit.cut"), {QKeySequence(QKeySequence::Cut)});
        map.insert(QStringLiteral("edit.copy"), {QKeySequence(QKeySequence::Copy)});
        map.insert(QStringLiteral("edit.paste"), {QKeySequence(QKeySequence::Paste)});
        map.insert(QStringLiteral("edit.selectAll"), {QKeySequence(QKeySequence::SelectAll)});
        map.insert(QStringLiteral("edit.find"), {QKeySequence(QKeySequence::Find)});
        map.insert(QStringLiteral("edit.replace"), {QKeySequence(QStringLiteral("Ctrl+H"))});
        map.insert(QStringLiteral("edit.completion"), {QKeySequence(QStringLiteral("Ctrl+Space"))});
        map.insert(QStringLiteral("edit.definition"), {QKeySequence(Qt::Key_F12)});
        map.insert(QStringLiteral("edit.codeAction"), {QKeySequence(QStringLiteral("Ctrl+."))});
        map.insert(QStringLiteral("edit.format"), {QKeySequence(QStringLiteral("Shift+Alt+F"))});
        map.insert(QStringLiteral("edit.references"), {QKeySequence(QStringLiteral("Shift+F12"))});
        map.insert(QStringLiteral("edit.rename"), {QKeySequence(Qt::Key_F2)});
        map.insert(QStringLiteral("run.run"), {QKeySequence(QStringLiteral("Ctrl+F5"))});
        map.insert(QStringLiteral("run.runFile"), {QKeySequence(QStringLiteral("Ctrl+F5"))});
        map.insert(QStringLiteral("run.stop"), {QKeySequence(QStringLiteral("Shift+F5"))});
        map.insert(QStringLiteral("run.debug"), {QKeySequence(Qt::Key_F5)});
        map.insert(QStringLiteral("run.stopDebug"), {QKeySequence(QStringLiteral("Shift+F5"))});
        map.insert(QStringLiteral("run.breakpoint"), {QKeySequence(Qt::Key_F9)});
        map.insert(QStringLiteral("view.settings"), {QKeySequence(QStringLiteral("Ctrl+,"))});
        return map;
    }

    map.insert(QStringLiteral("file.new"), {QKeySequence(QKeySequence::New)});
    map.insert(QStringLiteral("file.open"), {QKeySequence(QKeySequence::Open)});
    map.insert(QStringLiteral("file.openFolder"), {QKeySequence(QStringLiteral("Ctrl+Shift+O"))});
    map.insert(QStringLiteral("file.save"), {QKeySequence(QKeySequence::Save)});
    map.insert(QStringLiteral("file.saveAs"), {QKeySequence(QKeySequence::SaveAs)});
    map.insert(QStringLiteral("edit.undo"), {QKeySequence(QKeySequence::Undo)});
    map.insert(QStringLiteral("edit.redo"), {QKeySequence(QStringLiteral("Ctrl+Shift+Z"))});
    map.insert(QStringLiteral("edit.cut"), {QKeySequence(QKeySequence::Cut)});
    map.insert(QStringLiteral("edit.copy"), {QKeySequence(QKeySequence::Copy)});
    map.insert(QStringLiteral("edit.paste"), {QKeySequence(QKeySequence::Paste)});
    map.insert(QStringLiteral("edit.selectAll"), {QKeySequence(QKeySequence::SelectAll)});
    map.insert(QStringLiteral("edit.find"), {QKeySequence(QKeySequence::Find)});
    map.insert(QStringLiteral("edit.replace"), {QKeySequence(QStringLiteral("Ctrl+R"))});
    map.insert(QStringLiteral("edit.completion"), {QKeySequence(QStringLiteral("Ctrl+Space"))});
    map.insert(QStringLiteral("edit.definition"), {QKeySequence(QStringLiteral("Ctrl+B"))});
    map.insert(QStringLiteral("edit.codeAction"), {QKeySequence(QStringLiteral("Alt+Return"))});
    map.insert(QStringLiteral("edit.format"), {QKeySequence(QStringLiteral("Ctrl+Alt+L"))});
    map.insert(QStringLiteral("edit.references"), {QKeySequence(QStringLiteral("Alt+F7"))});
    map.insert(QStringLiteral("edit.rename"), {QKeySequence(QStringLiteral("Shift+F6"))});
    map.insert(QStringLiteral("run.run"), {QKeySequence(QStringLiteral("Shift+F10"))});
    map.insert(QStringLiteral("run.runFile"), {QKeySequence(QStringLiteral("Ctrl+Shift+F10"))});
    map.insert(QStringLiteral("run.stop"), {QKeySequence(QStringLiteral("Ctrl+F2"))});
    map.insert(QStringLiteral("run.debug"), {QKeySequence(QStringLiteral("Shift+F9"))});
    map.insert(QStringLiteral("run.stopDebug"), {QKeySequence(QStringLiteral("Shift+F5"))});
    map.insert(QStringLiteral("run.breakpoint"), {QKeySequence(QStringLiteral("Ctrl+F8"))});
    map.insert(QStringLiteral("view.settings"), {QKeySequence(QStringLiteral("Ctrl+Alt+S"))});
    return map;
}

QString ActionRegistry::shortcutsToString(const QList<QKeySequence>& shortcuts)
{
    QStringList parts;
    for (const QKeySequence& shortcut : shortcuts) {
        parts.append(shortcut.toString(QKeySequence::PortableText));
    }
    return parts.join(QLatin1Char(';'));
}

QList<QKeySequence> ActionRegistry::shortcutsFromString(const QString& text)
{
    QList<QKeySequence> shortcuts;
    if (text.isEmpty()) {
        return shortcuts;
    }

    for (const QString& part : text.split(QLatin1Char(';'))) {
        if (!part.trimmed().isEmpty()) {
            shortcuts.append(QKeySequence(part.trimmed()));
        }
    }
    return shortcuts;
}

} // namespace loom
