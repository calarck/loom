// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QDialog>
#include <QVector>

class QLabel;
class QPushButton;
class QTreeWidget;

namespace loom {

struct GitPushCommit
{
    QString hash;
    QString subject;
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

private:
    void resolveBranch();
    void resolveTarget();
    void checkTarget();
    void loadPreview();
    void applyPreview(const GitPushPreview& preview);
    void updateSummary();
    void showError(const QString& message);

    GitService* m_service = nullptr;
    QString m_branch;
    QString m_target;
    bool m_createsUpstream = false;
    bool m_targetExists = false;
    int m_ahead = 0;
    int m_behind = 0;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QLabel* m_warningLabel = nullptr;
    QTreeWidget* m_commits = nullptr;
    QTreeWidget* m_files = nullptr;
    QPushButton* m_pushButton = nullptr;
};

} // namespace loom
