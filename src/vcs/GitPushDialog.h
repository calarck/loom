// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QDialog>
#include <QPoint>
#include <QPointer>
#include <QVector>

class QCheckBox;
class QComboBox;
class QEvent;
class QLabel;
class QListWidget;
class QPushButton;
class QToolButton;
class QTreeWidget;

namespace loom {

class DiffViewer;

struct GitPushCommit
{
    QString hash;
    QString subject;
    QVector<GitChangedFile> files;
};

struct GitPushPreview
{
    QVector<GitPushCommit> commits;
    QVector<GitChangedFile> files;
};

/// Parses the output of `git log --name-status --pretty=format:%h%x1f%s`.
/// Commits are kept in log order and a file appears once, with the status of
/// the newest commit that touched it.
GitPushPreview parsePushLog(const QByteArray& output);

/// Confirms a push and shows what it will send: the target branch, the
/// commits that are not on the remote yet and the files they change.
///
/// The dialog only gathers information and reports the user's choice. The
/// caller runs the actual `git push` after exec() returns Accepted, using
/// target() and createsUpstream() to build the arguments.
class GitPushDialog : public QDialog
{
    Q_OBJECT

public:
    /// `branch` may be empty to use the current branch. `target` defaults to
    /// the branch's upstream, or `origin/<branch>` when it has none.
    explicit GitPushDialog(GitService* service, const QString& branch, const QString& target = {},
                           QWidget* parent = nullptr);

    QString branch() const { return m_branch; }
    QString target() const { return m_target; }
    /// True when the branch has no upstream, so the push should create one.
    bool createsUpstream() const { return m_createsUpstream; }
    /// True when the user asked to push all tags with the branch.
    bool pushTags() const;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void resolveBranch();
    void resolveTarget();
    void checkTarget();
    void loadPreview();
    void applyPreview(const GitPushPreview& preview);
    void updateCommitsView();
    void updateFilesView();
    void updateSummary();
    void showError(const QString& message);
    void setStatusState(const QString& state);
    void openFileDiff(const QString& path);
    void showFileDiff(const QString& path, const QString& diff);

    GitService* m_service = nullptr;
    QString m_branch;
    QString m_target;
    bool m_createsUpstream = false;
    bool m_targetExists = false;
    bool m_loading = true;
    bool m_error = false;
    bool m_groupByDirectory = true;
    bool m_updatingCommits = false;
    int m_selectedCommitIndex = -1;
    int m_ahead = 0;
    int m_behind = 0;
    QVector<GitPushCommit> m_previewCommits;
    QVector<GitChangedFile> m_previewFiles;

    QWidget* m_titleBar = nullptr;
    bool m_draggingWindow = false;
    QPoint m_windowDragOffset;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QLabel* m_warningLabel = nullptr;
    QListWidget* m_commits = nullptr;
    QTreeWidget* m_files = nullptr;
    QPushButton* m_pushButton = nullptr;
    QToolButton* m_pushArrowButton = nullptr;
    QCheckBox* m_pushTagsCheck = nullptr;
    QComboBox* m_pushTagsCombo = nullptr;
    QPointer<QDialog> m_diffDialog;
    QPointer<DiffViewer> m_diffViewer;
    int m_diffRequestId = 0;
};

} // namespace loom
