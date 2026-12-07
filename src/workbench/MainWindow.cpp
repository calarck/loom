// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/MainWindow.h"

#include "editor/CodeEditor.h"
#include "workbench/Theme.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWidget>

namespace {

QFrame* makeIsland()
{
    auto* island = new QFrame;
    island->setObjectName(QStringLiteral("Island"));
    return island;
}

QLabel* makeHeader(const QString& text)
{
    auto* label = new QLabel(text);
    label->setObjectName(QStringLiteral("PanelHeader"));
    return label;
}

QWidget* makeStripe(const QStringList& labels, int activeIndex)
{
    auto* stripe = new QFrame;
    stripe->setObjectName(QStringLiteral("Stripe"));
    stripe->setFixedWidth(58);

    auto* layout = new QVBoxLayout(stripe);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(2);

    auto* group = new QButtonGroup(stripe);
    group->setExclusive(true);

    for (int i = 0; i < labels.size(); ++i) {
        auto* button = new QToolButton(stripe);
        button->setText(labels.at(i));
        button->setToolTip(labels.at(i));
        button->setCheckable(true);
        button->setChecked(i == activeIndex);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button->setFixedHeight(44);
        group->addButton(button, i);
        layout->addWidget(button);
    }

    layout->addStretch(1);
    return stripe;
}

} // namespace

namespace loom {

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent)
{
    setWindowTitle(tr("Loom"));
    resize(1440, 900);
    setMinimumSize(800, 500);

    m_projectRoot = QDir::currentPath();

    createActions();
    createMenus();
    createCentralArea();
    createStatusBar();

    updateWindowTitle();
    updateStatusBar();
}

