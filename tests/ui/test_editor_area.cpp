// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AcpPanel.h"
#include "acp/AgentChatView.h"
#include "editor/CodeEditor.h"
#include "editor/EditorArea.h"
#include "editor/EditorAreaContainer.h"
#include "editor/EditorTabBar.h"
#include "keymap/ActionRegistry.h"
#include "run/RunPanel.h"
#include "settings/Settings.h"
#include "vcs/CommitGraphList.h"
#include "vcs/DiffViewer.h"
#include "vcs/GitBranchWidget.h"
#include "vcs/GitPanel.h"
#include "vcs/GitPushDialog.h"
#include "workbench/BreadcrumbBar.h"
#include "workbench/CompactItemDelegate.h"
#include "workbench/IconRegistry.h"
#include "workbench/LayoutManagerDialog.h"
#include "workbench/MainWindow.h"
#include "workbench/ProjectFileSystemModel.h"
#include "workbench/PythonInterpreterDialog.h"
#include "workbench/RecentProjectsMenu.h"
#include "workbench/Theme.h"
#include "workbench/ToolWindowStripe.h"
#include "workbench/ToolWindowTabWidget.h"
#include "workbench/WelcomeWidget.h"
#include "workbench/components/LinkTextEdit.h"
#include "workbench/components/Ui.h"

#include <QAction>
#include <QApplication>
#include <QBrush>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFont>
#include <QFrame>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStringConverter>
#include <QStyle>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QUrl>
#include <QWheelEvent>
#include <QWidgetAction>
#include <QtTest/QtTest>

#ifdef Q_OS_WIN
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

using namespace loom;

class TestEditorArea : public QObject
{
    Q_OBJECT

private slots:
    void openFileCreatesOneTab();
    void openingSameFileFocusesExistingTab();
    void savePreservesCrlf();
    void findBarSelectsNextMatch();
    void keymapPresets();
    void splitPanes();
    void encodingRoundTrip();
    void folding();
    void multiCursor();
    void closeLastTab();
    void closeAllTabs();
    void switchingProjectClosesOldDocuments();
    void switchingProjectKeepsOnlyNewSessionFiles();
    void recentProjectAsksWindowChoice();
    void recentProjectsMenuSearchAndRemove();
    void welcomeRecentProjectSearch();
    void welcomeRecentProjectRemoval();
    void welcomeRecentProjectRemovalPersists();
    void sessionRestoreStaysInsideProject();
    void pythonEnvironmentDetection();
    void editorContextMenuActions();
    void bottomToolWindowUsesFifthOfHeight();
    void bottomToolWindowExpandsToFifthOfHeight();
    void dropFileOpensTab();
    void largeFilePolicy();
    void virtualLargeFilePaging();
    void toolWindowStripes();
    void lastProjectRestored();
    void projectTreeHiddenFilesToggle();
    void projectTreeGitStatusColors();
    void acpRestrictedState();
    void acpContextChips();
    void acpComposerResizable();
    void linkTextEditActivates();
    void chatViewFollowsOutput();
    void chatViewLinksFileReferences();
    void imagePreviewAndBinaryFiles();
    void imageZoomWithCtrlWheel();
    void fixedMetrics();
    void topToolbarLayout();
    void gitMenuHasInitAndClone();
    void tabMetrics();
    void tabBarIgnoresWheel();
    void toolWindowHeaderActions();
    void rightDockCollapses();
    void leftDockCollapses();
    void collapsedProjectPanelResizableByDrag();
    void bottomToolWindowCollapses();
    void bottomToolWindowSeparatorSpansWidth();
    void toolWindowMove();
    void namedLayouts();
    void stripeWidths();
    void stripeDrop();
    void crossAnchorDrop();
    void iconRegistry();
    void fileTypeIcons();
    void componentPrimitives();
    void windowChrome();
    void layoutManagerDialog();
    void floatingToolWindow();
    void breadcrumbUpdates();
    void editorTopGitWidget();
    void gitBranchWidgetShowsHeadWithoutCommits();
    void gitBranchWidgetFollowsActiveFile();
    void gitCommitTreeShowsChanges();
    void diffViewerSideBySide();
    void diffTabReuse();
    void diffOpensInEditorTab();
    void doubleClickChangeOpensDiff();
    void commitChangeOpensDiffInEditor();
    void newUntrackedFileShowsDiff();
    void pushDialogIdeaStyle();
};

class TestableEditorArea : public loom::EditorArea
{
public:
    using loom::EditorArea::dropEvent;
};

void TestEditorArea::openFileCreatesOneTab()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.filePath(QStringLiteral("sample.py"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("def f():\n    return 1\n");
    file.close();

    EditorArea area;
    QString error;
    CodeEditor* editor = area.openFile(path, &error);
    QVERIFY2(editor != nullptr, qPrintable(error));
    QCOMPARE(area.count(), 1);
    QCOMPARE(editor->toPlainText(), QStringLiteral("def f():\n    return 1\n"));
}

void TestEditorArea::openingSameFileFocusesExistingTab()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.filePath(QStringLiteral("sample.js"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("const x = 1;\n");
    file.close();

    EditorArea area;
    CodeEditor* first = area.openFile(path);
    CodeEditor* second = area.openFile(path);
    QVERIFY(first != nullptr);
    QCOMPARE(first, second);
    QCOMPARE(area.count(), 1);
}

void TestEditorArea::savePreservesCrlf()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.filePath(QStringLiteral("crlf.txt"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("a\r\nb\r\n");
    file.close();

    EditorArea area;
    CodeEditor* editor = area.openFile(path);
    QVERIFY(editor != nullptr);
    QCOMPARE(area.currentLineEnding(), QStringLiteral("CRLF"));

    editor->moveCursor(QTextCursor::End);
    editor->insertPlainText(QStringLiteral("c"));
    QVERIFY(area.saveDocumentTo(editor, path));

    QFile saved(path);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), QByteArray("a\r\nb\r\nc"));
}

void TestEditorArea::findBarSelectsNextMatch()
{
    EditorArea area;
    CodeEditor* editor = area.newDocument();
    QVERIFY(editor != nullptr);

    editor->setPlainText(QStringLiteral("alpha beta alpha"));
    editor->showFindBar();

    auto* find = editor->findChild<QLineEdit*>(QStringLiteral("FindField"));
    QVERIFY(find != nullptr);

    find->setText(QStringLiteral("alpha"));
    QTest::keyClick(find, Qt::Key_Return);
    QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("alpha"));
    QCOMPARE(editor->textCursor().selectionStart(), 0);

    QTest::keyClick(find, Qt::Key_Return);
    QCOMPARE(editor->textCursor().selectedText(), QStringLiteral("alpha"));
    QCOMPARE(editor->textCursor().selectionStart(), 11);
}

void TestEditorArea::keymapPresets()
{
    ActionRegistry registry;
    QAction action;

    registry.registerAction(QStringLiteral("edit.find"), &action, QStringLiteral("Edit"),
                            {QKeySequence(QStringLiteral("Ctrl+F"))});

    registry.applyKeymap(QStringLiteral("idea"), {});
    QCOMPARE(action.shortcut(), QKeySequence(QStringLiteral("Ctrl+F")));

    registry.applyKeymap(QStringLiteral("idea"), {{QStringLiteral("edit.find"), QStringLiteral("Ctrl+Shift+F")}});
    QCOMPARE(action.shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+F")));

    registry.applyKeymap(QStringLiteral("idea"), {{QStringLiteral("edit.find"), QString()}});
    QVERIFY(action.shortcuts().isEmpty());
}

void TestEditorArea::splitPanes()
{
    EditorAreaContainer container;
    QCOMPARE(container.areaCount(), 1);

    container.newDocument();
    container.split(Qt::Horizontal);
    QCOMPARE(container.areaCount(), 2);
    QVERIFY(container.activeArea() != nullptr);

    container.closeActiveSplit();
    QCOMPARE(container.areaCount(), 1);
}

void TestEditorArea::encodingRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.filePath(QStringLiteral("utf16.txt"));
    const QString original = QStringLiteral("hello");

    QByteArray data("\xFF\xFE", 2);
    data.append(reinterpret_cast<const char*>(original.utf16()), original.size() * 2);

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
    file.close();

    EditorArea area;
    CodeEditor* editor = area.openFile(path);
    QVERIFY(editor != nullptr);
    QCOMPARE(editor->toPlainText(), original);
    QCOMPARE(area.currentEncoding(), QStringLiteral("UTF-16LE"));

    editor->moveCursor(QTextCursor::End);
    editor->insertPlainText(QStringLiteral("!"));
    QVERIFY(area.saveDocumentTo(editor, path));

    QFile saved(path);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    const QByteArray savedData = saved.readAll();
    QVERIFY(savedData.startsWith(QByteArray("\xFF\xFE", 2)));

    QStringDecoder decoder(QStringDecoder::Utf16LE);
    QCOMPARE(decoder.decode(savedData.mid(2)), QStringLiteral("hello!"));
}

void TestEditorArea::folding()
{
    EditorArea area;
    CodeEditor* editor = area.newDocument();
    QVERIFY(editor != nullptr);

    editor->setPlainText(QStringLiteral("void f() {\n    int x;\n}\n"));
    QTRY_VERIFY_WITH_TIMEOUT(!editor->foldRanges().isEmpty(), 3000);

    QVERIFY(editor->isLineVisible(1));
    editor->toggleFoldAt(0);
    QVERIFY(!editor->isLineVisible(1));
    editor->toggleFoldAt(0);
    QVERIFY(editor->isLineVisible(1));
}

void TestEditorArea::multiCursor()
{
    EditorArea area;
    CodeEditor* editor = area.newDocument();
    QVERIFY(editor != nullptr);

    editor->setPlainText(QStringLiteral("abc\ndef"));
    QTextCursor cursor(editor->document());
    cursor.setPosition(0);
    editor->setTextCursor(cursor);

    editor->addCursor(4);
    QTest::keyClicks(editor, QStringLiteral("X"));
    QCOMPARE(editor->toPlainText(), QStringLiteral("Xabc\nXdef"));
    editor->clearExtraCursors();
}

void TestEditorArea::closeLastTab()
{
    EditorArea area;
    area.newDocument();
    QCOMPARE(area.count(), 1);
    QCOMPARE(area.tabText(0), QStringLiteral("Untitled 1"));

    area.closeTab(0);
    QCOMPARE(area.count(), 0);

    CodeEditor* next = area.newDocument();
    QVERIFY(next != nullptr);
    QCOMPARE(area.tabText(0), QStringLiteral("Untitled 1"));
}

void TestEditorArea::closeAllTabs()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString first = dir.filePath(QStringLiteral("first.txt"));
    const QString second = dir.filePath(QStringLiteral("second.txt"));
    for (const QString& path : {first, second}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("content\n");
    }

    EditorArea area;
    QVERIFY(area.openFile(first) != nullptr);
    QVERIFY(area.openFile(second) != nullptr);
    QCOMPARE(area.count(), 2);

    QVERIFY(area.closeAll());
    QCOMPARE(area.count(), 0);
    QVERIFY(area.openPaths().isEmpty());
}

