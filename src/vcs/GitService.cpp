// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitService.h"

#include "vcs/GitBranchModel.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>

#include <algorithm>

namespace {

QString statusKind(QChar index, QChar worktree)
{
    if (index == QLatin1Char('U') || worktree == QLatin1Char('U') ||
        (index == QLatin1Char('A') && worktree == QLatin1Char('A')) ||
        (index == QLatin1Char('D') && worktree == QLatin1Char('D'))) {
        return QStringLiteral("Conflict");
    }
    if (index == QLatin1Char('R') || worktree == QLatin1Char('R')) {
        return QStringLiteral("Renamed");
    }
    if (index == QLatin1Char('A') || worktree == QLatin1Char('A')) {
        return QStringLiteral("Added");
    }
    if (index == QLatin1Char('D') || worktree == QLatin1Char('D')) {
        return QStringLiteral("Deleted");
    }
    if (index == QLatin1Char('M') || worktree == QLatin1Char('M')) {
        return QStringLiteral("Modified");
    }
    return QStringLiteral("Changed");
}

bool isInsideGitRepository(const QString& root)
{
    if (root.isEmpty()) {
        return false;
    }
    QDir dir(QFileInfo(root).absoluteFilePath());
    while (true) {
        if (QFileInfo::exists(dir.filePath(QStringLiteral(".git")))) {
            return true;
        }
        if (!dir.cdUp()) {
            return false;
        }
    }
}

loom::GitStatus parseStatus(const QByteArray& output)
{
    loom::GitStatus status;
    const QList<QByteArray> records = output.split('\0');

    for (int i = 0; i < records.size(); ++i) {
        const QByteArray& record = records.at(i);
        if (record.isEmpty()) {
            continue;
        }

        if (record.startsWith("# branch.head ")) {
            status.branch = QString::fromUtf8(record.mid(14));
            continue;
        }

        if (record.startsWith("1 ")) {
            const QList<QByteArray> fields = record.split(' ');
            if (fields.size() < 9) {
                continue;
            }
            loom::GitFileStatus file;
            file.indexStatus = QChar::fromLatin1(fields.at(1).at(0));
            file.worktreeStatus = QChar::fromLatin1(fields.at(1).at(1));
            file.path = QString::fromUtf8(fields.mid(8).join(' '));
            file.kind = statusKind(file.indexStatus, file.worktreeStatus);
            status.files.append(file);
            continue;
        }

        if (record.startsWith("2 ")) {
            const QList<QByteArray> fields = record.split(' ');
            if (fields.size() < 10) {
                continue;
            }
            loom::GitFileStatus file;
            file.indexStatus = QChar::fromLatin1(fields.at(1).at(0));
            file.worktreeStatus = QChar::fromLatin1(fields.at(1).at(1));
            file.path = QString::fromUtf8(fields.mid(9).join(' '));
            file.kind = statusKind(file.indexStatus, file.worktreeStatus);
            status.files.append(file);
            if (i + 1 < records.size()) {
                ++i;
            }
            continue;
        }

        if (record.startsWith("u ")) {
            const QList<QByteArray> fields = record.split(' ');
            if (fields.size() < 11) {
                continue;
            }
            loom::GitFileStatus file;
            file.indexStatus = QChar::fromLatin1(fields.at(1).at(0));
            file.worktreeStatus = QChar::fromLatin1(fields.at(1).at(1));
            file.path = QString::fromUtf8(fields.mid(10).join(' '));
            file.kind = QStringLiteral("Conflict");
            status.files.append(file);
            continue;
        }

        if (record.startsWith("? ")) {
            loom::GitFileStatus file;
            file.path = QString::fromUtf8(record.mid(2));
            file.indexStatus = QLatin1Char('?');
            file.worktreeStatus = QLatin1Char('?');
            file.kind = QStringLiteral("Untracked");
            status.files.append(file);
        }
    }

    return status;
}

} // namespace

