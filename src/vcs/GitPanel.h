// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QVector>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;

namespace loom {

class GitPanel : public QWidget
{
    Q_OBJECT

public:
    explicit GitPanel(QWidget* parent = nullptr);

    void setRepositoryRoot(const QString& root);

signals:
    void openFileRequested(const QString& path);

private:
    void refresh();
    void showDiff(const QString& path);
    void updateStatus(const GitStatus& status);

    GitService* m_service = nullptr;
    QLabel* m_branchLabel = nullptr;
    QLabel* m_messageLabel = nullptr;
    QListWidget* m_changes = nullptr;
    QPlainTextEdit* m_diff = nullptr;
    QLineEdit* m_commitMessage = nullptr;
    QVector<GitFileStatus> m_files;
};

} // namespace loom
