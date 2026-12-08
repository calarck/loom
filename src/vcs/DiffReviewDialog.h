// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/DiffParser.h"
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
    void applySelectedHunks();
    void populateHunks(const QString& diff);

    GitService* m_git = nullptr;
    QString m_root;
    QString m_currentPath;
    bool m_allowRevert = false;
    QListWidget* m_files = nullptr;
    QPlainTextEdit* m_diff = nullptr;
    QListWidget* m_hunks = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_applyHunksButton = nullptr;
    QPushButton* m_revertFileButton = nullptr;
    QPushButton* m_revertAllButton = nullptr;
    QVector<GitFileStatus> m_statusFiles;
    QVector<FileDiff> m_fileDiffs;
};

} // namespace loom
