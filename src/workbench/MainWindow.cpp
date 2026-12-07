// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/MainWindow.h"

#include "core/LanguageDetector.h"
#include "editor/CodeEditor.h"
#include "editor/EditorArea.h"
#include "lsp/LspManager.h"
#include "workbench/Theme.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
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
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QTreeWidgetItem>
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

    m_lspManager = new LspManager(this);
    m_lspManager->setWorkspaceRoot(m_projectRoot);

    connect(m_editorArea, &EditorArea::documentOpened, m_lspManager, &LspManager::documentOpened);
    connect(m_editorArea, &EditorArea::documentChanged, m_lspManager, &LspManager::documentChanged);
    connect(m_editorArea, &EditorArea::documentSaved, m_lspManager, &LspManager::documentSaved);
    connect(m_editorArea, &EditorArea::documentClosed, m_lspManager, &LspManager::documentClosed);
    connect(m_lspManager, &LspManager::diagnosticsReady, this, &MainWindow::onDiagnosticsReady);
    connect(m_lspManager, &LspManager::diagnosticsReady, m_editorArea, &EditorArea::applyDiagnostics);
    connect(m_lspManager, &LspManager::completionReady, this, &MainWindow::onCompletionReady);
    connect(m_lspManager, &LspManager::definitionReady, this, &MainWindow::onDefinitionReady);
    connect(m_lspManager, &LspManager::statusChanged, this, [this](const QString& path, const QString& status) {
        if (m_editorArea && path == m_editorArea->currentPath() && m_lspLabel) {
            m_lspLabel->setText(status);
        }
    });
    connect(m_lspManager, &LspManager::logMessage, this,
            [this](const QString& message) { statusBar()->showMessage(message, 4000); });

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
        if (CodeEditor* editor = currentEditor()) {
            editor->undo();
        }
    });

    m_redoAction = new QAction(tr("&Redo"), this);
    m_redoAction->setShortcut(QKeySequence::Redo);
    connect(m_redoAction, &QAction::triggered, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->redo();
        }
    });

    m_findAction = new QAction(tr("&Find..."), this);
    m_findAction->setShortcut(QKeySequence::Find);
    connect(m_findAction, &QAction::triggered, this, &MainWindow::findText);

    m_toggleThemeAction = new QAction(tr("Toggle &Theme"), this);
    connect(m_toggleThemeAction, &QAction::triggered, this, &MainWindow::toggleTheme);

    m_completionAction = new QAction(tr("Code &Completion"), this);
    m_completionAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Space")));
    connect(m_completionAction, &QAction::triggered, this, &MainWindow::triggerCompletion);

    m_definitionAction = new QAction(tr("Go to &Definition"), this);
    m_definitionAction->setShortcuts({QKeySequence(QStringLiteral("Ctrl+B")), QKeySequence(Qt::Key_F12)});
    connect(m_definitionAction, &QAction::triggered, this, &MainWindow::triggerDefinition);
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
        if (CodeEditor* editor = currentEditor()) {
            editor->cut();
        }
    });
    addAction(editMenu, tr("&Copy"), QKeySequence::Copy, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->copy();
        }
    });
    addAction(editMenu, tr("&Paste"), QKeySequence::Paste, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->paste();
        }
    });
    addAction(editMenu, tr("Select &All"), QKeySequence::SelectAll, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->selectAll();
        }
    });
    editMenu->addSeparator();
    editMenu->addAction(m_findAction);
    addAction(editMenu, tr("&Replace..."), QKeySequence::Replace, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->showReplaceBar();
        }
    });
    editMenu->addSeparator();
    editMenu->addAction(m_completionAction);
    editMenu->addAction(m_definitionAction);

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

    m_editorArea = new EditorArea(centerSplitter);
    m_editorArea->newDocument();

    connect(m_editorArea, &EditorArea::currentDocumentChanged, this, [this] {
        updateWindowTitle();
        updateStatusBar();
    });
    connect(m_editorArea, &EditorArea::documentModified, this, [this](CodeEditor*, bool) { updateWindowTitle(); });
    connect(m_editorArea, &EditorArea::statusMessage, this,
            [this](const QString& message) { statusBar()->showMessage(message, 3000); });

    m_toolWindowTabs = new QTabWidget(centerSplitter);
    m_toolWindowTabs->setDocumentMode(true);

    m_problemsTree = new QTreeWidget(m_toolWindowTabs);
    m_problemsTree->setColumnCount(2);
    m_problemsTree->setHeaderLabels({tr("Problem"), tr("Location")});
    m_problemsTree->setRootIsDecorated(true);
    m_problemsTree->setUniformRowHeights(true);
    m_problemsTree->header()->setStretchLastSection(false);
    m_problemsTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_problemsTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    connect(m_problemsTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        const QString path = item->data(0, Qt::UserRole).toString();
        if (!path.isEmpty()) {
            openLocation(path, item->data(0, Qt::UserRole + 1).toInt(), item->data(0, Qt::UserRole + 2).toInt());
        }
    });

    auto* terminal = new QPlainTextEdit(m_toolWindowTabs);
    terminal->setReadOnly(true);
    terminal->setPlainText(tr("Terminal arrives in M0.2."));

    auto* runOutput = new QPlainTextEdit(m_toolWindowTabs);
    runOutput->setReadOnly(true);
    runOutput->setPlainText(tr("Run output will appear here."));

    m_toolWindowTabs->addTab(m_problemsTree, tr("Problems"));
    m_toolWindowTabs->addTab(terminal, tr("Terminal"));
    m_toolWindowTabs->addTab(runOutput, tr("Run"));
    rebuildProblems();

    centerSplitter->addWidget(m_editorArea);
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
    if (!m_editorArea) {
        return;
    }

    m_editorArea->newDocument();
    updateWindowTitle();
    updateStatusBar();
}

