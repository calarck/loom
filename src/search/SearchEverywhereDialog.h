// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QDialog>
#include <QStringList>

class QAction;
class QLineEdit;
class QListWidget;

namespace loom {

class ActionRegistry;

class SearchEverywhereDialog : public QDialog
{
    Q_OBJECT

public:
    SearchEverywhereDialog(ActionRegistry* registry, const QStringList& files, const QString& root,
                           QWidget* parent = nullptr);

    QAction* selectedAction() const;
    QString selectedFile() const;

private:
    void refresh();
    void chooseCurrent();

    ActionRegistry* m_registry = nullptr;
    QStringList m_files;
    QString m_root;
    QLineEdit* m_query = nullptr;
    QListWidget* m_results = nullptr;
    QAction* m_selectedAction = nullptr;
    QString m_selectedFile;
};

} // namespace loom
