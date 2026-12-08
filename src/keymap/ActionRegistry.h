// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QStringList>

class QAction;

namespace loom {

struct ActionEntry
{
    QString id;
    QString category;
    QAction* action = nullptr;
    QList<QKeySequence> defaultShortcuts;
};

class ActionRegistry : public QObject
{
public:
    explicit ActionRegistry(QObject* parent = nullptr);

    void registerAction(const QString& id, QAction* action, const QString& category,
                        const QList<QKeySequence>& defaultShortcuts);
    QAction* action(const QString& id) const;
    QList<ActionEntry> entries() const;

    void applyKeymap(const QString& preset, const QHash<QString, QString>& overrides);
    QList<QKeySequence> effectiveShortcuts(const QString& id, const QString& preset,
                                           const QHash<QString, QString>& overrides) const;

    static QStringList presetIds();
    static QString presetName(const QString& id);
    static QHash<QString, QList<QKeySequence>> presetShortcuts(const QString& id);
    static QString shortcutsToString(const QList<QKeySequence>& shortcuts);
    static QList<QKeySequence> shortcutsFromString(const QString& text);

private:
    QHash<QString, ActionEntry> m_entries;
    QStringList m_order;
};

} // namespace loom