MainWindow::~MainWindow() = default;

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (maybeSave()) {
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::createActions()
{
    m_newAction = new QAction(tr("&New"), this);
    m_newAction->setShortcut(QKeySequence::New);
    connect(m_newAction, &QAction::triggered, this, &MainWindow::newFile);

    m_openAction = new QAction(tr("&Open File..."), this);
    m_openAction->setShortcut(QKeySequence::Open);
    connect(m_openAction, &QAction::triggered, this, &MainWindow::openFile);

    m_openFolderAction = new QAction(tr("Open &Folder..."), this);
    m_openFolderAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
    connect(m_openFolderAction, &QAction::triggered, this, &MainWindow::openFolder);

    m_saveAction = new QAction(tr("&Save"), this);
    m_saveAction->setShortcut(QKeySequence::Save);
    connect(m_saveAction, &QAction::triggered, this, [this] { saveFile(); });

    m_undoAction = new QAction(tr("&Undo"), this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    connect(m_undoAction, &QAction::triggered, this, [this] {
        if (m_editor) {
            m_editor->undo();
        }
    });

    m_redoAction = new QAction(tr("&Redo"), this);
    m_redoAction->setShortcut(QKeySequence::Redo);
    connect(m_redoAction, &QAction::triggered, this, [this] {
        if (m_editor) {
            m_editor->redo();
        }
    });

    m_findAction = new QAction(tr("&Find..."), this);
    m_findAction->setShortcut(QKeySequence::Find);
    connect(m_findAction, &QAction::triggered, this, &MainWindow::findText);

    m_toggleThemeAction = new QAction(tr("Toggle &Theme"), this);
    connect(m_toggleThemeAction, &QAction::triggered, this, &MainWindow::toggleTheme);
}

void MainWindow::createMenus()
{
    const auto addAction = [](QMenu* menu, const QString& text, const QKeySequence& shortcut, auto* context,
                              auto slot) {
        auto* action = new QAction(text, context);
        if (!shortcut.isEmpty()) {
            action->setShortcut(shortcut);
        }
        QObject::connect(action, &QAction::triggered, context, slot);
        menu->addAction(action);
        return action;
    };

    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(m_newAction);
    fileMenu->addAction(m_openAction);
    fileMenu->addAction(m_openFolderAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_saveAction);
    addAction(fileMenu, tr("Save &As..."), QKeySequence::SaveAs, this, [this] { saveFileAs(); });
    fileMenu->addSeparator();
    addAction(fileMenu, tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);
    editMenu->addSeparator();
    addAction(editMenu, tr("Cu&t"), QKeySequence::Cut, this, [this] {
        if (m_editor) {
            m_editor->cut();
        }
    });
    addAction(editMenu, tr("&Copy"), QKeySequence::Copy, this, [this] {
        if (m_editor) {
            m_editor->copy();
        }
    });
    addAction(editMenu, tr("&Paste"), QKeySequence::Paste, this, [this] {
        if (m_editor) {
            m_editor->paste();
        }
    });
    addAction(editMenu, tr("Select &All"), QKeySequence::SelectAll, this, [this] {
        if (m_editor) {
            m_editor->selectAll();
        }
    });
    editMenu->addSeparator();
    editMenu->addAction(m_findAction);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_toggleThemeAction);

    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    addAction(helpMenu, tr("About &Qt"), QKeySequence(), this, [this] { QMessageBox::aboutQt(this); });
    addAction(helpMenu, tr("&About Loom"), QKeySequence(), this, &MainWindow::showAbout);
}

void MainWindow::createCentralArea()
{
    auto* central = new QWidget(this);
    central->setObjectName(QStringLiteral("Frame"));

    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    auto* toolbarIsland = makeIsland();
    toolbarIsland->setFixedHeight(40);
    auto* toolbarLayout = new QHBoxLayout(toolbarIsland);
    toolbarLayout->setContentsMargins(4, 2, 4, 2);
    toolbarLayout->setSpacing(2);

    auto* toolbar = new QToolBar(toolbarIsland);
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    toolbar->addAction(m_newAction);
    toolbar->addAction(m_openAction);
    toolbar->addAction(m_openFolderAction);
    toolbar->addAction(m_saveAction);
    toolbar->addSeparator();
    toolbar->addAction(m_undoAction);
    toolbar->addAction(m_redoAction);
    toolbar->addSeparator();
    toolbar->addAction(m_findAction);
    toolbarLayout->addWidget(toolbar);
    toolbarLayout->addStretch(1);

    auto* themeButton = new QToolButton(toolbarIsland);
    themeButton->setDefaultAction(m_toggleThemeAction);
    toolbarLayout->addWidget(themeButton);

    auto* mainSplitter = new QSplitter(Qt::Horizontal, central);
    mainSplitter->setChildrenCollapsible(false);
    mainSplitter->setHandleWidth(6);

    // Left: tool window stripe + project tree.
    auto* left = new QWidget(mainSplitter);
    auto* leftLayout = new QHBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(6);
    leftLayout->addWidget(makeStripe({tr("Project"), tr("Git"), tr("Structure")}, 0));

    auto* projectIsland = makeIsland();
    auto* projectLayout = new QVBoxLayout(projectIsland);
    projectLayout->setContentsMargins(0, 0, 0, 0);
    projectLayout->setSpacing(0);
    projectLayout->addWidget(makeHeader(tr("Project")));

    m_projectModel = new QFileSystemModel(this);
    m_projectModel->setRootPath(m_projectRoot);
    m_projectModel->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);

    m_projectTree = new QTreeView(projectIsland);
    m_projectTree->setModel(m_projectModel);
    m_projectTree->setRootIndex(m_projectModel->index(m_projectRoot));
    m_projectTree->setHeaderHidden(true);
    m_projectTree->setAnimated(true);
    for (int column = 1; column < m_projectModel->columnCount(); ++column) {
        m_projectTree->hideColumn(column);
    }
    projectLayout->addWidget(m_projectTree, 1);
    leftLayout->addWidget(projectIsland, 1);
    mainSplitter->addWidget(left);

    // Center: editor tabs over a bottom tool window.
    auto* centerSplitter = new QSplitter(Qt::Vertical, mainSplitter);
    centerSplitter->setChildrenCollapsible(false);
    centerSplitter->setHandleWidth(6);

    m_editorTabs = new QTabWidget(centerSplitter);
    m_editorTabs->setDocumentMode(true);
    m_editorTabs->setMovable(true);
    m_editorTabs->setTabsClosable(false);

    m_editor = new CodeEditor(m_editorTabs);
    m_editorTabs->addTab(m_editor, tr("Untitled"));

    connect(m_editor, &QPlainTextEdit::cursorPositionChanged, this, &MainWindow::updateStatusBar);
    connect(m_editor->document(), &QTextDocument::modificationChanged, this, &MainWindow::updateWindowTitle);
    connect(m_editor->document(), &QTextDocument::undoAvailable, m_undoAction, &QAction::setEnabled);
    connect(m_editor->document(), &QTextDocument::redoAvailable, m_redoAction, &QAction::setEnabled);
    m_undoAction->setEnabled(false);
    m_redoAction->setEnabled(false);

    m_toolWindowTabs = new QTabWidget(centerSplitter);
    m_toolWindowTabs->setDocumentMode(true);

    auto* problems = new QPlainTextEdit(m_toolWindowTabs);
    problems->setReadOnly(true);
    problems->setPlainText(tr("No problems detected."));

    auto* terminal = new QPlainTextEdit(m_toolWindowTabs);
    terminal->setReadOnly(true);
    terminal->setPlainText(tr("Terminal arrives in M0.2."));

    auto* runOutput = new QPlainTextEdit(m_toolWindowTabs);
    runOutput->setReadOnly(true);
    runOutput->setPlainText(tr("Run output will appear here."));

    m_toolWindowTabs->addTab(problems, tr("Problems"));
    m_toolWindowTabs->addTab(terminal, tr("Terminal"));
    m_toolWindowTabs->addTab(runOutput, tr("Run"));

    centerSplitter->addWidget(m_editorTabs);
    centerSplitter->addWidget(m_toolWindowTabs);
    centerSplitter->setStretchFactor(0, 4);
    centerSplitter->setStretchFactor(1, 1);
    mainSplitter->addWidget(centerSplitter);

    // Right: AI assistant panel.
    auto* right = new QWidget(mainSplitter);
    auto* rightLayout = new QHBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(6);

    auto* assistantIsland = makeIsland();
    auto* assistantLayout = new QVBoxLayout(assistantIsland);
    assistantLayout->setContentsMargins(8, 8, 8, 8);
    assistantLayout->setSpacing(6);
    assistantLayout->addWidget(makeHeader(tr("AI Assistant")));

    auto* assistantHint = new QLabel(tr("ACP agent panel. Agent tasks arrive in M4."));
    assistantHint->setObjectName(QStringLiteral("PanelHint"));
    assistantHint->setWordWrap(true);
    assistantLayout->addWidget(assistantHint);

    auto* transcript = new QPlainTextEdit(assistantIsland);
    transcript->setReadOnly(true);
    transcript->setPlaceholderText(tr("Conversation will appear here."));
    assistantLayout->addWidget(transcript, 1);

    auto* composer = new QLineEdit(assistantIsland);
    composer->setPlaceholderText(tr("Ask the agent..."));
    assistantLayout->addWidget(composer);

    rightLayout->addWidget(assistantIsland, 1);
    rightLayout->addWidget(makeStripe({tr("AI"), tr("MCP")}, 0));
    mainSplitter->addWidget(right);

    mainSplitter->setSizes({280, 900, 360});
    centerSplitter->setSizes({600, 220});

    root->addWidget(toolbarIsland);
    root->addWidget(mainSplitter, 1);

    setCentralWidget(central);
}

