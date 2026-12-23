// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "settings/Settings.h"

#include <QByteArray>
#include <QDateTime>
#include <QObject>
#include <QQueue>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

class QProcess;

namespace loom {

struct GitFileStatus
{
    QString path;
    QChar indexStatus;
    QChar worktreeStatus;
    QString kind;
};

struct GitStatus
{
    QString branch;
    QVector<GitFileStatus> files;
};

struct GitLogEntry
{
    QString hash;
    QString author;
    QString date;
    QString subject;
    QStringList parents;
};

struct GitBranchRef
{
    QString name;
    QString hash;
    /// Upstream (tracking) branch of a local branch, empty when untracked.
    QString upstream;
    int ahead = 0;
    int behind = 0;
    bool remote = false;
    bool tag = false;
    bool current = false;
};

struct GitChangedFile
{
    QString status;
    QString path;
};

struct GitCommitDetails
{
    QString hash;
    QString author;
    QString date;
    QString message;
    QVector<GitChangedFile> files;
};

struct GitStashEntry
{
    /// Full reference such as `stash@{0}`.
    QString ref;
    QString hash;
    QString message;
};

struct GitBlameLine
{
    int line = 0;
    QString hash;
    QString author;
    QString summary;
    QDateTime time;
    QString text;
};

/// Project directory name derived from a Git URL, e.g. `repo` for
/// `https://host/owner/repo.git` or `git@host:owner/repo.git`.
QString repositoryNameFromUrl(const QString& url);
/// Directory that cloning `url` into `directory` would create. Empty when the
/// URL or destination directory is invalid.
QString cloneDestinationPath(const QString& url, const QString& directory);

class GitService : public QObject
{
    Q_OBJECT

public:
    explicit GitService(QObject* parent = nullptr);
    ~GitService() override;

    void setRepositoryRoot(const QString& root);
    QString repositoryRoot() const;

    /// Credentials used for HTTP(S) Git commands. When valid, the process runs
    /// with Loom as its credential helper and ignores system credential
    /// helpers, so another project's saved account cannot be used by mistake.
    void setCredentials(const GitCredentials& credentials);
    GitCredentials credentials() const;
    void clearCredentials();
    /// Override the executable used as the credential helper. The Loom
    /// executable handles `git` helper invocations itself; tests can provide a
    /// small script.
    void setCredentialHelperProgram(const QString& program);

    void refreshStatus();
    /// Diff of one path. `staged` compares the index against HEAD.
    /// `againstHead` (ignored when staged) compares the working tree against
    /// HEAD, so staged and unstaged edits are both visible.
    void requestDiff(const QString& path, bool staged = false, bool againstHead = false);
    /// Load the blob for `path` at HEAD for editor gutter diffing. Emits
    /// `fileAtHeadReady` with `inRepository` false when the path is outside
    /// the repository; `existsInHead` is false for new/untracked files.
    void requestFileAtHead(const QString& path);
    /// Load the commit list. An empty revision loads every ref ("--all"),
    /// otherwise only the given branch, remote branch or tag.
    void requestLog(int maxEntries = 100, const QString& revision = {});
    void requestBranches();
    /// Local, remote and tag refs grouped for the log's branch tree.
    void requestBranchTree();
    void requestCommitDiff(const QString& hash);
    /// Commit metadata, message and changed files for the details panel.
    void requestCommitDetails(const QString& hash);
    /// Diff of one file inside a commit.
    void requestCommitFileDiff(const QString& hash, const QString& path);
    void requestBlame(const QString& path);
    /// Stash list of the repository, newest first.
    void requestStashes();
    /// Diff of one stash entry against its base commit.
    void requestStashDiff(const QString& ref);
    void stashPush(const QString& message = {});
    void stashPop(const QString& ref);
    void stashDrop(const QString& ref);
    void checkoutBranch(const QString& branch);
    void createBranch(const QString& branch);
    void deleteBranch(const QString& branch);
    void stageAll();
    /// Initialise a new Git repository in `directory`.
    void initRepository(const QString& directory);
    /// Clone `url` into `directory/<project name>`; fails when that project
    /// directory already exists.
    void cloneRepository(const QString& url, const QString& directory);
    /// Commit the selected paths. Empty paths keep the legacy behaviour of
    /// committing every change. Amend and sign-off map to the matching git
    /// commit options; push runs after a successful commit.
    void commit(const QString& message, const QStringList& paths = {}, bool amend = false, bool signOff = false,
                bool push = false);

    using CommandCallback = std::function<void(int exitCode, const QByteArray& output, const QByteArray& error)>;
    void runCommand(const QStringList& arguments, CommandCallback callback);
    void runCommand(const QStringList& arguments, const QByteArray& input, CommandCallback callback);

signals:
    void statusReady(const GitStatus& status);
    void diffReady(const QString& path, const QString& diff);
    void fileAtHeadReady(const QString& path, bool inRepository, bool existsInHead, const QByteArray& data);
    void logReady(const QVector<GitLogEntry>& entries);
    void branchesReady(const QStringList& branches, const QString& current);
    void branchTreeReady(const QVector<GitBranchRef>& refs);
    void commitDiffReady(const QString& hash, const QString& diff);
    void commitDetailsReady(const GitCommitDetails& details);
    void commitFileDiffReady(const QString& hash, const QString& path, const QString& diff);
    void blameReady(const QString& path, const QVector<GitBlameLine>& lines);
    void stashesReady(const QVector<GitStashEntry>& entries);
    void stashDiffReady(const QString& ref, const QString& diff);
    void operationFinished(bool success, const QString& message);

private:
    using Callback = std::function<void(int, const QByteArray&, const QByteArray&)>;
    struct Job
    {
        QStringList arguments;
        QByteArray input;
        Callback callback;
        QString workingDirectory;
    };

    void enqueue(const QStringList& arguments, Callback callback, const QByteArray& input = {},
                 const QString& workingDirectory = {});
    void runNext();
    void finishCurrent();

    QProcess* m_process = nullptr;
    QQueue<Job> m_jobs;
    Callback m_current;
    QByteArray m_currentInput;
    QString m_root;
    GitCredentials m_credentials;
    QString m_credentialHelperProgram;
    bool m_busy = false;
};

} // namespace loom
