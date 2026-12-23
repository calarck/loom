// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitService.h"

#include "core/DiffParser.h"
#include "settings/Settings.h"
#include "vcs/CommitGraph.h"
#include "vcs/GitCredentialDialog.h"
#include "vcs/GitCredentials.h"
#include "vcs/GitPushDialog.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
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
    void unbornBranch();
    void blame();
    void hunkStaging();
    void commitSelection();
    void logGraphAndDetails();
    void graphLanes();
    void sideBySideRows();
    void mergeCommitDiffs();
    void pushPreviewParsing();
    void stashes();
    void fileAtHeadForGutter();
    void repositoryUrlParsing();
    void initRepository();
    void cloneRepository();
    void cloneExistingProject();
    void credentialHelperOverridesDefault();
    void credentialedCommandUsesStoredCredentials();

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
    // The log rows show who committed and when, so the service must provide
    // the author and a minute-precision date for every entry.
    QCOMPARE(entries.first().author, QStringLiteral("Loom Test"));
    const QRegularExpression minuteDate(QStringLiteral("^\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}$"));
    QVERIFY2(minuteDate.match(entries.first().date).hasMatch(), qPrintable(entries.first().date));

    QString commitDiff;
    connect(&service, &GitService::commitDiffReady, this,
            [&commitDiff](const QString&, const QString& value) { commitDiff = value; });
    service.requestCommitDiff(entries.first().hash);
    QTRY_VERIFY_WITH_TIMEOUT(commitDiff.contains(QStringLiteral("print('a')")), 5000);

    service.deleteBranch(QStringLiteral("feature"));
    QTRY_VERIFY_WITH_TIMEOUT(!branches.contains(QStringLiteral("feature")), 5000);
}