void MainWindow::openFile()
{
    if (!m_editorArea) {
        return;
    }

    const QString path = QFileDialog::getOpenFileName(this, tr("Open File"), m_projectRoot, tr("All Files (*)"));
    if (path.isEmpty()) {
        return;
    }

    openPath(path);
}

void MainWindow::openPath(const QString& path)
{
    if (!m_editorArea) {
        return;
    }

    QString error;
    if (!m_editorArea->openFile(path, &error) && !error.isEmpty()) {
        statusBar()->showMessage(error, 5000);
    }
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
    if (m_lspManager) {
        m_lspManager->setWorkspaceRoot(dir);
    }
    updateWindowTitle();
}

bool MainWindow::saveFile() { return m_editorArea && m_editorArea->saveCurrent(); }

bool MainWindow::saveFileAs() { return m_editorArea && m_editorArea->saveCurrentAs(); }

bool MainWindow::maybeSave() { return m_editorArea ? m_editorArea->maybeSaveAll() : true; }

void MainWindow::findText()
{
    if (CodeEditor* editor = currentEditor()) {
        editor->showFindBar();
    }
}

void MainWindow::toggleTheme()
{
    m_themeVariant = m_themeVariant == Theme::Variant::Dark ? Theme::Variant::Light : Theme::Variant::Dark;
    Theme::apply(*qApp, m_themeVariant);
    if (m_editorArea) {
        m_editorArea->refreshSyntaxThemes();
    }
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
    if (!m_editorArea) {
        setWindowTitle(tr("Loom"));
        return;
    }

    const QString tab = m_editorArea->tabText(m_editorArea->currentIndex());
    setWindowTitle(tab.isEmpty() ? tr("Loom") : QStringLiteral("%1 - Loom").arg(tab));
}

void MainWindow::updateStatusBar()
{
    if (!m_positionLabel || !m_editorArea) {
        return;
    }

    CodeEditor* editor = m_editorArea->currentEditor();
    if (!editor) {
        return;
    }

    const QTextCursor cursor = editor->textCursor();
    const int line = cursor.blockNumber() + 1;
    const int column = cursor.positionInBlock() + 1;

    m_positionLabel->setText(tr("Ln %1, Col %2").arg(line).arg(column));
    m_encodingLabel->setText(tr("UTF-8"));
    m_lineEndingLabel->setText(m_editorArea->currentLineEnding());
    m_languageLabel->setText(languageForPath(m_editorArea->currentPath()));
    m_lspLabel->setText(m_lspManager ? m_lspManager->statusForPath(m_editorArea->currentPath()) : tr("LSP: off"));
    m_agentLabel->setText(tr("ACP: idle"));
}