namespace loom {

QString repositoryNameFromUrl(const QString& url)
{
    QString trimmed = url.trimmed();
    while (trimmed.endsWith(QLatin1Char('/'))) {
        trimmed.chop(1);
    }
    if (trimmed.isEmpty()) {
        return {};
    }

    const int slash = trimmed.lastIndexOf(QLatin1Char('/'));
    const int backslash = trimmed.lastIndexOf(QLatin1Char('\\'));
    const int colon = trimmed.lastIndexOf(QLatin1Char(':'));
    const int separator = qMax(slash, qMax(backslash, colon));
    QString name = trimmed.mid(separator + 1);
    if (name.endsWith(QStringLiteral(".git"), Qt::CaseInsensitive)) {
        name.chop(4);
    }
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral("..")) {
        return {};
    }
    return name;
}

QString cloneDestinationPath(const QString& url, const QString& directory)
{
    const QString name = repositoryNameFromUrl(url);
    if (name.isEmpty() || directory.trimmed().isEmpty()) {
        return {};
    }
    return QDir(directory).absoluteFilePath(name);
}

GitService::GitService(QObject* parent) : QObject(parent), m_process(new QProcess(this))
{
    m_credentialHelperProgram = QCoreApplication::applicationFilePath();
    connect(m_process, &QProcess::started, this, [this] {
        if (!m_currentInput.isEmpty()) {
            m_process->write(m_currentInput);
            m_process->closeWriteChannel();
            m_currentInput.clear();
        }
    });
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int, QProcess::ExitStatus) { finishCurrent(); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || !m_current) {
            return;
        }
        Callback callback = std::move(m_current);
        m_current = nullptr;
        m_busy = false;
        callback(-1, {}, QByteArrayLiteral("git executable not found"));
        runNext();
    });
}