void TestGitService::unbornBranch()
{
    // A freshly initialised repository has an unborn HEAD: the branch exists
    // by name only, without a commit. It must still be reported as current.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    git(dir.path(), {QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("master")});

    GitService service;
    service.setRepositoryRoot(dir.path());

    GitStatus status;
    connect(&service, &GitService::statusReady, this, [&status](const GitStatus& value) { status = value; });
    service.refreshStatus();
    QTRY_COMPARE_WITH_TIMEOUT(status.branch, QStringLiteral("master"), 5000);

    QStringList branches;
    QString current;
    connect(&service, &GitService::branchesReady, this,
            [&branches, &current](const QStringList& value, const QString& branch) {
                branches = value;
                current = branch;
            });
    service.requestBranches();
    QTRY_COMPARE_WITH_TIMEOUT(current, QStringLiteral("master"), 5000);
    QVERIFY(branches.contains(QStringLiteral("master")));

    QVector<GitBranchRef> refs;
    connect(&service, &GitService::branchTreeReady, this,
            [&refs](const QVector<GitBranchRef>& value) { refs = value; });
    service.requestBranchTree();
    QTRY_VERIFY_WITH_TIMEOUT(!refs.isEmpty(), 5000);
    QCOMPARE(refs.first().name, QStringLiteral("master"));
    QVERIFY(refs.first().current);
    QVERIFY(!refs.first().remote);
    QVERIFY(!refs.first().tag);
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

void TestGitService::commitSelection()
{
    GitService service;
    service.setRepositoryRoot(m_dir.path());

    bool finished = false;
    bool succeeded = false;
    connect(&service, &GitService::operationFinished, this, [&](bool success, const QString&) {
        finished = true;
        succeeded = success;
    });

    QFile tracked(m_dir.filePath(QStringLiteral("a.py")));
    QVERIFY(tracked.open(QIODevice::Append));
    tracked.write("print('changed')\n");
    tracked.close();

    QFile untracked(m_dir.filePath(QStringLiteral("b.py")));
    QVERIFY(untracked.open(QIODevice::WriteOnly));
    untracked.write("print('b')\n");
    untracked.close();

    service.commit(QStringLiteral("only a"), {QStringLiteral("a.py")});
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QVERIFY(succeeded);

    const QByteArray untrackedStatus = git(m_dir.path(), {QStringLiteral("status"), QStringLiteral("--porcelain"),
                                                          QStringLiteral("--"), QStringLiteral("b.py")});
    QVERIFY(untrackedStatus.startsWith("??"));
    const QByteArray committedFiles = git(m_dir.path(), {QStringLiteral("show"), QStringLiteral("--name-only"),
                                                         QStringLiteral("--format="), QStringLiteral("HEAD")});
    QVERIFY(committedFiles.contains("a.py"));
    QVERIFY(!committedFiles.contains("b.py"));

    finished = false;
    service.commit(QStringLiteral("add b"), {QStringLiteral("b.py")}, false, true);
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QVERIFY(succeeded);
    QVERIFY(git(m_dir.path(), {QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%B")})
                .contains("Signed-off-by"));

    const QByteArray beforeAmend =
        git(m_dir.path(), {QStringLiteral("rev-list"), QStringLiteral("--count"), QStringLiteral("HEAD")});
    QVERIFY(tracked.open(QIODevice::Append));
    tracked.write("print('amended')\n");
    tracked.close();

    finished = false;
    service.commit(QStringLiteral("amended"), {QStringLiteral("a.py")}, true);
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QVERIFY(succeeded);
    QCOMPARE(git(m_dir.path(), {QStringLiteral("rev-list"), QStringLiteral("--count"), QStringLiteral("HEAD")}),
             beforeAmend);
    QVERIFY(git(m_dir.path(), {QStringLiteral("show"), QStringLiteral("--name-only"), QStringLiteral("--format="),
                               QStringLiteral("HEAD")})
                .contains("a.py"));
}

void TestGitService::logGraphAndDetails()
{
    GitService service;
    service.setRepositoryRoot(m_dir.path());

    QVector<GitLogEntry> entries;
    connect(&service, &GitService::logReady, this, [&entries](const QVector<GitLogEntry>& value) { entries = value; });
    service.requestLog(50);
    QTRY_VERIFY_WITH_TIMEOUT(!entries.isEmpty(), 5000);
    QCOMPARE(entries.first().hash.size(), 40);
    QVERIFY(entries.first().parents.size() <= 1);

    QVector<GitBranchRef> refs;
    connect(&service, &GitService::branchTreeReady, this,
            [&refs](const QVector<GitBranchRef>& value) { refs = value; });
    service.requestBranchTree();
    QTRY_VERIFY_WITH_TIMEOUT(!refs.isEmpty(), 5000);
    bool foundMain = false;
    for (const GitBranchRef& ref : refs) {
        if (ref.name == QStringLiteral("main") && ref.current && !ref.remote && !ref.tag) {
            foundMain = true;
        }
    }
    QVERIFY(foundMain);

    GitCommitDetails details;
    connect(&service, &GitService::commitDetailsReady, this,
            [&details](const GitCommitDetails& value) { details = value; });
    service.requestCommitDetails(entries.first().hash);
    QTRY_VERIFY_WITH_TIMEOUT(!details.files.isEmpty(), 5000);
    QCOMPARE(details.hash, entries.first().hash);
    QVERIFY(details.message.contains(QStringLiteral("initial")));
    QCOMPARE(details.files.first().path, QStringLiteral("a.py"));

    QString fileDiff;
    connect(&service, &GitService::commitFileDiffReady, this,
            [&fileDiff](const QString&, const QString&, const QString& value) { fileDiff = value; });
    service.requestCommitFileDiff(entries.first().hash, QStringLiteral("a.py"));
    QTRY_VERIFY_WITH_TIMEOUT(fileDiff.contains(QStringLiteral("print('a')")), 5000);
}

void TestGitService::graphLanes()
{
    GitLogEntry merge;
    merge.hash = QStringLiteral("m");
    merge.parents = {QStringLiteral("a"), QStringLiteral("b")};
    GitLogEntry first;
    first.hash = QStringLiteral("a");
    GitLogEntry second;
    second.hash = QStringLiteral("b");

    const QVector<GraphRow> rows = computeGraphRows({merge, first, second});
    QCOMPARE(rows.size(), 3);
    QCOMPARE(rows.at(0).lane, 0);
    QVERIFY(rows.at(0).laneCount >= 2);

    bool mergedIntoSecondLane = false;
    for (const GraphEdge& edge : rows.at(0).edges) {
        if (edge.fromRow == 1 && edge.toRow == 2 && edge.toLane == 1) {
            mergedIntoSecondLane = true;
        }
    }
    QVERIFY(mergedIntoSecondLane);
}

void TestGitService::sideBySideRows()
{
    const QString diff = QStringLiteral("diff --git a/a.txt b/a.txt\n"
                                        "--- a/a.txt\n"
                                        "+++ b/a.txt\n"
                                        "@@ -1,3 +1,3 @@\n"
                                        " context\n"
                                        "-old\n"
                                        "+new\n"
                                        " tail\n");
    const QVector<DiffSideBySideRow> rows = buildSideBySideRows(diff);
    QCOMPARE(rows.size(), 5);
    QCOMPARE(rows.at(0).kind, DiffRowKind::FileHeader);
    QCOMPARE(rows.at(0).leftText, QStringLiteral("a.txt"));
    QCOMPARE(rows.at(1).kind, DiffRowKind::HunkHeader);
    QCOMPARE(rows.at(1).hunkIndex, 0);
    QCOMPARE(rows.at(2).kind, DiffRowKind::Context);
    QCOMPARE(rows.at(2).leftLine, 1);
    QCOMPARE(rows.at(2).rightLine, 1);
    QCOMPARE(rows.at(3).kind, DiffRowKind::Modified);
    QCOMPARE(rows.at(3).leftLine, 2);
    QCOMPARE(rows.at(3).leftText, QStringLiteral("old"));
    QCOMPARE(rows.at(3).rightLine, 2);
    QCOMPARE(rows.at(3).rightText, QStringLiteral("new"));
    QCOMPARE(rows.at(3).hunkIndex, 0);
    QCOMPARE(rows.at(4).kind, DiffRowKind::Context);
    QCOMPARE(rows.at(4).leftLine, 3);
    QCOMPARE(rows.at(4).rightLine, 3);
}

void TestGitService::mergeCommitDiffs()
{
    git(m_dir.path(), {QStringLiteral("checkout"), QStringLiteral("-b"), QStringLiteral("feature")});
    QFile feature(m_dir.filePath(QStringLiteral("f.txt")));
    QVERIFY(feature.open(QIODevice::WriteOnly));
    feature.write("feature\n");
    feature.close();
    git(m_dir.path(), {QStringLiteral("add"), QStringLiteral("f.txt")});
    git(m_dir.path(), {QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("feature work")});

    git(m_dir.path(), {QStringLiteral("checkout"), QStringLiteral("main")});
    QFile mainFile(m_dir.filePath(QStringLiteral("a.py")));
    QVERIFY(mainFile.open(QIODevice::Append));
    mainFile.write("print('main')\n");
    mainFile.close();
    git(m_dir.path(), {QStringLiteral("commit"), QStringLiteral("-am"), QStringLiteral("main work")});
    git(m_dir.path(), {QStringLiteral("merge"), QStringLiteral("--no-ff"), QStringLiteral("feature"),
                       QStringLiteral("-m"), QStringLiteral("merge feature")});
    const QString merge =
        QString::fromUtf8(git(m_dir.path(), {QStringLiteral("rev-parse"), QStringLiteral("HEAD")})).trimmed();

    GitService service;
    service.setRepositoryRoot(m_dir.path());

    GitCommitDetails details;
    connect(&service, &GitService::commitDetailsReady, this,
            [&details](const GitCommitDetails& value) { details = value; });
    service.requestCommitDetails(merge);
    QTRY_VERIFY_WITH_TIMEOUT(!details.files.isEmpty(), 5000);
    bool foundFeature = false;
    for (const GitChangedFile& file : details.files) {
        if (file.path == QStringLiteral("f.txt") && file.status == QStringLiteral("A")) {
            foundFeature = true;
        }
    }
    QVERIFY(foundFeature);

    QString fileDiff;
    connect(&service, &GitService::commitFileDiffReady, this,
            [&fileDiff](const QString&, const QString&, const QString& value) { fileDiff = value; });
    service.requestCommitFileDiff(merge, QStringLiteral("f.txt"));
    QTRY_VERIFY_WITH_TIMEOUT(!fileDiff.isEmpty(), 5000);
    QVERIFY(fileDiff.contains(QStringLiteral("+feature")));

    QString commitDiff;
    connect(&service, &GitService::commitDiffReady, this,
            [&commitDiff](const QString&, const QString& value) { commitDiff = value; });
    service.requestCommitDiff(merge);
    QTRY_VERIFY_WITH_TIMEOUT(!commitDiff.isEmpty(), 5000);
    QVERIFY(commitDiff.contains(QStringLiteral("feature")));
}

void TestGitService::pushPreviewParsing()
{
    // `git log --name-status --pretty=format:%h%x1f%s` output, newest first.
    const QByteArray output = "a1b2c3d\x1f"
                              "First change\n"
                              "M\tfile1.txt\n"
                              "A\tfile2.txt\n"
                              "\n"
                              "e4f5g6h\x1f"
                              "Second change\n"
                              "M\tfile1.txt\n"
                              "D\told.txt\n"
                              "R100\told name.txt\tnew name.txt\n";

    const GitPushPreview preview = parsePushLog(output);
    QCOMPARE(preview.commits.size(), 2);
    QCOMPARE(preview.commits.at(0).hash, QStringLiteral("a1b2c3d"));
    QCOMPARE(preview.commits.at(0).subject, QStringLiteral("First change"));
    QCOMPARE(preview.commits.at(1).hash, QStringLiteral("e4f5g6h"));

    // A path touched by several commits appears once, with the newest status.
    QCOMPARE(preview.files.size(), 4);
    QCOMPARE(preview.files.at(0).path, QStringLiteral("file1.txt"));
    QCOMPARE(preview.files.at(0).status, QStringLiteral("M"));
    QCOMPARE(preview.files.at(1).status, QStringLiteral("A"));
    QCOMPARE(preview.files.at(2).status, QStringLiteral("D"));
    QCOMPARE(preview.files.at(3).path, QStringLiteral("new name.txt"));
    QCOMPARE(preview.files.at(3).status, QStringLiteral("R100"));
}

void TestGitService::stashes()
{
    git(m_dir.path(), {QStringLiteral("stash"), QStringLiteral("clear")});

    GitService service;
    service.setRepositoryRoot(m_dir.path());

    QVector<GitStashEntry> stashes;
    connect(&service, &GitService::stashesReady, this,
            [&stashes](const QVector<GitStashEntry>& value) { stashes = value; });

    QFile file(m_dir.filePath(QStringLiteral("a.py")));
    QVERIFY(file.open(QIODevice::Append));
    file.write("print('stashed')\n");
    file.close();

    bool finished = false;
    bool succeeded = false;
    connect(&service, &GitService::operationFinished, this, [&](bool success, const QString&) {
        finished = true;
        succeeded = success;
    });

    service.stashPush(QStringLiteral("wip"));
    QTRY_VERIFY_WITH_TIMEOUT(finished && succeeded, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!stashes.isEmpty(), 5000);
    QVERIFY(stashes.first().ref.startsWith(QStringLiteral("stash@{")));
    QVERIFY(stashes.first().message.contains(QStringLiteral("wip")));
    QCOMPARE(git(m_dir.path(), {QStringLiteral("status"), QStringLiteral("--porcelain")}).trimmed(), QByteArray());

    QString diff;
    connect(&service, &GitService::stashDiffReady, this,
            [&diff](const QString&, const QString& value) { diff = value; });
    service.requestStashDiff(stashes.first().ref);
    QTRY_VERIFY_WITH_TIMEOUT(diff.contains(QStringLiteral("print('stashed')")), 5000);

    finished = false;
    service.stashPop(stashes.first().ref);
    QTRY_VERIFY_WITH_TIMEOUT(finished && succeeded, 5000);
    QVERIFY(!git(m_dir.path(), {QStringLiteral("status"), QStringLiteral("--porcelain")}).trimmed().isEmpty());
}

void TestGitService::fileAtHeadForGutter()
{
    GitService service;
    service.setRepositoryRoot(m_dir.path());

    struct HeadResult
    {
        bool inRepository = false;
        bool exists = false;
        QByteArray data;
    };
    QHash<QString, HeadResult> results;
    connect(&service, &GitService::fileAtHeadReady, this,
            [&results](const QString& path, bool inRepository, bool exists, const QByteArray& data) {
                results.insert(path, HeadResult{inRepository, exists, data});
            });

    const QString tracked = m_dir.filePath(QStringLiteral("a.py"));
    service.requestFileAtHead(tracked);
    QTRY_VERIFY_WITH_TIMEOUT(results.contains(tracked), 5000);
    QVERIFY(results.value(tracked).inRepository);
    QVERIFY(results.value(tracked).exists);
    QCOMPARE(results.value(tracked).data, QByteArray("print('a')\n"));

    const QString missing = m_dir.filePath(QStringLiteral("missing.py"));
    service.requestFileAtHead(missing);
    QTRY_VERIFY_WITH_TIMEOUT(results.contains(missing), 5000);
    QVERIFY(results.value(missing).inRepository);
    QVERIFY(!results.value(missing).exists);
    QVERIFY(results.value(missing).data.isEmpty());

    QTemporaryDir outsideDir;
    QVERIFY(outsideDir.isValid());
    const QString outside = outsideDir.filePath(QStringLiteral("outside.py"));
    service.requestFileAtHead(outside);
    QTRY_VERIFY_WITH_TIMEOUT(results.contains(outside), 5000);
    QVERIFY(!results.value(outside).inRepository);
    QVERIFY(!results.value(outside).exists);
}

void TestGitService::repositoryUrlParsing()
{
    QCOMPARE(loom::repositoryNameFromUrl(QStringLiteral("https://github.com/owner/repo.git")), QStringLiteral("repo"));
    QCOMPARE(loom::repositoryNameFromUrl(QStringLiteral("git@github.com:owner/repo.git")), QStringLiteral("repo"));
    QCOMPARE(loom::repositoryNameFromUrl(QStringLiteral("https://example.com/owner/repo/")), QStringLiteral("repo"));
    QCOMPARE(loom::repositoryNameFromUrl(QStringLiteral("git@github.com:repo.git")), QStringLiteral("repo"));
    QVERIFY(loom::repositoryNameFromUrl(QString()).isEmpty());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QCOMPARE(loom::cloneDestinationPath(QStringLiteral("https://github.com/owner/repo.git"), dir.path()),
             QDir(dir.path()).filePath(QStringLiteral("repo")));
    QVERIFY(loom::cloneDestinationPath(QString(), dir.path()).isEmpty());
}

void TestGitService::initRepository()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    GitService service;
    bool finished = false;
    bool succeeded = false;
    QString message;
    connect(&service, &GitService::operationFinished, this, [&](bool success, const QString& value) {
        finished = true;
        succeeded = success;
        message = value;
    });

    service.initRepository(dir.path());
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QVERIFY2(succeeded, qPrintable(message));
    QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral(".git"))));

    // Running init in a repository that already exists must not recreate it.
    finished = false;
    succeeded = true;
    service.initRepository(dir.path());
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QVERIFY(!succeeded);
    QVERIFY(message.contains(QStringLiteral("exist"), Qt::CaseInsensitive));
}