void MainWindow::createStatusBar()
{
    QStatusBar* bar = statusBar();
    bar->setSizeGripEnabled(true);

    m_positionLabel = new QLabel(bar);
    m_positionLabel->setObjectName(QStringLiteral("StatusItem"));

    m_encodingLabel = new QLabel(bar);
    m_encodingLabel->setObjectName(QStringLiteral("StatusItem"));

    m_lineEndingLabel = new QLabel(bar);
    m_lineEndingLabel->setObjectName(QStringLiteral("StatusItem"));

    m_languageLabel = new QLabel(bar);
    m_languageLabel->setObjectName(QStringLiteral("StatusItem"));

    m_lspLabel = new QLabel(bar);
    m_lspLabel->setObjectName(QStringLiteral("StatusItem"));

    m_agentLabel = new QLabel(bar);
    m_agentLabel->setObjectName(QStringLiteral("StatusItem"));

    bar->addWidget(m_positionLabel);
    bar->addWidget(m_encodingLabel);
    bar->addWidget(m_lineEndingLabel);
    bar->addWidget(m_languageLabel);
    bar->addPermanentWidget(m_lspLabel);
    bar->addPermanentWidget(m_agentLabel);
}

void MainWindow::newFile()
{
    if (!maybeSave()) {
        return;
    }

    m_currentPath.clear();
    m_lineEnding = QStringLiteral("LF");
    m_editor->clear();
    m_editor->document()->setModified(false);
    m_editorTabs->setTabText(0, tr("Untitled"));
    updateWindowTitle();
    updateStatusBar();
}