void TestEditorArea::switchingProjectClosesOldDocuments()
{
    QTemporaryDir first;
    QTemporaryDir second;
    QVERIFY(first.isValid());
    QVERIFY(second.isValid());

    const QString oldFile = first.filePath(QStringLiteral("old.txt"));
    QFile oldDocument(oldFile);
    QVERIFY(oldDocument.open(QIODevice::WriteOnly));
    oldDocument.write("old\n");
    oldDocument.close();

    SettingsService& service = SettingsService::instance();
    QTemporaryDir settingsDir;
    service.setConfigPathForTests(settingsDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = first.path();
    settings.projectTrust.insert(QFileInfo(second.path()).canonicalFilePath(), QStringLiteral("trusted"));
    service.setSettings(settings);

    MainWindow window(false);
    window.openPath(oldFile);
    auto* editorArea = window.findChild<EditorAreaContainer*>();
    QVERIFY(editorArea != nullptr);
    QCOMPARE(editorArea->openPaths().size(), 1);

    window.openFolderPath(second.path());
    QVERIFY(editorArea->openPaths().isEmpty());

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::switchingProjectKeepsOnlyNewSessionFiles()
{
    QTemporaryDir first;
    QTemporaryDir second;
    QTemporaryDir settingsDir;
    QVERIFY(first.isValid());
    QVERIFY(second.isValid());
    QVERIFY(settingsDir.isValid());

    const QString oldFile = first.filePath(QStringLiteral("old.txt"));
    const QString newFile = second.filePath(QStringLiteral("new.txt"));
    for (const QString& path : {oldFile, newFile}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("content\n");
    }

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(settingsDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = first.path();
    settings.projectTrust.insert(QFileInfo(second.path()).canonicalFilePath(), QStringLiteral("trusted"));
    ProjectSession session;
    session.openFiles = {newFile};
    session.activeFile = newFile;
    settings.projectSessions.insert(QFileInfo(second.path()).canonicalFilePath(), session);
    service.setSettings(settings);

    MainWindow window(true, false);
    window.openPath(oldFile);
    auto* editorArea = window.findChild<EditorAreaContainer*>();
    QVERIFY(editorArea != nullptr);
    QCOMPARE(editorArea->openPaths(), QStringList{oldFile});

    window.openFolderPath(second.path());
    QCOMPARE(editorArea->openPaths(), QStringList{newFile});

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::recentProjectAsksWindowChoice()
{
    QTemporaryDir first;
    QTemporaryDir second;
    QTemporaryDir settingsDir;
    QVERIFY(first.isValid());
    QVERIFY(second.isValid());
    QVERIFY(settingsDir.isValid());

    const QString openFile = first.filePath(QStringLiteral("open.txt"));
    QFile file(openFile);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("content\n");
    file.close();

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(settingsDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = first.path();
    settings.recentProjects = {second.path()};
    settings.projectTrust.insert(QFileInfo(first.path()).canonicalFilePath(), QStringLiteral("trusted"));
    settings.projectTrust.insert(QFileInfo(second.path()).canonicalFilePath(), QStringLiteral("trusted"));
    service.setSettings(settings);

    MainWindow window(false);
    window.openPath(openFile);

    QAction* recentAction = nullptr;
    for (QAction* action : window.findChildren<QAction*>()) {
        if (action->text() == QFileInfo(second.path()).fileName()) {
            recentAction = action;
            break;
        }
    }
    QVERIFY(recentAction != nullptr);

    bool sawDialog = false;
    QTimer::singleShot(50, &window, [&sawDialog] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box) {
            return;
        }
        sawDialog = true;
        box->reject();
    });

    recentAction->trigger();
    QVERIFY(sawDialog);
    QCOMPARE(SettingsService::instance().settings().lastProject, first.path());

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::recentProjectsMenuSearchAndRemove()
{
    QTemporaryDir settingsDir;
    QVERIFY(settingsDir.isValid());
    const QString first = QStringLiteral("/home/user/projects/loom");
    const QString second = QStringLiteral("/home/user/projects/notes");
    const QString third = QStringLiteral("/opt/work/loom-ide");

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(settingsDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.recentProjects = {first, second, third};
    service.setSettings(settings);

    MainWindow window(false);
    auto* menu = window.findChild<RecentProjectsMenu*>(QStringLiteral("recentProjectsMenu"));
    QVERIFY(menu != nullptr);
    auto* search = menu->findChild<QLineEdit*>(QStringLiteral("recentProjectsSearch"));
    QVERIFY(search != nullptr);

    const auto projectActionTexts = [menu] {
        QStringList texts;
        for (QAction* action : menu->actions()) {
            if (action->text().isEmpty() || action->text().contains(QStringLiteral("recent projects"))) {
                continue;
            }
            texts.append(action->text());
        }
        return texts;
    };
    const auto display = [](const QString& path) { return QDir::toNativeSeparators(path); };
    const auto projectName = [](const QString& path) { return QFileInfo(path).fileName(); };

    QCOMPARE(projectActionTexts(), QStringList({projectName(first), projectName(second), projectName(third)}));

    // The full path stays available as the row tooltip and for search matching.
    QWidget* firstRow = nullptr;
    for (QAction* action : menu->actions()) {
        auto* widgetAction = qobject_cast<QWidgetAction*>(action);
        QWidget* row = widgetAction ? widgetAction->defaultWidget() : nullptr;
        if (row && row->property("recentProjectPath").toString() == display(first)) {
            firstRow = row;
            break;
        }
    }
    QVERIFY(firstRow != nullptr);
    auto* firstLabel = firstRow->findChild<QLabel*>(QStringLiteral("recentProjectPath"));
    QVERIFY(firstLabel != nullptr);
    QCOMPARE(firstLabel->text(), projectName(first));
    QCOMPARE(firstLabel->toolTip(), display(first));

    search->setText(QStringLiteral("LOOM"));
    QCOMPARE(projectActionTexts(), QStringList({projectName(first), projectName(third)}));

    search->setText(QStringLiteral("projects"));
    QCOMPARE(projectActionTexts(), QStringList({projectName(first), projectName(second)}));

    search->setText(QStringLiteral("missing"));
    QVERIFY(projectActionTexts().isEmpty());
    bool hasPlaceholder = false;
    for (QAction* action : menu->actions()) {
        if (action->text().contains(QStringLiteral("No matching recent projects"))) {
            hasPlaceholder = true;
            QVERIFY(!action->isEnabled());
        }
    }
    QVERIFY(hasPlaceholder);

    search->clear();
    QCOMPARE(projectActionTexts().size(), 3);

    QWidget* remove = nullptr;
    for (QAction* action : menu->actions()) {
        auto* widgetAction = qobject_cast<QWidgetAction*>(action);
        QWidget* row = widgetAction ? widgetAction->defaultWidget() : nullptr;
        if (!row || row->property("recentProjectPath").toString() != display(second)) {
            continue;
        }
        remove = row->findChild<QToolButton*>(QStringLiteral("recentProjectRemoveButton"));
        break;
    }
    QVERIFY(remove != nullptr);
    QTest::mouseClick(remove, Qt::LeftButton);

    QTRY_COMPARE(service.settings().recentProjects, QStringList({first, third}));
    QTRY_COMPARE(projectActionTexts(), QStringList({projectName(first), projectName(third)}));

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::welcomeRecentProjectSearch()
{
    const QStringList projects = {
        QStringLiteral("/home/user/projects/loom"),
        QStringLiteral("/home/user/projects/notes"),
        QStringLiteral("/opt/work/loom-ide"),
    };
    WelcomeWidget welcome(projects);

    auto* search = welcome.findChild<QLineEdit*>(QStringLiteral("LoomLineEdit"));
    QVERIFY(search != nullptr);
    auto* list = welcome.findChild<QListWidget*>();
    QVERIFY(list != nullptr);
    QCOMPARE(list->count(), projects.size());
    QCOMPARE(list->item(0)->data(Qt::UserRole).toString(), projects.at(0));
    QWidget* firstRow = list->itemWidget(list->item(0));
    QVERIFY(firstRow != nullptr);
    auto* firstLabel = firstRow->findChild<QLabel*>(QStringLiteral("recentProjectPath"));
    QVERIFY(firstLabel != nullptr);
    QCOMPARE(firstLabel->text(), QDir::toNativeSeparators(projects.at(0)));

    QSignalSpy opened(&welcome, &WelcomeWidget::openProjectRequested);

    // Filtering is case-insensitive and keeps the recent-project order.
    search->setText(QStringLiteral("LOOM"));
    QCOMPARE(list->count(), 2);
    QCOMPARE(list->item(0)->data(Qt::UserRole).toString(), projects.at(0));
    QCOMPARE(list->item(1)->data(Qt::UserRole).toString(), projects.at(2));

    // Enter opens the first matching project.
    QTest::keyClick(search, Qt::Key_Return);
    QCOMPARE(opened.count(), 1);
    QCOMPARE(opened.takeFirst().at(0).toString(), projects.at(0));

    // A query without matches shows a disabled placeholder and ignores Enter.
    search->setText(QStringLiteral("  missing  "));
    QCOMPARE(list->count(), 1);
    QVERIFY(!(list->item(0)->flags() & Qt::ItemIsEnabled));
    QTest::keyClick(search, Qt::Key_Return);
    QCOMPARE(opened.count(), 0);

    // Clearing the query restores all recent projects.
    search->clear();
    QCOMPARE(list->count(), projects.size());
}

void TestEditorArea::welcomeRecentProjectRemoval()
{
    const QStringList projects = {
        QStringLiteral("/home/user/projects/loom"),
        QStringLiteral("/home/user/projects/notes"),
        QStringLiteral("/opt/work/loom-ide"),
    };
    WelcomeWidget welcome(projects);

    auto* search = welcome.findChild<QLineEdit*>(QStringLiteral("LoomLineEdit"));
    auto* list = welcome.findChild<QListWidget*>();
    QVERIFY(search != nullptr);
    QVERIFY(list != nullptr);
    QCOMPARE(list->count(), projects.size());

    QSignalSpy removed(&welcome, &WelcomeWidget::removeRecentProjectRequested);

    const auto removeButtonFor = [list](int row) {
        QWidget* rowWidget = list->itemWidget(list->item(row));
        return rowWidget ? rowWidget->findChild<QToolButton*>(QStringLiteral("recentProjectRemoveButton")) : nullptr;
    };

    auto* removeSecond = removeButtonFor(1);
    QVERIFY(removeSecond != nullptr);
    QTest::mouseClick(removeSecond, Qt::LeftButton);
    QTRY_COMPARE(list->count(), 2);
    QCOMPARE(removed.count(), 1);
    QCOMPARE(removed.at(0).at(0).toString(), projects.at(1));
    QCOMPARE(list->item(0)->data(Qt::UserRole).toString(), projects.at(0));
    QCOMPARE(list->item(1)->data(Qt::UserRole).toString(), projects.at(2));

    // Removal keeps the active search filter; clearing it shows the rest.
    search->setText(QStringLiteral("notes"));
    QCOMPARE(list->count(), 1);
    QVERIFY(!(list->item(0)->flags() & Qt::ItemIsEnabled));
    search->clear();
    QCOMPARE(list->count(), 2);

    // Removing every remaining entry falls back to the empty message.
    auto* removeFirst = removeButtonFor(0);
    QVERIFY(removeFirst != nullptr);
    QTest::mouseClick(removeFirst, Qt::LeftButton);
    QTRY_COMPARE(list->count(), 1);
    QTRY_COMPARE(removed.count(), 2);
    QCOMPARE(list->item(0)->data(Qt::UserRole).toString(), projects.at(2));
    auto* removeLast = removeButtonFor(0);
    QVERIFY(removeLast != nullptr);
    QTest::mouseClick(removeLast, Qt::LeftButton);
    QTRY_COMPARE(removed.count(), 3);
    QTRY_VERIFY(!(list->item(0)->flags() & Qt::ItemIsEnabled));
    QTRY_VERIFY(list->item(0)->text().contains(QStringLiteral("No recent projects")));
}

void TestEditorArea::welcomeRecentProjectRemovalPersists()
{
    QTemporaryDir settingsDir;
    QVERIFY(settingsDir.isValid());
    const QString first = QStringLiteral("/tmp/loom-recent-first");
    const QString second = QStringLiteral("/tmp/loom-recent-second");

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(settingsDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.recentProjects = {first, second};
    service.setSettings(settings);

    MainWindow window(false);
    WelcomeWidget* welcome = nullptr;
    QTRY_VERIFY((welcome = window.findChild<WelcomeWidget*>()) != nullptr);
    auto* list = welcome->findChild<QListWidget*>();
    QVERIFY(list != nullptr);
    QTRY_COMPARE(list->count(), 2);

    QWidget* row = list->itemWidget(list->item(1));
    QVERIFY(row != nullptr);
    auto* remove = row->findChild<QToolButton*>(QStringLiteral("recentProjectRemoveButton"));
    QVERIFY(remove != nullptr);
    QTest::mouseClick(remove, Qt::LeftButton);

    QTRY_COMPARE(service.settings().recentProjects, QStringList{first});
    QTRY_COMPARE(list->count(), 1);

    // The File > Recent Projects menu is rebuilt without the removed project.
    for (QAction* action : window.findChildren<QAction*>()) {
        QVERIFY(action->text() != QFileInfo(second).fileName());
    }

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::sessionRestoreStaysInsideProject()
{
    QTemporaryDir project;
    QTemporaryDir other;
    QTemporaryDir settingsDir;
    QVERIFY(project.isValid());
    QVERIFY(other.isValid());
    QVERIFY(settingsDir.isValid());

    const QString inside = project.filePath(QStringLiteral("inside.txt"));
    const QString outside = other.filePath(QStringLiteral("outside.txt"));
    for (const QString& path : {inside, outside}) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("content\n");
    }

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(settingsDir.filePath(QStringLiteral("settings.toml")));
    const QString root = QFileInfo(project.path()).canonicalFilePath();
    Settings settings;
    settings.lastProject = project.path();
    settings.projectTrust.insert(root, QStringLiteral("trusted"));
    ProjectSession session;
    session.openFiles = {inside, outside};
    session.activeFile = outside;
    settings.projectSessions.insert(root, session);
    service.setSettings(settings);

    MainWindow window(true, false);
    window.openFolderPath(project.path());
    auto* editorArea = window.findChild<EditorAreaContainer*>();
    QVERIFY(editorArea != nullptr);
    QCOMPARE(editorArea->openPaths(), QStringList{inside});
    QCOMPARE(editorArea->currentPath(), inside);

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::pythonEnvironmentDetection()
{
    QTemporaryDir project;
    QVERIFY(project.isValid());

#ifdef Q_OS_WIN
    const QString venvPython = project.filePath(QStringLiteral(".venv/Scripts/python.exe"));
#else
    const QString venvPython = project.filePath(QStringLiteral(".venv/bin/python"));
#endif
    QVERIFY(QDir().mkpath(QFileInfo(venvPython).absolutePath()));
    QFile file(venvPython);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("#!/bin/sh\n");
    file.close();
    QVERIFY(file.setPermissions(file.permissions() | QFileDevice::ExeOwner));

    const QVector<PythonEnvironment> environments = PythonInterpreterDialog::detectEnvironments(project.path());
    const QString expected = QDir::cleanPath(QFileInfo(venvPython).absoluteFilePath());
    bool found = false;
    for (const PythonEnvironment& environment : environments) {
        if (environment.path == expected) {
            found = true;
            break;
        }
    }
    QVERIFY(found);
}

void TestEditorArea::editorContextMenuActions()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.filePath(QStringLiteral("script.py"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("print(1)\n");
    file.close();

    EditorArea area;
    CodeEditor* editor = area.openFile(path);
    QVERIFY(editor != nullptr);

    QSignalSpy run(&area, &EditorArea::runFileRequested);
    QSignalSpy debug(&area, &EditorArea::debugFileRequested);
    QVERIFY(QMetaObject::invokeMethod(editor, "runRequested"));
    QVERIFY(QMetaObject::invokeMethod(editor, "debugRequested"));

    QCOMPARE(run.count(), 1);
    QCOMPARE(run.at(0).at(0).toString(), path);
    QCOMPARE(debug.count(), 1);
    QCOMPARE(debug.at(0).at(0).toString(), path);

    QSignalSpy selection(&area, &EditorArea::addSelectionToContextRequested);
    QVERIFY(QMetaObject::invokeMethod(editor, "addSelectionToContextRequested",
                                      Q_ARG(QString, QStringLiteral("selected")), Q_ARG(int, 2), Q_ARG(int, 4)));
    QCOMPARE(selection.count(), 1);
    QCOMPARE(selection.at(0).at(0).toString(), path);
    QCOMPARE(selection.at(0).at(1).toString(), QStringLiteral("selected"));
    QCOMPARE(selection.at(0).at(2).toInt(), 2);
    QCOMPARE(selection.at(0).at(3).toInt(), 4);
}

void TestEditorArea::bottomToolWindowUsesFifthOfHeight()
{
    for (const QSize& size : {QSize(1440, 900), QSize(1920, 1032)}) {
        MainWindow window(false);
        window.resize(size);
        window.show();
        QTest::qWait(100);

        auto* bottom = window.findChild<QWidget*>(QStringLiteral("bottomTabs"));
        QVERIFY(bottom != nullptr);
        const int limit = size.height() / 5 + 30;
        QVERIFY2(bottom->height() <= limit, qPrintable(QStringLiteral("bottom height at %1x%2: %3")
                                                           .arg(size.width())
                                                           .arg(size.height())
                                                           .arg(bottom->height())));
    }
}

void TestEditorArea::bottomToolWindowExpandsToFifthOfHeight()
{
    MainWindow window(false);
    window.resize(1440, 900);
    window.show();
    QTest::qWait(100);

    auto* toggle = window.findChild<QToolButton*>(QStringLiteral("bottomToolWindowToggle"));
    QVERIFY(toggle != nullptr);
    toggle->click();
    QTest::qWait(100);

    auto* bottom = window.findChild<QWidget*>(QStringLiteral("bottomTabs"));
    QVERIFY(bottom != nullptr);
    QVERIFY(!bottom->isHidden());
    QVERIFY2(bottom->height() <= window.height() / 5 + 30,
             qPrintable(QStringLiteral("bottom height: %1").arg(bottom->height())));
}

void TestEditorArea::dropFileOpensTab()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString path = dir.filePath(QStringLiteral("dropped.txt"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("dropped");
    file.close();

    TestableEditorArea area;
    area.newDocument();

    QMimeData mime;
    mime.setUrls({QUrl::fromLocalFile(path)});
    QDropEvent event(QPointF(20, 20), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
    area.dropEvent(&event);

    QCOMPARE(area.count(), 2);
}

void TestEditorArea::largeFilePolicy()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const auto write = [&dir](const QString& name, int size) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::WriteOnly)) {
            return false;
        }
        return file.write(QByteArray(size, 'a')) == size;
    };

    QVERIFY(write(QStringLiteral("a.json"), 2048));
    QVERIFY(write(QStringLiteral("b.json"), 2048));
    QVERIFY(write(QStringLiteral("huge.json"), 8192));

    EditorArea area;
    area.setLargeFileLimitsForTests(1024, 4096);

    CodeEditor* first = area.openFile(dir.filePath(QStringLiteral("a.json")));
    QVERIFY(first != nullptr);
    QVERIFY(first->isLargeFileMode());
    QCOMPARE(area.count(), 1);

    CodeEditor* second = area.openFile(dir.filePath(QStringLiteral("b.json")));
    QVERIFY(second != nullptr);
    QCOMPARE(area.count(), 1);
    QVERIFY(area.currentIsLargeFile());

    QString error;
    QVERIFY(area.openFile(dir.filePath(QStringLiteral("huge.json")), &error) == nullptr);
    QVERIFY(!error.isEmpty());
}

void TestEditorArea::virtualLargeFilePaging()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("many-lines.txt"));

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    for (int line = 0; line < 500; ++line) {
        file.write(QStringLiteral("line %1: the quick brown fox\n").arg(line).toUtf8());
    }
    file.close();

    EditorArea area;
    area.setLargeFileLimitsForTests(1024, 100000);

    CodeEditor* editor = area.openFile(path);
    QVERIFY(editor != nullptr);
    QVERIFY(editor->isVirtualFile());
    QVERIFY(editor->isLargeFileMode());

    const int pageLines = editor->virtualPageLineCount();
    QVERIFY(pageLines >= 80);

    QPair<int, int> range = editor->loadedPageRange();
    QCOMPARE(range.first, 0);
    QCOMPARE(range.second, 0);

    QScrollBar* bar = editor->verticalScrollBar();
    QVERIFY(bar->maximum() > 0);

    for (int step = 0; step < 6; ++step) {
        bar->setValue(bar->maximum());
        QTest::qWait(20);
        range = editor->loadedPageRange();
        QVERIFY(range.second - range.first + 1 <= 3);
    }
    QVERIFY(range.second >= 3);
    QVERIFY(editor->document()->blockCount() <= 3 * pageLines + 3);

    const int firstBefore = range.first;
    bar->setValue(0);
    QTest::qWait(20);
    range = editor->loadedPageRange();
    QVERIFY(range.first < firstBefore);
    QVERIFY(range.second - range.first + 1 <= 3);
    QVERIFY(editor->document()->blockCount() <= 3 * pageLines + 3);
    QVERIFY2(bar->value() > 0, qPrintable(QStringLiteral("value after prepend=%1").arg(bar->value())));

    int guard = 0;
    while (range.first > 0 && guard++ < 20) {
        const int previousFirst = range.first;
        bar->setValue(0);
        QTest::qWait(20);
        range = editor->loadedPageRange();
        QVERIFY2(range.first < previousFirst, qPrintable(QStringLiteral("first=%1 previous=%2 value=%3 max=%4")
                                                             .arg(range.first)
                                                             .arg(previousFirst)
                                                             .arg(bar->value())
                                                             .arg(bar->maximum())));
        QVERIFY(range.second - range.first + 1 <= 3);
    }
    QCOMPARE(range.first, 0);
}

void TestEditorArea::toolWindowStripes()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);

    auto* leftTop = window.findChild<QStackedWidget*>(QStringLiteral("leftToolArea"));
    auto* leftBottom = window.findChild<QStackedWidget*>(QStringLiteral("leftSplitToolArea"));
    auto* rightTop = window.findChild<QStackedWidget*>(QStringLiteral("rightToolArea"));
    auto* rightBottom = window.findChild<QStackedWidget*>(QStringLiteral("rightSplitToolArea"));
    auto* projectButton = window.findChild<QToolButton*>(QStringLiteral("projectStripeButton"));
    auto* structureButton = window.findChild<QToolButton*>(QStringLiteral("structureStripeButton"));
    auto* aiButton = window.findChild<QToolButton*>(QStringLiteral("aiStripeButton"));
    auto* mcpButton = window.findChild<QToolButton*>(QStringLiteral("mcpStripeButton"));
    QVERIFY(leftTop != nullptr);
    QVERIFY(leftBottom != nullptr);
    QVERIFY(rightTop != nullptr);
    QVERIFY(rightBottom != nullptr);
    QVERIFY(projectButton != nullptr);
    QVERIFY(structureButton != nullptr);
    QVERIFY(aiButton != nullptr);
    QVERIFY(mcpButton == nullptr);

    // The AI entry is the primary action of the right stripe and is larger
    // than the other stripe buttons.
    QCOMPARE(aiButton->iconSize(), QSize(20, 20));
    QCOMPARE(projectButton->iconSize(), QSize(16, 16));

    QVERIFY(!leftTop->isHidden());
    projectButton->click();
    QVERIFY(leftTop->isHidden());
    projectButton->click();
    QVERIFY(!leftTop->isHidden());

    structureButton->click();
    QVERIFY(!leftBottom->isHidden());
    QCOMPARE(leftBottom->currentWidget()->objectName(), QStringLiteral("structurePanel"));

    aiButton->click();
    QVERIFY(rightTop->isHidden());
    aiButton->click();
    QVERIFY(!rightTop->isHidden());
    QCOMPARE(rightTop->currentWidget()->objectName(), QStringLiteral("assistantPanel"));

    QTest::qWait(100);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::lastProjectRestored()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(dir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = dir.path();
    service.setSettings(settings);

    MainWindow window(false);
    auto* tree = window.findChild<QTreeView*>(QStringLiteral("projectTree"));
    QVERIFY(tree != nullptr);
    auto* model = qobject_cast<QFileSystemModel*>(tree->model());
    QVERIFY(model != nullptr);
    QCOMPARE(QFileInfo(model->filePath(tree->rootIndex())).canonicalFilePath(),
             QFileInfo(dir.path()).canonicalFilePath());

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::projectTreeHiddenFilesToggle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral(".idea")));
    for (const auto& [name, contents] : QList<QPair<QString, QByteArray>>{{QStringLiteral(".env"), "A=1\n"},
                                                                          {QStringLiteral("main.py"), "print(1)\n"}}) {
        QFile file(dir.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }

#ifdef Q_OS_WIN
    // A leading dot is not a hidden attribute on Windows, and QDir::Hidden
    // follows the attribute there. Mark the dot entries so the toggle test
    // exercises the same behavior on every platform.
    for (const QString& name : {QStringLiteral(".env"), QStringLiteral(".idea")}) {
        const QString path = dir.filePath(name);
        QVERIFY(SetFileAttributesW(reinterpret_cast<LPCWSTR>(path.utf16()), FILE_ATTRIBUTE_HIDDEN));
    }
#endif

    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = dir.path();
    service.setSettings(settings);

    MainWindow window(false);
    auto* tree = window.findChild<QTreeView*>(QStringLiteral("projectTree"));
    QVERIFY(tree != nullptr);
    auto* model = qobject_cast<QFileSystemModel*>(tree->model());
    QVERIFY(model != nullptr);
    auto* hiddenCheck = window.findChild<QCheckBox*>(QStringLiteral("projectHiddenFilesCheck"));
    QVERIFY(hiddenCheck != nullptr);
    QVERIFY(!hiddenCheck->isChecked());
    QVERIFY(!model->filter().testFlag(QDir::Hidden));

    const auto namesUnderRoot = [&] {
        QStringList names;
        const QModelIndex root = tree->rootIndex();
        for (int row = 0; row < model->rowCount(root); ++row) {
            names.append(model->fileName(model->index(row, 0, root)));
        }
        return names;
    };
    QTRY_VERIFY_WITH_TIMEOUT(namesUnderRoot().contains(QStringLiteral("main.py")), 5000);
    QVERIFY(!namesUnderRoot().contains(QStringLiteral(".env")));

    hiddenCheck->click();
    QVERIFY(hiddenCheck->isChecked());
    QVERIFY(model->filter().testFlag(QDir::Hidden));
    QTRY_VERIFY_WITH_TIMEOUT(namesUnderRoot().contains(QStringLiteral(".env")), 5000);
    QVERIFY(namesUnderRoot().contains(QStringLiteral(".idea")));
    QVERIFY(service.settings().showHiddenFiles);

    hiddenCheck->click();
    QVERIFY(!hiddenCheck->isChecked());
    QVERIFY(!model->filter().testFlag(QDir::Hidden));
    QTRY_VERIFY_WITH_TIMEOUT(!namesUnderRoot().contains(QStringLiteral(".env")), 5000);
    QVERIFY(!service.settings().showHiddenFiles);

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::projectTreeGitStatusColors()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const auto runGit = [&dir](const QStringList& arguments) {
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.start(QStringLiteral("git"), arguments);
        process.waitForFinished(10000);
        return process.exitCode();
    };
    const auto writeFile = [&dir](const QString& name, const QByteArray& data) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::WriteOnly)) {
            return false;
        }
        return file.write(data) == data.size();
    };

    QCOMPARE(runGit({QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")}), 0);
    QCOMPARE(runGit({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")}), 0);
    QCOMPARE(runGit({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")}), 0);
    QVERIFY(writeFile(QStringLiteral("modified.txt"), "a\n"));
    QVERIFY(writeFile(QStringLiteral("deleted.txt"), "old\n"));
    QVERIFY(writeFile(QStringLiteral("clean.txt"), "clean\n"));
    QVERIFY(writeFile(QStringLiteral(".gitignore"), "ignored.txt\n"));
    QCOMPARE(runGit({QStringLiteral("add"), QStringLiteral(".")}), 0);
    QCOMPARE(runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("base")}), 0);

    QVERIFY(writeFile(QStringLiteral("modified.txt"), "changed\n"));
    QVERIFY(writeFile(QStringLiteral("added.txt"), "new staged\n"));
    QCOMPARE(runGit({QStringLiteral("add"), QStringLiteral("added.txt")}), 0);
    QVERIFY(writeFile(QStringLiteral("untracked.txt"), "new untracked\n"));
    QVERIFY(writeFile(QStringLiteral("ignored.txt"), "ignored\n"));
    QVERIFY(QFile::remove(dir.filePath(QStringLiteral("deleted.txt"))));

    // A deleted path can still be held by the model while the file system
    // watcher catches up; it must render grey with a strikethrough.
    {
        ProjectFileSystemModel model;
        model.setRootPath(dir.path());
        const QString kept = dir.filePath(QStringLiteral("clean.txt"));
        QTRY_VERIFY_WITH_TIMEOUT(model.index(kept).isValid(), 5000);
        const QModelIndex index = model.index(kept);
        GitFileStatus deleted;
        deleted.path = QStringLiteral("clean.txt");
        deleted.indexStatus = QLatin1Char('D');
        deleted.worktreeStatus = QLatin1Char(' ');
        deleted.kind = QStringLiteral("Deleted");
        model.setGitStatus(dir.path(), {deleted});
        const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
        QCOMPARE(qvariant_cast<QBrush>(model.data(index, Qt::ForegroundRole)).color(), tokens.vcsDeleted);
        QVERIFY(model.data(index, Qt::FontRole).value<QFont>().strikeOut());
        model.clearGitStatus();
        QVERIFY(!model.data(index, Qt::ForegroundRole).isValid());
        QVERIFY(!model.data(index, Qt::FontRole).value<QFont>().strikeOut());
    }

    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = dir.path();
    settings.mcpEnabled = false;
    service.setSettings(settings);

    MainWindow window(false);
    auto* tree = window.findChild<QTreeView*>(QStringLiteral("projectTree"));
    QVERIFY(tree != nullptr);
    auto* model = qobject_cast<ProjectFileSystemModel*>(tree->model());
    QVERIFY(model != nullptr);

    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    const auto indexFor = [model, &dir](const QString& name) { return model->index(dir.filePath(name)); };
    const auto foregroundFor = [&indexFor](const QString& name) -> QColor {
        const QModelIndex index = indexFor(name);
        if (!index.isValid()) {
            return QColor();
        }
        const QVariant value = index.data(Qt::ForegroundRole);
        if (!value.isValid()) {
            return QColor();
        }
        const QBrush brush = qvariant_cast<QBrush>(value);
        return brush.style() == Qt::NoBrush ? QColor() : brush.color();
    };

    QTRY_VERIFY_WITH_TIMEOUT(indexFor(QStringLiteral("modified.txt")).isValid(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(foregroundFor(QStringLiteral("modified.txt")) == tokens.vcsModified, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(foregroundFor(QStringLiteral("added.txt")) == tokens.vcsAdded, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(foregroundFor(QStringLiteral("untracked.txt")) == tokens.vcsUntracked, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(indexFor(QStringLiteral("ignored.txt")).isValid(), 5000);
    QVERIFY(!foregroundFor(QStringLiteral("ignored.txt")).isValid());
    QVERIFY(!foregroundFor(QStringLiteral("clean.txt")).isValid());

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::chatViewFollowsOutput()
{
    AgentChatView view;
    view.resize(300, 180);
    view.show();

    for (int i = 0; i < 30; ++i) {
        view.addNotice(QStringLiteral("line %1").arg(i));
    }
    QTest::qWait(50);

    QScrollBar* bar = view.verticalScrollBar();
    QVERIFY(bar->maximum() > 0);
    QCOMPARE(bar->value(), bar->maximum());

    view.addUserMessage(QStringLiteral("a question"));
    QTest::qWait(50);
    QCOMPARE(bar->value(), bar->maximum());
}

void TestEditorArea::chatViewLinksFileReferences()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString relativePath = QStringLiteral("src/example.ts");
    const QString filePath = dir.filePath(relativePath);
    QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("src")));
    QFile file(filePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("const value = 1;\n");
    file.close();

    AgentChatView view;
    view.setProjectRoot(dir.path());
    QSignalSpy opened(&view, &AgentChatView::fileLinkActivated);
    view.addAgentMessage(QStringLiteral("The problem is in %1:12:3.").arg(relativePath));

    auto* label = view.findChild<QLabel*>(QStringLiteral("ChatAgentText"));
    QVERIFY(label != nullptr);
    QCOMPARE(label->textFormat(), Qt::RichText);

    const QRegularExpression hrefPattern(QStringLiteral("href=\"([^\"]+)\""));
    const QRegularExpressionMatch match = hrefPattern.match(label->text());
    QVERIFY(match.hasMatch());

    label->linkActivated(match.captured(1));
    QCOMPARE(opened.count(), 1);
    QCOMPARE(opened.at(0).at(0).toString(), QFileInfo(filePath).canonicalFilePath());
    QCOMPARE(opened.at(0).at(1).toInt(), 12);
    QCOMPARE(opened.at(0).at(2).toInt(), 3);
}

void TestEditorArea::imagePreviewAndBinaryFiles()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString imagePath = dir.filePath(QStringLiteral("sample.png"));
    QImage image(12, 8, QImage::Format_ARGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(imagePath));

    const QString binaryPath = dir.filePath(QStringLiteral("sample.bin"));
    QFile binary(binaryPath);
    QVERIFY(binary.open(QIODevice::WriteOnly));
    binary.write(QByteArray("\x00\x01\x02\x03\xff\xfe", 6));
    binary.close();

    EditorArea area;
    QString error;
    QVERIFY(area.openFile(imagePath, &error) == nullptr);
    QVERIFY(error.isEmpty());
    QCOMPARE(area.count(), 1);
    area.closeTab(0);
    QCOMPARE(area.count(), 0);

    error.clear();
    QVERIFY(area.openFile(binaryPath, &error) == nullptr);
    QVERIFY(error.isEmpty());
    QCOMPARE(area.count(), 1);
    QVERIFY(area.findChild<QPushButton*>() != nullptr);
    area.closeTab(0);
    QCOMPARE(area.count(), 0);
}

void TestEditorArea::imageZoomWithCtrlWheel()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString imagePath = dir.filePath(QStringLiteral("zoom.png"));
    QImage image(100, 50, QImage::Format_ARGB32);
    image.fill(Qt::blue);
    QVERIFY(image.save(imagePath));

    EditorArea area;
    area.resize(400, 300);
    area.show();
    area.openFile(imagePath);
    QTest::qWait(50);

    QLabel* preview = nullptr;
    for (QLabel* label : area.findChildren<QLabel*>()) {
        if (!label->pixmap().isNull()) {
            preview = label;
            break;
        }
    }
    QVERIFY(preview != nullptr);
    const QSize before = preview->pixmap().size();

    QWheelEvent event(QPointF(10, 10), QPointF(10, 10), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::ControlModifier,
                      Qt::NoScrollPhase, false);
    QApplication::sendEvent(preview, &event);
    QTest::qWait(10);

    QVERIFY(preview->pixmap().width() > before.width());
}

void TestEditorArea::acpContextChips()
{
    AcpPanel panel;
    panel.setActiveFile(QStringLiteral("/tmp/demo.py"));
    QTest::qWait(10);

    auto* fileLabel = panel.findChild<QLabel*>(QStringLiteral("acpContextFile"));
    QVERIFY(fileLabel != nullptr);
    QCOMPARE(fileLabel->text(), QStringLiteral("demo.py"));

    auto* remove = panel.findChild<QToolButton*>(QStringLiteral("acpContextRemove"));
    QVERIFY(remove != nullptr);
    remove->click();
    QTest::qWait(20);
    QVERIFY(panel.findChild<QLabel*>(QStringLiteral("acpContextFile")) == nullptr);

    panel.addContextFile(QStringLiteral("/tmp/other.py"));
    QTest::qWait(20);
    auto* added = panel.findChild<QLabel*>(QStringLiteral("acpContextFile"));
    QVERIFY(added != nullptr);
    QCOMPARE(added->text(), QStringLiteral("other.py"));

    panel.addContextSnippet(QStringLiteral("/tmp/demo.py"), QStringLiteral("selected text"), 2, 4);
    QTest::qWait(20);
    auto* snippet = panel.findChild<QLabel*>(QStringLiteral("acpContextSnippet"));
    QVERIFY(snippet != nullptr);
    QCOMPARE(snippet->text(), QStringLiteral("demo.py:3"));
    auto* snippetRemove = snippet->parentWidget()->findChild<QToolButton*>(QStringLiteral("acpContextRemove"));
    QVERIFY(snippetRemove != nullptr);
    snippetRemove->click();
    QTest::qWait(20);
    QVERIFY(panel.findChild<QLabel*>(QStringLiteral("acpContextSnippet")) == nullptr);
}

void TestEditorArea::acpComposerResizable()
{
    AcpPanel panel;
    panel.resize(700, 500);
    panel.show();

    auto* splitter = panel.findChild<QSplitter*>(QStringLiteral("acpChatSplitter"));
    auto* input = panel.findChild<QPlainTextEdit*>(QStringLiteral("acpInput"));
    auto* composer = panel.findChild<QFrame*>(QStringLiteral("ChatComposer"));
    QVERIFY(splitter != nullptr);
    QVERIFY(input != nullptr);
    QVERIFY(composer != nullptr);
    QVERIFY(splitter->handle(1) != nullptr);

    composer->show();
    QTest::qWait(20);

    splitter->setSizes({300, 260});
    QTest::qWait(20);
    const int tall = input->height();

    splitter->setSizes({520, 40});
    QTest::qWait(20);
    QVERIFY2(input->height() < tall, qPrintable(QStringLiteral("tall=%1 short=%2").arg(tall).arg(input->height())));

    panel.hide();
}

void TestEditorArea::acpRestrictedState()
{
    AcpPanel panel;
    panel.setProjectRoot(QDir::tempPath());
    panel.setRestricted(true);

    auto* newTask = panel.findChild<QToolButton*>(QStringLiteral("acpNewTaskButton"));
    auto* send = panel.findChild<QToolButton*>(QStringLiteral("acpSendButton"));
    auto* trust = panel.findChild<QToolButton*>(QStringLiteral("acpTrustButton"));
    QVERIFY(newTask != nullptr);
    QVERIFY(send != nullptr);
    QVERIFY(trust != nullptr);

    QVERIFY(!newTask->isEnabled());
    QVERIFY(!send->isEnabled());
    QVERIFY(!trust->isHidden());

    QSignalSpy spy(&panel, &AcpPanel::trustRequested);
    trust->click();
    QCOMPARE(spy.count(), 1);

    panel.setRestricted(false);
    QVERIFY(newTask->isEnabled());
}

void TestEditorArea::linkTextEditActivates()
{
    LinkTextEdit edit;
    edit.resize(400, 100);
    edit.setPlainText(QStringLiteral("error at /tmp/demo.py:3"));
    edit.show();
    QTest::qWait(20);

    const QTextCursor linkCursor = edit.document()->find(QStringLiteral("/tmp/demo.py:3"));
    QVERIFY(!linkCursor.isNull());
    QTextCursor inside = linkCursor;
    inside.setPosition(linkCursor.selectionStart() + 4);
    const QPoint position = edit.cursorRect(inside).center();

    const QVector<QTextLayout::FormatRange> formats = edit.document()->firstBlock().layout()->formats();
    QVERIFY(!formats.isEmpty());
    QCOMPARE(formats.first().format.foreground().color(), Theme::tokens(Theme::currentVariant()).link);

    QSignalSpy spy(&edit, &LinkTextEdit::linkActivated);
    QTest::mouseClick(edit.viewport(), Qt::LeftButton, Qt::NoModifier, position);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.first().at(0).toString(), QStringLiteral("/tmp/demo.py:3"));

    edit.hide();
}

void TestEditorArea::fixedMetrics()
{
    MainWindow window(false);

    auto* leftStripe = window.findChild<QWidget*>(QStringLiteral("leftStripe"));
    auto* rightStripe = window.findChild<QWidget*>(QStringLiteral("rightStripe"));
    auto* toolbar = window.findChild<QWidget*>(QStringLiteral("mainToolbarIsland"));
    QVERIFY(leftStripe != nullptr);
    QVERIFY(rightStripe != nullptr);
    QVERIFY(toolbar != nullptr);

    const ThemeMetrics metrics = Theme::metrics();
    QCOMPARE(leftStripe->minimumWidth(), 40);
    QCOMPARE(leftStripe->maximumWidth(), 96);
    QCOMPARE(rightStripe->minimumWidth(), 32);
    QCOMPARE(rightStripe->maximumWidth(), 96);
    QCOMPARE(toolbar->height(), metrics.titleBarHeight);
    QCOMPARE(window.statusBar()->height(), metrics.statusBarHeight);

    auto* projectTree = window.findChild<QTreeView*>(QStringLiteral("projectTree"));
    QVERIFY(projectTree != nullptr);
    QVERIFY(dynamic_cast<CompactItemDelegate*>(projectTree->itemDelegate()) != nullptr);
    QCOMPARE(CompactItemDelegate::kIconTextGap, 2);

    auto* toolTabBar = qobject_cast<EditorTabBar*>(window.findChild<QTabBar*>(QStringLiteral("toolTabBar")));
    QVERIFY(toolTabBar != nullptr);
    QCOMPARE(toolTabBar->minimumHeight(), metrics.tabBarHeight);
    QCOMPARE(toolTabBar->tabSizeHint(0).height(), metrics.tabHeight);
}

void TestEditorArea::topToolbarLayout()
{
    MainWindow window(false);
    window.show();
    QTest::qWait(100);

    auto* toolbar = window.findChild<QToolBar*>(QStringLiteral("mainToolBar"));
    auto* title = window.findChild<QLabel*>(QStringLiteral("projectTitle"));
    auto* runButton = window.findChild<QToolButton*>(QStringLiteral("mainRunButton"));
    auto* debugButton = window.findChild<QToolButton*>(QStringLiteral("mainDebugButton"));
    auto* stopButton = window.findChild<QToolButton*>(QStringLiteral("mainStopButton"));
    auto* themeButton = window.findChild<QToolButton*>(QStringLiteral("mainThemeButton"));
    QVERIFY(toolbar == nullptr);
    QVERIFY(title != nullptr);
    QVERIFY(runButton != nullptr);
    QVERIFY(debugButton != nullptr);
    QVERIFY(stopButton != nullptr);
    QVERIFY(themeButton != nullptr);
    QVERIFY(!runButton->icon().isNull());
    QVERIFY(!debugButton->icon().isNull());
    QVERIFY(!stopButton->icon().isNull());

    // The stop button only appears while a run process is active.
    QVERIFY(!stopButton->isVisible());
    auto* runPanel = window.findChild<RunPanel*>();
    QVERIFY(runPanel != nullptr);
    QVERIFY(QMetaObject::invokeMethod(runPanel, "runningChanged", Q_ARG(bool, true)));
    QVERIFY(stopButton->isVisible());
    QVERIFY(QMetaObject::invokeMethod(runPanel, "runningChanged", Q_ARG(bool, false)));
    QVERIFY(!stopButton->isVisible());

    // Project name follows the Help menu. On macOS the menu bar lives in the
    // system menu bar instead of the title row (MainWindow uses the same
    // #ifndef), so there is no in-window menu to follow there.
#ifndef Q_OS_MACOS
    QMenuBar* menuBar = window.menuBar();
    QVERIFY(menuBar != nullptr);
    const QPoint titleOrigin = title->mapToGlobal(QPoint(0, 0));
    const QPoint menuEnd = menuBar->mapToGlobal(QPoint(menuBar->width(), 0));
    QVERIFY(titleOrigin.x() >= menuEnd.x());
#endif

    // Run and Debug sit directly left of the theme toggle, and the window
    // controls stay at the far right.
    QVERIFY(runButton->x() < debugButton->x());
    QVERIFY(debugButton->x() < themeButton->x());
#ifndef Q_OS_MACOS
    auto* minimizeButton = window.findChild<QToolButton*>(QStringLiteral("windowMinimize"));
    auto* closeButton = window.findChild<QToolButton*>(QStringLiteral("windowClose"));
    QVERIFY(minimizeButton != nullptr);
    QVERIFY(closeButton != nullptr);
    const int themeX = themeButton->mapTo(&window, QPoint(0, 0)).x();
    const int minimizeX = minimizeButton->mapTo(&window, QPoint(0, 0)).x();
    const int closeX = closeButton->mapTo(&window, QPoint(0, 0)).x();
    QVERIFY(themeX < minimizeX);
    QVERIFY(closeX > minimizeX);
#endif
}

void TestEditorArea::gitMenuHasInitAndClone()
{
    MainWindow window(false);
    // The menu bar is reparented into the title row, so QMainWindow::menuBar()
    // would create an empty replacement; use the actual widget by name.
    QMenuBar* menuBar = window.findChild<QMenuBar*>(QStringLiteral("mainMenuBar"));
    if (!menuBar) {
        menuBar = window.menuBar();
    }
    QVERIFY(menuBar != nullptr);

    int helpIndex = -1;
    int gitIndex = -1;
    QStringList menuTexts;
    for (int i = 0; i < menuBar->actions().size(); ++i) {
        const QString text = menuBar->actions().at(i)->text();
        menuTexts.append(text);
        if (text.contains(QStringLiteral("Help"))) {
            helpIndex = i;
        } else if (text.contains(QStringLiteral("Git"))) {
            gitIndex = i;
        }
    }
    QVERIFY2(helpIndex > 0, qPrintable(menuTexts.join(QStringLiteral(", "))));
    QCOMPARE(gitIndex, helpIndex - 1);

    QMenu* gitMenu = menuBar->actions().at(gitIndex)->menu();
    QVERIFY(gitMenu != nullptr);
    bool hasInit = false;
    bool hasClone = false;
    for (QAction* action : gitMenu->actions()) {
        if (action->text().contains(QStringLiteral("Init"), Qt::CaseInsensitive)) {
            hasInit = true;
        } else if (action->text().contains(QStringLiteral("Clone"), Qt::CaseInsensitive)) {
            hasClone = true;
        }
    }
    QVERIFY(hasInit);
    QVERIFY(hasClone);
}

void TestEditorArea::tabMetrics()
{
    EditorArea area;
    area.newDocument();

    QVERIFY(area.tabBar() != nullptr);
    auto* bar = qobject_cast<EditorTabBar*>(area.tabBar());
    QVERIFY(bar != nullptr);
    QCOMPARE(bar->minimumHeight(), 38);
    QCOMPARE(bar->tabSizeHint(0).height(), 28);
}

void TestEditorArea::tabBarIgnoresWheel()
{
    MainWindow window(false);
    window.resize(1440, 900);
    window.show();
    QTest::qWait(100);

    auto* bottom = window.findChild<QTabWidget*>(QStringLiteral("bottomTabs"));
    QVERIFY(bottom != nullptr);
    QVERIFY(bottom->count() >= 2);
    bottom->setCurrentIndex(0);
    QTabBar* bar = bottom->tabBar();
    QVERIFY(bar != nullptr);

    QWheelEvent wheel(QPointF(10, 10), QPointF(bar->mapToGlobal(QPoint(10, 10))), QPoint(), QPoint(0, -120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(bar, &wheel);
    QCOMPARE(bottom->currentIndex(), 0);

    EditorArea area;
    area.openWidgetTab(new QWidget(&area), QStringLiteral("First"));
    area.openWidgetTab(new QWidget(&area), QStringLiteral("Second"));
    area.setCurrentIndex(0);
    QWheelEvent editorWheel(QPointF(10, 10), QPointF(area.tabBar()->mapToGlobal(QPoint(10, 10))), QPoint(),
                            QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(area.tabBar(), &editorWheel);
    QCOMPARE(area.currentIndex(), 0);
}

void TestEditorArea::toolWindowHeaderActions()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);

    auto* leftArea = window.findChild<QStackedWidget*>(QStringLiteral("leftToolArea"));
    auto* hideButton = window.findChild<QToolButton*>(QStringLiteral("hide_project"));
    auto* maximizeButton = window.findChild<QToolButton*>(QStringLiteral("maximize_project"));
    auto* projectStripe = window.findChild<QToolButton*>(QStringLiteral("projectStripeButton"));
    auto* centerSplitter = window.findChild<QSplitter*>(QStringLiteral("centerSplitter"));
    QVERIFY(leftArea != nullptr);
    QVERIFY(hideButton != nullptr);
    QVERIFY(maximizeButton != nullptr);
    QVERIFY(projectStripe != nullptr);
    QVERIFY(centerSplitter != nullptr);

    QVERIFY(!leftArea->isHidden());
    hideButton->click();
    QVERIFY(leftArea->isHidden());

    projectStripe->click();
    QVERIFY(!leftArea->isHidden());

    maximizeButton->click();
    QVERIFY(centerSplitter->isHidden());
    maximizeButton->click();
    QVERIFY(!centerSplitter->isHidden());

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::rightDockCollapses()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);
    window.show();
    QTest::qWait(100);

    auto* mainSplitter = window.findChild<QSplitter*>(QStringLiteral("mainSplitter"));
    auto* aiButton = window.findChild<QToolButton*>(QStringLiteral("aiStripeButton"));
    QVERIFY(mainSplitter != nullptr);
    QVERIFY(aiButton != nullptr);

    const QList<int> expanded = mainSplitter->sizes();
    aiButton->click();
    QTest::qWait(50);
    const QList<int> collapsed = mainSplitter->sizes();
    QVERIFY2(collapsed.at(2) < expanded.at(2),
             qPrintable(QStringLiteral("collapsed=%1 expanded=%2").arg(collapsed.at(2)).arg(expanded.at(2))));
    auto* rightDockSplitter = window.findChild<QSplitter*>(QStringLiteral("rightDockSplitter"));
    QVERIFY(rightDockSplitter != nullptr);
    QVERIFY2(collapsed.at(2) <= 34, qPrintable(QStringLiteral("collapsed right=%1 dockMin=%2 dockSizes=%3")
                                                   .arg(collapsed.at(2))
                                                   .arg(rightDockSplitter->minimumSizeHint().width())
                                                   .arg(QStringList([&] {
                                                            QStringList values;
                                                            for (int value : rightDockSplitter->sizes()) {
                                                                values.append(QString::number(value));
                                                            }
                                                            return values;
                                                        }())
                                                            .join(QLatin1Char(',')))));
    QVERIFY(collapsed.at(1) > expanded.at(1));

    aiButton->click();
    QTest::qWait(50);
    const QList<int> restored = mainSplitter->sizes();
    QVERIFY(qAbs(restored.at(2) - expanded.at(2)) <= 2);
    QVERIFY(qAbs(restored.at(1) - expanded.at(1)) <= 2);

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::leftDockCollapses()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);
    window.show();
    QTest::qWait(100);

    auto* mainSplitter = window.findChild<QSplitter*>(QStringLiteral("mainSplitter"));
    auto* projectButton = window.findChild<QToolButton*>(QStringLiteral("projectStripeButton"));
    QVERIFY(mainSplitter != nullptr);
    QVERIFY(projectButton != nullptr);

    const QList<int> expanded = mainSplitter->sizes();
    projectButton->click();
    QTest::qWait(50);
    const QList<int> collapsed = mainSplitter->sizes();
    QVERIFY2(collapsed.at(0) <= 30, qPrintable(QStringLiteral("collapsed left=%1").arg(collapsed.at(0))));
    QVERIFY(collapsed.at(1) > expanded.at(1));

    projectButton->click();
    QTest::qWait(50);
    const QList<int> restored = mainSplitter->sizes();
    QVERIFY(qAbs(restored.at(0) - expanded.at(0)) <= 2);
    QVERIFY(qAbs(restored.at(1) - expanded.at(1)) <= 2);

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::collapsedProjectPanelResizableByDrag()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);
    window.show();
    QTest::qWait(100);

    auto* mainSplitter = window.findChild<QSplitter*>(QStringLiteral("mainSplitter"));
    auto* projectButton = window.findChild<QToolButton*>(QStringLiteral("projectStripeButton"));
    auto* projectPanel = window.findChild<QWidget*>(QStringLiteral("projectPanel"));
    QVERIFY(mainSplitter != nullptr);
    QVERIFY(projectButton != nullptr);
    QVERIFY(projectPanel != nullptr);

    projectButton->click();
    QTest::qWait(50);
    const QList<int> collapsed = mainSplitter->sizes();
    QVERIFY2(collapsed.at(0) <= 30, qPrintable(QStringLiteral("collapsed left=%1").arg(collapsed.at(0))));
    QVERIFY(!projectPanel->isVisible());

    auto dragHandle = [mainSplitter](int dx) {
        QWidget* handle = mainSplitter->handle(1);
        const QPoint start = handle->rect().center();
        const QPoint middle = start + QPoint(dx / 2, 0);
        const QPoint end = start + QPoint(dx, 0);
        const QPointF startGlobal = handle->mapToGlobal(start);
        const QPointF middleGlobal = handle->mapToGlobal(middle);
        const QPointF endGlobal = handle->mapToGlobal(end);
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(start), startGlobal, Qt::LeftButton, Qt::LeftButton,
                          Qt::NoModifier);
        QApplication::sendEvent(handle, &press);
        QMouseEvent move(QEvent::MouseMove, QPointF(middle), middleGlobal, Qt::NoButton, Qt::LeftButton,
                         Qt::NoModifier);
        QApplication::sendEvent(handle, &move);
        QMouseEvent moveEnd(QEvent::MouseMove, QPointF(end), endGlobal, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(handle, &moveEnd);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(end), endGlobal, Qt::LeftButton, Qt::NoButton,
                            Qt::NoModifier);
        QApplication::sendEvent(handle, &release);
        QCoreApplication::processEvents();
    };

    dragHandle(120);
    const QList<int> expanded = mainSplitter->sizes();
    QVERIFY2(expanded.at(0) > collapsed.at(0) + 40,
             qPrintable(QStringLiteral("dragged left=%1 collapsed=%2").arg(expanded.at(0)).arg(collapsed.at(0))));
    QVERIFY(projectPanel->isVisible());
    QVERIFY(expanded.at(1) < collapsed.at(1));

    // The expanded dock must also be shrinkable to the left, past the old
    // 323 px minimum forced by the hidden Commit page.
    dragHandle(-60);
    const QList<int> narrowed = mainSplitter->sizes();
    QVERIFY2(narrowed.at(0) < expanded.at(0),
             qPrintable(QStringLiteral("narrowed left=%1 expanded=%2").arg(narrowed.at(0)).arg(expanded.at(0))));

    dragHandle(60);
    const QList<int> resized = mainSplitter->sizes();
    QVERIFY2(resized.at(0) > narrowed.at(0) + 20,
             qPrintable(QStringLiteral("resized left=%1 narrowed=%2").arg(resized.at(0)).arg(narrowed.at(0))));

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::bottomToolWindowCollapses()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);
    window.show();
    QTest::qWait(100);

    auto* centerSplitter = window.findChild<QSplitter*>(QStringLiteral("centerSplitter"));
    auto* bottomSplitter = window.findChild<ToolWindowTabWidget*>(QStringLiteral("bottomTabs"));
    auto* toggle = window.findChild<QToolButton*>(QStringLiteral("bottomToolWindowToggle"));
    QVERIFY(centerSplitter != nullptr);
    QVERIFY(toggle != nullptr);

    const QList<int> initiallyCollapsed = centerSplitter->sizes();
    QVERIFY(initiallyCollapsed.size() == 3);
    QCOMPARE(initiallyCollapsed.at(2), 0);
    if (bottomSplitter) {
        QVERIFY(bottomSplitter->isHidden());
    }

    toggle->click();
    QTest::qWait(50);
    const QList<int> expanded = centerSplitter->sizes();
    QVERIFY(expanded.at(2) > 0);
    QVERIFY(expanded.at(1) < initiallyCollapsed.at(1));

    toggle->click();
    QTest::qWait(50);
    const QList<int> collapsed = centerSplitter->sizes();
    QCOMPARE(collapsed.at(2), 0);
    QVERIFY(collapsed.at(1) > expanded.at(1));
    if (bottomSplitter) {
        QVERIFY(bottomSplitter->isHidden());
    }

    toggle->click();
    QTest::qWait(50);
    const QList<int> restored = centerSplitter->sizes();
    QVERIFY(qAbs(restored.at(1) - expanded.at(1)) <= 2);
    QVERIFY(qAbs(restored.at(2) - expanded.at(2)) <= 2);

    auto* tabs = bottomSplitter;
    QVERIFY(tabs != nullptr);
    const auto clickAndCheck = [&window, tabs](const QString& buttonName, const QString& tabText) {
        auto* button = window.findChild<QToolButton*>(buttonName);
        QVERIFY(button != nullptr);
        button->click();
        QTest::qWait(20);
        QCOMPARE(tabs->tabText(tabs->currentIndex()), tabText);
    };
    clickAndCheck(QStringLiteral("terminalStripeButton"), QStringLiteral("Terminal"));
    clickAndCheck(QStringLiteral("runStripeButton"), QStringLiteral("Run"));
    clickAndCheck(QStringLiteral("debugStripeButton"), QStringLiteral("Debug"));
    clickAndCheck(QStringLiteral("gitStripeButton"), QStringLiteral("Git"));

    auto* commitButton = window.findChild<QToolButton*>(QStringLiteral("commitStripeButton"));
    auto* leftArea = window.findChild<QStackedWidget*>(QStringLiteral("leftToolArea"));
    QVERIFY(commitButton != nullptr);
    QVERIFY(leftArea != nullptr);
    commitButton->click();
    QTest::qWait(20);
    QVERIFY(leftArea->currentWidget() != nullptr);
    QCOMPARE(leftArea->currentWidget()->objectName(), QStringLiteral("commitPanel"));

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::bottomToolWindowSeparatorSpansWidth()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);
    window.resize(1200, 800);
    window.show();
    QTest::qWait(100);

    auto* bottomTabs = window.findChild<ToolWindowTabWidget*>(QStringLiteral("bottomTabs"));
    auto* toggle = window.findChild<QToolButton*>(QStringLiteral("bottomToolWindowToggle"));
    QVERIFY(bottomTabs != nullptr);
    QVERIFY(toggle != nullptr);

    toggle->click();
    QTest::qWait(100);
    QVERIFY(!bottomTabs->isHidden());

    // The separator must span the whole bottom bar, including the corner
    // widget area where the tab bar itself does not reach.
    auto* separator = bottomTabs->findChild<QFrame*>(QStringLiteral("DockSeparator"));
    QVERIFY(separator != nullptr);
    QCOMPARE(separator->height(), 1);
    QCOMPARE(separator->y(), 0);
    QCOMPARE(separator->width(), bottomTabs->width());

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::toolWindowMove()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    {
        MainWindow window(false);
        auto* move = window.findChild<QAction*>(QStringLiteral("move_structure_right"));
        QVERIFY(move != nullptr);
        move->trigger();

        auto* structureButton = window.findChild<QToolButton*>(QStringLiteral("structureStripeButton"));
        QVERIFY(structureButton != nullptr);
        QCOMPARE(structureButton->parentWidget()->objectName(), QStringLiteral("rightStripe"));
        QCOMPARE(SettingsService::instance().settings().toolWindowAnchors.value(QStringLiteral("structure")),
                 QStringLiteral("right"));
        QTest::qWait(100);
    }

    {
        MainWindow restored(false);
        auto* structureButton = restored.findChild<QToolButton*>(QStringLiteral("structureStripeButton"));
        QVERIFY(structureButton != nullptr);
        QCOMPARE(structureButton->parentWidget()->objectName(), QStringLiteral("rightStripe"));
        QTest::qWait(100);
    }

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::namedLayouts()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);
    window.saveToolWindowLayoutAs(QStringLiteral("Layout A"));

    auto* move = window.findChild<QAction*>(QStringLiteral("move_structure_right"));
    QVERIFY(move != nullptr);
    move->trigger();

    auto* structureButton = window.findChild<QToolButton*>(QStringLiteral("structureStripeButton"));
    QVERIFY(structureButton != nullptr);
    QCOMPARE(structureButton->parentWidget()->objectName(), QStringLiteral("rightStripe"));

    window.restoreToolWindowLayout(QStringLiteral("Layout A"));
    QCOMPARE(structureButton->parentWidget()->objectName(), QStringLiteral("leftStripe"));

    window.renameToolWindowLayout(QStringLiteral("Layout A"), QStringLiteral("Layout B"));
    QVERIFY(SettingsService::instance().settings().toolWindowLayouts.contains(QStringLiteral("Layout B")));
    QVERIFY(!SettingsService::instance().settings().toolWindowLayouts.contains(QStringLiteral("Layout A")));

    window.deleteToolWindowLayout(QStringLiteral("Layout B"));
    QVERIFY(!SettingsService::instance().settings().toolWindowLayouts.contains(QStringLiteral("Layout B")));

    QTest::qWait(100);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::stripeWidths()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));

    Settings settings;
    settings.leftStripeWidth = 80;
    settings.rightStripeWidth = 72;
    settings.mcpEnabled = false;
    service.setSettings(settings);

    MainWindow window(false);

    auto* leftStripe = window.findChild<QWidget*>(QStringLiteral("leftStripe"));
    auto* rightStripe = window.findChild<QWidget*>(QStringLiteral("rightStripe"));
    auto* leftSplitter = window.findChild<QSplitter*>(QStringLiteral("leftDockSplitter"));
    auto* rightSplitter = window.findChild<QSplitter*>(QStringLiteral("rightDockSplitter"));
    QVERIFY(leftStripe != nullptr);
    QVERIFY(rightStripe != nullptr);
    QVERIFY(leftSplitter != nullptr);
    QVERIFY(rightSplitter != nullptr);

    QCOMPARE(leftStripe->minimumWidth(), 40);
    QCOMPARE(leftStripe->maximumWidth(), 96);
    QCOMPARE(rightStripe->minimumWidth(), 32);
    QCOMPARE(rightStripe->maximumWidth(), 96);

    window.show();
    QTest::qWait(100);

    QCOMPARE(rightSplitter->sizes().last(), 32);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("leftStripeMoreButton")) != nullptr);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("rightStripeMoreButton")) == nullptr);

    QTest::qWait(100);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::stripeDrop()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);
    auto* rightStripe = window.findChild<ToolWindowStripe*>(QStringLiteral("rightStripe"));
    QVERIFY(rightStripe != nullptr);
    rightStripe->dropToolWindow(QStringLiteral("structure"), QPoint(10, 10));

    auto* structureButton = window.findChild<QToolButton*>(QStringLiteral("structureStripeButton"));
    QVERIFY(structureButton != nullptr);
    QCOMPARE(structureButton->parentWidget()->objectName(), QStringLiteral("rightStripe"));

    QTest::qWait(100);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::crossAnchorDrop()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);

    auto* bottomRight = window.findChild<ToolWindowTabWidget*>(QStringLiteral("bottomTabs"));
    auto* rightStripe = window.findChild<ToolWindowStripe*>(QStringLiteral("rightStripe"));
    auto* rightArea = window.findChild<QStackedWidget*>(QStringLiteral("rightToolArea"));
    QVERIFY(bottomRight != nullptr);
    QVERIFY(rightStripe != nullptr);
    QVERIFY(rightArea != nullptr);

    QWidget* terminal = nullptr;
    for (int index = 0; index < bottomRight->count(); ++index) {
        if (bottomRight->widget(index)->property("loomToolWindowId").toString() == QStringLiteral("terminal")) {
            terminal = bottomRight->widget(index);
            break;
        }
    }
    QVERIFY(terminal != nullptr);

    // Bottom -> side.
    rightStripe->dropToolWindow(QStringLiteral("terminal"), QPoint(10, 10));
    QCOMPARE(bottomRight->indexOf(terminal), -1);
    QCOMPARE(rightArea->indexOf(terminal) >= 0, true);
    QCOMPARE(SettingsService::instance().settings().toolWindowAnchors.value(QStringLiteral("terminal")),
             QStringLiteral("right"));

    // Side -> bottom.
    rightStripe->dropToolWindow(QStringLiteral("structure"), QPoint(10, 10), QStringLiteral("side"));
    auto* structureButton = window.findChild<QToolButton*>(QStringLiteral("structureStripeButton"));
    QVERIFY(structureButton != nullptr);
    QCOMPARE(structureButton->parentWidget()->objectName(), QStringLiteral("rightStripe"));

    bottomRight->dropToolWindow(QStringLiteral("structure"));
    QCOMPARE(SettingsService::instance().settings().toolWindowAnchors.value(QStringLiteral("structure")),
             QStringLiteral("bottom"));
    QVERIFY(structureButton->isHidden());
    QVERIFY(bottomRight->indexOf(window.findChild<QWidget*>(QStringLiteral("structurePanel"))) >= 0);

    QTest::qWait(100);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::iconRegistry()
{
    IconRegistry& registry = IconRegistry::instance();
    QVERIFY(!registry.icon(QStringLiteral("save")).isNull());
    QVERIFY(registry.names().contains(QStringLiteral("save")));

    // Bundled expui icons must actually render, not silently fall back to the
    // Qt style icon (which would happen if the SVG icon engine is unavailable).
    QVERIFY(QFile::exists(QStringLiteral(":/icons/more.svg")));
    QVERIFY(QFile::exists(QStringLiteral(":/icons/more_dark.svg")));
    QVERIFY(!QIcon(QStringLiteral(":/icons/more.svg")).pixmap(16, 16).isNull());

    bool resolved = false;
    QPixmap pixmap(4, 4);
    pixmap.fill(Qt::red);
    QIcon custom;
    custom.addPixmap(pixmap);
    registry.setPluginIconResolver([&resolved](const QString& name) {
        if (name == QStringLiteral("save")) {
            resolved = true;
            QPixmap marker(2, 2);
            marker.fill(Qt::green);
            QIcon icon;
            icon.addPixmap(marker);
            return icon;
        }
        return QIcon();
    });
    QVERIFY(!registry.icon(QStringLiteral("save")).isNull());
    QVERIFY(resolved);
    registry.setPluginIconResolver({});

    QVERIFY(!registry.icon(QStringLiteral("not-a-real-icon"), QStyle::SP_FileIcon).isNull());
}

