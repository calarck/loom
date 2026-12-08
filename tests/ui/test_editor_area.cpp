// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AcpPanel.h"
#include "editor/CodeEditor.h"
#include "editor/EditorArea.h"
#include "editor/EditorAreaContainer.h"
#include "editor/EditorTabBar.h"
#include "keymap/ActionRegistry.h"
#include "settings/Settings.h"
#include "workbench/BreadcrumbBar.h"
#include "workbench/LayoutManagerDialog.h"
#include "workbench/MainWindow.h"
#include "workbench/ToolWindowStripe.h"
#include "workbench/components/Ui.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStringConverter>
#include <QTabBar>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QUrl>
#include <QtTest/QtTest>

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
    void dropFileOpensTab();
    void largeFilePolicy();
    void toolWindowStripes();
    void lastProjectRestored();
    void acpRestrictedState();
    void fixedMetrics();
    void tabMetrics();
    void toolWindowHeaderActions();
    void toolWindowMove();
    void namedLayouts();
    void stripeWidths();
    void stripeDrop();
    void componentPrimitives();
    void windowChrome();
    void layoutManagerDialog();
    void floatingToolWindow();
    void breadcrumbUpdates();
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
    QVERIFY(mcpButton != nullptr);

    QVERIFY(!leftTop->isHidden());
    projectButton->click();
    QVERIFY(leftTop->isHidden());
    projectButton->click();
    QVERIFY(!leftTop->isHidden());

    structureButton->click();
    QVERIFY(!leftBottom->isHidden());
    QCOMPARE(leftBottom->currentWidget()->objectName(), QStringLiteral("structurePanel"));

    mcpButton->click();
    QVERIFY(!rightBottom->isHidden());
    QCOMPARE(rightBottom->currentWidget()->objectName(), QStringLiteral("mcpPanel"));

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
    QCOMPARE(leftStripe->minimumWidth(), 44);
    QCOMPARE(leftStripe->maximumWidth(), 96);
    QCOMPARE(rightStripe->minimumWidth(), 44);
    QCOMPARE(rightStripe->maximumWidth(), 96);
    QCOMPARE(toolbar->height(), metrics.titleBarHeight);
    QCOMPARE(window.statusBar()->height(), metrics.statusBarHeight);

    auto* toolTabBar = qobject_cast<EditorTabBar*>(window.findChild<QTabBar*>(QStringLiteral("toolTabBar")));
    QVERIFY(toolTabBar != nullptr);
    QCOMPARE(toolTabBar->minimumHeight(), metrics.tabBarHeight);
    QCOMPARE(toolTabBar->tabSizeHint(0).height(), metrics.tabHeight);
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

    QCOMPARE(leftStripe->minimumWidth(), 44);
    QCOMPARE(leftStripe->maximumWidth(), 96);
    QCOMPARE(rightStripe->minimumWidth(), 44);
    QCOMPARE(rightStripe->maximumWidth(), 96);

    window.show();
    QTest::qWait(100);

    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("leftStripeMoreButton")) != nullptr);
    QVERIFY(window.findChild<QToolButton*>(QStringLiteral("rightStripeMoreButton")) != nullptr);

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

QTEST_MAIN(TestEditorArea)

#include "test_editor_area.moc"