void MainWindow::openFile()
{
    if (!maybeSave()) {
        return;
    }

    const QString path = QFileDialog::getOpenFileName(this, tr("Open File"), m_projectRoot, tr("All Files (*)"));
    if (path.isEmpty()) {
        return;
    }

    loadFile(path);
}

void MainWindow::openFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Open Folder"), m_projectRoot);
    if (dir.isEmpty()) {
        return;
    }

    m_projectRoot = dir;
    m_projectModel->setRootPath(dir);
    m_projectTree->setRootIndex(m_projectModel->index(dir));
    updateWindowTitle();
}

bool MainWindow::loadFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Loom"), tr("Cannot open file:\n%1").arg(path));
        return false;
    }

    const QByteArray data = file.readAll();
    QString text = QString::fromUtf8(data);
    if (text.startsWith(QChar(0xFEFF))) {
        text.remove(0, 1);
    }

    m_lineEnding = data.contains("\r\n") ? QStringLiteral("CRLF") : QStringLiteral("LF");
    m_currentPath = path;

    m_editor->setPlainText(text);
    m_editor->document()->setModified(false);
    m_editorTabs->setTabText(0, QFileInfo(path).fileName());
    updateWindowTitle();
    updateStatusBar();
    return true;
}

bool MainWindow::saveFile()
{
    if (m_currentPath.isEmpty()) {
        return saveFileAs();
    }
    return saveTo(m_currentPath);
}

bool MainWindow::saveFileAs()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save File As"), m_currentPath.isEmpty() ? m_projectRoot : m_currentPath, tr("All Files (*)"));
    if (path.isEmpty()) {
        return false;
    }
    return saveTo(path);
}

bool MainWindow::saveTo(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Loom"), tr("Cannot save file:\n%1").arg(path));
        return false;
    }

    QString text = m_editor->toPlainText();
    if (m_lineEnding == QStringLiteral("CRLF")) {
        text.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
    }

    const QByteArray data = text.toUtf8();
    if (file.write(data) != data.size()) {
        QMessageBox::warning(this, tr("Loom"), tr("Failed while writing:\n%1").arg(path));
        return false;
    }

    m_currentPath = path;
    m_editor->document()->setModified(false);
    m_editorTabs->setTabText(0, QFileInfo(path).fileName());
    updateWindowTitle();
    updateStatusBar();
    return true;
}