void TestEditorArea::fileTypeIcons()
{
    IconRegistry& registry = IconRegistry::instance();
    const QIcon python = registry.fileIcon(QStringLiteral("/tmp/example.py"));
    const QIcon json = registry.fileIcon(QStringLiteral("/tmp/example.json"));
    const QIcon spreadsheet = registry.fileIcon(QStringLiteral("/tmp/example.xlsx"));

    QVERIFY(!python.isNull());
    QVERIFY(!json.isNull());
    QVERIFY(!spreadsheet.isNull());
    QVERIFY(python.cacheKey() != json.cacheKey());
    QVERIFY(json.cacheKey() != spreadsheet.cacheKey());
    QCOMPARE(registry.fileIcon(QStringLiteral("/tmp/other.py")).cacheKey(), python.cacheKey());

    // Known file types resolve to the bundled expui icon instead of the
    // procedurally drawn fallback.
    QVERIFY(QFile::exists(QStringLiteral(":/icons/fileTypes/python.svg")));
    QVERIFY(!QIcon(QStringLiteral(":/icons/fileTypes/python.svg")).pixmap(16, 16).isNull());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("sample.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{}\n");
    file.close();

    ProjectFileSystemModel model;
    model.setRootPath(dir.path());
    const QModelIndex index = model.index(path);
    QTRY_VERIFY(index.isValid());
    QTRY_VERIFY(!model.data(index, Qt::DecorationRole).value<QIcon>().isNull());
}

