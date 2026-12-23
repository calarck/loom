// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitBranchModel.h"
#include "vcs/GitBranchWidget.h"
#include "vcs/GitBranchesPopup.h"
#include "vcs/GitCloneDialog.h"
#include "vcs/GitCredentialDialog.h"
#include "vcs/GitService.h"

#include <QCheckBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QtTest/QtTest>

using namespace loom;

namespace {

GitBranchRef branch(const QString& name, bool remote = false, bool tag = false, bool current = false,
                    const QString& upstream = {}, int ahead = 0, int behind = 0)
{
    GitBranchRef ref;
    ref.name = name;
    ref.remote = remote;
    ref.tag = tag;
    ref.current = current;
    ref.upstream = upstream;
    ref.ahead = ahead;
    ref.behind = behind;
    return ref;
}

QTreeWidgetItem* findItem(QTreeWidgetItem* parent, const QString& text)
{
    if (!parent) {
        return nullptr;
    }
    if (parent->text(0) == text) {
        return parent;
    }
    for (int i = 0; i < parent->childCount(); ++i) {
        if (QTreeWidgetItem* found = findItem(parent->child(i), text)) {
            return found;
        }
    }
    return nullptr;
}

QTreeWidgetItem* findItem(QTreeWidget* tree, const QString& text)
{
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        if (QTreeWidgetItem* found = findItem(tree->topLevelItem(i), text)) {
            return found;
        }
    }
    return nullptr;
}

} // namespace

class TestGitBranchWidget : public QObject
{
    Q_OBJECT

private slots:
    void upstreamTrackParsing();
    void branchFilterMatches();
    void syncCounters();
    void widgetShowsBranchAndSync();
    void clickOpensPopup();
    void popupActions();
    void manyBranchesScroll();
    void popupFiltersRefs();
    void popupSelectsCurrentBranch();
    void cloneDialogTargetCheck();
    void credentialDialogFields();
};

void TestGitBranchWidget::upstreamTrackParsing()
{
    GitUpstreamState state = parseUpstreamTrack(QStringLiteral("origin/main"), QStringLiteral("[ahead 2, behind 3]"));
    QCOMPARE(state.upstream, QStringLiteral("origin/main"));
    QCOMPARE(state.ahead, 2);
    QCOMPARE(state.behind, 3);
    QVERIFY(!state.gone);

    state = parseUpstreamTrack(QStringLiteral("origin/main"), QStringLiteral("[behind 5]"));
    QCOMPARE(state.ahead, 0);
    QCOMPARE(state.behind, 5);

    state = parseUpstreamTrack(QStringLiteral("origin/main"), QStringLiteral("[gone]"));
    QVERIFY(state.gone);

    state = parseUpstreamTrack(QString(), QString());
    QCOMPARE(state.ahead, 0);
    QCOMPARE(state.behind, 0);
    QVERIFY(state.upstream.isEmpty());
}

void TestGitBranchWidget::branchFilterMatches()
{
    QVERIFY(branchMatchesFilter(QStringLiteral("feature/login"), QString()));
    QVERIFY(branchMatchesFilter(QStringLiteral("feature/login"), QStringLiteral("feat")));
    QVERIFY(branchMatchesFilter(QStringLiteral("feature/login"), QStringLiteral("FEAT LOG")));
    QVERIFY(branchMatchesFilter(QStringLiteral("feature/login"), QStringLiteral("ftr")));
    QVERIFY(!branchMatchesFilter(QStringLiteral("feature/login"), QStringLiteral("main")));
}

void TestGitBranchWidget::syncCounters()
{
    QCOMPARE(branchSyncText(0, 0), QString());
    QCOMPARE(branchSyncText(2, 0), QStringLiteral("2\u2191"));
    QCOMPARE(branchSyncText(0, 3), QStringLiteral("3\u2193"));
    QCOMPARE(branchSyncText(2, 3), QStringLiteral("3\u2193 2\u2191"));
}

void TestGitBranchWidget::widgetShowsBranchAndSync()
{
    GitService service;
    GitBranchWidget widget(&service);

    const QVector<GitBranchRef> refs{
        branch(QStringLiteral("main"), false, false, true, QStringLiteral("origin/main"), 2, 1),
        branch(QStringLiteral("origin/main"), true),
    };

    widget.setCurrentBranch(QStringLiteral("main"));
    widget.setBranchRefs(refs);

    auto* name = widget.findChild<QLabel*>(QStringLiteral("GitBranchName"));
    auto* incoming = widget.findChild<QLabel*>(QStringLiteral("GitBranchIncoming"));
    auto* outgoing = widget.findChild<QLabel*>(QStringLiteral("GitBranchOutgoing"));
    QVERIFY(name);
    QVERIFY(incoming);
    QVERIFY(outgoing);
    QCOMPARE(name->text(), QStringLiteral("main"));
    QVERIFY(!incoming->isHidden());
    QVERIFY(!outgoing->isHidden());

    widget.setCurrentBranch(QStringLiteral("feature/untracked"));
    QVERIFY(incoming->isHidden());
    QVERIFY(outgoing->isHidden());
}

