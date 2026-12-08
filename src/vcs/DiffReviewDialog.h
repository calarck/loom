// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QDialog>
#include <QVector>

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace loom {

class DiffReviewDialog : public QDialog
{
    Q_OBJECT

public:
    explicit DiffReviewDialog(const QString& repositoryRoot, bool allowRevert, QWidget* parent = nullptr);

private:
    void refresh();
    void showSelectedDiff();
    void revertSelected();
    void revertAll();

    GitService* m_git = nullptr;
    QString m_root;
    bool m_allowRevert = false;
    QListWidget* m_files = nullptr;
    QPlainTextEdit* m_diff = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_revertFileButton = nullptr;
    QPushButton* m_revertAllButton = nullptr;
    QVector<GitFileStatus> m_statusFiles;
};

} // namespace loom