void TestEditorArea::componentPrimitives()
{
    auto* primary = ui::button(QStringLiteral("Primary"), ui::ButtonVariant::Primary);
    QCOMPARE(primary->objectName(), QStringLiteral("LoomButton"));
    QCOMPARE(primary->property("loomVariant").toString(), QStringLiteral("primary"));

    auto* ghost = ui::button(QStringLiteral("Ghost"), ui::ButtonVariant::Ghost);
    QCOMPARE(ghost->property("loomVariant").toString(), QStringLiteral("ghost"));

    auto* edit = ui::lineEdit(QStringLiteral("Search"));
    QCOMPARE(edit->objectName(), QStringLiteral("LoomLineEdit"));
    QCOMPARE(edit->placeholderText(), QStringLiteral("Search"));

    auto* tree = ui::tree({QStringLiteral("A"), QStringLiteral("B")});
    QCOMPARE(tree->objectName(), QStringLiteral("LoomTree"));
    QCOMPARE(tree->columnCount(), 2);

    auto* check = ui::checkBox(QStringLiteral("Check"), true);
    QCOMPARE(check->objectName(), QStringLiteral("LoomCheckBox"));
    QVERIFY(check->isChecked());

    auto* combo = ui::comboBox({QStringLiteral("One"), QStringLiteral("Two")});
    QCOMPARE(combo->count(), 2);

    auto* spin = ui::spinBox(1, 10, 4);
    QCOMPARE(spin->value(), 4);

    auto* progress = ui::progressBar();
    QCOMPARE(progress->objectName(), QStringLiteral("LoomProgressBar"));

    auto* title = ui::label(QStringLiteral("Title"), ui::LabelRole::Title);
    QCOMPARE(title->property("loomRole").toString(), QStringLiteral("title"));

    QDialog* dialog = ui::dialog(QStringLiteral("Test"), nullptr);
    QVERIFY(dialog->layout() != nullptr);
    dialog->layout()->addWidget(ui::dialogButtons(dialog));
    QVERIFY(dialog->findChild<QDialogButtonBox*>() != nullptr);

    delete dialog;
    delete primary;
    delete ghost;
    delete edit;
    delete tree;
    delete check;
    delete combo;
    delete spin;
    delete progress;
    delete title;
}