bool MainWindow::maybeSave()
{
    if (!m_editor->document()->isModified()) {
        return true;
    }

    const QMessageBox::StandardButton answer =
        QMessageBox::warning(this, tr("Loom"), tr("The document has been modified.\nDo you want to save your changes?"),
                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

    switch (answer) {
    case QMessageBox::Save:
        return saveFile();
    case QMessageBox::Discard:
        return true;
    default:
        return false;
    }
}

void MainWindow::findText()
{
    bool ok = false;
    const QString text = QInputDialog::getText(this, tr("Find"), tr("Find:"), QLineEdit::Normal,
                                               m_editor->textCursor().selectedText(), &ok);
    if (!ok || text.isEmpty()) {
        return;
    }

    if (!m_editor->find(text)) {
        QTextCursor cursor = m_editor->textCursor();
        cursor.movePosition(QTextCursor::Start);
        m_editor->setTextCursor(cursor);
        if (!m_editor->find(text)) {
            statusBar()->showMessage(tr("Not found: %1").arg(text), 2000);
        }
    }
}

void MainWindow::toggleTheme()
{
    m_themeVariant = m_themeVariant == Theme::Variant::Dark ? Theme::Variant::Light : Theme::Variant::Dark;
    Theme::apply(*qApp, m_themeVariant);
    update();
}

void MainWindow::showAbout()
{
    QMessageBox::about(this, tr("About Loom"),
                       tr("<b>Loom IDE</b> %1<br><br>"
                          "A native Qt/C++ IDE with an IDEA-style workbench.<br>"
                          "No WebView, no JavaScript UI runtime.<br><br>"
                          "License: GPL-3.0-or-later")
                           .arg(QCoreApplication::applicationVersion()));
}

void MainWindow::updateWindowTitle()
{
    const QString name = m_currentPath.isEmpty() ? tr("Untitled") : QFileInfo(m_currentPath).fileName();
    const bool modified = m_editor && m_editor->document()->isModified();
    setWindowTitle(QStringLiteral("%1%2 - Loom").arg(name, modified ? QStringLiteral("*") : QString()));
}

void MainWindow::updateStatusBar()
{
    if (!m_editor || !m_positionLabel) {
        return;
    }

    const QTextCursor cursor = m_editor->textCursor();
    const int line = cursor.blockNumber() + 1;
    const int column = cursor.positionInBlock() + 1;

    m_positionLabel->setText(tr("Ln %1, Col %2").arg(line).arg(column));
    m_encodingLabel->setText(tr("UTF-8"));
    m_lineEndingLabel->setText(m_lineEnding);
    m_languageLabel->setText(languageForPath(m_currentPath));
    m_lspLabel->setText(tr("LSP: off"));
    m_agentLabel->setText(tr("ACP: idle"));
}

QString MainWindow::languageForPath(const QString& path) const
{
    const QString suffix = QFileInfo(path).suffix().toLower();

    if (suffix == QStringLiteral("cpp") || suffix == QStringLiteral("cc") || suffix == QStringLiteral("cxx") ||
        suffix == QStringLiteral("h") || suffix == QStringLiteral("hpp")) {
        return QStringLiteral("C++");
    }
    if (suffix == QStringLiteral("py")) {
        return QStringLiteral("Python");
    }
    if (suffix == QStringLiteral("js") || suffix == QStringLiteral("mjs") || suffix == QStringLiteral("cjs")) {
        return QStringLiteral("JavaScript");
    }
    if (suffix == QStringLiteral("ts") || suffix == QStringLiteral("tsx")) {
        return QStringLiteral("TypeScript");
    }
    if (suffix == QStringLiteral("json")) {
        return QStringLiteral("JSON");
    }
    if (suffix == QStringLiteral("md")) {
        return QStringLiteral("Markdown");
    }
    if (suffix == QStringLiteral("toml")) {
        return QStringLiteral("TOML");
    }

    return tr("Plain Text");
}

} // namespace loom