void TestGitService::cloneRepository()
{
    QTemporaryDir source;
    QVERIFY(source.isValid());
    git(source.path(), {QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")});
    git(source.path(), {QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")});
    git(source.path(), {QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")});
    QFile file(source.filePath(QStringLiteral("hello.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("hello\n");
    file.close();
    git(source.path(), {QStringLiteral("add"), QStringLiteral("hello.txt")});
    git(source.path(), {QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")});

    QTemporaryDir parent;
    QVERIFY(parent.isValid());
    const QString projectName = QFileInfo(source.path()).fileName();

    GitService service;
    bool finished = false;
    bool succeeded = false;
    QString message;
    connect(&service, &GitService::operationFinished, this, [&](bool success, const QString& value) {
        finished = true;
        succeeded = success;
        message = value;
    });

    service.cloneRepository(source.path(), parent.path());
    QTRY_VERIFY_WITH_TIMEOUT(finished, 10000);
    QVERIFY2(succeeded, qPrintable(message));

    const QString target = QDir(parent.path()).filePath(projectName);
    QVERIFY(QFileInfo::exists(target + QStringLiteral("/.git")));
    QVERIFY(QFileInfo::exists(target + QStringLiteral("/hello.txt")));
}

void TestGitService::cloneExistingProject()
{
    QTemporaryDir parent;
    QVERIFY(parent.isValid());
    QVERIFY(QDir(parent.path()).mkdir(QStringLiteral("demo")));

    GitService service;
    bool finished = false;
    bool succeeded = true;
    QString message;
    connect(&service, &GitService::operationFinished, this, [&](bool success, const QString& value) {
        finished = true;
        succeeded = success;
        message = value;
    });

    service.cloneRepository(QStringLiteral("https://example.com/team/demo.git"), parent.path());
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QVERIFY(!succeeded);
    QVERIFY(message.contains(QStringLiteral("exist"), Qt::CaseInsensitive));
}

void TestGitService::credentialHelperOverridesDefault()
{
    const QString helperDir = QDir(m_dir.path()).filePath(QStringLiteral("helper dir"));
    QVERIFY(QDir().mkpath(helperDir));
    const QString helper = QDir(helperDir).filePath(QStringLiteral("credential-helper.sh"));
    QFile helperFile(helper);
    QVERIFY(helperFile.open(QIODevice::WriteOnly | QIODevice::Text));
    helperFile.write("#!/bin/sh\n"
                     "if [ \"$1\" = get ]; then\n"
                     "  printf 'username=%s\\npassword=%s\\n' \"$LOOM_GIT_CREDENTIAL_USERNAME\" "
                     "\"$LOOM_GIT_CREDENTIAL_PASSWORD\"\n"
                     "fi\n");
    helperFile.close();
    QVERIFY(helperFile.setPermissions(helperFile.permissions() | QFileDevice::ExeOwner));

    QVERIFY(git(m_dir.path(), {QStringLiteral("config"), QStringLiteral("credential.helper"),
                               QStringLiteral("!f() { echo username=wrong; echo password=wrong; }; f")})
                .isEmpty());

    GitService service;
    service.setRepositoryRoot(m_dir.path());
    service.setCredentialHelperProgram(helper);
    service.setCredentials(GitCredentials{QStringLiteral("alice"), QStringLiteral("s3cret")});

    bool finished = false;
    int exitCode = -1;
    QByteArray output;
    service.runCommand({QStringLiteral("credential"), QStringLiteral("fill")},
                       QByteArrayLiteral("protocol=https\nhost=example.com\nusername=legacy\n\n"),
                       [&](int code, const QByteArray& out, const QByteArray&) {
                           finished = true;
                           exitCode = code;
                           output = out;
                       });
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QCOMPARE(exitCode, 0);
    QVERIFY2(output.contains("username=alice"), output.constData());
    QVERIFY2(output.contains("password=s3cret"), output.constData());
    QVERIFY(!output.contains("wrong"));
    QVERIFY(!output.contains("legacy"));
}

void TestGitService::credentialedCommandUsesStoredCredentials()
{
    SettingsService& settingsService = SettingsService::instance();
    settingsService.setConfigPathForTests(QDir(m_dir.path()).filePath(QStringLiteral("settings.toml")));
    const auto restoreSettings = qScopeGuard([&] {
        settingsService.setSettings(Settings{});
        settingsService.setConfigPathForTests({});
    });

    Settings settings;
    storeGitCredentials(settings, m_dir.path(), GitCredentials{QStringLiteral("alice"), QStringLiteral("s3cret")});
    settingsService.setSettings(settings);
    QVERIFY(git(m_dir.path(), {QStringLiteral("remote"), QStringLiteral("add"), QStringLiteral("origin"),
                               QStringLiteral("https://example.com/team/demo.git")})
                .isEmpty());

    GitService service;
    service.setRepositoryRoot(m_dir.path());
    bool finished = false;
    int exitCode = -1;
    QByteArray output;
    runGitCommandWithCredentials(&service, nullptr, QStringLiteral("origin"),
                                 {QStringLiteral("config"), QStringLiteral("user.name")},
                                 [&](int code, const QByteArray& out, const QByteArray&) {
                                     finished = true;
                                     exitCode = code;
                                     output = out;
                                 });
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QCOMPARE(exitCode, 0);
    QCOMPARE(output.trimmed(), QByteArrayLiteral("Loom Test"));

    // A remote that does not use HTTP(S) must not prompt or apply credentials.
    service.setCredentials(GitCredentials{QStringLiteral("stale"), QStringLiteral("stale")});
    QVERIFY(git(m_dir.path(), {QStringLiteral("remote"), QStringLiteral("set-url"), QStringLiteral("origin"),
                               QStringLiteral("git@example.com:team/demo.git")})
                .isEmpty());
    finished = false;
    exitCode = -1;
    runGitCommandWithCredentials(&service, nullptr, QStringLiteral("origin"),
                                 {QStringLiteral("config"), QStringLiteral("user.name")},
                                 [&](int code, const QByteArray& out, const QByteArray&) {
                                     finished = true;
                                     exitCode = code;
                                     output = out;
                                 });
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QCOMPARE(exitCode, 0);
    QVERIFY(!service.credentials().isValid());
}

QTEST_GUILESS_MAIN(TestGitService)

#include "test_git_service.moc"
