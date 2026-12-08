// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QTabWidget;

namespace loom {

class GitPanel : public QWidget
{
    Q_OBJECT

public:
    explicit GitPanel(QWidget* parent = nullptr);

    void setRepositoryRoot(const QString& root);
    void showBlame(const QString& path);

signals:
    void openFileRequested(const QString& path);

private:
    void refresh();
    void showDiff(const QString& path);
    void requestCurrentDiff();
    void stageSelectedHunk();
    void stageSelectedFile();
    void markResolved();
    void updateStatus(const GitStatus& status);
    void updateBranches(const QStringList& branches, const QString& current);
    void updateLog(const QVector<GitLogEntry>& entries);
    void checkoutSelectedBranch();
    void createBranch();
    void showSelectedCommit();

    GitService* m_service = nullptr;
    QLabel* m_messageLabel = nullptr;
    QComboBox* m_branches = nullptr;
    QTabWidget* m_tabs = nullptr;
    QListWidget* m_changes = nullptr;
    QPlainTextEdit* m_diff = nullptr;
    QListWidget* m_logList = nullptr;
    QPlainTextEdit* m_logDiff = nullptr;
    QPlainTextEdit* m_blameView = nullptr;
    QCheckBox* m_stagedCheck = nullptr;
    QLineEdit* m_commitMessage = nullptr;
    QVector<GitFileStatus> m_files;
    QVector<GitLogEntry> m_logEntries;
    QString m_currentBranch;
    QString m_currentDiffPath;
    bool m_currentDiffStaged = false;
};

} // namespace loom
