// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitService.h"

#include "core/DiffParser.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace loom;

namespace {

QByteArray git(const QString& directory, const QStringList& arguments)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.start(QStringLiteral("git"), arguments);
    process.waitForFinished(10000);
    return process.readAllStandardOutput() + process.readAllStandardError();
}

} // namespace

class TestGitService : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void statusDiffAndCommit();
    void worktreeCommand();
    void branchesAndLog();
    void blame();
    void hunkStaging();

private:
    QTemporaryDir m_dir;
};

void TestGitService::init()
{
    QVERIFY(m_dir.isValid());

    git(m_dir.path(), {QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")});
    git(m_dir.path(), {QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")});
    git(m_dir.path(), {QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")});

    QFile file(m_dir.filePath(QStringLiteral("a.py")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("print('a')\n");
    file.close();

    git(m_dir.path(), {QStringLiteral("add"), QStringLiteral("a.py")});
    git(m_dir.path(), {QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")});
}

void TestGitService::statusDiffAndCommit()
{
    GitService service;
    service.setRepositoryRoot(m_dir.path());

    GitStatus status;
    connect(&service, &GitService::statusReady, this, [&status](const GitStatus& value) { status = value; });

    QFile file(m_dir.filePath(QStringLiteral("a.py")));
    QVERIFY(file.open(QIODevice::Append));
    file.write("print('b')\n");
    file.close();

    service.refreshStatus();
    QTRY_VERIFY_WITH_TIMEOUT(!status.files.isEmpty(), 5000);
    QCOMPARE(status.files.first().kind, QStringLiteral("Modified"));

    QString diff;
    connect(&service, &GitService::diffReady, this, [&diff](const QString&, const QString& value) { diff = value; });
    service.requestDiff(QStringLiteral("a.py"));
    QTRY_VERIFY_WITH_TIMEOUT(diff.contains(QStringLiteral("print('b')")), 5000);

    bool committed = false;
    connect(&service, &GitService::operationFinished, this,
            [&committed](bool success, const QString&) { committed = success; });
    service.commit(QStringLiteral("second"));
    QTRY_VERIFY_WITH_TIMEOUT(committed, 5000);
    QCOMPARE(git(m_dir.path(), {QStringLiteral("status"), QStringLiteral("--porcelain")}).trimmed(), QByteArray());
}

void TestGitService::branchesAndLog()
{
    GitService service;
    service.setRepositoryRoot(m_dir.path());

    QStringList branches;
    QString current;
    connect(&service, &GitService::branchesReady, this,
            [&branches, &current](const QStringList& value, const QString& branch) {
                branches = value;
                current = branch;
            });

    service.requestBranches();
    QTRY_VERIFY_WITH_TIMEOUT(branches.contains(QStringLiteral("main")), 5000);
    QCOMPARE(current, QStringLiteral("main"));

    service.createBranch(QStringLiteral("feature"));
    QTRY_COMPARE_WITH_TIMEOUT(current, QStringLiteral("feature"), 5000);

    service.checkoutBranch(QStringLiteral("main"));
    QTRY_COMPARE_WITH_TIMEOUT(current, QStringLiteral("main"), 5000);

    QVector<GitLogEntry> entries;
    connect(&service, &GitService::logReady, this, [&entries](const QVector<GitLogEntry>& value) { entries = value; });
    service.requestLog(10);
    QTRY_VERIFY_WITH_TIMEOUT(!entries.isEmpty(), 5000);

    QString commitDiff;
    connect(&service, &GitService::commitDiffReady, this,
            [&commitDiff](const QString&, const QString& value) { commitDiff = value; });
    service.requestCommitDiff(entries.first().hash);
    QTRY_VERIFY_WITH_TIMEOUT(commitDiff.contains(QStringLiteral("print('a')")), 5000);

    service.deleteBranch(QStringLiteral("feature"));
    QTRY_VERIFY_WITH_TIMEOUT(!branches.contains(QStringLiteral("feature")), 5000);
}

void TestGitService::worktreeCommand()
{
    GitService service;
    service.setRepositoryRoot(m_dir.path());

    const QString worktrees = m_dir.path() + QStringLiteral(".worktrees");
    QVERIFY(QDir().mkpath(worktrees));
    const QString worktreePath = worktrees + QStringLiteral("/test");

    int exitCode = -1;
    service.runCommand({QStringLiteral("worktree"), QStringLiteral("add"), QStringLiteral("-b"),
                        QStringLiteral("agent/test"), worktreePath},
                       [&exitCode](int code, const QByteArray&, const QByteArray&) { exitCode = code; });
    QTRY_COMPARE_WITH_TIMEOUT(exitCode, 0, 5000);
    QVERIFY(QFile::exists(worktreePath + QStringLiteral("/a.py")));

    exitCode = -1;
    service.runCommand({QStringLiteral("worktree"), QStringLiteral("remove"), QStringLiteral("--force"), worktreePath},
                       [&exitCode](int code, const QByteArray&, const QByteArray&) { exitCode = code; });
    QTRY_COMPARE_WITH_TIMEOUT(exitCode, 0, 5000);
    QVERIFY(!QDir(worktreePath).exists());
}

void TestGitService::blame()
{
    GitService service;
    service.setRepositoryRoot(m_dir.path());

    QVector<GitBlameLine> lines;
    connect(&service, &GitService::blameReady, this,
            [&lines](const QString&, const QVector<GitBlameLine>& value) { lines = value; });
    service.requestBlame(QStringLiteral("a.py"));

    QTRY_VERIFY_WITH_TIMEOUT(!lines.isEmpty(), 5000);
    QCOMPARE(lines.first().author, QStringLiteral("Loom Test"));
    QVERIFY(lines.first().text.contains(QStringLiteral("print")));
}

void TestGitService::hunkStaging()
{
    GitService service;
    service.setRepositoryRoot(m_dir.path());

    QStringList content;
    for (int i = 0; i < 20; ++i) {
        content.append(QStringLiteral("value_%1 = %1").arg(i));
    }

    QFile file(m_dir.filePath(QStringLiteral("hunks.py")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write((content.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    file.close();
    git(m_dir.path(), {QStringLiteral("add"), QStringLiteral("hunks.py")});
    git(m_dir.path(), {QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("hunks")});

    content[1] = QStringLiteral("value_1 = 100");
    content[18] = QStringLiteral("value_18 = 1800");
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write((content.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    file.close();

    QString diff;
    connect(&service, &GitService::diffReady, this, [&diff](const QString&, const QString& value) { diff = value; });
    service.requestDiff(QStringLiteral("hunks.py"));
    QTRY_VERIFY_WITH_TIMEOUT(diff.contains(QStringLiteral("@@")), 5000);

    const QVector<FileDiff> files = parseUnifiedDiff(diff);
    QCOMPARE(files.size(), 1);
    QVERIFY(files.first().hunks.size() >= 2);

    const QString patch = buildHunkPatch(files.first(), {0});
    bool applied = false;
    int exitCode = -1;
    service.runCommand({QStringLiteral("apply"), QStringLiteral("--cached")}, patch.toUtf8(),
                       [&](int code, const QByteArray&, const QByteArray& error) {
                           exitCode = code;
                           applied = true;
                           if (code != 0) {
                               qWarning() << error;
                           }
                       });

    QTRY_VERIFY_WITH_TIMEOUT(applied, 5000);
    QCOMPARE(exitCode, 0);

    const QByteArray staged = git(m_dir.path(), {QStringLiteral("diff"), QStringLiteral("--cached"),
                                                 QStringLiteral("--"), QStringLiteral("hunks.py")});
    const QByteArray unstaged =
        git(m_dir.path(), {QStringLiteral("diff"), QStringLiteral("--"), QStringLiteral("hunks.py")});

    const auto hunkCount = [](const QByteArray& diff) {
        int count = 0;
        for (const QByteArray& line : diff.split('\n')) {
            if (line.startsWith("@@")) {
                ++count;
            }
        }
        return count;
    };
    QCOMPARE(hunkCount(staged), 1);
    QCOMPARE(hunkCount(unstaged), 1);

    git(m_dir.path(), {QStringLiteral("reset"), QStringLiteral("--hard")});
}

QTEST_GUILESS_MAIN(TestGitService)

#include "test_git_service.moc"