void TestGitBranchWidget::clickOpensPopup()
{
    GitService service;
    GitBranchWidget widget(&service);
    widget.setCurrentBranch(QStringLiteral("main"));
    widget.setBranchRefs({
        branch(QStringLiteral("main"), false, false, true, QStringLiteral("origin/main"), 2, 1),
        branch(QStringLiteral("feature/login")),
        branch(QStringLiteral("origin/main"), true),
    });
    widget.resize(200, 24);
    widget.show();
    QTest::qWait(20);

    auto* name = widget.findChild<QLabel*>(QStringLiteral("GitBranchName"));
    QVERIFY(name);
    QTest::mouseClick(name, Qt::LeftButton, Qt::NoModifier, name->rect().center());
    QTest::qWait(20);

    auto* tree = widget.findChild<QTreeWidget*>(QStringLiteral("GitBranchesTree"));
    QVERIFY(tree);
    qDebug() << "popup visible" << tree->window()->isVisible() << tree->window()->windowFlags();
    QVERIFY(tree->window()->isVisible());
    tree->window()->hide();
    widget.hide();
}

void TestGitBranchWidget::popupActions()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto git = [&dir](const QStringList& arguments) {
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.start(QStringLiteral("git"), arguments);
        process.waitForFinished(10000);
        return process.exitCode();
    };
    QCOMPARE(git({QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")}), 0);
    git({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")});
    git({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")});
    QFile file(dir.filePath(QStringLiteral("a.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("a\n");
    file.close();
    git({QStringLiteral("add"), QStringLiteral("a.txt")});
    git({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")});

    GitService service;
    service.setRepositoryRoot(dir.path());
    GitBranchWidget widget(&service);
    widget.setCurrentBranch(QStringLiteral("main"));
    widget.setBranchRefs({branch(QStringLiteral("main"), false, false, true)});
    widget.resize(200, 24);
    widget.show();
    QTest::qWait(20);

    auto* tree = widget.findChild<QTreeWidget*>(QStringLiteral("GitBranchesTree"));
    QVERIFY(tree != nullptr);

    QTest::mouseClick(&widget, Qt::LeftButton);
    QTest::qWait(20);
    QVERIFY(tree->window()->isVisible());

    QSignalSpy commitSpy(&widget, &GitBranchWidget::commitRequested);
    QTreeWidgetItem* commitItem = findItem(tree, QStringLiteral("Commit..."));
    QVERIFY(commitItem != nullptr);
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualItemRect(commitItem).center());
    QTRY_COMPARE_WITH_TIMEOUT(commitSpy.count(), 1, 5000);

    QTest::mouseClick(&widget, Qt::LeftButton);
    QTest::qWait(20);
    QVERIFY(tree->window()->isVisible());

    QSignalSpy statusSpy(&widget, &GitBranchWidget::statusMessage);
    QTreeWidgetItem* updateItem = findItem(tree, QStringLiteral("Update Project"));
    QVERIFY(updateItem != nullptr);
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualItemRect(updateItem).center());
    QTRY_VERIFY_WITH_TIMEOUT(!statusSpy.isEmpty(), 5000);
    QVERIFY(statusSpy.last().at(0).toString().contains(QStringLiteral("failed")));

    widget.hide();
}

void TestGitBranchWidget::manyBranchesScroll()
{
    GitService service;
    GitBranchWidget widget(&service);
    QVector<GitBranchRef> refs;
    for (int i = 0; i < 40; ++i) {
        refs.append(branch(QStringLiteral("branch-%1").arg(i, 2, 10, QLatin1Char('0'))));
    }
    refs.append(branch(QStringLiteral("zzz-current"), false, false, true));
    widget.setCurrentBranch(QStringLiteral("zzz-current"));
    widget.setBranchRefs(refs);
    widget.resize(200, 24);
    widget.show();
    QTest::qWait(20);
    QTest::mouseClick(&widget, Qt::LeftButton);
    QTest::qWait(20);
    auto* tree = widget.findChild<QTreeWidget*>(QStringLiteral("GitBranchesTree"));
    QVERIFY(tree);
    QTreeWidgetItem* commitItem = findItem(tree, QStringLiteral("Commit..."));
    QVERIFY(commitItem);
    const QRect rect = tree->visualItemRect(commitItem);
    QVERIFY(tree->viewport()->rect().contains(rect));
    tree->window()->hide();
    widget.hide();
}

void TestGitBranchWidget::popupFiltersRefs()
{
    GitService service;
    GitBranchesPopup popup(&service);
    popup.setBranchRefs({
        branch(QStringLiteral("main"), false, false, true, QStringLiteral("origin/main")),
        branch(QStringLiteral("feature/login")),
        branch(QStringLiteral("origin/main"), true),
        branch(QStringLiteral("v1.0"), false, true),
    });

    auto* tree = popup.findChild<QTreeWidget*>(QStringLiteral("GitBranchesTree"));
    auto* search = popup.findChild<QLineEdit*>(QStringLiteral("GitBranchSearch"));
    QVERIFY(tree);
    QVERIFY(search);

    search->setText(QStringLiteral("feat"));

    QTreeWidgetItem* feature = findItem(tree, QStringLiteral("feature/login"));
    QTreeWidgetItem* main = findItem(tree, QStringLiteral("main"));
    QVERIFY(feature);
    QVERIFY(main);
    QVERIFY(!feature->isHidden());
    QVERIFY(main->isHidden());
}

void TestGitBranchWidget::popupSelectsCurrentBranch()
{
    GitService service;
    GitBranchesPopup popup(&service);
    popup.setBranchRefs({
        branch(QStringLiteral("main")),
        branch(QStringLiteral("feature/login"), false, false, true),
    });
    popup.setCurrentBranch(QStringLiteral("feature/login"));

    auto* tree = popup.findChild<QTreeWidget*>(QStringLiteral("GitBranchesTree"));
    QVERIFY(tree);
    QVERIFY(tree->currentItem());
    QCOMPARE(tree->currentItem()->text(0), QStringLiteral("feature/login"));
}

void TestGitBranchWidget::cloneDialogTargetCheck()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("demo")));

    GitCloneDialog dialog(dir.path());
    auto* url = dialog.findChild<QLineEdit*>(QStringLiteral("gitCloneUrlEdit"));
    auto* directory = dialog.findChild<QLineEdit*>(QStringLiteral("gitCloneDirectoryEdit"));
    auto* status = dialog.findChild<QLabel*>(QStringLiteral("gitCloneStatusLabel"));
    auto* cloneButton = dialog.findChild<QPushButton*>(QStringLiteral("gitCloneConfirmButton"));
    QVERIFY(url);
    QVERIFY(directory);
    QVERIFY(status);
    QVERIFY(cloneButton);
    QCOMPARE(directory->text(), dir.path());

    url->setText(QStringLiteral("https://example.com/team/demo.git"));
    QVERIFY(dialog.targetExists());
    QCOMPARE(dialog.targetPath(), QDir(dir.path()).filePath(QStringLiteral("demo")));
    QVERIFY(status->text().contains(QStringLiteral("exist"), Qt::CaseInsensitive));

    url->setText(QStringLiteral("https://example.com/team/fresh.git"));
    QVERIFY(!dialog.targetExists());
    QCOMPARE(dialog.targetPath(), QDir(dir.path()).filePath(QStringLiteral("fresh")));
    QVERIFY(status->text().contains(QStringLiteral("fresh"), Qt::CaseInsensitive));
    QVERIFY(cloneButton->isEnabled());

    url->clear();
    QVERIFY(!cloneButton->isEnabled());
}

void TestGitBranchWidget::credentialDialogFields()
{
    GitCredentialDialog dialog(QStringLiteral("demo"), QStringLiteral("https://example.com/team/demo.git"),
                               GitCredentials{QStringLiteral("alice"), QStringLiteral("secret")}, true);
    auto* username = dialog.findChild<QLineEdit*>(QStringLiteral("gitCredentialUsernameEdit"));
    auto* password = dialog.findChild<QLineEdit*>(QStringLiteral("gitCredentialPasswordEdit"));
    auto* remember = dialog.findChild<QCheckBox*>(QStringLiteral("gitCredentialRememberCheck"));
    auto* accept = dialog.findChild<QPushButton*>(QStringLiteral("gitCredentialAcceptButton"));
    QVERIFY(username);
    QVERIFY(password);
    QVERIFY(remember);
    QVERIFY(accept);

    QCOMPARE(username->text(), QStringLiteral("alice"));
    QCOMPARE(password->text(), QStringLiteral("secret"));
    QCOMPARE(password->echoMode(), QLineEdit::Password);
    QVERIFY(remember->isChecked());
    QVERIFY(accept->isEnabled());

    QCOMPARE(dialog.credentials().username, QStringLiteral("alice"));
    QCOMPARE(dialog.credentials().password, QStringLiteral("secret"));
    QVERIFY(dialog.remember());

    username->clear();
    QVERIFY(!accept->isEnabled());
    QVERIFY(!dialog.credentials().isValid());
    username->setText(QStringLiteral("bob"));
    password->clear();
    QVERIFY(!accept->isEnabled());
    password->setText(QStringLiteral("token"));
    QVERIFY(accept->isEnabled());
    remember->setChecked(false);
    QVERIFY(!dialog.remember());
    QCOMPARE(dialog.credentials().username, QStringLiteral("bob"));
    QCOMPARE(dialog.credentials().password, QStringLiteral("token"));
}

QTEST_MAIN(TestGitBranchWidget)
#include "test_git_branch_widget.moc"