void TestEditorArea::windowChrome()
{
    MainWindow window(false);

#ifndef Q_OS_MACOS
    QVERIFY(window.windowFlags() & Qt::FramelessWindowHint);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("windowMinimize")) != nullptr);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("windowMaximize")) != nullptr);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("windowClose")) != nullptr);
#endif

    QVERIFY(window.findChild<QLabel*>(QStringLiteral("projectTitle")) != nullptr);
}

void TestEditorArea::layoutManagerDialog()
{
    LayoutManagerDialog dialog({QStringLiteral("A"), QStringLiteral("B")}, QStringLiteral("A"));
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("layoutList"));
    QVERIFY(list != nullptr);
    QCOMPARE(list->count(), 2);
    QCOMPARE(list->currentItem()->text(), QStringLiteral("A"));

    dialog.setLayouts({QStringLiteral("C")}, QStringLiteral("C"));
    QCOMPARE(list->count(), 1);
    QCOMPARE(list->currentItem()->text(), QStringLiteral("C"));
}

void TestEditorArea::floatingToolWindow()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    service.setSettings(Settings{});

    MainWindow window(false);
    auto* floatAction = window.findChild<QAction*>(QStringLiteral("float_structure"));
    QVERIFY(floatAction != nullptr);
    floatAction->trigger();

    auto* dialog = window.findChild<QDialog*>(QStringLiteral("floating_structure"));
    QVERIFY(dialog != nullptr);
    QVERIFY(!dialog->isHidden());

    dialog->close();
    QTRY_VERIFY(window.findChild<QDialog*>(QStringLiteral("floating_structure")) == nullptr);

    QTest::qWait(100);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::breadcrumbUpdates()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = configDir.path();
    settings.mcpEnabled = false;
    service.setSettings(settings);

    const QString path = configDir.filePath(QStringLiteral("nested/sample.py"));
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("print(1)\n");
    file.close();

    MainWindow window(false);
    auto* editorArea = window.findChild<EditorAreaContainer*>(QStringLiteral("editorArea"));
    QVERIFY(editorArea != nullptr);
    editorArea->openFile(path);

    auto* breadcrumb = window.findChild<BreadcrumbBar*>(QStringLiteral("editorBreadcrumb"));
    QVERIFY(breadcrumb != nullptr);
    const auto labels = breadcrumb->findChildren<QLabel*>(QStringLiteral("LoomBreadcrumbSegment"));
    QVERIFY(labels.size() >= 2);
    QCOMPARE(labels.last()->text(), QStringLiteral("sample.py"));

    QTest::qWait(100);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::editorTopGitWidget()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const auto runGit = [&dir](const QStringList& arguments) {
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.start(QStringLiteral("git"), arguments);
        process.waitForFinished(10000);
        return process.exitCode();
    };
    QCOMPARE(runGit({QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")}), 0);
    runGit({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")});
    runGit({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")});
    QFile file(dir.filePath(QStringLiteral("a.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("a\n");
    file.close();
    runGit({QStringLiteral("add"), QStringLiteral("a.txt")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")});

    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.projectTrust[QFileInfo(dir.path()).canonicalFilePath()] = QStringLiteral("trusted");
    service.setSettings(settings);

    MainWindow window(false);
    window.show();
    window.openFolderPath(dir.path());

    auto* branchWidget = window.findChild<GitBranchWidget*>();
    QVERIFY(branchWidget != nullptr);
    auto* branchName = branchWidget->findChild<QLabel*>(QStringLiteral("GitBranchName"));
    QVERIFY(branchName != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(branchName->text(), QStringLiteral("main"), 5000);

    auto* projectTitle = window.findChild<QLabel*>(QStringLiteral("projectTitle"));
    QVERIFY(projectTitle != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(branchWidget->mapToGlobal(QPoint(0, 0)).x() >=
                                 projectTitle->mapToGlobal(QPoint(projectTitle->width(), 0)).x(),
                             5000);

    // The popup's Commit action reveals the left Commit tool window.
    auto* leftArea = window.findChild<QStackedWidget*>(QStringLiteral("leftToolArea"));
    auto* commitPanel = window.findChild<QWidget*>(QStringLiteral("commitPanel"));
    QVERIFY(leftArea != nullptr);
    QVERIFY(commitPanel != nullptr);
    leftArea->setCurrentIndex(0);

    QTest::mouseClick(branchWidget, Qt::LeftButton);
    QTest::qWait(20);
    auto* popupTree = branchWidget->findChild<QTreeWidget*>(QStringLiteral("GitBranchesTree"));
    QVERIFY(popupTree != nullptr);
    QVERIFY(popupTree->window()->isVisible());
    const std::function<QTreeWidgetItem*(QTreeWidgetItem*, const QString&)> findBranchItem =
        [&](QTreeWidgetItem* parent, const QString& text) -> QTreeWidgetItem* {
        if (parent->text(0) == text) {
            return parent;
        }
        for (int i = 0; i < parent->childCount(); ++i) {
            if (QTreeWidgetItem* found = findBranchItem(parent->child(i), text)) {
                return found;
            }
        }
        return nullptr;
    };
    QTreeWidgetItem* commitItem = nullptr;
    for (int i = 0; i < popupTree->topLevelItemCount() && !commitItem; ++i) {
        commitItem = findBranchItem(popupTree->topLevelItem(i), QStringLiteral("Commit..."));
    }
    QVERIFY(commitItem != nullptr);
    QTest::mouseClick(popupTree->viewport(), Qt::LeftButton, Qt::NoModifier,
                      popupTree->visualItemRect(commitItem).center());
    QTRY_COMPARE_WITH_TIMEOUT(leftArea->currentWidget(), commitPanel, 5000);

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::gitBranchWidgetShowsHeadWithoutCommits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QProcess git;
    git.setWorkingDirectory(dir.path());
    git.start(QStringLiteral("git"), {QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("master")});
    QVERIFY(git.waitForFinished(10000));
    QCOMPARE(git.exitCode(), 0);

    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.projectTrust[QFileInfo(dir.path()).canonicalFilePath()] = QStringLiteral("trusted");
    service.setSettings(settings);

    MainWindow window(false);
    window.show();
    window.openFolderPath(dir.path());

    auto* branchWidget = window.findChild<GitBranchWidget*>();
    QVERIFY(branchWidget != nullptr);
    auto* branchName = branchWidget->findChild<QLabel*>(QStringLiteral("GitBranchName"));
    QVERIFY(branchName != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(branchName->text(), QStringLiteral("master"), 5000);

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::gitBranchWidgetFollowsActiveFile()
{
    const auto makeRepo = [](QTemporaryDir& dir, const QString& branch, const QString& file) {
        QProcess git;
        git.setWorkingDirectory(dir.path());
        git.start(QStringLiteral("git"), {QStringLiteral("init"), QStringLiteral("-b"), branch});
        git.waitForFinished(10000);
        git.start(QStringLiteral("git"),
                  {QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom")});
        git.waitForFinished(10000);
        git.start(QStringLiteral("git"),
                  {QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("loom@example.com")});
        git.waitForFinished(10000);
        QFile created(QDir(dir.path()).filePath(file));
        if (!created.open(QIODevice::WriteOnly)) {
            return false;
        }
        created.write("x\n");
        created.close();
        git.start(QStringLiteral("git"), {QStringLiteral("add"), file});
        git.waitForFinished(10000);
        git.start(QStringLiteral("git"), {QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")});
        git.waitForFinished(10000);
        return git.exitCode() == 0;
    };

    QTemporaryDir first;
    QTemporaryDir second;
    QVERIFY(first.isValid());
    QVERIFY(second.isValid());
    QVERIFY(makeRepo(first, QStringLiteral("master"), QStringLiteral("a.txt")));
    QVERIFY(makeRepo(second, QStringLiteral("main"), QStringLiteral("b.txt")));

    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.projectTrust[QFileInfo(first.path()).canonicalFilePath()] = QStringLiteral("trusted");
    settings.projectTrust[QFileInfo(second.path()).canonicalFilePath()] = QStringLiteral("trusted");
    service.setSettings(settings);

    MainWindow window(false);
    window.show();
    window.openFolderPath(first.path());

    auto* branchWidget = window.findChild<GitBranchWidget*>();
    QVERIFY(branchWidget != nullptr);
    auto* branchName = branchWidget->findChild<QLabel*>(QStringLiteral("GitBranchName"));
    QVERIFY(branchName != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(branchName->text(), QStringLiteral("master"), 5000);

    auto* editorArea = window.findChild<EditorAreaContainer*>(QStringLiteral("editorArea"));
    QVERIFY(editorArea != nullptr);
    QVERIFY(editorArea->openFile(QDir(second.path()).filePath(QStringLiteral("b.txt"))) != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(branchName->text(), QStringLiteral("main"), 5000);

    QVERIFY(editorArea->openFile(QDir(first.path()).filePath(QStringLiteral("a.txt"))) != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(branchName->text(), QStringLiteral("master"), 5000);

    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::gitCommitTreeShowsChanges()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const auto runGit = [&dir](const QStringList& arguments) {
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.start(QStringLiteral("git"), arguments);
        process.waitForFinished(10000);
        return process.exitCode();
    };

    QCOMPARE(runGit({QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")}), 0);
    runGit({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")});
    runGit({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")});

    QFile file(dir.filePath(QStringLiteral("a.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("a\n");
    file.close();
    runGit({QStringLiteral("add"), QStringLiteral("a.txt")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")});

    QVERIFY(file.open(QIODevice::Append));
    file.write("b\n");
    file.close();

    // Build a branch and a merge so the graph has more than one lane.
    runGit({QStringLiteral("checkout"), QStringLiteral("-b"), QStringLiteral("feature")});
    QFile featureFile(dir.filePath(QStringLiteral("f.txt")));
    QVERIFY(featureFile.open(QIODevice::WriteOnly));
    featureFile.write("f\n");
    featureFile.close();
    runGit({QStringLiteral("add"), QStringLiteral("f.txt")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("feature work")});
    runGit({QStringLiteral("checkout"), QStringLiteral("main")});
    QFile mainFile(dir.filePath(QStringLiteral("m.txt")));
    QVERIFY(mainFile.open(QIODevice::WriteOnly));
    mainFile.write("m\n");
    mainFile.close();
    runGit({QStringLiteral("add"), QStringLiteral("m.txt")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("main work")});
    runGit({QStringLiteral("merge"), QStringLiteral("--no-ff"), QStringLiteral("feature"), QStringLiteral("-m"),
            QStringLiteral("merge feature")});

    GitPanel panel;
    panel.setRepositoryRoot(dir.path());

    auto* tree = panel.findChild<QTreeWidget*>(QStringLiteral("gitChangesTree"));
    QVERIFY(tree != nullptr);
    QCOMPARE(tree->columnCount(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(tree->topLevelItemCount() > 0, 5000);
    QVERIFY(tree->topLevelItem(0)->childCount() > 0);
    QCOMPARE(tree->topLevelItem(0)->child(0)->checkState(0), Qt::Checked);

    auto* graph = panel.findChild<CommitGraphList*>(QStringLiteral("gitCommitGraph"));
    QVERIFY(graph != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(graph->entryCount() >= 4, 5000);

    auto* branchTree = panel.findChild<QTreeWidget*>(QStringLiteral("gitBranchTree"));
    QVERIFY(branchTree != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(branchTree->topLevelItemCount() >= 2, 5000);

    // The editor-top branch widget mirrors the branch and offers the
    // Rebased-style popup tree.
    GitBranchWidget* branchWidget = panel.editorBranchWidget();
    QVERIFY(branchWidget != nullptr);
    auto* branchName = branchWidget->findChild<QLabel*>(QStringLiteral("GitBranchName"));
    QVERIFY(branchName != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(branchName->text(), QStringLiteral("main"), 5000);
    auto* branchesTree = branchWidget->findChild<QTreeWidget*>(QStringLiteral("GitBranchesTree"));
    QVERIFY(branchesTree != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(branchesTree->topLevelItemCount() > 0, 5000);

    // Selecting a commit fills the details pane and its changed file tree.
    auto* detailsFiles = panel.findChild<QTreeWidget*>(QStringLiteral("commitDetailsFiles"));
    auto* detailsMeta = panel.findChild<QLabel*>(QStringLiteral("commitDetailsMeta"));
    QVERIFY(detailsFiles != nullptr);
    QVERIFY(detailsMeta != nullptr);
    graph->setFocus();
    QTest::keyClick(graph, Qt::Key_Down);
    QTRY_VERIFY_WITH_TIMEOUT(!detailsMeta->text().isEmpty(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(detailsFiles->topLevelItemCount() > 0, 5000);
    QVERIFY(detailsFiles->topLevelItem(0)->childCount() > 0);

    // Double-clicking a changed file opens its diff in the editor.
    QTreeWidgetItem* changedFile = nullptr;
    const std::function<void(QTreeWidgetItem*)> visitFile = [&](QTreeWidgetItem* item) {
        if (!changedFile && !item->data(0, Qt::UserRole).toString().isEmpty()) {
            changedFile = item;
            return;
        }
        for (int i = 0; i < item->childCount(); ++i) {
            visitFile(item->child(i));
        }
    };
    for (int i = 0; i < detailsFiles->topLevelItemCount() && !changedFile; ++i) {
        visitFile(detailsFiles->topLevelItem(i));
    }
    QVERIFY(changedFile != nullptr);

    QSignalSpy detailsDiffSpy(&panel, &GitPanel::openDiffRequested);
    QMetaObject::invokeMethod(detailsFiles, "itemDoubleClicked", Qt::DirectConnection,
                              Q_ARG(QTreeWidgetItem*, changedFile), Q_ARG(int, 0));
    for (int i = 0; i < 50 && detailsDiffSpy.isEmpty(); ++i) {
        QTest::qWait(100);
    }
    QVERIFY(!detailsDiffSpy.isEmpty());
    QVERIFY(!detailsDiffSpy.first().at(1).toString().isEmpty());

    // AI generation needs a configured model and checked files, and stays
    // disabled while the project is restricted.
    auto* aiButton = panel.findChild<QToolButton*>(QStringLiteral("generateCommitMessageButton"));
    QVERIFY(aiButton != nullptr);
    QVERIFY(panel.findChild<QToolButton*>(QStringLiteral("generateCommitMessageSettingsButton")) != nullptr);
    QVERIFY(panel.findChild<QLabel*>(QStringLiteral("commitMessageModelLabel")) != nullptr);

    const Settings savedSettings = SettingsService::instance().settings();
    Settings settings = savedSettings;
    settings.commitMessageModel.clear();
    SettingsService::instance().setSettings(settings);
    QVERIFY(!aiButton->isEnabled());

    settings.commitMessageModel = QStringLiteral("opencode/test-model");
    SettingsService::instance().setSettings(settings);
    QTRY_VERIFY_WITH_TIMEOUT(aiButton->isEnabled(), 5000);

    panel.setRestricted(true);
    QVERIFY(!aiButton->isEnabled());
    panel.setRestricted(false);
    QVERIFY(aiButton->isEnabled());

    // Starting generation turns the AI action into a stop button, and clicking
    // it again aborts the pending generation instead of starting a new one.
    auto* statusLabel = panel.findChild<QLabel*>(QStringLiteral("commitMessageStatusLabel"));
    QVERIFY(statusLabel != nullptr);
    const qint64 aiIconKey = aiButton->icon().cacheKey();
    aiButton->click();
    QVERIFY(aiButton->isEnabled());
    QCOMPARE(aiButton->toolTip(), QStringLiteral("Stop Commit Message Generation"));
    const qint64 stopIconKey = aiButton->icon().cacheKey();
    QVERIFY(stopIconKey != aiIconKey);

    aiButton->click();
    QVERIFY(aiButton->isEnabled());
    QCOMPARE(aiButton->toolTip(), QStringLiteral("Generate Commit Message with AI"));
    QVERIFY(aiButton->icon().cacheKey() != stopIconKey);
    QCOMPARE(statusLabel->text(), QStringLiteral("Commit message generation stopped"));

    // A diff command still in flight must not restart generation after stop.
    QTest::qWait(300);
    QCOMPARE(statusLabel->text(), QStringLiteral("Commit message generation stopped"));
    QCOMPARE(aiButton->toolTip(), QStringLiteral("Generate Commit Message with AI"));

    SettingsService::instance().setSettings(savedSettings);
}

void TestEditorArea::diffViewerSideBySide()
{
    DiffViewer viewer;
    viewer.setDiff(QStringLiteral("diff --git a/a.txt b/a.txt\n"
                                  "--- a/a.txt\n"
                                  "+++ b/a.txt\n"
                                  "@@ -1,2 +1,2 @@\n"
                                  " keep\n"
                                  "-old\n"
                                  "+new\n"));

    auto* unified = viewer.findChild<QPlainTextEdit*>(QStringLiteral("diffUnifiedPane"));
    auto* left = viewer.findChild<QPlainTextEdit*>(QStringLiteral("diffLeftPane"));
    auto* right = viewer.findChild<QPlainTextEdit*>(QStringLiteral("diffRightPane"));
    auto* sideButton = viewer.findChild<QToolButton*>(QStringLiteral("diffSideBySideButton"));
    QVERIFY(unified != nullptr);
    QVERIFY(left != nullptr);
    QVERIFY(right != nullptr);
    QVERIFY(sideButton != nullptr);

    // Side by side is the default; the single button toggles unified.
    QVERIFY(viewer.isSideBySide());
    QCOMPARE(left->toPlainText(), QStringLiteral("a.txt\n@@ -1,2 +1,2 @@\nkeep\nold"));
    QCOMPARE(right->toPlainText(), QStringLiteral("a.txt\n@@ -1,2 +1,2 @@\nkeep\nnew"));

    sideButton->click();
    QVERIFY(!viewer.isSideBySide());
    QVERIFY(unified->toPlainText().contains(QStringLiteral("-old")));

    sideButton->click();
    QVERIFY(viewer.isSideBySide());
}

void TestEditorArea::diffTabReuse()
{
    EditorAreaContainer area;
    auto* page = new QWidget;
    const int index = area.openWidgetTab(page, QStringLiteral("Diff: a.txt"));
    QCOMPARE(index, 0);
    QCOMPARE(area.activeArea()->count(), 1);
    QCOMPARE(area.currentTabText(), QStringLiteral("Diff: a.txt"));

    area.openWidgetTab(page, QStringLiteral("Diff: b.txt"));
    QCOMPARE(area.activeArea()->count(), 1);
    QCOMPARE(area.currentTabText(), QStringLiteral("Diff: b.txt"));

    area.activeArea()->closeTab(0);
    QCOMPARE(area.activeArea()->count(), 0);
}

void TestEditorArea::diffOpensInEditorTab()
{
    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = configDir.path();
    settings.mcpEnabled = false;
    service.setSettings(settings);

    MainWindow window(false);
    const QString diff = QStringLiteral("diff --git a/a.txt b/a.txt\n"
                                        "--- a/a.txt\n"
                                        "+++ b/a.txt\n"
                                        "@@ -1 +1 @@\n"
                                        "-old\n"
                                        "+new\n");
    window.showDiff(QStringLiteral("a.txt"), diff);

    auto* viewer = window.findChild<DiffViewer*>(QStringLiteral("editorDiffTab"));
    auto* editorArea = window.findChild<EditorAreaContainer*>(QStringLiteral("editorArea"));
    QVERIFY(viewer != nullptr);
    QVERIFY(editorArea != nullptr);
    QVERIFY(viewer->diff().contains(QStringLiteral("-old")));
    QCOMPARE(editorArea->currentTabText(), QStringLiteral("Diff: a.txt"));

    window.showDiff(QStringLiteral("b.txt"), diff);
    QCOMPARE(window.findChild<DiffViewer*>(QStringLiteral("editorDiffTab")), viewer);
    QCOMPARE(editorArea->currentTabText(), QStringLiteral("Diff: b.txt"));

    QTest::qWait(50);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::doubleClickChangeOpensDiff()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const auto runGit = [&dir](const QStringList& arguments) {
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.start(QStringLiteral("git"), arguments);
        process.waitForFinished(10000);
        return process.exitCode();
    };
    runGit({QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")});
    runGit({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")});
    runGit({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")});
    QFile file(dir.filePath(QStringLiteral("a.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("a\n");
    file.close();
    runGit({QStringLiteral("add"), QStringLiteral("a.txt")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")});
    QVERIFY(file.open(QIODevice::Append));
    file.write("b\n");
    file.close();

    // A second tracked file with its own change, plus an untracked file.
    QFile second(dir.filePath(QStringLiteral("b.txt")));
    QVERIFY(second.open(QIODevice::WriteOnly));
    second.write("second\n");
    second.close();
    runGit({QStringLiteral("add"), QStringLiteral("b.txt")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("second")});
    QVERIFY(second.open(QIODevice::Append));
    second.write("changed\n");
    second.close();

    QFile untracked(dir.filePath(QStringLiteral("c.txt")));
    QVERIFY(untracked.open(QIODevice::WriteOnly));
    untracked.write("untracked\n");
    untracked.close();

    GitPanel panel;
    panel.setRepositoryRoot(dir.path());

    auto* tree = panel.findChild<QTreeWidget*>(QStringLiteral("gitChangesTree"));
    QVERIFY(tree != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(tree->topLevelItemCount() > 0, 5000);

    const std::function<QTreeWidgetItem*(QTreeWidgetItem*, const QString&)> find =
        [&](QTreeWidgetItem* item, const QString& name) -> QTreeWidgetItem* {
        if (item->text(0).endsWith(name)) {
            return item;
        }
        for (int i = 0; i < item->childCount(); ++i) {
            if (QTreeWidgetItem* found = find(item->child(i), name)) {
                return found;
            }
        }
        return nullptr;
    };
    const auto itemFor = [&](const QString& name) -> QTreeWidgetItem* {
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            if (QTreeWidgetItem* found = find(tree->topLevelItem(i), name)) {
                return found;
            }
        }
        return nullptr;
    };

    QVERIFY(itemFor(QStringLiteral("a.txt")) != nullptr);
    QVERIFY(itemFor(QStringLiteral("b.txt")) != nullptr);
    QVERIFY(itemFor(QStringLiteral("c.txt")) != nullptr);

    QSignalSpy spy(&panel, &GitPanel::openDiffRequested);
    const auto openDiff = [&](const QString& name) {
        spy.clear();
        // Async status refreshes rebuild the tree and invalidate item pointers,
        // so look the item up each time instead of keeping it across waits.
        QTreeWidgetItem* item = itemFor(name);
        if (!item) {
            return QList<QVariant>{};
        }
        tree->setCurrentItem(item);
        QMetaObject::invokeMethod(tree, "itemDoubleClicked", Qt::DirectConnection, Q_ARG(QTreeWidgetItem*, item),
                                  Q_ARG(int, 0));
        for (int i = 0; i < 50 && spy.isEmpty(); ++i) {
            QTest::qWait(100);
        }
        return spy.isEmpty() ? QList<QVariant>{} : spy.takeFirst();
    };

    const QList<QVariant> firstDiff = openDiff(QStringLiteral("a.txt"));
    QCOMPARE(firstDiff.value(0).toString(), QStringLiteral("a.txt"));
    QVERIFY(firstDiff.value(1).toString().contains(QStringLiteral("+b")));

    // The second file must show its own diff, not the previously loaded one.
    const QList<QVariant> secondDiff = openDiff(QStringLiteral("b.txt"));
    QCOMPARE(secondDiff.value(0).toString(), QStringLiteral("b.txt"));
    QVERIFY(secondDiff.value(1).toString().contains(QStringLiteral("+changed")));

    // Untracked files are shown as a whole added file.
    const QList<QVariant> untrackedDiff = openDiff(QStringLiteral("c.txt"));
    QCOMPARE(untrackedDiff.value(0).toString(), QStringLiteral("c.txt"));
    QVERIFY(untrackedDiff.value(1).toString().contains(QStringLiteral("+untracked")));

    // A single click opens the diff as well, reusing the same editor tab.
    spy.clear();
    QTreeWidgetItem* itemA = itemFor(QStringLiteral("a.txt"));
    QVERIFY(itemA != nullptr);
    tree->setCurrentItem(itemA);
    for (int i = 0; i < 50 && spy.isEmpty(); ++i) {
        QTest::qWait(100);
    }
    QVERIFY(!spy.isEmpty());
    QCOMPARE(spy.first().at(0).toString(), QStringLiteral("a.txt"));
}

void TestEditorArea::commitChangeOpensDiffInEditor()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const auto runGit = [&dir](const QStringList& arguments) {
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.start(QStringLiteral("git"), arguments);
        process.waitForFinished(10000);
        return process.exitCode();
    };
    runGit({QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")});
    runGit({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")});
    runGit({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")});
    QFile file(dir.filePath(QStringLiteral("a.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("a\n");
    file.close();
    runGit({QStringLiteral("add"), QStringLiteral("a.txt")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")});
    QVERIFY(file.open(QIODevice::Append));
    file.write("changed\n");
    file.close();
    runGit({QStringLiteral("add"), QStringLiteral("a.txt")});

    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = dir.path();
    settings.mcpEnabled = false;
    service.setSettings(settings);

    MainWindow window(false);
    auto* tree = window.findChild<QTreeWidget*>(QStringLiteral("gitChangesTree"));
    QVERIFY(tree != nullptr);
    QTRY_VERIFY_WITH_TIMEOUT(tree->topLevelItemCount() > 0, 5000);

    QTreeWidgetItem* item = nullptr;
    const std::function<void(QTreeWidgetItem*)> visit = [&](QTreeWidgetItem* node) {
        if (!item && node->data(0, Qt::UserRole).toString() == QStringLiteral("a.txt")) {
            item = node;
            return;
        }
        for (int i = 0; i < node->childCount(); ++i) {
            visit(node->child(i));
        }
    };
    for (int i = 0; i < tree->topLevelItemCount() && !item; ++i) {
        visit(tree->topLevelItem(i));
    }
    QVERIFY(item != nullptr);

    tree->setCurrentItem(item);
    QMetaObject::invokeMethod(tree, "itemDoubleClicked", Qt::DirectConnection, Q_ARG(QTreeWidgetItem*, item),
                              Q_ARG(int, 0));

    DiffViewer* viewer = nullptr;
    for (int i = 0; i < 50 && !viewer; ++i) {
        QTest::qWait(100);
        viewer = window.findChild<DiffViewer*>(QStringLiteral("editorDiffTab"));
    }
    QVERIFY(viewer != nullptr);
    QVERIFY2(viewer->diff().contains(QStringLiteral("+changed")), qPrintable(viewer->diff()));

    QTest::qWait(50);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::newUntrackedFileShowsDiff()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const auto runGit = [&dir](const QStringList& arguments) {
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.start(QStringLiteral("git"), arguments);
        process.waitForFinished(10000);
        return process.exitCode();
    };
    runGit({QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")});
    runGit({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")});
    runGit({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")});
    QFile file(dir.filePath(QStringLiteral("a.txt")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("a\n");
    file.close();
    runGit({QStringLiteral("add"), QStringLiteral("a.txt")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("initial")});

    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("newdir")));
    QFile untracked(dir.filePath(QStringLiteral("newdir/new.txt")));
    QVERIFY(untracked.open(QIODevice::WriteOnly));
    untracked.write("untracked content\n");
    untracked.close();

    QTemporaryDir configDir;
    QVERIFY(configDir.isValid());
    SettingsService& service = SettingsService::instance();
    service.setConfigPathForTests(configDir.filePath(QStringLiteral("settings.toml")));
    Settings settings;
    settings.lastProject = dir.path();
    settings.mcpEnabled = false;
    service.setSettings(settings);

    MainWindow window(false);
    auto* tree = window.findChild<QTreeWidget*>(QStringLiteral("gitChangesTree"));
    QVERIFY(tree != nullptr);

    QTreeWidgetItem* item = nullptr;
    const std::function<void(QTreeWidgetItem*)> visit = [&](QTreeWidgetItem* node) {
        if (!item && node->data(0, Qt::UserRole).toString() == QStringLiteral("newdir/new.txt")) {
            item = node;
            return;
        }
        for (int i = 0; i < node->childCount(); ++i) {
            visit(node->child(i));
        }
    };
    for (int attempt = 0; attempt < 50 && !item; ++attempt) {
        QTest::qWait(100);
        for (int i = 0; i < tree->topLevelItemCount() && !item; ++i) {
            visit(tree->topLevelItem(i));
        }
    }
    QVERIFY(item != nullptr);
    QVERIFY(item->text(0).contains(QStringLiteral("new.txt")));

    tree->setCurrentItem(item);
    DiffViewer* viewer = nullptr;
    for (int i = 0; i < 50 && !viewer; ++i) {
        QTest::qWait(100);
        viewer = window.findChild<DiffViewer*>(QStringLiteral("editorDiffTab"));
    }
    QVERIFY(viewer != nullptr);
    QVERIFY2(viewer->diff().contains(QStringLiteral("+untracked content")), qPrintable(viewer->diff()));
    QVERIFY(viewer->isSideBySide());
    auto* left = viewer->findChild<QPlainTextEdit*>(QStringLiteral("diffLeftPane"));
    auto* right = viewer->findChild<QPlainTextEdit*>(QStringLiteral("diffRightPane"));
    QVERIFY(left != nullptr);
    QVERIFY(right != nullptr);
    QVERIFY2(right->toPlainText().contains(QStringLiteral("untracked content")), qPrintable(right->toPlainText()));
    QVERIFY(!left->toPlainText().contains(QStringLiteral("untracked content")));

    QTest::qWait(50);
    service.setSettings(Settings{});
    service.setConfigPathForTests({});
}

void TestEditorArea::pushDialogIdeaStyle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const auto runGit = [&dir](const QStringList& arguments) {
        QProcess process;
        process.setWorkingDirectory(dir.path());
        process.start(QStringLiteral("git"), arguments);
        process.waitForFinished(10000);
        return process.exitCode();
    };
    runGit({QStringLiteral("init"), QStringLiteral("-b"), QStringLiteral("main")});
    runGit({QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Loom Test")});
    runGit({QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("test@example.com")});
    QFile tracked(dir.filePath(QStringLiteral("a.txt")));
    QVERIFY(tracked.open(QIODevice::WriteOnly));
    tracked.write("a\n");
    tracked.close();
    QFile oldFile(dir.filePath(QStringLiteral("old.txt")));
    QVERIFY(oldFile.open(QIODevice::WriteOnly));
    oldFile.write("old\n");
    oldFile.close();
    runGit({QStringLiteral("add"), QStringLiteral(".")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("base")});
    runGit({QStringLiteral("branch"), QStringLiteral("origin/main")});

    QVERIFY(tracked.open(QIODevice::Append));
    tracked.write("a2\n");
    tracked.close();
    QVERIFY(QDir(dir.path()).mkdir(QStringLiteral("src")));
    QFile added(dir.filePath(QStringLiteral("src/b.txt")));
    QVERIFY(added.open(QIODevice::WriteOnly));
    added.write("b\n");
    added.close();
    QVERIFY(QFile::remove(dir.filePath(QStringLiteral("old.txt"))));
    runGit({QStringLiteral("add"), QStringLiteral("-A")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("change files")});

    QVERIFY(tracked.open(QIODevice::Append));
    tracked.write("a3\n");
    tracked.close();
    QFile latest(dir.filePath(QStringLiteral("c.txt")));
    QVERIFY(latest.open(QIODevice::WriteOnly));
    latest.write("c\n");
    latest.close();
    runGit({QStringLiteral("add"), QStringLiteral("-A")});
    runGit({QStringLiteral("commit"), QStringLiteral("-m"), QStringLiteral("latest change")});

    GitService service;
    service.setRepositoryRoot(dir.path());
    GitPushDialog dialog(&service, QStringLiteral("main"));
    dialog.show();

    QVERIFY(dialog.windowTitle().contains(QStringLiteral("Push Commits to")));
    auto* commits = dialog.findChild<QListWidget*>(QStringLiteral("pushCommitsList"));
    auto* files = dialog.findChild<QTreeWidget*>(QStringLiteral("pushFilesTree"));
    auto* tagsCheck = dialog.findChild<QCheckBox*>(QStringLiteral("pushTagsCheck"));
    auto* tagsCombo = dialog.findChild<QComboBox*>(QStringLiteral("pushTagsCombo"));
    QVERIFY(commits != nullptr);
    QVERIFY(files != nullptr);
    QVERIFY(tagsCheck != nullptr);
    QVERIFY(tagsCombo != nullptr);
    QVERIFY(dialog.findChild<QToolButton*>(QStringLiteral("pushConfirmArrow")) == nullptr);

    QTRY_VERIFY_WITH_TIMEOUT(commits->count() >= 3, 5000);
    QCOMPARE(commits->item(0)->text(), QStringLiteral("main \u2192 origin : main"));
    QCOMPARE(commits->item(1)->text(), QStringLiteral("latest change"));
    QCOMPARE(commits->item(2)->text(), QStringLiteral("change files"));

    const auto findFile = [&](const QString& path) -> QTreeWidgetItem* {
        const std::function<QTreeWidgetItem*(QTreeWidgetItem*)> visit = [&](QTreeWidgetItem* node) -> QTreeWidgetItem* {
            if (node->data(0, Qt::UserRole).toString() == path) {
                return node;
            }
            for (int i = 0; i < node->childCount(); ++i) {
                if (QTreeWidgetItem* found = visit(node->child(i))) {
                    return found;
                }
            }
            return nullptr;
        };
        for (int i = 0; i < files->topLevelItemCount(); ++i) {
            if (QTreeWidgetItem* found = visit(files->topLevelItem(i))) {
                return found;
            }
        }
        return nullptr;
    };

    // The default branch row shows every pushed file with its change status.
    QTRY_VERIFY_WITH_TIMEOUT(files->topLevelItemCount() > 0, 5000);
    QCOMPARE(files->topLevelItem(0)->text(0), QStringLiteral("4 files"));
    QVERIFY(findFile(QStringLiteral("a.txt")) != nullptr);
    QVERIFY(findFile(QStringLiteral("a.txt"))->text(0).contains(QStringLiteral("Modified")));
    QVERIFY(findFile(QStringLiteral("c.txt")) != nullptr);
    QVERIFY(findFile(QStringLiteral("c.txt"))->text(0).contains(QStringLiteral("Added")));
    QVERIFY(findFile(QStringLiteral("src/b.txt")) != nullptr);
    QVERIFY(findFile(QStringLiteral("src/b.txt"))->text(0).contains(QStringLiteral("Added")));
    QVERIFY(findFile(QStringLiteral("old.txt")) != nullptr);
    QVERIFY(findFile(QStringLiteral("old.txt"))->text(0).contains(QStringLiteral("Deleted")));

    // Selecting a commit narrows the file tree to that commit's changes.
    commits->setCurrentRow(1);
    QCOMPARE(files->topLevelItem(0)->text(0), QStringLiteral("2 files"));
    QVERIFY(findFile(QStringLiteral("a.txt")) != nullptr);
    QVERIFY(findFile(QStringLiteral("a.txt"))->text(0).contains(QStringLiteral("Modified")));
    QVERIFY(findFile(QStringLiteral("c.txt")) != nullptr);
    QVERIFY(findFile(QStringLiteral("c.txt"))->text(0).contains(QStringLiteral("Added")));
    QVERIFY(findFile(QStringLiteral("old.txt")) == nullptr);
    QVERIFY(findFile(QStringLiteral("src/b.txt")) == nullptr);

    commits->setCurrentRow(2);
    QCOMPARE(files->topLevelItem(0)->text(0), QStringLiteral("3 files"));
    QVERIFY(findFile(QStringLiteral("old.txt")) != nullptr);
    QVERIFY(findFile(QStringLiteral("old.txt"))->text(0).contains(QStringLiteral("Deleted")));
    QVERIFY(findFile(QStringLiteral("src/b.txt")) != nullptr);
    QVERIFY(findFile(QStringLiteral("src/b.txt"))->text(0).contains(QStringLiteral("Added")));
    QVERIFY(findFile(QStringLiteral("c.txt")) == nullptr);

    commits->setCurrentRow(0);
    QCOMPARE(files->topLevelItem(0)->text(0), QStringLiteral("4 files"));
    QVERIFY(findFile(QStringLiteral("old.txt")) != nullptr);

    // Double-clicking a file opens a popup diff in side-by-side mode.
    const auto openDiff = [&](const QString& path) -> DiffViewer* {
        QTreeWidgetItem* fileItem = findFile(path);
        if (!fileItem) {
            return nullptr;
        }
        QMetaObject::invokeMethod(files, "itemDoubleClicked", Qt::DirectConnection, Q_ARG(QTreeWidgetItem*, fileItem),
                                  Q_ARG(int, 0));
        DiffViewer* viewer = nullptr;
        for (int i = 0; i < 50 && !viewer; ++i) {
            QTest::qWait(100);
            auto* diffDialog = dialog.findChild<QDialog*>(QStringLiteral("GitPushFileDiffDialog"));
            if (diffDialog && diffDialog->isVisible()) {
                viewer = diffDialog->findChild<DiffViewer*>(QStringLiteral("pushFileDiffViewer"));
            }
        }
        return viewer;
    };

    DiffViewer* defaultViewer = openDiff(QStringLiteral("a.txt"));
    QVERIFY(defaultViewer != nullptr);
    QVERIFY(defaultViewer->isSideBySide());
    QTRY_VERIFY_WITH_TIMEOUT(defaultViewer->diff().contains(QStringLiteral("+a3")), 5000);
    auto* rightPane = defaultViewer->findChild<QPlainTextEdit*>(QStringLiteral("diffRightPane"));
    QVERIFY(rightPane != nullptr);
    QVERIFY(rightPane->toPlainText().contains(QStringLiteral("a3")));

    auto* diffDialog = dialog.findChild<QDialog*>(QStringLiteral("GitPushFileDiffDialog"));
    QVERIFY(diffDialog != nullptr);
    diffDialog->close();
    QTRY_VERIFY_WITH_TIMEOUT(dialog.findChild<QDialog*>(QStringLiteral("GitPushFileDiffDialog")) == nullptr, 2000);

    commits->setCurrentRow(1);
    DiffViewer* commitViewer = openDiff(QStringLiteral("c.txt"));
    QVERIFY(commitViewer != nullptr);
    QVERIFY(commitViewer->isSideBySide());
    QTRY_VERIFY_WITH_TIMEOUT(commitViewer->diff().contains(QStringLiteral("\n+c")), 5000);
    rightPane = commitViewer->findChild<QPlainTextEdit*>(QStringLiteral("diffRightPane"));
    QVERIFY(rightPane != nullptr);
    QVERIFY(rightPane->toPlainText().contains(QStringLiteral("c")));
    diffDialog = dialog.findChild<QDialog*>(QStringLiteral("GitPushFileDiffDialog"));
    if (diffDialog) {
        diffDialog->close();
    }

    commits->setCurrentRow(0);

    QVERIFY(!tagsCombo->isEnabled());
    QVERIFY(!dialog.pushTags());
    tagsCheck->click();
    QVERIFY(tagsCombo->isEnabled());
    QVERIFY(dialog.pushTags());
}

QTEST_MAIN(TestEditorArea)

#include "test_editor_area.moc"
