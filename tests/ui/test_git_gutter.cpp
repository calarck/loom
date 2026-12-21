// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/LineChanges.h"
#include "editor/CodeEditor.h"
#include "editor/EditorAreaContainer.h"
#include "settings/Settings.h"
#include "vcs/GitPanel.h"
#include "workbench/MainWindow.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace loom;

namespace {

bool runGit(const QString& directory, const QStringList& arguments)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.start(QStringLiteral("git"), arguments);
    if (!process.waitForFinished(10000)) {
        return false;
    }
    return process.exitCode() == 0;
}

bool hasChange(const QVector<LineChange>& changes, int line, LineChangeKind kind)
{
    for (const LineChange& change : changes) {
        if (change.line == line && change.kind == kind) {
            return true;
        }
    }
    return false;
}

} // namespace

class TestGitGutter : public QObject
{
    Q_OBJECT

private slots:
    void editorShowsLiveUncommittedLineMarkers();
};

void TestGitGutter::editorShowsLiveUncommittedLineMarkers()
{
    QTemporaryDir repo;
    QTemporaryDir settingsDir;
    QVERIFY(repo.isValid());
    QVERIFY(settingsDir.isValid());
    QVERIFY(runGit(repo.path(), {QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")}));
    QVERIFY(runGit(repo.path(), {QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")}));
    QVERIFY(runGit(repo.path(),
                   {QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")}));

    const QString filePath = repo.filePath(QStringLiteral("demo.txt"));
    QFile file(filePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("line1\nline2\nline3\nline4\nline5\n");
    file.close();
    QVERIFY(runGit(repo.path(), {QStringLiteral("add"), QStringLiteral("demo.txt")}));
    QVERIFY(runGit(repo.path(), {QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")}));

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(settingsDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = repo.path();
    settings.projectTrust.insert(QFileInfo(repo.path()).canonicalFilePath(), QStringLiteral("trusted"));
    service.setSettings(settings);

    MainWindow window(false);
    auto* editorArea = window.findChild<EditorAreaContainer*>();
    QVERIFY(editorArea != nullptr);
    window.openFolderPath(repo.path());
    window.openPath(filePath);
    CodeEditor* editor = editorArea->currentEditor();
    QVERIFY(editor != nullptr);
    QCOMPARE(editorArea->currentPath(), filePath);

    // A clean committed file eventually has no markers even though the async
    // base fetch has to finish first.
    QTest::qWait(300);
    QVERIFY(editor->gitLineChanges().isEmpty());

    // Unsaved local edits update the gutter live: line 2 modified, new line
    // inserted after line 3.
    editor->setPlainText(QStringLiteral("line1\nLINE2\nline3\nINSERTED\nline4\nline5\n"));
    QTRY_VERIFY_WITH_TIMEOUT(editor->gitLineChanges().size() == 2, 5000);
    QVERIFY(hasChange(editor->gitLineChanges(), 1, LineChangeKind::Modified));
    QVERIFY(hasChange(editor->gitLineChanges(), 3, LineChangeKind::Added));

    // Removing a line shows the deleted fold marker at the following line.
    editor->setPlainText(QStringLiteral("line1\nline2\nline3\nline5\n"));
    QTRY_VERIFY_WITH_TIMEOUT(hasChange(editor->gitLineChanges(), 3, LineChangeKind::Deleted), 5000);

    // An untracked file has no HEAD blob, so every editor line is added.
    const QString untrackedPath = repo.filePath(QStringLiteral("new.txt"));
    QFile untracked(untrackedPath);
    QVERIFY(untracked.open(QIODevice::WriteOnly));
    untracked.write("new1\nnew2\n");
    untracked.close();
    window.openPath(untrackedPath);
    CodeEditor* untrackedEditor = editorArea->currentEditor();
    QVERIFY(untrackedEditor != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(untrackedEditor->gitLineChanges().size(), 2, 5000);
    QVERIFY(hasChange(untrackedEditor->gitLineChanges(), 0, LineChangeKind::Added));
    QVERIFY(hasChange(untrackedEditor->gitLineChanges(), 1, LineChangeKind::Added));

    // Committing the edited content moves HEAD, and the refreshed base clears
    // the markers once the editor matches the new commit.
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write("line1\nline2\nline3\nline5\n");
    file.close();
    QVERIFY(runGit(repo.path(), {QStringLiteral("add"), QStringLiteral("demo.txt")}));
    QVERIFY(runGit(repo.path(), {QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("edited")}));
    auto* gitPanel = window.findChild<GitPanel*>();
    QVERIFY(gitPanel != nullptr);
    gitPanel->scheduleStatusRefresh();
    QTRY_VERIFY_WITH_TIMEOUT(editor->gitLineChanges().isEmpty(), 5000);

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

QTEST_MAIN(TestGitGutter)
#include "test_git_gutter.moc"
