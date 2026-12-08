// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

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

class GitService : public QObject
{
    Q_OBJECT

public:
    explicit GitService(QObject* parent = nullptr);
    ~GitService() override;

    void setRepositoryRoot(const QString& root);
    QString repositoryRoot() const;

    void refreshStatus();
    void requestDiff(const QString& path, bool staged = false);
    void requestLog(int maxEntries = 100);
    void requestBranches();
    void requestCommitDiff(const QString& hash);
    void requestBlame(const QString& path);
    void checkoutBranch(const QString& branch);
    void createBranch(const QString& branch);
    void deleteBranch(const QString& branch);
    void stageAll();
    void commit(const QString& message);

    using CommandCallback = std::function<void(int exitCode, const QByteArray& output, const QByteArray& error)>;
    void runCommand(const QStringList& arguments, CommandCallback callback);
    void runCommand(const QStringList& arguments, const QByteArray& input, CommandCallback callback);

signals:
    void statusReady(const GitStatus& status);
    void diffReady(const QString& path, const QString& diff);
    void logReady(const QVector<GitLogEntry>& entries);
    void branchesReady(const QStringList& branches, const QString& current);
    void commitDiffReady(const QString& hash, const QString& diff);
    void blameReady(const QString& path, const QVector<GitBlameLine>& lines);
    void operationFinished(bool success, const QString& message);

private:
    using Callback = std::function<void(int, const QByteArray&, const QByteArray&)>;
    struct Job
    {
        QStringList arguments;
        QByteArray input;
        Callback callback;
    };

    void enqueue(const QStringList& arguments, Callback callback, const QByteArray& input = {});
    void runNext();
    void finishCurrent();

    QProcess* m_process = nullptr;
    QQueue<Job> m_jobs;
    Callback m_current;
    QByteArray m_currentInput;
    QString m_root;
    bool m_busy = false;
};

} // namespace loom