CodeEditor* MainWindow::currentEditor() const { return m_editorArea ? m_editorArea->currentEditor() : nullptr; }

QString MainWindow::languageForPath(const QString& path) const { return languageNameForPath(path); }

void MainWindow::triggerCompletion()
{
    CodeEditor* editor = currentEditor();
    if (!editor || !m_lspManager || !m_editorArea) {
        return;
    }

    const QString path = m_editorArea->currentPath();
    if (path.isEmpty()) {
        return;
    }

    const QTextCursor cursor = editor->textCursor();
    m_lspManager->requestCompletion(path, cursor.blockNumber(), cursor.positionInBlock());
}

void MainWindow::triggerDefinition()
{
    CodeEditor* editor = currentEditor();
    if (!editor || !m_lspManager || !m_editorArea) {
        return;
    }

    const QString path = m_editorArea->currentPath();
    if (path.isEmpty()) {
        return;
    }

    const QTextCursor cursor = editor->textCursor();
    m_lspManager->requestDefinition(path, cursor.blockNumber(), cursor.positionInBlock());
}

void MainWindow::onDiagnosticsReady(const QString& path, const QVector<Diagnostic>& diagnostics)
{
    if (diagnostics.isEmpty()) {
        m_diagnostics.remove(path);
    } else {
        m_diagnostics.insert(path, diagnostics);
    }
    rebuildProblems();
}

void MainWindow::onCompletionReady(const QString& path, const QVector<CompletionItem>& items)
{
    if (!m_editorArea || path != m_editorArea->currentPath()) {
        return;
    }
    if (CodeEditor* editor = currentEditor()) {
        editor->showCompletion(items);
    }
}

void MainWindow::onDefinitionReady(const QString& path, int line, int character)
{
    openLocation(path, line, character);
}

void MainWindow::openLocation(const QString& path, int line, int character)
{
    if (!m_editorArea || path.isEmpty()) {
        return;
    }

    if (CodeEditor* editor = m_editorArea->openFile(path)) {
        editor->jumpTo(line, character);
    }
}

void MainWindow::rebuildProblems()
{
    if (!m_problemsTree) {
        return;
    }

    m_problemsTree->clear();

    int total = 0;
    for (auto it = m_diagnostics.cbegin(); it != m_diagnostics.cend(); ++it) {
        if (it.value().isEmpty()) {
            continue;
        }

        auto* fileItem = new QTreeWidgetItem(m_problemsTree);
        fileItem->setText(0, QStringLiteral("%1 (%2)").arg(QFileInfo(it.key()).fileName()).arg(it.value().size()));
        fileItem->setText(1, QFileInfo(it.key()).absolutePath());
        fileItem->setToolTip(0, it.key());

        for (const Diagnostic& diagnostic : it.value()) {
            QString severity;
            QColor color;
            switch (diagnostic.severity) {
            case DiagnosticSeverity::Error:
                severity = tr("Error");
                color = QColor(QStringLiteral("#f14c4c"));
                break;
            case DiagnosticSeverity::Warning:
                severity = tr("Warning");
                color = QColor(QStringLiteral("#cca700"));
                break;
            case DiagnosticSeverity::Information:
                severity = tr("Info");
                color = QColor(QStringLiteral("#3794ff"));
                break;
            case DiagnosticSeverity::Hint:
                severity = tr("Hint");
                color = QColor(QStringLiteral("#8c8f95"));
                break;
            }

            auto* item = new QTreeWidgetItem(fileItem);
            item->setText(0, QStringLiteral("%1: %2").arg(severity, diagnostic.message));
            item->setText(1, QStringLiteral("%1:%2").arg(diagnostic.startLine + 1).arg(diagnostic.startColumn + 1));
            item->setForeground(0, color);
            item->setData(0, Qt::UserRole, it.key());
            item->setData(0, Qt::UserRole + 1, diagnostic.startLine);
            item->setData(0, Qt::UserRole + 2, diagnostic.startColumn);
            ++total;
        }

        fileItem->setExpanded(true);
    }

    if (total == 0) {
        auto* empty = new QTreeWidgetItem(m_problemsTree);
        empty->setText(0, tr("No problems detected."));
        empty->setFlags(Qt::NoItemFlags);
    }
}

} // namespace loom
