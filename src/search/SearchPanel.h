// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/EditorTypes.h"
#include "search/SearchService.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QProgressBar;
class QToolButton;
class QTreeWidget;

namespace loom {

class SearchPanel : public QWidget
{
    Q_OBJECT

public:
    explicit SearchPanel(QWidget* parent = nullptr);

    void setProjectRoot(const QString& root);
    QStringList projectFiles() const;
    void focusQuery();

signals:
    void openRequested(const QString& path, int line, int column);
    void applyEditsRequested(const WorkspaceEdit& edit);

private:
    void startSearch();
    void updateResults(const QVector<SearchMatch>& matches, bool truncated, const QString& error);
    void replaceAll();

    SearchService* m_service = nullptr;
    QLineEdit* m_query = nullptr;
    QLineEdit* m_replace = nullptr;
    QProgressBar* m_progress = nullptr;
    QToolButton* m_caseButton = nullptr;
    QToolButton* m_wordButton = nullptr;
    QToolButton* m_regexButton = nullptr;
    QTreeWidget* m_results = nullptr;
    QLabel* m_resultLabel = nullptr;
    QVector<SearchMatch> m_matches;
    QString m_root;
};

} // namespace loom