GitService::~GitService()
{
    if (m_process) {
        m_process->disconnect(this);
    }
    m_current = nullptr;
    m_jobs.clear();

    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

void GitService::setRepositoryRoot(const QString& root)
{
    if (m_root != root) {
        m_credentials = {};
    }
    m_root = root;
}

QString GitService::repositoryRoot() const { return m_root; }

void GitService::setCredentials(const GitCredentials& credentials) { m_credentials = credentials; }

GitCredentials GitService::credentials() const { return m_credentials; }

void GitService::clearCredentials() { m_credentials = {}; }

void GitService::setCredentialHelperProgram(const QString& program)
{
    m_credentialHelperProgram = program.isEmpty() ? QCoreApplication::applicationFilePath() : program;
}

void GitService::refreshStatus()
{
    enqueue({QStringLiteral("status"), QStringLiteral("--porcelain=v2"), QStringLiteral("--branch"),
             QStringLiteral("--untracked-files=all"), QStringLiteral("-z")},
            [this](int code, const QByteArray& output, const QByteArray& error) {
                if (code != 0) {
                    emit operationFinished(false, QString::fromUtf8(error));
                    return;
                }
                emit statusReady(parseStatus(output));
            });
}

void GitService::requestDiff(const QString& path, bool staged, bool againstHead)
{
    QStringList arguments{QStringLiteral("diff"), QStringLiteral("--no-color")};
    if (staged) {
        arguments.append(QStringLiteral("--cached"));
    } else if (againstHead) {
        arguments.append(QStringLiteral("HEAD"));
    }
    arguments.append(QStringLiteral("--"));
    if (!path.isEmpty()) {
        arguments.append(path);
    }

    enqueue(arguments, [this, path](int code, const QByteArray& output, const QByteArray& error) {
        emit diffReady(path, code == 0 ? QString::fromUtf8(output) : QString::fromUtf8(error));
    });
}

void GitService::requestFileAtHead(const QString& path)
{
    const QString absolutePath = QFileInfo(path).absoluteFilePath();
    if (m_root.isEmpty() || !isInsideGitRepository(m_root)) {
        emit fileAtHeadReady(path, false, false, {});
        return;
    }

    const QString relative = QDir(m_root).relativeFilePath(absolutePath);
    if (relative.isEmpty() || QDir::isAbsolutePath(relative) || relative == QStringLiteral("..") ||
        relative.startsWith(QStringLiteral("../"))) {
        emit fileAtHeadReady(path, false, false, {});
        return;
    }

    QString gitPath = relative;
    gitPath.replace(QLatin1Char('\\'), QLatin1Char('/'));
    // `HEAD:./` resolves relative to the current working directory, so this
    // also works when the repository root is a subdirectory of the work tree.
    enqueue({QStringLiteral("show"), QStringLiteral("HEAD:./") + gitPath},
            [this, path](int code, const QByteArray& output, const QByteArray&) {
                emit fileAtHeadReady(path, true, code == 0, code == 0 ? output : QByteArray());
            });
}

void GitService::requestLog(int maxEntries, const QString& revision)
{
    QStringList arguments{QStringLiteral("log"),
                          QStringLiteral("--date-order"),
                          QStringLiteral("--date=format-local:%Y-%m-%d %H:%M"),
                          QStringLiteral("-n"),
                          QString::number(maxEntries),
                          QStringLiteral("--pretty=format:%H%x1f%P%x1f%an%x1f%ad%x1f%s")};
    if (revision.isEmpty()) {
        arguments.append(QStringLiteral("--all"));
    } else {
        arguments.append(revision);
    }

    enqueue(arguments, [this](int code, const QByteArray& output, const QByteArray& error) {
        if (code != 0) {
            emit operationFinished(false, QString::fromUtf8(error));
            return;
        }

        QVector<GitLogEntry> entries;
        for (const QByteArray& line : output.split('\n')) {
            const QList<QByteArray> fields = line.split('\x1f');
            if (fields.size() < 5) {
                continue;
            }
            GitLogEntry entry;
            entry.hash = QString::fromUtf8(fields.at(0));
            entry.parents = QString::fromUtf8(fields.at(1)).split(QLatin1Char(' '), Qt::SkipEmptyParts);
            entry.author = QString::fromUtf8(fields.at(2));
            entry.date = QString::fromUtf8(fields.at(3));
            entry.subject = QString::fromUtf8(fields.mid(4).join('\x1f'));
            entries.append(entry);
        }
        emit logReady(entries);
    });
}

void GitService::requestBranchTree()
{
    enqueue({QStringLiteral("for-each-ref"),
             QStringLiteral("--format=%(objectname)%09%(refname)%09%(HEAD)%09%(upstream:short)%09%(upstream:track)"),
             QStringLiteral("refs/heads"), QStringLiteral("refs/remotes"), QStringLiteral("refs/tags")},
            [this](int code, const QByteArray& output, const QByteArray& error) {
                if (code != 0) {
                    emit operationFinished(false, QString::fromUtf8(error));
                    return;
                }

                QVector<GitBranchRef> locals;
                QVector<GitBranchRef> remotes;
                QVector<GitBranchRef> tags;
                for (const QByteArray& raw : output.split('\n')) {
                    const QList<QByteArray> fields = raw.split('\t');
                    if (fields.size() < 3) {
                        continue;
                    }
                    const QString refname = QString::fromUtf8(fields.at(1));
                    GitBranchRef ref;
                    ref.hash = QString::fromUtf8(fields.at(0));
                    ref.current = fields.at(2).trimmed() == "*";
                    const GitUpstreamState upstream =
                        parseUpstreamTrack(QString::fromUtf8(fields.value(3)), QString::fromUtf8(fields.value(4)));
                    ref.upstream = upstream.upstream;
                    ref.ahead = upstream.ahead;
                    ref.behind = upstream.behind;
                    if (refname.startsWith(QStringLiteral("refs/heads/"))) {
                        ref.name = refname.mid(11);
                        locals.append(ref);
                    } else if (refname.startsWith(QStringLiteral("refs/remotes/"))) {
                        ref.name = refname.mid(13);
                        ref.remote = true;
                        if (!ref.name.endsWith(QStringLiteral("/HEAD"))) {
                            remotes.append(ref);
                        }
                    } else if (refname.startsWith(QStringLiteral("refs/tags/"))) {
                        ref.name = refname.mid(10);
                        ref.tag = true;
                        tags.append(ref);
                    }
                }

                const auto byName = [](const GitBranchRef& left, const GitBranchRef& right) {
                    return left.name.localeAwareCompare(right.name) < 0;
                };
                std::sort(locals.begin(), locals.end(), byName);
                std::sort(remotes.begin(), remotes.end(), byName);
                std::sort(tags.begin(), tags.end(), byName);

                const bool hasCurrent =
                    std::any_of(locals.cbegin(), locals.cend(), [](const GitBranchRef& ref) { return ref.current; });
                if (!hasCurrent) {
                    // An unborn HEAD has no ref yet, so `for-each-ref` cannot
                    // list it. Ask HEAD for its branch name so the tree still
                    // shows the branch that the next commit will create.
                    enqueue({QStringLiteral("symbolic-ref"), QStringLiteral("--short"), QStringLiteral("HEAD")},
                            [this, locals, remotes, tags](int refCode, const QByteArray& refOutput,
                                                          const QByteArray&) mutable {
                                const QString head = refCode == 0 ? QString::fromUtf8(refOutput).trimmed() : QString();
                                if (!head.isEmpty()) {
                                    GitBranchRef ref;
                                    ref.name = head;
                                    ref.current = true;
                                    locals.prepend(ref);
                                }
                                emit branchTreeReady(locals + remotes + tags);
                            });
                    return;
                }
                emit branchTreeReady(locals + remotes + tags);
            });
}

void GitService::requestCommitDetails(const QString& hash)
{
    enqueue({QStringLiteral("show"), QStringLiteral("-s"), QStringLiteral("--date=format-local:%Y-%m-%d %H:%M"),
             QStringLiteral("--format=%H%x1f%an%x1f%ad%x1f%B"), hash},
            [this, hash](int code, const QByteArray& output, const QByteArray& error) {
                if (code != 0) {
                    emit operationFinished(false, QString::fromUtf8(error).trimmed());
                    return;
                }

                const QList<QByteArray> fields = output.split('\x1f');
                GitCommitDetails details;
                details.hash = QString::fromUtf8(fields.value(0));
                details.author = QString::fromUtf8(fields.value(1));
                details.date = QString::fromUtf8(fields.value(2));
                details.message = QString::fromUtf8(fields.mid(3).join('\x1f')).trimmed();

                enqueue({QStringLiteral("show"), QStringLiteral("--first-parent"), QStringLiteral("--name-status"),
                         QStringLiteral("--format="), hash},
                        [this, details](int fileCode, const QByteArray& files, const QByteArray& fileError) mutable {
                            if (fileCode != 0) {
                                emit operationFinished(false, QString::fromUtf8(fileError).trimmed());
                                return;
                            }
                            for (const QByteArray& raw : files.split('\n')) {
                                const QList<QByteArray> columns = raw.split('\t');
                                if (columns.size() < 2) {
                                    continue;
                                }
                                GitChangedFile file;
                                file.status = QString::fromUtf8(columns.at(0).left(1));
                                file.path = QString::fromUtf8(columns.last());
                                details.files.append(file);
                            }
                            emit commitDetailsReady(details);
                        });
            });
}

void GitService::requestCommitFileDiff(const QString& hash, const QString& path)
{
    enqueue({QStringLiteral("show"), QStringLiteral("--first-parent"), QStringLiteral("--no-color"),
             QStringLiteral("--format="), hash, QStringLiteral("--"), path},
            [this, hash, path](int code, const QByteArray& output, const QByteArray& error) {
                emit commitFileDiffReady(hash, path, code == 0 ? QString::fromUtf8(output) : QString::fromUtf8(error));
            });
}

void GitService::requestBranches()
{
    enqueue({QStringLiteral("branch"), QStringLiteral("--format=%(refname:short)%09%(HEAD)")},
            [this](int code, const QByteArray& output, const QByteArray& error) {
                if (code != 0) {
                    emit operationFinished(false, QString::fromUtf8(error));
                    return;
                }

                QStringList branches;
                QString current;
                for (const QByteArray& raw : output.split('\n')) {
                    const QByteArray line = raw.trimmed();
                    if (line.isEmpty()) {
                        continue;
                    }
                    const QList<QByteArray> fields = line.split('\t');
                    const QString name = QString::fromUtf8(fields.value(0)).trimmed();
                    if (name.isEmpty()) {
                        continue;
                    }
                    branches.append(name);
                    if (fields.value(1).trimmed() == "*") {
                        current = name;
                    }
                }

                if (!branches.isEmpty()) {
                    emit branchesReady(branches, current);
                    return;
                }

                // A repository without commits has an unborn HEAD: `git branch`
                // prints nothing, but HEAD still names the branch to be created.
                enqueue({QStringLiteral("symbolic-ref"), QStringLiteral("--short"), QStringLiteral("HEAD")},
                        [this](int refCode, const QByteArray& refOutput, const QByteArray&) {
                            const QString head = refCode == 0 ? QString::fromUtf8(refOutput).trimmed() : QString();
                            emit branchesReady(head.isEmpty() ? QStringList() : QStringList{head}, head);
                        });
            });
}

void GitService::requestCommitDiff(const QString& hash)
{
    // --first-parent keeps merge commits readable: plain `git show` on a
    // merge prints a combined diff that is often empty.
    enqueue({QStringLiteral("show"), QStringLiteral("--first-parent"), QStringLiteral("--no-color"),
             QStringLiteral("--format="), hash},
            [this, hash](int code, const QByteArray& output, const QByteArray& error) {
                emit commitDiffReady(hash, code == 0 ? QString::fromUtf8(output) : QString::fromUtf8(error));
            });
}

void GitService::requestBlame(const QString& path)
{
    enqueue({QStringLiteral("blame"), QStringLiteral("--line-porcelain"), QStringLiteral("--"), path},
            [this, path](int code, const QByteArray& output, const QByteArray& error) {
                if (code != 0) {
                    emit operationFinished(false, QString::fromUtf8(error));
                    return;
                }

                QVector<GitBlameLine> lines;
                QString hash;
                QString author;
                QString summary;
                qint64 timestamp = 0;
                int finalLine = 0;

                for (const QByteArray& raw : output.split('\n')) {
                    if (raw.startsWith('\t')) {
                        lines.append(GitBlameLine{finalLine, hash.left(8), author, summary,
                                                  QDateTime::fromSecsSinceEpoch(timestamp),
                                                  QString::fromUtf8(raw.mid(1))});
                        continue;
                    }
                    if (raw.isEmpty()) {
                        continue;
                    }

                    const QList<QByteArray> fields = raw.split(' ');
                    if (fields.size() >= 3 && fields.at(0).size() == 40) {
                        hash = QString::fromUtf8(fields.at(0));
                        finalLine = fields.at(2).toInt();
                    } else if (raw.startsWith("author ")) {
                        author = QString::fromUtf8(raw.mid(7));
                    } else if (raw.startsWith("summary ")) {
                        summary = QString::fromUtf8(raw.mid(8));
                    } else if (raw.startsWith("author-time ")) {
                        timestamp = raw.mid(12).toLongLong();
                    }
                }

                emit blameReady(path, lines);
            });
}

void GitService::requestStashes()
{
    enqueue({QStringLiteral("stash"), QStringLiteral("list"), QStringLiteral("--format=%gd%x1f%H%x1f%s")},
            [this](int code, const QByteArray& output, const QByteArray& error) {
                if (code != 0) {
                    emit operationFinished(false, QString::fromUtf8(error).trimmed());
                    return;
                }

                QVector<GitStashEntry> entries;
                const QStringList lines = QString::fromUtf8(output).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
                for (const QString& line : lines) {
                    const QStringList fields = line.split(QChar(0x1f));
                    if (fields.size() < 3) {
                        continue;
                    }
                    entries.append(GitStashEntry{fields.at(0), fields.at(1), fields.at(2)});
                }
                emit stashesReady(entries);
            });
}

void GitService::requestStashDiff(const QString& ref)
{
    enqueue({QStringLiteral("stash"), QStringLiteral("show"), QStringLiteral("-p"), ref},
            [this, ref](int code, const QByteArray& output, const QByteArray& error) {
                if (code != 0) {
                    emit stashDiffReady(ref, QString::fromUtf8(error).trimmed());
                    return;
                }
                emit stashDiffReady(ref, QString::fromUtf8(output));
            });
}

void GitService::stashPush(const QString& message)
{
    const QString label = message.trimmed().isEmpty() ? tr("Loom stash") : message.trimmed();
    enqueue({QStringLiteral("stash"), QStringLiteral("push"), QStringLiteral("-m"), label},
            [this](int code, const QByteArray&, const QByteArray& error) {
                emit operationFinished(code == 0,
                                       code == 0 ? tr("Stashed changes") : QString::fromUtf8(error).trimmed());
                if (code == 0) {
                    refreshStatus();
                    requestStashes();
                }
            });
}

void GitService::stashPop(const QString& ref)
{
    enqueue({QStringLiteral("stash"), QStringLiteral("pop"), ref},
            [this](int code, const QByteArray&, const QByteArray& error) {
                emit operationFinished(code == 0, code == 0 ? tr("Stash applied") : QString::fromUtf8(error).trimmed());
                if (code == 0) {
                    refreshStatus();
                    requestStashes();
                }
            });
}

void GitService::stashDrop(const QString& ref)
{
    enqueue({QStringLiteral("stash"), QStringLiteral("drop"), ref},
            [this](int code, const QByteArray&, const QByteArray& error) {
                emit operationFinished(code == 0, code == 0 ? tr("Stash dropped") : QString::fromUtf8(error).trimmed());
                if (code == 0) {
                    requestStashes();
                }
            });
}

void GitService::checkoutBranch(const QString& branch)
{
    enqueue({QStringLiteral("checkout"), branch}, [this, branch](int code, const QByteArray&, const QByteArray& error) {
        emit operationFinished(code == 0, code == 0 ? tr("Checked out %1").arg(branch) : QString::fromUtf8(error));
        if (code == 0) {
            refreshStatus();
            requestBranches();
        }
    });
}

void GitService::createBranch(const QString& branch)
{
    enqueue({QStringLiteral("checkout"), QStringLiteral("-b"), branch},
            [this, branch](int code, const QByteArray&, const QByteArray& error) {
                emit operationFinished(code == 0, code == 0 ? tr("Created %1").arg(branch) : QString::fromUtf8(error));
                if (code == 0) {
                    refreshStatus();
                    requestBranches();
                }
            });
}

void GitService::deleteBranch(const QString& branch)
{
    enqueue({QStringLiteral("branch"), QStringLiteral("-d"), branch},
            [this, branch](int code, const QByteArray&, const QByteArray& error) {
                emit operationFinished(code == 0, code == 0 ? tr("Deleted %1").arg(branch) : QString::fromUtf8(error));
                if (code == 0) {
                    requestBranches();
                }
            });
}

void GitService::stageAll()
{
    enqueue({QStringLiteral("add"), QStringLiteral("-A")},
            [this](int code, const QByteArray&, const QByteArray& error) {
                emit operationFinished(code == 0, code == 0 ? tr("Staged all changes") : QString::fromUtf8(error));
                if (code == 0) {
                    refreshStatus();
                }
            });
}

void GitService::commit(const QString& message, const QStringList& paths, bool amend, bool signOff, bool push)
{
    const auto doCommit = [this, message, paths, amend, signOff, push] {
        QStringList arguments{QStringLiteral("commit"), QStringLiteral("-m"), message};
        if (amend) {
            arguments.append(QStringLiteral("--amend"));
        }
        if (signOff) {
            arguments.append(QStringLiteral("--signoff"));
        }
        if (!paths.isEmpty()) {
            arguments.append(QStringLiteral("--"));
            arguments.append(paths);
        }

        enqueue(arguments, [this, push](int commitCode, const QByteArray&, const QByteArray& commitError) {
            if (commitCode != 0) {
                emit operationFinished(false, QString::fromUtf8(commitError).trimmed());
                return;
            }

            if (!push) {
                emit operationFinished(true, tr("Committed"));
                refreshStatus();
                return;
            }

            enqueue({QStringLiteral("push")}, [this](int pushCode, const QByteArray&, const QByteArray& pushError) {
                emit operationFinished(pushCode == 0, pushCode == 0 ? tr("Committed and pushed")
                                                                    : QString::fromUtf8(pushError).trimmed());
                refreshStatus();
            });
        });
    };

    QStringList addArguments{QStringLiteral("add"), QStringLiteral("-A")};
    if (!paths.isEmpty()) {
        addArguments.append(QStringLiteral("--"));
        addArguments.append(paths);
    }

    enqueue(addArguments, [this, doCommit](int code, const QByteArray&, const QByteArray& error) {
        if (code != 0) {
            emit operationFinished(false, QString::fromUtf8(error).trimmed());
            return;
        }
        doCommit();
    });
}

void GitService::initRepository(const QString& directory)
{
    if (directory.trimmed().isEmpty() || !QFileInfo(directory).isDir()) {
        emit operationFinished(false, tr("Directory does not exist: %1").arg(directory));
        return;
    }
    const QString target = QDir(directory).filePath(QStringLiteral(".git"));
    if (QFileInfo::exists(target)) {
        emit operationFinished(false, tr("Git repository already exists in %1").arg(directory));
        return;
    }

    enqueue(
        {QStringLiteral("init")},
        [this, directory](int code, const QByteArray&, const QByteArray& error) {
            emit operationFinished(code == 0, code == 0 ? tr("Initialized Git repository in %1").arg(directory)
                                                        : QString::fromUtf8(error).trimmed());
        },
        {}, directory);
}

void GitService::cloneRepository(const QString& url, const QString& directory)
{
    const QString trimmedUrl = url.trimmed();
    const QString projectName = repositoryNameFromUrl(trimmedUrl);
    if (projectName.isEmpty()) {
        emit operationFinished(false, tr("Invalid Git repository URL: %1").arg(url));
        return;
    }
    if (directory.trimmed().isEmpty() || !QFileInfo(directory).isDir()) {
        emit operationFinished(false, tr("Directory does not exist: %1").arg(directory));
        return;
    }

    const QString target = cloneDestinationPath(trimmedUrl, directory);
    if (QFileInfo::exists(target)) {
        emit operationFinished(false, tr("Project already exists: %1").arg(target));
        return;
    }

    enqueue(
        {QStringLiteral("clone"), QStringLiteral("--"), trimmedUrl, target},
        [this, target](int code, const QByteArray&, const QByteArray& error) {
            emit operationFinished(code == 0,
                                   code == 0 ? tr("Cloned %1").arg(target) : QString::fromUtf8(error).trimmed());
        },
        {}, directory);
}

void GitService::runCommand(const QStringList& arguments, CommandCallback callback)
{
    enqueue(arguments, std::move(callback));
}

void GitService::runCommand(const QStringList& arguments, const QByteArray& input, CommandCallback callback)
{
    enqueue(arguments, std::move(callback), input);
}

void GitService::enqueue(const QStringList& arguments, Callback callback, const QByteArray& input,
                         const QString& workingDirectory)
{
    m_jobs.enqueue(Job{arguments, input, std::move(callback), workingDirectory});
    runNext();
}

void GitService::runNext()
{
    if (m_busy || m_jobs.isEmpty()) {
        return;
    }

    m_busy = true;
    Job job = m_jobs.dequeue();
    m_current = std::move(job.callback);
    m_currentInput = job.input;

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // Read-only commands such as `git status` must not refresh the index and
    // leave an index.lock behind when the IDE shuts down mid-command.
    environment.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));

    QStringList arguments = job.arguments;
    if (m_credentials.isValid() && !m_credentialHelperProgram.isEmpty()) {
        // Clear every configured credential helper before adding Loom's own:
        // otherwise a saved system account would be tried before the project
        // credentials and could authenticate as the wrong user (or fail).
        QString helper = QDir::fromNativeSeparators(m_credentialHelperProgram);
        helper.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
        const QString quotedHelper = QLatin1Char('\'') + helper + QLatin1Char('\'');
        arguments = QStringList{QStringLiteral("-c"), QStringLiteral("credential.helper="), QStringLiteral("-c"),
                                QStringLiteral("credential.helper=!") + quotedHelper} +
                    arguments;

        environment.insert(QStringLiteral("LOOM_GIT_CREDENTIAL_HELPER"), QStringLiteral("1"));
        environment.insert(QStringLiteral("LOOM_GIT_CREDENTIAL_USERNAME"), m_credentials.username);
        environment.insert(QStringLiteral("LOOM_GIT_CREDENTIAL_PASSWORD"), m_credentials.password);
        // Never hang waiting for a terminal prompt; our helper supplies both
        // the username and password even when the remote URL embeds a user.
        environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
        environment.insert(QStringLiteral("GIT_ASKPASS_REQUIRE"), QStringLiteral("never"));
    }

    m_process->setProcessEnvironment(environment);
    m_process->setWorkingDirectory(job.workingDirectory.isEmpty() ? m_root : job.workingDirectory);
    m_process->start(QStringLiteral("git"), arguments);
}

void GitService::finishCurrent()
{
    const QByteArray output = m_process->readAllStandardOutput();
    const QByteArray error = m_process->readAllStandardError();
    const int exitCode = m_process->exitCode();

    Callback callback = std::move(m_current);
    m_current = nullptr;
    m_busy = false;

    if (callback) {
        callback(exitCode, output, error);
    }
    runNext();
}

} // namespace loom
