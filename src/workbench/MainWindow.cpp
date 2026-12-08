// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/MainWindow.h"

#include "acp/AcpPanel.h"
#include "core/LanguageDetector.h"
#include "dap/DebugPanel.h"
#include "editor/CodeEditor.h"
#include "editor/EditorAreaContainer.h"
#include "editor/EditorTabBar.h"
#include "keymap/ActionRegistry.h"
#include "lsp/LspManager.h"
#include "mcp/McpHttpServer.h"
#include "mcp/McpServer.h"
#include "notifications/NotificationService.h"
#include "notifications/NotificationsPanel.h"
#include "plugin/PluginManager.h"
#include "plugin/PluginToolWindowWidget.h"
#include "run/RunPanel.h"
#include "search/SearchEverywhereDialog.h"
#include "search/SearchPanel.h"
#include "settings/Settings.h"
#include "terminal/TerminalPanel.h"
#include "update/UpdateChecker.h"
#include "vcs/GitPanel.h"
#include "workbench/BreadcrumbBar.h"
#include "workbench/LayoutManagerDialog.h"
#include "workbench/SettingsDialog.h"
#include "workbench/StripeButton.h"
#include "workbench/Theme.h"
#include "workbench/ToolWindowHeader.h"
#include "workbench/ToolWindowStripe.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHostAddress>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTextCursor>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>

#include <functional>

namespace {

QFrame* makeIsland()
{
    auto* island = new QFrame;
    island->setObjectName(QStringLiteral("Island"));
    return island;
}

} // namespace

namespace loom {

MainWindow::MainWindow(bool sessionEnabled, bool startServices, QWidget* parent)
    : QMainWindow(parent), m_sessionEnabled(sessionEnabled), m_startServices(startServices)
{
    setWindowTitle(tr("Loom"));
    resize(1440, 900);
    setMinimumSize(800, 500);

#ifndef Q_OS_MACOS
    setWindowFlag(Qt::FramelessWindowHint, true);
#endif
    qApp->installEventFilter(this);

    m_projectRoot = QDir::currentPath();
    const Settings& startupSettings = SettingsService::instance().settings();
    if (!startupSettings.lastProject.isEmpty() && QFileInfo(startupSettings.lastProject).isDir()) {
        m_projectRoot = startupSettings.lastProject;
    }
    m_actionRegistry = new ActionRegistry(this);

    m_themeVariant = Theme::fromName(SettingsService::instance().settings().theme);
    m_pluginManager = new PluginManager(this);
    m_pluginManager->setProjectRoot(m_projectRoot);
    Theme::setTokenOverrides(m_pluginManager->activeThemeOverrides());
    Theme::apply(*qApp, m_themeVariant);

    connect(m_pluginManager, &PluginManager::themeOverridesChanged, this,
            [this](const QHash<QString, QColor>& overrides) {
                Theme::setTokenOverrides(overrides);
                Theme::apply(*qApp, m_themeVariant);
                if (m_editorArea) {
                    m_editorArea->refreshSyntaxThemes();
                }
                update();
            });

    createActions();
    createMenus();
    createCentralArea();
    createStatusBar();

    m_lspManager = new LspManager(this);
    m_lspManager->setWorkspaceRoot(m_projectRoot);

    connect(m_editorArea, &EditorAreaContainer::documentOpened, m_lspManager, &LspManager::documentOpened);
    connect(m_editorArea, &EditorAreaContainer::documentChanged, m_lspManager, &LspManager::documentChanged);
    connect(m_editorArea, &EditorAreaContainer::documentSaved, m_lspManager, &LspManager::documentSaved);
    connect(m_editorArea, &EditorAreaContainer::documentClosed, m_lspManager, &LspManager::documentClosed);
    connect(m_lspManager, &LspManager::diagnosticsReady, this, &MainWindow::onDiagnosticsReady);
    connect(m_lspManager, &LspManager::diagnosticsReady, m_editorArea, &EditorAreaContainer::applyDiagnostics);
    connect(m_lspManager, &LspManager::completionReady, this, &MainWindow::onCompletionReady);
    connect(m_lspManager, &LspManager::definitionReady, this, &MainWindow::onDefinitionReady);
    connect(m_lspManager, &LspManager::hoverReady, this, &MainWindow::onHoverReady);
    connect(m_lspManager, &LspManager::documentSymbolsReady, this, &MainWindow::onDocumentSymbolsReady);
    connect(m_lspManager, &LspManager::workspaceSymbolsReady, this, &MainWindow::onWorkspaceSymbolsReady);
    connect(m_lspManager, &LspManager::codeActionsReady, this, &MainWindow::onCodeActionsReady);
    connect(m_lspManager, &LspManager::formattingReady, this, &MainWindow::onFormattingReady);
    connect(m_lspManager, &LspManager::referencesReady, this, &MainWindow::onReferencesReady);
    connect(m_lspManager, &LspManager::renameReady, this, &MainWindow::onRenameReady);
    connect(m_lspManager, &LspManager::statusChanged, this, [this](const QString& path, const QString& status) {
        if (m_editorArea && path == m_editorArea->currentPath() && m_lspLabel) {
            m_lspLabel->setText(status);
        }
    });
    connect(m_lspManager, &LspManager::logMessage, this,
            [this](const QString& message) { statusBar()->showMessage(message, 4000); });

    if (m_terminal) {
        m_terminal->setWorkingDirectory(m_projectRoot);
    }
    if (m_gitPanel) {
        m_gitPanel->setRepositoryRoot(m_projectRoot);
    }
    if (m_runPanel) {
        m_runPanel->setProjectRoot(m_projectRoot);
    }
    if (m_acpPanel) {
        m_acpPanel->setProjectRoot(m_projectRoot);
    }
    if (m_searchPanel) {
        m_searchPanel->setProjectRoot(m_projectRoot);
    }
    if (m_debugPanel) {
        m_debugPanel->setProjectRoot(m_projectRoot);
        connect(m_editorArea, &EditorAreaContainer::breakpointToggled, m_debugPanel, &DebugPanel::setBreakpoint);
    }

    connect(m_editorArea, &EditorAreaContainer::welcomeOpenProjectRequested, this, &MainWindow::openFolderPath);
    connect(m_editorArea, &EditorAreaContainer::welcomeOpenFolderRequested, this, &MainWindow::openFolder);
    connect(m_editorArea, &EditorAreaContainer::welcomeNewFileRequested, this, &MainWindow::newFile);
    connect(m_acpPanel, &AcpPanel::trustRequested, this, [this] { promptForTrust(m_projectRoot); });

    connect(m_pluginManager, &PluginManager::pluginsChanged, this, &MainWindow::refreshPluginContributions);
    connect(m_pluginManager, &PluginManager::commandOutput, this,
            [this](const QString& text) { statusBar()->showMessage(text, 5000); });

    const Settings& settings = SettingsService::instance().settings();
    m_themeVariant = Theme::fromName(settings.theme);
    m_actionRegistry->applyKeymap(settings.keymap, settings.keyOverrides);
    applyEditorSettings();

    updateWindowTitle();
    updateStatusBar();
    updateBreadcrumb();

    QTimer::singleShot(0, this, [this] {
        if (!m_startServices) {
            if (m_editorArea) {
                m_editorArea->showWelcome({});
            }
            return;
        }

        applyProjectTrust();
        setupMcpServer();

        if (m_sessionEnabled) {
            if (m_editorArea) {
                restoreSession();
            }

            const QString lastFile = SettingsService::instance().settings().lastFile;
            if (!lastFile.isEmpty() && QFileInfo::exists(lastFile)) {
                if (!m_editorArea || !m_editorArea->activatePath(lastFile)) {
                    openPath(lastFile);
                }
                return;
            }

            if (m_editorArea && m_editorArea->openPaths().isEmpty()) {
                m_editorArea->showWelcome(SettingsService::instance().settings().recentProjects);
            }
            return;
        }

        if (m_editorArea) {
            m_editorArea->showWelcome(SettingsService::instance().settings().recentProjects);
        }
    });
}

MainWindow::~MainWindow() { qApp->removeEventFilter(this); }

void MainWindow::setupWindowChrome()
{
    if (m_titleBar) {
        m_titleBar->installEventFilter(this);
    }
    updateWindowControls();
}

void MainWindow::updateWindowControls()
{
    if (!m_maximizeButton) {
        return;
    }
    m_maximizeButton->setIcon(
        style()->standardIcon(isMaximized() ? QStyle::SP_TitleBarNormalButton : QStyle::SP_TitleBarMaxButton));
    m_maximizeButton->setToolTip(isMaximized() ? tr("Restore") : tr("Maximize"));
}

Qt::Edges MainWindow::resizeEdgesAt(const QPoint& position) const
{
    constexpr int margin = 6;
    Qt::Edges edges;
    if (position.x() < margin) {
        edges |= Qt::LeftEdge;
    }
    if (position.x() > width() - margin) {
        edges |= Qt::RightEdge;
    }
    if (position.y() < margin) {
        edges |= Qt::TopEdge;
    }
    if (position.y() > height() - margin) {
        edges |= Qt::BottomEdge;
    }
    return edges;
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        updateWindowControls();
    }
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    auto* widget = qobject_cast<QWidget*>(watched);

    if (widget && (widget == this || isAncestorOf(widget)) && event->type() == QEvent::MouseButtonPress &&
        !isMaximized() && !isFullScreen()) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton) {
            const Qt::Edges edges = resizeEdgesAt(mapFromGlobal(mouse->globalPosition().toPoint()));
            if (edges && windowHandle() && windowHandle()->startSystemResize(edges)) {
                return true;
            }
        }
    }

    if (watched == m_titleBar) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton) {
                QWidget* child = m_titleBar->childAt(mouse->position().toPoint());
                bool onControl = false;
                for (QWidget* current = child; current && current != m_titleBar; current = current->parentWidget()) {
                    if (qobject_cast<QAbstractButton*>(current)) {
                        onControl = true;
                        break;
                    }
                }

                if (!onControl) {
                    if (windowHandle() && windowHandle()->startSystemMove()) {
                        return true;
                    }
                    m_draggingWindow = true;
                    m_windowDragOffset = mouse->globalPosition().toPoint() - frameGeometry().topLeft();
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseMove && m_draggingWindow) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->buttons() & Qt::LeftButton) {
                move(mouse->globalPosition().toPoint() - m_windowDragOffset);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_draggingWindow = false;
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            isMaximized() ? showNormal() : showMaximized();
            return true;
        }
    }

    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    if (!m_stripeWidthsApplied) {
        m_stripeWidthsApplied = true;
        QTimer::singleShot(0, this, &MainWindow::applySavedStripeWidths);
    }
}

void MainWindow::applySavedStripeWidths()
{
    const Settings& settings = SettingsService::instance().settings();

    if (m_leftDockSplitter && m_leftDockSplitter->count() == 2) {
        const QList<int> sizes = m_leftDockSplitter->sizes();
        const int total = sizes.at(0) + sizes.at(1);
        const int stripe = qBound(44, settings.leftStripeWidth, 96);
        m_leftDockSplitter->setSizes({stripe, qMax(0, total - stripe)});
    }

    if (m_rightDockSplitter && m_rightDockSplitter->count() == 2) {
        const QList<int> sizes = m_rightDockSplitter->sizes();
        const int total = sizes.at(0) + sizes.at(1);
        const int stripe = qBound(44, settings.rightStripeWidth, 96);
        m_rightDockSplitter->setSizes({qMax(0, total - stripe), stripe});
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (maybeSave()) {
        if (m_sessionEnabled) {
            saveSession();
        }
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

    m_encodingAction = new QAction(tr("File &Encoding..."), this);
    connect(m_encodingAction, &QAction::triggered, this, &MainWindow::changeEncoding);

    m_toggleThemeAction = new QAction(tr("Toggle &Theme"), this);
    connect(m_toggleThemeAction, &QAction::triggered, this, &MainWindow::toggleTheme);

    m_completionAction = new QAction(tr("Code &Completion"), this);
    m_completionAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Space")));
    connect(m_completionAction, &QAction::triggered, this, &MainWindow::triggerCompletion);

    m_definitionAction = new QAction(tr("Go to &Definition"), this);
    m_definitionAction->setShortcuts({QKeySequence(QStringLiteral("Ctrl+B")), QKeySequence(Qt::Key_F12)});
    connect(m_definitionAction, &QAction::triggered, this, &MainWindow::triggerDefinition);

    m_hoverAction = new QAction(tr("&Quick Documentation"), this);
    m_hoverAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
    connect(m_hoverAction, &QAction::triggered, this, &MainWindow::triggerHover);

    m_documentSymbolsAction = new QAction(tr("File &Structure"), this);
    m_documentSymbolsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+F12")));
    connect(m_documentSymbolsAction, &QAction::triggered, this, &MainWindow::triggerDocumentSymbols);

    m_workspaceSymbolsAction = new QAction(tr("Symbols in &Project"), this);
    m_workspaceSymbolsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Shift+N")));
    connect(m_workspaceSymbolsAction, &QAction::triggered, this, &MainWindow::triggerWorkspaceSymbols);

    m_codeActionAction = new QAction(tr("Show Context &Actions"), this);
    m_codeActionAction->setShortcut(QKeySequence(QStringLiteral("Alt+Return")));
    connect(m_codeActionAction, &QAction::triggered, this, &MainWindow::triggerCodeActions);

    m_formatAction = new QAction(tr("Re&format Code"), this);
    m_formatAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    connect(m_formatAction, &QAction::triggered, this, &MainWindow::triggerFormatting);

    m_referencesAction = new QAction(tr("Find &References"), this);
    m_referencesAction->setShortcut(QKeySequence(QStringLiteral("Alt+F7")));
    connect(m_referencesAction, &QAction::triggered, this, &MainWindow::triggerReferences);

    m_renameAction = new QAction(tr("&Rename..."), this);
    m_renameAction->setShortcut(QKeySequence(QStringLiteral("Shift+F6")));
    connect(m_renameAction, &QAction::triggered, this, &MainWindow::triggerRename);

    m_runAction = new QAction(tr("&Run"), this);
    m_runAction->setShortcut(QKeySequence(QStringLiteral("Shift+F10")));
    connect(m_runAction, &QAction::triggered, this, [this] {
        if (m_runPanel) {
            m_runPanel->runSelected();
        }
    });

    m_runFileAction = new QAction(tr("Run Current &File"), this);
    m_runFileAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F10")));
    connect(m_runFileAction, &QAction::triggered, this, [this] {
        if (m_runPanel && m_editorArea) {
            m_runPanel->runFile(m_editorArea->currentPath());
        }
    });

    m_stopAction = new QAction(tr("&Stop"), this);
    m_stopAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+F2")));
    connect(m_stopAction, &QAction::triggered, this, [this] {
        if (m_runPanel) {
            m_runPanel->stop();
        }
    });

    m_toggleBreakpointAction = new QAction(tr("Toggle &Breakpoint"), this);
    m_toggleBreakpointAction->setShortcut(QKeySequence(Qt::Key_F9));
    connect(m_toggleBreakpointAction, &QAction::triggered, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->toggleBreakpoint();
        }
    });

    m_startDebugAction = new QAction(tr("Start &Debugging"), this);
    m_startDebugAction->setShortcut(QKeySequence(QStringLiteral("Shift+F9")));
    connect(m_startDebugAction, &QAction::triggered, this, [this] {
        if (m_debugPanel && m_editorArea) {
            m_debugPanel->startDebugging(m_editorArea->currentPath());
        }
    });

    m_stopDebugAction = new QAction(tr("Stop De&bugging"), this);
    m_stopDebugAction->setShortcut(QKeySequence(QStringLiteral("Shift+F5")));
    connect(m_stopDebugAction, &QAction::triggered, this, [this] {
        if (m_debugPanel) {
            m_debugPanel->stopDebugging();
        }
    });

    m_settingsAction = new QAction(tr("&Settings..."), this);
    m_settingsAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    connect(m_settingsAction, &QAction::triggered, this, &MainWindow::openSettings);

    m_trustAction = new QAction(tr("Project &Trust..."), this);
    connect(m_trustAction, &QAction::triggered, this, [this] { promptForTrust(m_projectRoot); });

    m_splitRightAction = new QAction(tr("Split &Right"), this);
    m_splitRightAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+\\")));
    connect(m_splitRightAction, &QAction::triggered, this, [this] {
        if (m_editorArea) {
            m_editorArea->split(Qt::Horizontal);
        }
    });

    m_splitDownAction = new QAction(tr("Split &Down"), this);
    m_splitDownAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+\\")));
    connect(m_splitDownAction, &QAction::triggered, this, [this] {
        if (m_editorArea) {
            m_editorArea->split(Qt::Vertical);
        }
    });

    m_closeSplitAction = new QAction(tr("&Close Split"), this);
    m_closeSplitAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F4")));
    connect(m_closeSplitAction, &QAction::triggered, this, [this] {
        if (m_editorArea) {
            m_editorArea->closeActiveSplit();
        }
    });

    m_checkUpdatesAction = new QAction(tr("Check for &Updates..."), this);
    connect(m_checkUpdatesAction, &QAction::triggered, this, &MainWindow::checkForUpdates);

    m_gitBlameAction = new QAction(tr("Git &Blame"), this);
    m_gitBlameAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+B")));
    connect(m_gitBlameAction, &QAction::triggered, this, [this] {
        if (!m_gitPanel || !m_editorArea) {
            return;
        }
        const QString path = m_editorArea->currentPath();
        if (path.isEmpty()) {
            return;
        }
        showToolWindow(m_gitPanel);
        m_gitPanel->showBlame(path);
    });

    m_searchEverywhereAction = new QAction(tr("Search &Everywhere"), this);
    m_searchEverywhereAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+A")));
    connect(m_searchEverywhereAction, &QAction::triggered, this, &MainWindow::openSearchEverywhere);

    m_actionRegistry->registerAction(QStringLiteral("file.new"), m_newAction, tr("File"),
                                     {QKeySequence(QKeySequence::New)});
    m_actionRegistry->registerAction(QStringLiteral("file.open"), m_openAction, tr("File"),
                                     {QKeySequence(QKeySequence::Open)});
    m_actionRegistry->registerAction(QStringLiteral("file.openFolder"), m_openFolderAction, tr("File"),
                                     {QKeySequence(QStringLiteral("Ctrl+Shift+O"))});
    m_actionRegistry->registerAction(QStringLiteral("file.save"), m_saveAction, tr("File"),
                                     {QKeySequence(QKeySequence::Save)});
    m_actionRegistry->registerAction(QStringLiteral("file.encoding"), m_encodingAction, tr("File"), {});
    m_actionRegistry->registerAction(QStringLiteral("edit.undo"), m_undoAction, tr("Edit"),
                                     {QKeySequence(QKeySequence::Undo)});
    m_actionRegistry->registerAction(QStringLiteral("edit.redo"), m_redoAction, tr("Edit"),
                                     {QKeySequence(QKeySequence::Redo)});
    m_actionRegistry->registerAction(QStringLiteral("edit.find"), m_findAction, tr("Edit"),
                                     {QKeySequence(QKeySequence::Find)});
    m_actionRegistry->registerAction(QStringLiteral("edit.completion"), m_completionAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+Space"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.definition"), m_definitionAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+B"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.hover"), m_hoverAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+Q"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.documentSymbols"), m_documentSymbolsAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+F12"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.workspaceSymbols"), m_workspaceSymbolsAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+Alt+Shift+N"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.codeAction"), m_codeActionAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Alt+Return"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.format"), m_formatAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+Alt+L"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.references"), m_referencesAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Alt+F7"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.rename"), m_renameAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Shift+F6"))});
    m_actionRegistry->registerAction(QStringLiteral("run.run"), m_runAction, tr("Run"),
                                     {QKeySequence(QStringLiteral("Shift+F10"))});
    m_actionRegistry->registerAction(QStringLiteral("run.runFile"), m_runFileAction, tr("Run"),
                                     {QKeySequence(QStringLiteral("Ctrl+Shift+F10"))});
    m_actionRegistry->registerAction(QStringLiteral("run.stop"), m_stopAction, tr("Run"),
                                     {QKeySequence(QStringLiteral("Ctrl+F2"))});
    m_actionRegistry->registerAction(QStringLiteral("run.breakpoint"), m_toggleBreakpointAction, tr("Run"),
                                     {QKeySequence(QStringLiteral("Ctrl+F8"))});
    m_actionRegistry->registerAction(QStringLiteral("run.debug"), m_startDebugAction, tr("Run"),
                                     {QKeySequence(QStringLiteral("Shift+F9"))});
    m_actionRegistry->registerAction(QStringLiteral("run.stopDebug"), m_stopDebugAction, tr("Run"),
                                     {QKeySequence(QStringLiteral("Shift+F5"))});
    m_actionRegistry->registerAction(QStringLiteral("view.toggleTheme"), m_toggleThemeAction, tr("View"), {});
    m_actionRegistry->registerAction(QStringLiteral("view.settings"), m_settingsAction, tr("View"),
                                     {QKeySequence(QStringLiteral("Ctrl+,"))});
    m_actionRegistry->registerAction(QStringLiteral("file.trust"), m_trustAction, tr("File"), {});
    m_actionRegistry->registerAction(QStringLiteral("view.searchEverywhere"), m_searchEverywhereAction, tr("View"),
                                     {QKeySequence(QStringLiteral("Ctrl+Shift+A"))});
    m_actionRegistry->registerAction(QStringLiteral("view.splitRight"), m_splitRightAction, tr("View"),
                                     {QKeySequence(QStringLiteral("Ctrl+\\"))});
    m_actionRegistry->registerAction(QStringLiteral("view.splitDown"), m_splitDownAction, tr("View"),
                                     {QKeySequence(QStringLiteral("Ctrl+Shift+\\"))});
    m_actionRegistry->registerAction(QStringLiteral("view.closeSplit"), m_closeSplitAction, tr("View"),
                                     {QKeySequence(QStringLiteral("Ctrl+Shift+F4"))});
    m_actionRegistry->registerAction(QStringLiteral("help.checkUpdates"), m_checkUpdatesAction, tr("Help"), {});
    m_actionRegistry->registerAction(QStringLiteral("git.blame"), m_gitBlameAction, tr("View"),
                                     {QKeySequence(QStringLiteral("Ctrl+Alt+B"))});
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
    m_recentProjectsMenu = fileMenu->addMenu(tr("Recent Projects"));
    rebuildRecentProjectsMenu();
    fileMenu->addSeparator();
    fileMenu->addAction(m_saveAction);
    QAction* saveAsAction =
        addAction(fileMenu, tr("Save &As..."), QKeySequence::SaveAs, this, [this] { saveFileAs(); });
    m_actionRegistry->registerAction(QStringLiteral("file.saveAs"), saveAsAction, tr("File"),
                                     {QKeySequence(QKeySequence::SaveAs)});
    fileMenu->addAction(m_encodingAction);
    fileMenu->addSeparator();
    QAction* quitAction = addAction(fileMenu, tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);
    m_actionRegistry->registerAction(QStringLiteral("file.quit"), quitAction, tr("File"),
                                     {QKeySequence(QKeySequence::Quit)});
    fileMenu->insertAction(quitAction, m_trustAction);
    fileMenu->insertSeparator(quitAction);

    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);
    editMenu->addSeparator();
    QAction* cutAction = addAction(editMenu, tr("Cu&t"), QKeySequence::Cut, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->cut();
        }
    });
    m_actionRegistry->registerAction(QStringLiteral("edit.cut"), cutAction, tr("Edit"),
                                     {QKeySequence(QKeySequence::Cut)});
    QAction* copyAction = addAction(editMenu, tr("&Copy"), QKeySequence::Copy, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->copy();
        }
    });
    m_actionRegistry->registerAction(QStringLiteral("edit.copy"), copyAction, tr("Edit"),
                                     {QKeySequence(QKeySequence::Copy)});
    QAction* pasteAction = addAction(editMenu, tr("&Paste"), QKeySequence::Paste, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->paste();
        }
    });
    m_actionRegistry->registerAction(QStringLiteral("edit.paste"), pasteAction, tr("Edit"),
                                     {QKeySequence(QKeySequence::Paste)});
    QAction* selectAllAction = addAction(editMenu, tr("Select &All"), QKeySequence::SelectAll, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->selectAll();
        }
    });
    m_actionRegistry->registerAction(QStringLiteral("edit.selectAll"), selectAllAction, tr("Edit"),
                                     {QKeySequence(QKeySequence::SelectAll)});
    editMenu->addSeparator();
    editMenu->addAction(m_findAction);
    QAction* replaceAction = addAction(editMenu, tr("&Replace..."), QKeySequence::Replace, this, [this] {
        if (CodeEditor* editor = currentEditor()) {
            editor->showReplaceBar();
        }
    });
    m_actionRegistry->registerAction(QStringLiteral("edit.replace"), replaceAction, tr("Edit"),
                                     {QKeySequence(QKeySequence::Replace)});
    editMenu->addSeparator();
    editMenu->addAction(m_completionAction);
    editMenu->addAction(m_definitionAction);
    editMenu->addAction(m_hoverAction);
    editMenu->addAction(m_documentSymbolsAction);
    editMenu->addAction(m_workspaceSymbolsAction);
    editMenu->addAction(m_codeActionAction);
    editMenu->addAction(m_formatAction);
    editMenu->addAction(m_referencesAction);
    editMenu->addAction(m_renameAction);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_searchEverywhereAction);
    viewMenu->addAction(m_toggleThemeAction);
    viewMenu->addAction(m_settingsAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_splitRightAction);
    viewMenu->addAction(m_splitDownAction);
    viewMenu->addAction(m_closeSplitAction);
    viewMenu->addAction(m_gitBlameAction);

    m_layoutsMenu = viewMenu->addMenu(tr("Tool Window Layouts"));
    rebuildLayoutsMenu();

    QMenu* runMenu = menuBar()->addMenu(tr("&Run"));
    runMenu->addAction(m_runAction);
    runMenu->addAction(m_runFileAction);
    runMenu->addAction(m_stopAction);
    runMenu->addSeparator();
    runMenu->addAction(m_toggleBreakpointAction);
    runMenu->addAction(m_startDebugAction);
    runMenu->addAction(m_stopDebugAction);

    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(m_checkUpdatesAction);
    helpMenu->addSeparator();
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
    toolbarIsland->setObjectName(QStringLiteral("mainToolbarIsland"));
    toolbarIsland->setFixedHeight(Theme::metrics().titleBarHeight);
    auto* toolbarLayout = new QHBoxLayout(toolbarIsland);
    toolbarLayout->setContentsMargins(4, 2, 4, 2);
    toolbarLayout->setSpacing(2);

    auto* toolbar = new QToolBar(toolbarIsland);
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolbar->addAction(m_newAction);
    toolbar->addAction(m_openAction);
    toolbar->addAction(m_openFolderAction);
    toolbar->addAction(m_saveAction);
    toolbar->addSeparator();
    toolbar->addAction(m_undoAction);
    toolbar->addAction(m_redoAction);
    toolbar->addSeparator();
    toolbar->addAction(m_findAction);
    toolbar->addSeparator();
    toolbar->addAction(m_runAction);
    toolbarLayout->addWidget(toolbar);

    m_titleLabel = new QLabel(QFileInfo(m_projectRoot).fileName(), toolbarIsland);
    m_titleLabel->setObjectName(QStringLiteral("projectTitle"));
    toolbarLayout->addWidget(m_titleLabel);
    toolbarLayout->addStretch(1);

    auto* themeButton = new QToolButton(toolbarIsland);
    themeButton->setDefaultAction(m_toggleThemeAction);
    toolbarLayout->addWidget(themeButton);

#ifndef Q_OS_MACOS
    auto* windowControls = new QWidget(toolbarIsland);
    auto* controlsLayout = new QHBoxLayout(windowControls);
    controlsLayout->setContentsMargins(6, 0, 0, 0);
    controlsLayout->setSpacing(2);

    m_minimizeButton = new QToolButton(windowControls);
    m_minimizeButton->setObjectName(QStringLiteral("windowMinimize"));
    m_minimizeButton->setIcon(style()->standardIcon(QStyle::SP_TitleBarMinButton));
    m_minimizeButton->setFixedSize(28, 24);
    m_minimizeButton->setAutoRaise(true);
    controlsLayout->addWidget(m_minimizeButton);

    m_maximizeButton = new QToolButton(windowControls);
    m_maximizeButton->setObjectName(QStringLiteral("windowMaximize"));
    m_maximizeButton->setIcon(style()->standardIcon(QStyle::SP_TitleBarMaxButton));
    m_maximizeButton->setFixedSize(28, 24);
    m_maximizeButton->setAutoRaise(true);
    controlsLayout->addWidget(m_maximizeButton);

    m_closeButton = new QToolButton(windowControls);
    m_closeButton->setObjectName(QStringLiteral("windowClose"));
    m_closeButton->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    m_closeButton->setFixedSize(28, 24);
    m_closeButton->setAutoRaise(true);
    controlsLayout->addWidget(m_closeButton);

    toolbarLayout->addWidget(windowControls);

    connect(m_minimizeButton, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(m_maximizeButton, &QToolButton::clicked, this, [this] { isMaximized() ? showNormal() : showMaximized(); });
    connect(m_closeButton, &QToolButton::clicked, this, &QWidget::close);
#endif

    m_titleBar = toolbarIsland;
    setupWindowChrome();

    m_mainSplitter = new QSplitter(Qt::Horizontal, central);
    m_mainSplitter->setObjectName(QStringLiteral("mainSplitter"));
    m_mainSplitter->setChildrenCollapsible(false);
    m_mainSplitter->setHandleWidth(6);

    // Left dock: stripe + project/structure islands.
    auto* left = new QWidget(m_mainSplitter);
    m_leftDock = left;
    auto* leftLayout = new QHBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(6);

    auto* leftStripe = new ToolWindowStripe(QStringLiteral("left"), left);
    auto* leftStripeLayout = leftStripe->buttonLayout();

    m_projectStripeButton = createStripeButton(QStringLiteral("project"), tr("Project"), leftStripe);
    m_projectStripeButton->setObjectName(QStringLiteral("projectStripeButton"));
    m_structureStripeButton = createStripeButton(QStringLiteral("structure"), tr("Structure"), leftStripe);
    m_structureStripeButton->setObjectName(QStringLiteral("structureStripeButton"));
    m_gitStripeButton = createStripeButton(QStringLiteral("git"), tr("Git"), leftStripe);
    m_gitStripeButton->setObjectName(QStringLiteral("gitStripeButton"));
    leftStripeLayout->addWidget(m_projectStripeButton);
    leftStripeLayout->addWidget(m_structureStripeButton);
    leftStripeLayout->addWidget(m_gitStripeButton);
    leftStripeLayout->addStretch(1);

    auto* leftMoreButton = new QToolButton(leftStripe);
    leftMoreButton->setText(QStringLiteral("..."));
    leftMoreButton->setObjectName(QStringLiteral("leftStripeMoreButton"));
    leftMoreButton->setToolTip(tr("More Tool Windows"));
    leftStripeLayout->addWidget(leftMoreButton);

    auto* leftMoreMenu = new QMenu(leftMoreButton);
    leftMoreMenu->setObjectName(QStringLiteral("leftStripeMoreMenu"));
    connect(leftMoreMenu, &QMenu::aboutToShow, this,
            [this, leftMoreMenu] { rebuildStripeMoreMenu(leftMoreMenu, QStringLiteral("left")); });
    connect(leftMoreButton, &QToolButton::clicked, this, [leftMoreMenu, leftMoreButton] {
        leftMoreMenu->exec(leftMoreButton->mapToGlobal(QPoint(0, leftMoreButton->height())));
    });

    m_stripeLayouts.insert(QStringLiteral("left"), leftStripeLayout);
    m_stripeLayouts.insert(QStringLiteral("left-split"), leftStripeLayout);

    auto* leftSplitter = new QSplitter(Qt::Vertical, left);
    leftSplitter->setHandleWidth(6);
    leftSplitter->setChildrenCollapsible(true);

    m_leftTopArea = new QStackedWidget(leftSplitter);
    m_leftTopArea->setObjectName(QStringLiteral("leftToolArea"));

    auto* projectIsland = makeIsland();
    auto* projectLayout = new QVBoxLayout(projectIsland);
    projectLayout->setContentsMargins(0, 0, 0, 0);
    projectLayout->setSpacing(0);
    auto* projectHeader = new ToolWindowHeader(QStringLiteral("project"), tr("Project"), projectIsland);
    projectLayout->addWidget(projectHeader);
    connect(projectHeader, &ToolWindowHeader::hideRequested, this, [this] {
        if (m_leftTopArea) {
            m_leftTopArea->hide();
        }
        updateStripeState();
    });
    connect(projectHeader, &ToolWindowHeader::maximizeRequested, this,
            [this, projectHeader] { toggleMaximizeToolWindow(m_leftTopArea, m_projectPanel, projectHeader); });

    m_projectModel = new QFileSystemModel(this);
    m_projectModel->setRootPath(m_projectRoot);
    m_projectModel->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);

    m_projectTree = new QTreeView(projectIsland);
    m_projectTree->setObjectName(QStringLiteral("projectTree"));
    m_projectTree->setModel(m_projectModel);
    m_projectTree->setRootIndex(m_projectModel->index(m_projectRoot));
    m_projectTree->setHeaderHidden(true);
    m_projectTree->setAnimated(true);
    m_projectTree->setDragEnabled(true);
    m_projectTree->setDragDropMode(QAbstractItemView::DragOnly);
    m_projectTree->setDefaultDropAction(Qt::CopyAction);
    connect(m_projectTree, &QTreeView::clicked, this, &MainWindow::openProjectIndex);
    connect(m_projectTree, &QTreeView::doubleClicked, this, &MainWindow::openProjectIndex);
    connect(m_projectTree, &QTreeView::activated, this, &MainWindow::openProjectIndex);
    for (int column = 1; column < m_projectModel->columnCount(); ++column) {
        m_projectTree->hideColumn(column);
    }
    projectLayout->addWidget(m_projectTree, 1);
    m_leftTopArea->addWidget(projectIsland);
    m_projectPanel = projectIsland;
    m_projectPanel->setObjectName(QStringLiteral("projectPanel"));

    m_leftBottomArea = new QStackedWidget(leftSplitter);
    m_leftBottomArea->setObjectName(QStringLiteral("leftSplitToolArea"));

    auto* structureIsland = makeIsland();
    auto* structureLayout = new QVBoxLayout(structureIsland);
    structureLayout->setContentsMargins(0, 0, 0, 0);
    structureLayout->setSpacing(0);
    auto* structureHeader = new ToolWindowHeader(QStringLiteral("structure"), tr("Structure"), structureIsland);
    structureLayout->addWidget(structureHeader);
    connect(structureHeader, &ToolWindowHeader::hideRequested, this, [this] {
        if (m_leftBottomArea) {
            m_leftBottomArea->hide();
        }
        updateStripeState();
    });
    connect(structureHeader, &ToolWindowHeader::maximizeRequested, this,
            [this, structureHeader] { toggleMaximizeToolWindow(m_leftBottomArea, m_structurePanel, structureHeader); });

    m_structureTree = new QTreeWidget(structureIsland);
    m_structureTree->setColumnCount(2);
    m_structureTree->setHeaderLabels({tr("Symbol"), tr("Kind")});
    m_structureTree->setUniformRowHeights(true);
    connect(m_structureTree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item, int) {
        if (!item) {
            return;
        }
        openLocation(item->data(0, Qt::UserRole).toString(), item->data(0, Qt::UserRole + 1).toInt(),
                     item->data(0, Qt::UserRole + 2).toInt());
    });
    structureLayout->addWidget(m_structureTree, 1);
    m_leftBottomArea->addWidget(structureIsland);
    m_structurePanel = structureIsland;
    m_structurePanel->setObjectName(QStringLiteral("structurePanel"));

    leftSplitter->addWidget(m_leftTopArea);
    leftSplitter->addWidget(m_leftBottomArea);
    leftSplitter->setSizes({400, 300});
    m_leftBottomArea->hide();
    m_leftDockSplitter = new QSplitter(Qt::Horizontal, left);
    m_leftDockSplitter->setObjectName(QStringLiteral("leftDockSplitter"));
    m_leftDockSplitter->setHandleWidth(6);
    m_leftDockSplitter->setChildrenCollapsible(false);
    m_leftDockSplitter->addWidget(leftStripe);
    m_leftDockSplitter->addWidget(leftSplitter);
    m_leftDockSplitter->setStretchFactor(0, 0);
    m_leftDockSplitter->setStretchFactor(1, 1);
    m_leftDockSplitter->setSizes({SettingsService::instance().settings().leftStripeWidth, 320});
    connect(m_leftDockSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        if (m_leftDockSplitter->sizes().isEmpty()) {
            return;
        }
        Settings settings = SettingsService::instance().settings();
        settings.leftStripeWidth = qBound(44, m_leftDockSplitter->sizes().first(), 96);
        SettingsService::instance().setSettings(settings);
        SettingsService::instance().save();
    });
    leftLayout->addWidget(m_leftDockSplitter, 1);
    m_sideAreas.insert(QStringLiteral("left"), m_leftTopArea);
    m_sideAreas.insert(QStringLiteral("left-split"), m_leftBottomArea);
    m_mainSplitter->addWidget(left);

    // Center: editor tabs over a bottom tool window.
    m_centerSplitter = new QSplitter(Qt::Vertical, m_mainSplitter);
    m_centerSplitter->setObjectName(QStringLiteral("centerSplitter"));
    m_centerSplitter->setChildrenCollapsible(false);
    m_centerSplitter->setHandleWidth(6);

    m_breadcrumb = new BreadcrumbBar(m_centerSplitter);
    m_centerSplitter->addWidget(m_breadcrumb);

    m_editorArea = new EditorAreaContainer(m_centerSplitter);
    m_editorArea->setObjectName(QStringLiteral("editorArea"));

    connect(m_editorArea, &EditorAreaContainer::currentDocumentChanged, this, [this] {
        updateWindowTitle();
        updateStatusBar();
        updateBreadcrumb();
    });
    connect(m_editorArea, &EditorAreaContainer::documentModified, this,
            [this](CodeEditor*, bool) { updateWindowTitle(); });
    connect(m_editorArea, &EditorAreaContainer::statusMessage, this,
            [this](const QString& message) { statusBar()->showMessage(message, 3000); });

    m_bottomSplitter = new QSplitter(Qt::Horizontal, m_centerSplitter);
    m_bottomSplitter->setHandleWidth(6);

    m_bottomLeftTabs = new LoomTabWidget(m_bottomSplitter);
    m_toolWindowTabs = new LoomTabWidget(m_bottomSplitter);

    m_problemsTree = new QTreeWidget(m_bottomLeftTabs);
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

    auto* terminal = new TerminalPanel(m_toolWindowTabs);
    m_terminal = terminal;

    m_runPanel = new RunPanel(m_toolWindowTabs);

    m_bottomLeftTabs->addTab(m_problemsTree, tr("Problems"));

    m_referencesList = new QListWidget(m_bottomLeftTabs);
    connect(m_referencesList, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        const QString path = item->data(Qt::UserRole).toString();
        if (!path.isEmpty()) {
            openLocation(path, item->data(Qt::UserRole + 1).toInt(), item->data(Qt::UserRole + 2).toInt());
        }
    });
    m_bottomLeftTabs->addTab(m_referencesList, tr("References"));

    m_searchPanel = new SearchPanel(m_bottomLeftTabs);
    connect(m_searchPanel, &SearchPanel::openRequested, this, &MainWindow::openLocation);
    connect(m_searchPanel, &SearchPanel::applyEditsRequested, this, [this](const WorkspaceEdit& edit) {
        if (m_editorArea) {
            m_editorArea->applyWorkspaceEdit(edit);
        }
    });
    m_bottomLeftTabs->addTab(m_searchPanel, tr("Search"));

    m_toolWindowTabs->addTab(terminal, tr("Terminal"));
    m_toolWindowTabs->addTab(m_runPanel, tr("Run"));

    m_gitPanel = new GitPanel(m_toolWindowTabs);
    connect(m_gitPanel, &GitPanel::openFileRequested, this, &MainWindow::openPath);
    m_toolWindowTabs->addTab(m_gitPanel, tr("Git"));

    m_debugPanel = new DebugPanel(m_toolWindowTabs);
    m_toolWindowTabs->addTab(m_debugPanel, tr("Debug"));

    m_notificationsPanel = new NotificationsPanel(m_bottomLeftTabs);
    m_bottomLeftTabs->addTab(m_notificationsPanel, tr("Notifications"));
    rebuildProblems();

    m_centerSplitter->addWidget(m_editorArea);
    m_bottomSplitter->addWidget(m_bottomLeftTabs);
    m_bottomSplitter->addWidget(m_toolWindowTabs);
    m_bottomSplitter->setSizes({500, 700});
    m_centerSplitter->addWidget(m_bottomSplitter);
    m_centerSplitter->setStretchFactor(0, 0);
    m_centerSplitter->setStretchFactor(1, 4);
    m_centerSplitter->setStretchFactor(2, 1);
    m_mainSplitter->addWidget(m_centerSplitter);

    // Right dock: AI assistant and MCP information.
    auto* right = new QWidget(m_mainSplitter);
    m_rightDock = right;
    auto* rightLayout = new QHBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(6);

    auto* rightSplitter = new QSplitter(Qt::Vertical, right);
    rightSplitter->setHandleWidth(6);
    rightSplitter->setChildrenCollapsible(true);

    m_rightTopArea = new QStackedWidget(rightSplitter);
    m_rightTopArea->setObjectName(QStringLiteral("rightToolArea"));

    auto* assistantIsland = makeIsland();
    auto* assistantLayout = new QVBoxLayout(assistantIsland);
    assistantLayout->setContentsMargins(8, 8, 8, 8);
    assistantLayout->setSpacing(6);
    auto* assistantHeader = new ToolWindowHeader(QStringLiteral("assistant"), tr("AI Assistant"), assistantIsland);
    assistantLayout->addWidget(assistantHeader);
    connect(assistantHeader, &ToolWindowHeader::hideRequested, this, [this] {
        if (m_rightTopArea) {
            m_rightTopArea->hide();
        }
        updateStripeState();
    });
    connect(assistantHeader, &ToolWindowHeader::maximizeRequested, this,
            [this, assistantHeader] { toggleMaximizeToolWindow(m_rightTopArea, m_assistantPanel, assistantHeader); });

    m_acpPanel = new AcpPanel(assistantIsland);
    assistantLayout->addWidget(m_acpPanel, 1);
    m_rightTopArea->addWidget(assistantIsland);
    m_assistantPanel = assistantIsland;
    m_assistantPanel->setObjectName(QStringLiteral("assistantPanel"));

    m_rightBottomArea = new QStackedWidget(rightSplitter);
    m_rightBottomArea->setObjectName(QStringLiteral("rightSplitToolArea"));

    auto* mcpIsland = makeIsland();
    auto* mcpLayout = new QVBoxLayout(mcpIsland);
    mcpLayout->setContentsMargins(8, 8, 8, 8);
    mcpLayout->setSpacing(6);
    auto* mcpHeader = new ToolWindowHeader(QStringLiteral("mcp"), tr("MCP"), mcpIsland);
    mcpLayout->addWidget(mcpHeader);
    connect(mcpHeader, &ToolWindowHeader::hideRequested, this, [this] {
        if (m_rightBottomArea) {
            m_rightBottomArea->hide();
        }
        updateStripeState();
    });
    connect(mcpHeader, &ToolWindowHeader::maximizeRequested, this,
            [this, mcpHeader] { toggleMaximizeToolWindow(m_rightBottomArea, m_mcpPanel, mcpHeader); });

    m_mcpEndpointLabel = new QLabel(tr("MCP server is not running."), mcpIsland);
    m_mcpEndpointLabel->setWordWrap(true);
    mcpLayout->addWidget(m_mcpEndpointLabel);

    auto* mcpHint = new QLabel(tr("Connect agents through the stdio bridge:\nloom --mcp-stdio"), mcpIsland);
    mcpHint->setWordWrap(true);
    mcpLayout->addWidget(mcpHint);

    auto* copyConfigButton = new QToolButton(mcpIsland);
    copyConfigButton->setText(tr("Copy stdio config"));
    connect(copyConfigButton, &QToolButton::clicked, this, [this] {
        const QString config =
            QStringLiteral("{\n  \"mcpServers\": {\n    \"loom\": {\n      \"type\": \"stdio\",\n      "
                           "\"command\": \"%1\",\n      \"args\": [\"--mcp-stdio\"]\n    }\n  }\n}")
                .arg(QCoreApplication::applicationFilePath());
        QGuiApplication::clipboard()->setText(config);
        statusBar()->showMessage(tr("Copied MCP stdio configuration"), 3000);
    });
    mcpLayout->addWidget(copyConfigButton);
    mcpLayout->addStretch(1);
    m_rightBottomArea->addWidget(mcpIsland);
    m_mcpPanel = mcpIsland;
    m_mcpPanel->setObjectName(QStringLiteral("mcpPanel"));

    rightSplitter->addWidget(m_rightTopArea);
    rightSplitter->addWidget(m_rightBottomArea);
    rightSplitter->setSizes({500, 300});
    m_rightBottomArea->hide();
    rightLayout->addWidget(rightSplitter, 1);

    auto* rightStripe = new ToolWindowStripe(QStringLiteral("right"), right);
    auto* rightStripeLayout = rightStripe->buttonLayout();

    m_aiStripeButton = createStripeButton(QStringLiteral("assistant"), tr("AI"), rightStripe);
    m_aiStripeButton->setObjectName(QStringLiteral("aiStripeButton"));
    m_mcpStripeButton = createStripeButton(QStringLiteral("mcp"), tr("MCP"), rightStripe);
    m_mcpStripeButton->setObjectName(QStringLiteral("mcpStripeButton"));
    rightStripeLayout->addWidget(m_aiStripeButton);
    rightStripeLayout->addWidget(m_mcpStripeButton);
    rightStripeLayout->addStretch(1);

    auto* rightMoreButton = new QToolButton(rightStripe);
    rightMoreButton->setText(QStringLiteral("..."));
    rightMoreButton->setObjectName(QStringLiteral("rightStripeMoreButton"));
    rightMoreButton->setToolTip(tr("More Tool Windows"));
    rightStripeLayout->addWidget(rightMoreButton);

    auto* rightMoreMenu = new QMenu(rightMoreButton);
    rightMoreMenu->setObjectName(QStringLiteral("rightStripeMoreMenu"));
    connect(rightMoreMenu, &QMenu::aboutToShow, this,
            [this, rightMoreMenu] { rebuildStripeMoreMenu(rightMoreMenu, QStringLiteral("right")); });
    connect(rightMoreButton, &QToolButton::clicked, this, [rightMoreMenu, rightMoreButton] {
        rightMoreMenu->exec(rightMoreButton->mapToGlobal(QPoint(0, rightMoreButton->height())));
    });

    m_stripeLayouts.insert(QStringLiteral("right"), rightStripeLayout);
    m_stripeLayouts.insert(QStringLiteral("right-split"), rightStripeLayout);
    m_rightDockSplitter = new QSplitter(Qt::Horizontal, right);
    m_rightDockSplitter->setObjectName(QStringLiteral("rightDockSplitter"));
    m_rightDockSplitter->setHandleWidth(6);
    m_rightDockSplitter->setChildrenCollapsible(false);
    m_rightDockSplitter->addWidget(rightSplitter);
    m_rightDockSplitter->addWidget(rightStripe);
    m_rightDockSplitter->setStretchFactor(0, 1);
    m_rightDockSplitter->setStretchFactor(1, 0);
    m_rightDockSplitter->setSizes({320, SettingsService::instance().settings().rightStripeWidth});
    connect(m_rightDockSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        if (m_rightDockSplitter->sizes().isEmpty()) {
            return;
        }
        Settings settings = SettingsService::instance().settings();
        settings.rightStripeWidth = qBound(44, m_rightDockSplitter->sizes().last(), 96);
        SettingsService::instance().setSettings(settings);
        SettingsService::instance().save();
    });
    rightLayout->addWidget(m_rightDockSplitter, 1);
    m_sideAreas.insert(QStringLiteral("right"), m_rightTopArea);
    m_sideAreas.insert(QStringLiteral("right-split"), m_rightBottomArea);
    m_mainSplitter->addWidget(right);

    m_mainSplitter->setSizes({280, 900, 360});
    m_centerSplitter->setSizes({24, 600, 220});

    m_restrictedBanner = new QFrame(central);
    m_restrictedBanner->setObjectName(QStringLiteral("RestrictedBanner"));
    auto* bannerLayout = new QHBoxLayout(m_restrictedBanner);
    bannerLayout->setContentsMargins(8, 4, 8, 4);
    bannerLayout->setSpacing(6);

    m_restrictedLabel = new QLabel(m_restrictedBanner);
    m_restrictedLabel->setObjectName(QStringLiteral("RestrictedText"));
    m_restrictedLabel->setWordWrap(true);
    bannerLayout->addWidget(m_restrictedLabel, 1);

    auto* trustButton = new QToolButton(m_restrictedBanner);
    trustButton->setText(tr("Trust Project"));
    connect(trustButton, &QToolButton::clicked, this, [this] { promptForTrust(m_projectRoot); });
    bannerLayout->addWidget(trustButton);

    m_restrictedBanner->hide();
    root->addWidget(m_restrictedBanner);

    root->addWidget(toolbarIsland);
    root->addWidget(m_mainSplitter, 1);

    setupSideToolWindows();
    connect(leftStripe, &ToolWindowStripe::toolWindowDropped, this,
            [this](const QString& id, const QString& anchor) { moveToolWindow(id, anchor); });
    connect(rightStripe, &ToolWindowStripe::toolWindowDropped, this,
            [this](const QString& id, const QString& anchor) { moveToolWindow(id, anchor); });
    connect(m_gitStripeButton, &QToolButton::clicked, this, [this] { showToolWindow(m_gitPanel); });
    connect(m_toolWindowTabs, &QTabWidget::currentChanged, this, [this](int) { updateStripeState(); });
    connect(m_bottomLeftTabs, &QTabWidget::currentChanged, this, [this](int) { updateStripeState(); });

    setCentralWidget(central);
}

void MainWindow::createStatusBar()
{
    QStatusBar* bar = statusBar();
    bar->setFixedHeight(Theme::metrics().statusBarHeight);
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

    m_trustLabel = new QLabel(bar);
    m_trustLabel->setObjectName(QStringLiteral("StatusItem"));

    bar->addWidget(m_positionLabel);
    bar->addWidget(m_encodingLabel);
    bar->addWidget(m_lineEndingLabel);
    bar->addWidget(m_languageLabel);
    bar->addPermanentWidget(m_lspLabel);
    bar->addPermanentWidget(m_agentLabel);
    bar->addPermanentWidget(m_trustLabel);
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
        return;
    }

    Settings settings = SettingsService::instance().settings();
    settings.lastFile = path;
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
}

void MainWindow::openProjectIndex(const QModelIndex& index)
{
    if (!index.isValid() || !m_projectModel || m_projectModel->isDir(index)) {
        return;
    }
    openPath(m_projectModel->filePath(index));
}

void MainWindow::openFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Open Folder"), m_projectRoot);
    if (dir.isEmpty()) {
        return;
    }
    openFolderPath(dir);
}

void MainWindow::openFolderPath(const QString& dir)
{
    if (m_sessionEnabled) {
        saveSession();
    }

    Settings workspaceSettings = SettingsService::instance().settings();
    workspaceSettings.lastProject = dir;
    workspaceSettings.lastFile.clear();
    SettingsService::instance().setSettings(workspaceSettings);
    SettingsService::instance().save();

    m_projectRoot = dir;
    if (m_titleLabel) {
        m_titleLabel->setText(QFileInfo(dir).fileName());
    }
    updateBreadcrumb();
    m_projectModel->setRootPath(dir);
    m_projectTree->setRootIndex(m_projectModel->index(dir));
    if (m_lspManager) {
        m_lspManager->setWorkspaceRoot(dir);
    }
    if (m_terminal) {
        m_terminal->setWorkingDirectory(dir);
    }
    if (m_gitPanel) {
        m_gitPanel->setRepositoryRoot(dir);
    }
    if (m_runPanel) {
        m_runPanel->setProjectRoot(dir);
    }
    if (m_acpPanel) {
        m_acpPanel->setProjectRoot(dir);
    }
    if (m_debugPanel) {
        m_debugPanel->setProjectRoot(dir);
    }
    if (m_searchPanel) {
        m_searchPanel->setProjectRoot(dir);
    }
    if (m_mcpServer) {
        m_mcpServer->setWorkspaceRoot(dir);
    }
    if (m_pluginManager) {
        m_pluginManager->setProjectRoot(dir);
        Theme::setTokenOverrides(m_pluginManager->activeThemeOverrides());
        Theme::apply(*qApp, m_themeVariant);
        if (m_editorArea) {
            m_editorArea->refreshSyntaxThemes();
        }
    }

    if (!SettingsService::instance().settings().projectTrust.contains(QFileInfo(dir).canonicalFilePath())) {
        promptForTrust(dir);
    }
    applyProjectTrust();
    addRecentProject(dir);

    if (m_sessionEnabled) {
        restoreSession();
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

void MainWindow::changeEncoding()
{
    if (!m_editorArea) {
        return;
    }

    const QStringList encodings{QStringLiteral("UTF-8"),    QStringLiteral("UTF-8 BOM"), QStringLiteral("UTF-16LE"),
                                QStringLiteral("UTF-16BE"), QStringLiteral("UTF-32LE"),  QStringLiteral("UTF-32BE"),
                                QStringLiteral("GB18030")};
    const QString current = m_editorArea->currentEncoding();

    bool ok = false;
    const QString choice = QInputDialog::getItem(this, tr("File Encoding"), tr("Encoding:"), encodings,
                                                 qMax(0, encodings.indexOf(current)), false, &ok);
    if (!ok) {
        return;
    }

    const bool bom = choice == QStringLiteral("UTF-8 BOM") || choice.startsWith(QStringLiteral("UTF-16")) ||
                     choice.startsWith(QStringLiteral("UTF-32"));
    const QString encoding = choice == QStringLiteral("UTF-8 BOM") ? QStringLiteral("UTF-8") : choice;
    m_editorArea->setCurrentEncoding(encoding, bom);
    updateStatusBar();
}

void MainWindow::applyTheme(Theme::Variant variant)
{
    m_themeVariant = variant;
    Theme::apply(*qApp, variant);
    if (m_editorArea) {
        m_editorArea->refreshSyntaxThemes();
    }
    update();
}

void MainWindow::toggleTheme()
{
    switch (m_themeVariant) {
    case Theme::Variant::Dark:
        m_themeVariant = Theme::Variant::Light;
        break;
    case Theme::Variant::Light:
        m_themeVariant = Theme::Variant::HighContrast;
        break;
    case Theme::Variant::HighContrast:
        m_themeVariant = Theme::Variant::Dark;
        break;
    }
    Theme::apply(*qApp, m_themeVariant);
    if (m_editorArea) {
        m_editorArea->refreshSyntaxThemes();
    }
    update();

    Settings settings = SettingsService::instance().settings();
    settings.theme = Theme::name(m_themeVariant);
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
}

void MainWindow::openSettings()
{
    const QString oldLanguage = SettingsService::instance().settings().language;

    SettingsDialog dialog(m_actionRegistry, m_pluginManager, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const Settings& settings = SettingsService::instance().settings();
    m_themeVariant = Theme::fromName(settings.theme);
    Theme::apply(*qApp, m_themeVariant);
    if (m_editorArea) {
        m_editorArea->refreshSyntaxThemes();
    }
    applyEditorSettings();
    updateStatusBar();

    if (settings.language != oldLanguage) {
        QMessageBox::information(this, tr("Language"), tr("Restart Loom to apply the language change."));
    }
}

void MainWindow::checkForUpdates()
{
    const QString url = qEnvironmentVariable("LOOM_UPDATE_URL", SettingsService::instance().settings().updateUrl);
    if (url.isEmpty()) {
        QMessageBox::information(this, tr("Updates"),
                                 tr("No update server is configured. Set a manifest URL in Settings > Updates."));
        return;
    }

    if (!m_updateChecker) {
        m_updateChecker = new UpdateChecker(this);
        connect(m_updateChecker, &UpdateChecker::checked, this,
                [this](bool success, const UpdateInfo& info, const QString& error) {
                    if (m_checkUpdatesAction) {
                        m_checkUpdatesAction->setEnabled(true);
                    }
                    if (!success) {
                        QMessageBox::warning(this, tr("Updates"), error);
                        return;
                    }
                    if (!UpdateChecker::isNewerVersion(QCoreApplication::applicationVersion(), info.version)) {
                        QMessageBox::information(this, tr("Updates"), tr("Loom is up to date."));
                        return;
                    }
                    const QMessageBox::StandardButton answer = QMessageBox::question(
                        this, tr("Update Available"),
                        tr("Loom %1 is available.\n\n%2\n\nOpen the download page?").arg(info.version, info.notes),
                        QMessageBox::Yes | QMessageBox::No);
                    if (answer == QMessageBox::Yes && !info.url.isEmpty()) {
                        QDesktopServices::openUrl(QUrl(info.url));
                    }
                });
    }

    if (m_checkUpdatesAction) {
        m_checkUpdatesAction->setEnabled(false);
    }
    m_updateChecker->check(QUrl(url));
}

void MainWindow::applyEditorSettings()
{
    const Settings& settings = SettingsService::instance().settings();
    if (m_editorArea) {
        m_editorArea->applyEditorSettings(settings.editorFontFamily, settings.editorFontSize, settings.tabSize);
    }
    if (m_terminal) {
        m_terminal->setTerminalFontSize(settings.terminalFontSize);
    }
    if (m_acpPanel) {
        m_acpPanel->setUseWorktreeDefault(settings.agentUseWorktree);
        m_acpPanel->reloadAgents();
    }
}

void MainWindow::openSearchEverywhere()
{
    const QStringList files = m_searchPanel ? m_searchPanel->projectFiles() : QStringList{};
    SearchEverywhereDialog dialog(m_actionRegistry, files, m_projectRoot, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    if (QAction* action = dialog.selectedAction()) {
        action->trigger();
    } else if (!dialog.selectedFile().isEmpty()) {
        openLocation(dialog.selectedFile(), 0, 0);
    }
}

void MainWindow::setupMcpServer()
{
    const Settings& settings = SettingsService::instance().settings();
    if (!settings.mcpEnabled) {
        return;
    }

    m_mcpServer = new McpServer(this);
    m_mcpServer->setWorkspaceRoot(m_projectRoot);
    registerIdeTools();

    m_mcpHttpServer = new McpHttpServer(m_mcpServer, this);

    QString error;
    bool listening = false;
    const int startPort = qBound(1024, settings.mcpPort, 65535);
    for (int port = startPort; port < startPort + 10 && port <= 65535 && !listening; ++port) {
        listening = m_mcpHttpServer->listen(QHostAddress::LocalHost, quint16(port), &error);
    }
    if (!listening) {
        listening = m_mcpHttpServer->listen(QHostAddress::LocalHost, 0, &error);
    }
    if (!listening) {
        qWarning() << "MCP HTTP server failed:" << error;
        return;
    }

    if (!m_mcpHttpServer->publishDiscovery(&error)) {
        qWarning() << "MCP discovery failed:" << error;
    }

    if (m_mcpEndpointLabel) {
        m_mcpEndpointLabel->setText(tr("MCP endpoint: http://127.0.0.1:%1/mcp").arg(m_mcpHttpServer->port()));
    }

    connect(&NotificationService::instance(), &NotificationService::changed, this, [this] {
        if (!m_mcpHttpServer) {
            return;
        }
        const QVector<Notification> history = NotificationService::instance().history();
        if (history.isEmpty()) {
            return;
        }
        const Notification& notification = history.first();
        m_mcpHttpServer->broadcastNotification(
            QJsonObject{{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                        {QStringLiteral("method"), QStringLiteral("notifications/message")},
                        {QStringLiteral("params"), QJsonObject{{QStringLiteral("level"), notification.severity},
                                                               {QStringLiteral("logger"), notification.title},
                                                               {QStringLiteral("data"), notification.message}}}});
    });
}

void MainWindow::registerIdeTools()
{
    if (!m_mcpServer) {
        return;
    }

    const auto property = [](const QString& type, const QString& description) {
        return QJsonObject{{QStringLiteral("type"), type}, {QStringLiteral("description"), description}};
    };
    const auto schema = [](const QJsonObject& properties, QJsonArray required = {}) {
        QJsonObject result{
            {QStringLiteral("type"), QStringLiteral("object")},
            {QStringLiteral("properties"), properties},
        };
        if (!required.isEmpty()) {
            result.insert(QStringLiteral("required"), required);
        }
        return result;
    };

    const auto normalizePath = [this](const QString& path) {
        QString result = path;
        if (QFileInfo(result).isRelative()) {
            result = m_projectRoot + QLatin1Char('/') + result;
        }
        return QDir::cleanPath(QFileInfo(result).absoluteFilePath());
    };

    const auto formatProblems = [](const QVector<Diagnostic>& diagnostics) {
        if (diagnostics.isEmpty()) {
            return QStringLiteral("No problems");
        }
        QStringList lines;
        for (const Diagnostic& diagnostic : diagnostics) {
            lines.append(
                QStringLiteral("%1:%2:%3 %4%5")
                    .arg(diagnostic.startLine + 1)
                    .arg(diagnostic.startColumn + 1)
                    .arg(diagnostic.message)
                    .arg(diagnostic.source.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(diagnostic.source)));
        }
        return lines.join(QLatin1Char('\n'));
    };

    m_mcpServer->registerTool(
        QStringLiteral("get_current_file"), QStringLiteral("Return the active editor path and optionally its text."),
        schema(QJsonObject{{QStringLiteral("includeContent"),
                            property(QStringLiteral("boolean"), QStringLiteral("Include the file text"))}}),
        [this](const QJsonObject& arguments, bool* isError) {
            CodeEditor* editor = currentEditor();
            if (!editor || !m_editorArea) {
                *isError = true;
                return QStringLiteral("No active editor");
            }
            const QString path = m_editorArea->currentPath();
            QString result = path.isEmpty() ? QStringLiteral("Untitled") : path;
            if (arguments.value(QStringLiteral("includeContent")).toBool()) {
                result += QStringLiteral("\n\n") + editor->toPlainText();
            }
            return result;
        });

    m_mcpServer->registerTool(QStringLiteral("get_all_open_file_paths"),
                              QStringLiteral("List every file open in the editor."), schema({}),
                              [this](const QJsonObject&, bool* isError) {
                                  if (!m_editorArea) {
                                      *isError = true;
                                      return QStringLiteral("No editor area");
                                  }
                                  return m_editorArea->openPaths().join(QLatin1Char('\n'));
                              });

    m_mcpServer->registerTool(
        QStringLiteral("open_file_in_editor"),
        QStringLiteral("Open a file in the editor at a 1-based line and column."),
        schema(
            QJsonObject{
                {QStringLiteral("path"), property(QStringLiteral("string"), QStringLiteral("File path"))},
                {QStringLiteral("line"), property(QStringLiteral("integer"), QStringLiteral("1-based line"))},
                {QStringLiteral("column"), property(QStringLiteral("integer"), QStringLiteral("1-based column"))},
            },
            QJsonArray{QStringLiteral("path")}),
        [this, normalizePath](const QJsonObject& arguments, bool* isError) {
            if (!m_editorArea) {
                *isError = true;
                return QStringLiteral("No editor area");
            }
            const QString path = normalizePath(arguments.value(QStringLiteral("path")).toString());
            if (!QFileInfo::exists(path)) {
                *isError = true;
                return QStringLiteral("File not found: %1").arg(path);
            }
            openLocation(path, qMax(0, arguments.value(QStringLiteral("line")).toInt(1) - 1),
                         qMax(0, arguments.value(QStringLiteral("column")).toInt(1) - 1));
            return QStringLiteral("Opened %1").arg(path);
        });

    m_mcpServer->registerTool(
        QStringLiteral("get_file_problems"), QStringLiteral("Return diagnostics for one file."),
        schema(QJsonObject{{QStringLiteral("path"), property(QStringLiteral("string"), QStringLiteral("File path"))}},
               QJsonArray{QStringLiteral("path")}),
        [this, normalizePath, formatProblems](const QJsonObject& arguments, bool*) {
            return formatProblems(
                m_diagnostics.value(normalizePath(arguments.value(QStringLiteral("path")).toString())));
        });

    m_mcpServer->registerTool(QStringLiteral("get_project_problems"),
                              QStringLiteral("Return diagnostics for every file."), schema({}),
                              [this, formatProblems](const QJsonObject&, bool*) {
                                  QStringList all;
                                  for (auto it = m_diagnostics.cbegin(); it != m_diagnostics.cend(); ++it) {
                                      if (it.value().isEmpty()) {
                                          continue;
                                      }
                                      all.append(QStringLiteral("== %1 ==").arg(it.key()));
                                      all.append(formatProblems(it.value()));
                                  }
                                  return all.isEmpty() ? QStringLiteral("No problems") : all.join(QLatin1Char('\n'));
                              });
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

    const QString tab = m_editorArea->currentTabText();
    setWindowTitle(tab.isEmpty() ? tr("Loom") : QStringLiteral("%1 - Loom").arg(tab));
}

void MainWindow::updateStatusBar()
{
    if (!m_positionLabel || !m_editorArea) {
        return;
    }

    CodeEditor* editor = m_editorArea->currentEditor();
    if (!editor) {
        m_positionLabel->clear();
        m_encodingLabel->clear();
        m_lineEndingLabel->clear();
        m_languageLabel->clear();
        m_lspLabel->setText(tr("LSP: off"));
        m_agentLabel->setText(tr("ACP: idle"));
        return;
    }

    const QTextCursor cursor = editor->textCursor();
    const int line = cursor.blockNumber() + 1;
    const int column = cursor.positionInBlock() + 1;

    m_positionLabel->setText(tr("Ln %1, Col %2").arg(line).arg(column));
    m_encodingLabel->setText(m_editorArea->currentEncoding());
    m_lineEndingLabel->setText(m_editorArea->currentLineEnding());
    if (m_editorArea->currentIsLargeFile()) {
        m_languageLabel->setText(tr("Large File (read-only)"));
        m_lspLabel->setText(tr("LSP: off"));
    } else {
        m_languageLabel->setText(languageForPath(m_editorArea->currentPath()));
        m_lspLabel->setText(m_lspManager ? m_lspManager->statusForPath(m_editorArea->currentPath()) : tr("LSP: off"));
    }
    m_agentLabel->setText(tr("ACP: idle"));
}

void MainWindow::updateBreadcrumb()
{
    if (!m_breadcrumb || !m_editorArea) {
        return;
    }

    const QString path = m_editorArea->currentPath();
    if (path.isEmpty()) {
        m_breadcrumb->setSegments({tr("Untitled")});
        return;
    }

    QString relative = QDir(m_projectRoot).relativeFilePath(path);
    if (relative.startsWith(QStringLiteral(".."))) {
        relative = path;
    }

    QStringList segments = relative.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (segments.isEmpty()) {
        segments.append(QFileInfo(path).fileName());
    }
    m_breadcrumb->setSegments(segments);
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

void MainWindow::triggerHover()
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
    m_lspManager->requestHover(path, cursor.blockNumber(), cursor.positionInBlock());
}

void MainWindow::triggerDocumentSymbols()
{
    if (!m_lspManager || !m_editorArea) {
        return;
    }
    const QString path = m_editorArea->currentPath();
    if (!path.isEmpty()) {
        m_lspManager->requestDocumentSymbols(path);
    }
}

void MainWindow::triggerWorkspaceSymbols()
{
    if (!m_lspManager || !m_editorArea) {
        return;
    }
    const QString path = m_editorArea->currentPath();
    if (path.isEmpty()) {
        return;
    }

    bool ok = false;
    const QString query =
        QInputDialog::getText(this, tr("Symbols in Project"), tr("Query:"), QLineEdit::Normal, {}, &ok);
    if (ok) {
        m_lspManager->requestWorkspaceSymbols(path, query);
    }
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

void MainWindow::onHoverReady(const QString& path, const QString& text, int startLine, int startColumn, int endLine,
                              int endColumn)
{
    Q_UNUSED(startLine);
    Q_UNUSED(startColumn);
    Q_UNUSED(endLine);
    Q_UNUSED(endColumn);

    if (!m_editorArea || path != m_editorArea->currentPath()) {
        return;
    }
    if (CodeEditor* editor = currentEditor()) {
        editor->showHover(text);
    }
}

void MainWindow::onDocumentSymbolsReady(const QString& path, const QVector<DocumentSymbol>& symbols)
{
    if (!m_structureTree) {
        return;
    }

    m_structureTree->clear();
    const std::function<void(QTreeWidgetItem*, const QVector<DocumentSymbol>&)> add =
        [&](QTreeWidgetItem* parent, const QVector<DocumentSymbol>& list) {
            for (const DocumentSymbol& symbol : list) {
                auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_structureTree);
                item->setText(0, symbol.name);
                item->setText(1, symbol.kind);
                item->setData(0, Qt::UserRole, path);
                item->setData(0, Qt::UserRole + 1, symbol.line);
                item->setData(0, Qt::UserRole + 2, symbol.column);
                add(item, symbol.children);
            }
        };
    add(nullptr, symbols);
    m_structureTree->expandAll();
    if (m_structurePanel) {
        showToolWindow(m_structurePanel);
    }
}

void MainWindow::onWorkspaceSymbolsReady(const QVector<WorkspaceSymbol>& symbols)
{
    if (!m_referencesList) {
        return;
    }

    m_referencesList->clear();
    for (const WorkspaceSymbol& symbol : symbols) {
        auto* item = new QListWidgetItem(QStringLiteral("%1  %2:%3  %4")
                                             .arg(symbol.name)
                                             .arg(QFileInfo(symbol.location.path).fileName())
                                             .arg(symbol.location.line + 1)
                                             .arg(QDir::toNativeSeparators(symbol.location.path)),
                                         m_referencesList);
        item->setData(Qt::UserRole, symbol.location.path);
        item->setData(Qt::UserRole + 1, symbol.location.line);
        item->setData(Qt::UserRole + 2, symbol.location.column);
    }

    showToolWindow(m_referencesList);
    statusBar()->showMessage(tr("%1 symbols").arg(symbols.size()), 3000);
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

void MainWindow::triggerCodeActions()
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
    m_lspManager->requestCodeActions(path, cursor.blockNumber(), cursor.positionInBlock());
}

void MainWindow::triggerFormatting()
{
    if (!m_lspManager || !m_editorArea) {
        return;
    }

    const QString path = m_editorArea->currentPath();
    if (!path.isEmpty()) {
        m_lspManager->requestFormatting(path);
    }
}

void MainWindow::triggerReferences()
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
    m_lspManager->requestReferences(path, cursor.blockNumber(), cursor.positionInBlock());
}

void MainWindow::triggerRename()
{
    CodeEditor* editor = currentEditor();
    if (!editor || !m_lspManager || !m_editorArea) {
        return;
    }

    const QString path = m_editorArea->currentPath();
    if (path.isEmpty()) {
        return;
    }

    bool ok = false;
    const QString newName = QInputDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal,
                                                  editor->textCursor().selectedText(), &ok);
    if (!ok || newName.isEmpty()) {
        return;
    }

    const QTextCursor cursor = editor->textCursor();
    m_lspManager->requestRename(path, cursor.blockNumber(), cursor.positionInBlock(), newName);
}

void MainWindow::onCodeActionsReady(const QString& path, const QVector<CodeAction>& actions)
{
    if (!m_editorArea || path != m_editorArea->currentPath()) {
        return;
    }

    CodeEditor* editor = currentEditor();
    if (!editor) {
        return;
    }

    if (actions.isEmpty()) {
        statusBar()->showMessage(tr("No context actions"), 2000);
        return;
    }

    QMenu menu(this);
    QVector<QAction*> entries;
    for (const CodeAction& codeAction : actions) {
        QAction* action = menu.addAction(codeAction.title);
        entries.append(action);
    }

    const QPoint position = editor->mapToGlobal(editor->cursorRect().bottomLeft());
    QAction* chosen = menu.exec(position);
    if (!chosen) {
        return;
    }

    const int index = entries.indexOf(chosen);
    if (index < 0) {
        return;
    }

    if (!m_editorArea->applyWorkspaceEdit(actions.at(index).edit)) {
        statusBar()->showMessage(tr("Some edits could not be applied"), 3000);
    }
}

void MainWindow::onFormattingReady(const QString& path, const WorkspaceEdit& edit)
{
    Q_UNUSED(path);

    if (edit.changes.isEmpty()) {
        statusBar()->showMessage(tr("No formatting changes"), 2000);
        return;
    }

    if (!m_editorArea->applyWorkspaceEdit(edit)) {
        statusBar()->showMessage(tr("Some edits could not be applied"), 3000);
    }
}

void MainWindow::onReferencesReady(const QString& path, const QVector<SourceLocation>& locations)
{
    if (!m_referencesList || !m_toolWindowTabs) {
        return;
    }

    m_referencesList->clear();
    for (const SourceLocation& location : locations) {
        auto* item = new QListWidgetItem(QStringLiteral("%1:%2:%3  %4")
                                             .arg(QFileInfo(location.path).fileName())
                                             .arg(location.line + 1)
                                             .arg(location.column + 1)
                                             .arg(QDir::toNativeSeparators(location.path)),
                                         m_referencesList);
        item->setData(Qt::UserRole, location.path);
        item->setData(Qt::UserRole + 1, location.line);
        item->setData(Qt::UserRole + 2, location.column);
    }

    showToolWindow(m_referencesList);

    if (locations.isEmpty()) {
        statusBar()->showMessage(tr("No references found for %1").arg(QFileInfo(path).fileName()), 3000);
    } else {
        statusBar()->showMessage(tr("%1 references").arg(locations.size()), 3000);
    }
}

void MainWindow::onRenameReady(const QString& path, const WorkspaceEdit& edit)
{
    Q_UNUSED(path);

    if (edit.changes.isEmpty()) {
        statusBar()->showMessage(tr("Rename produced no changes"), 3000);
        return;
    }

    const QMessageBox::StandardButton answer =
        QMessageBox::question(this, tr("Rename"), tr("Apply rename across %1 file(s)?").arg(edit.changes.size()),
                              QMessageBox::Yes | QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    if (!m_editorArea->applyWorkspaceEdit(edit)) {
        statusBar()->showMessage(tr("Some edits could not be applied"), 3000);
    }
}

void MainWindow::applyProjectTrust()
{
    const QString canonical = QFileInfo(m_projectRoot).canonicalFilePath();
    const QString state = SettingsService::instance().settings().projectTrust.value(canonical);
    m_restrictedMode = state != QStringLiteral("trusted");

    if (m_restrictedBanner) {
        m_restrictedBanner->setVisible(m_restrictedMode);
    }
    if (m_restrictedLabel) {
        m_restrictedLabel->setText(
            tr("Restricted Mode: %1 is not trusted. Agents, terminal, run and plugin commands are disabled.")
                .arg(canonical));
    }
    if (m_trustLabel) {
        m_trustLabel->setText(m_restrictedMode ? tr("Restricted") : tr("Trusted"));
    }

    if (m_acpPanel) {
        if (m_restrictedMode) {
            m_acpPanel->stop();
        }
        m_acpPanel->setRestricted(m_restrictedMode);
    }
    if (m_terminal) {
        m_terminal->setEnabled(!m_restrictedMode);
        if (m_restrictedMode) {
            m_terminal->stopShell();
        } else {
            m_terminal->startShell();
        }
    }
    for (QAction* action : {m_runAction, m_runFileAction, m_startDebugAction, m_stopAction, m_stopDebugAction}) {
        if (action) {
            action->setEnabled(!m_restrictedMode);
        }
    }

    refreshPluginContributions();
}

void MainWindow::promptForTrust(const QString& path)
{
    const QString canonical = QFileInfo(path).canonicalFilePath();

    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("Trust Project"));
    box.setText(tr("Do you trust the contents of this project?"));
    box.setInformativeText(tr("%1\n\nTrusting enables AI agents, terminal commands, build scripts and plugin code. "
                              "Restricted mode only allows browsing and editing.")
                               .arg(canonical));

    QAbstractButton* trustButton = box.addButton(tr("Trust Project"), QMessageBox::AcceptRole);
    QAbstractButton* restrictedButton = box.addButton(tr("Restricted Mode"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();

    Settings settings = SettingsService::instance().settings();
    if (box.clickedButton() == trustButton) {
        settings.projectTrust[canonical] = QStringLiteral("trusted");
    } else if (box.clickedButton() == restrictedButton) {
        settings.projectTrust[canonical] = QStringLiteral("restricted");
    } else {
        return;
    }

    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
    applyProjectTrust();
}

bool MainWindow::restoreSession()
{
    if (!m_editorArea) {
        return false;
    }

    const QString root = QFileInfo(m_projectRoot).canonicalFilePath();
    const ProjectSession session = SettingsService::instance().settings().projectSessions.value(root);

    int opened = 0;
    for (const QString& path : session.openFiles) {
        if (opened >= 40) {
            break;
        }
        if (QFileInfo::exists(path) && m_editorArea->openFile(path)) {
            ++opened;
        }
    }

    if (!session.activeFile.isEmpty()) {
        m_editorArea->activatePath(session.activeFile);
    }
    return opened > 0;
}

void MainWindow::saveSession()
{
    if (!m_editorArea) {
        return;
    }

    Settings settings = SettingsService::instance().settings();
    ProjectSession session;
    session.openFiles = m_editorArea->openPaths();
    session.activeFile = m_editorArea->currentPath();
    settings.projectSessions.insert(QFileInfo(m_projectRoot).canonicalFilePath(), session);
    settings.lastProject = m_projectRoot;
    settings.lastFile = session.activeFile;
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
}

void MainWindow::addRecentProject(const QString& path)
{
    Settings settings = SettingsService::instance().settings();
    settings.recentProjects.removeAll(path);
    settings.recentProjects.prepend(path);
    while (settings.recentProjects.size() > 20) {
        settings.recentProjects.removeLast();
    }
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
    rebuildRecentProjectsMenu();
}

void MainWindow::rebuildRecentProjectsMenu()
{
    if (!m_recentProjectsMenu) {
        return;
    }

    m_recentProjectsMenu->clear();
    const QStringList recent = SettingsService::instance().settings().recentProjects;
    if (recent.isEmpty()) {
        QAction* empty = m_recentProjectsMenu->addAction(tr("No recent projects"));
        empty->setEnabled(false);
        return;
    }

    for (const QString& path : recent) {
        QAction* action = m_recentProjectsMenu->addAction(QDir::toNativeSeparators(path));
        connect(action, &QAction::triggered, this, [this, path] { openFolderPath(path); });
    }
}

QToolButton* MainWindow::createStripeButton(const QString& id, const QString& text, QWidget* parent)
{
    auto* button = new StripeButton(id, parent);
    button->setText(text);
    button->setToolTip(text);
    button->setCheckable(true);
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    button->setFixedHeight(44);
    return button;
}

void MainWindow::setupSideToolWindows()
{
    m_sideToolWindows = {
        {QStringLiteral("project"), tr("Project"), m_projectPanel, m_projectStripeButton, m_leftTopArea,
         QStringLiteral("left")},
        {QStringLiteral("structure"), tr("Structure"), m_structurePanel, m_structureStripeButton, m_leftBottomArea,
         QStringLiteral("left-split")},
        {QStringLiteral("assistant"), tr("AI Assistant"), m_assistantPanel, m_aiStripeButton, m_rightTopArea,
         QStringLiteral("right")},
        {QStringLiteral("mcp"), tr("MCP"), m_mcpPanel, m_mcpStripeButton, m_rightBottomArea,
         QStringLiteral("right-split")},
    };

    for (SideToolWindowEntry& entry : m_sideToolWindows) {
        connect(entry.button, &QToolButton::clicked, this, [this, id = entry.id] { toggleToolWindow(id); });

        auto* menu = new QMenu(entry.button);
        for (const QString& anchor : {QStringLiteral("left"), QStringLiteral("left-split"),
                                      QStringLiteral("right-split"), QStringLiteral("right")}) {
            QAction* action = menu->addAction(anchorLabel(anchor));
            action->setObjectName(QStringLiteral("move_") + entry.id + QLatin1Char('_') + anchor);
            connect(action, &QAction::triggered, this, [this, id = entry.id, anchor] { moveToolWindow(id, anchor); });
        }
        menu->addSeparator();
        QAction* hideAction = menu->addAction(tr("Hide"));
        connect(hideAction, &QAction::triggered, this, [this, id = entry.id] {
            if (SideToolWindowEntry* item = sideEntry(id)) {
                item->area->hide();
                updateStripeState();
            }
        });
        QAction* maximizeAction = menu->addAction(tr("Maximize"));
        connect(maximizeAction, &QAction::triggered, this, [this, id = entry.id] {
            if (SideToolWindowEntry* item = sideEntry(id)) {
                auto* header = item->panel->findChild<ToolWindowHeader*>();
                toggleMaximizeToolWindow(item->area, item->panel, header);
            }
        });
        QAction* floatAction = menu->addAction(tr("Float"));
        floatAction->setObjectName(QStringLiteral("float_") + entry.id);
        connect(floatAction, &QAction::triggered, this, [this, id = entry.id] { floatToolWindow(id); });

        entry.button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(entry.button, &QWidget::customContextMenuRequested, this,
                [menu, button = entry.button](const QPoint& position) { menu->exec(button->mapToGlobal(position)); });
    }

    applySavedToolWindowLayout();
    updateStripeState();
}

void MainWindow::toggleToolWindow(const QString& id)
{
    SideToolWindowEntry* entry = sideEntry(id);
    if (!entry) {
        return;
    }

    if (entry->floating) {
        entry->floating->raise();
        entry->floating->activateWindow();
        return;
    }

    if (!entry->area->isHidden() && entry->area->currentWidget() == entry->panel) {
        entry->area->hide();
    } else {
        entry->area->setCurrentWidget(entry->panel);
        entry->area->show();
    }
    updateStripeState();
}

void MainWindow::moveToolWindow(const QString& id, const QString& anchor)
{
    SideToolWindowEntry* entry = sideEntry(id);
    if (!entry) {
        return;
    }
    if (entry->floating) {
        if (entry->anchor == anchor) {
            return;
        }
        dockToolWindow(id);
        entry = sideEntry(id);
    }
    if (!entry || entry->anchor == anchor) {
        return;
    }

    QStackedWidget* target = m_sideAreas.value(anchor);
    if (!target) {
        return;
    }

    QStackedWidget* previousArea = entry->area;
    previousArea->removeWidget(entry->panel);
    target->addWidget(entry->panel);
    entry->area = target;

    QVBoxLayout* previousLayout = m_stripeLayouts.value(entry->anchor);
    QVBoxLayout* targetLayout = m_stripeLayouts.value(anchor);
    if (previousLayout) {
        previousLayout->removeWidget(entry->button);
    }
    if (targetLayout) {
        targetLayout->insertWidget(0, entry->button);
    }

    entry->anchor = anchor;
    if (previousArea->count() == 0) {
        previousArea->hide();
    }
    target->setCurrentWidget(entry->panel);
    target->show();

    updateStripeState();
    if (!m_restoringToolWindowLayout) {
        saveToolWindowLayout();
    }
}

void MainWindow::floatToolWindow(const QString& id)
{
    SideToolWindowEntry* entry = sideEntry(id);
    if (!entry) {
        return;
    }
    if (entry->floating) {
        entry->floating->raise();
        entry->floating->activateWindow();
        return;
    }

    auto* dialog = new QDialog(this);
    dialog->setObjectName(QStringLiteral("floating_") + id);
    dialog->setWindowTitle(entry->title);
    dialog->resize(480, 640);

    auto* layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    entry->area->removeWidget(entry->panel);
    layout->addWidget(entry->panel);
    entry->floating = dialog;
    if (entry->area->count() == 0) {
        entry->area->hide();
    }

    connect(dialog, &QDialog::finished, this, [this, id] { dockToolWindow(id); });
    dialog->show();
    dialog->raise();
    updateStripeState();
}

void MainWindow::dockToolWindow(const QString& id)
{
    SideToolWindowEntry* entry = sideEntry(id);
    if (!entry || !entry->floating) {
        return;
    }

    QDialog* dialog = entry->floating;
    entry->floating = nullptr;

    if (dialog->layout()) {
        dialog->layout()->removeWidget(entry->panel);
    }
    entry->area->addWidget(entry->panel);
    entry->area->setCurrentWidget(entry->panel);
    entry->area->show();
    dialog->deleteLater();
    updateStripeState();
}

void MainWindow::saveToolWindowLayout()
{
    Settings settings = SettingsService::instance().settings();

    for (const SideToolWindowEntry& entry : m_sideToolWindows) {
        settings.toolWindowAnchors.insert(entry.id, entry.anchor);
    }

    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
}

void MainWindow::saveToolWindowLayoutAs(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }

    Settings settings = SettingsService::instance().settings();
    QHash<QString, QString> anchors;
    for (const SideToolWindowEntry& entry : m_sideToolWindows) {
        anchors.insert(entry.id, entry.anchor);
    }
    settings.toolWindowLayouts.insert(trimmed, anchors);
    settings.activeToolWindowLayout = trimmed;
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
    rebuildLayoutsMenu();
}

void MainWindow::restoreToolWindowLayout(const QString& name)
{
    Settings settings = SettingsService::instance().settings();
    if (!settings.toolWindowLayouts.contains(name)) {
        return;
    }

    const QHash<QString, QString> anchors = settings.toolWindowLayouts.value(name);
    m_restoringToolWindowLayout = true;
    const QVector<SideToolWindowEntry> entries = m_sideToolWindows;
    for (const SideToolWindowEntry& entry : entries) {
        const QString target = anchors.value(entry.id);
        if (!target.isEmpty() && target != entry.anchor) {
            moveToolWindow(entry.id, target);
        }
    }
    m_restoringToolWindowLayout = false;

    settings.activeToolWindowLayout = name;
    SettingsService::instance().setSettings(settings);
    saveToolWindowLayout();
    rebuildLayoutsMenu();
}

void MainWindow::renameToolWindowLayout(const QString& from, const QString& to)
{
    const QString trimmed = to.trimmed();
    if (from.isEmpty() || trimmed.isEmpty() ||
        (from != trimmed && SettingsService::instance().settings().toolWindowLayouts.contains(trimmed))) {
        return;
    }

    Settings settings = SettingsService::instance().settings();
    if (!settings.toolWindowLayouts.contains(from)) {
        return;
    }

    const QHash<QString, QString> layout = settings.toolWindowLayouts.take(from);
    settings.toolWindowLayouts.insert(trimmed, layout);
    if (settings.activeToolWindowLayout == from) {
        settings.activeToolWindowLayout = trimmed;
    }
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
    rebuildLayoutsMenu();
}

void MainWindow::deleteToolWindowLayout(const QString& name)
{
    Settings settings = SettingsService::instance().settings();
    settings.toolWindowLayouts.remove(name);
    if (settings.activeToolWindowLayout == name) {
        settings.activeToolWindowLayout.clear();
    }
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
    rebuildLayoutsMenu();
}

void MainWindow::rebuildLayoutsMenu()
{
    if (!m_layoutsMenu) {
        return;
    }

    m_layoutsMenu->clear();
    const Settings settings = SettingsService::instance().settings();

    QAction* saveAction = m_layoutsMenu->addAction(tr("Save Current Layout As..."));
    connect(saveAction, &QAction::triggered, this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Save Layout"), tr("Layout name:"), QLineEdit::Normal,
                                                   SettingsService::instance().settings().activeToolWindowLayout, &ok);
        if (ok) {
            saveToolWindowLayoutAs(name);
        }
    });

    m_layoutsMenu->addSeparator();

    QStringList names = settings.toolWindowLayouts.keys();
    names.sort();
    for (const QString& name : names) {
        QAction* action = m_layoutsMenu->addAction(name);
        action->setCheckable(true);
        action->setChecked(name == settings.activeToolWindowLayout);
        action->setObjectName(QStringLiteral("layout_") + name);
        connect(action, &QAction::triggered, this, [this, name] { restoreToolWindowLayout(name); });
    }

    if (names.isEmpty()) {
        QAction* empty = m_layoutsMenu->addAction(tr("No saved layouts"));
        empty->setEnabled(false);
    }

    m_layoutsMenu->addSeparator();

    QAction* manageAction = m_layoutsMenu->addAction(tr("Manage Layouts..."));
    connect(manageAction, &QAction::triggered, this, &MainWindow::openLayoutManager);

    QAction* renameAction = m_layoutsMenu->addAction(tr("Rename Active Layout..."));
    renameAction->setEnabled(!settings.activeToolWindowLayout.isEmpty());
    connect(renameAction, &QAction::triggered, this, [this] {
        const QString current = SettingsService::instance().settings().activeToolWindowLayout;
        bool ok = false;
        const QString name =
            QInputDialog::getText(this, tr("Rename Layout"), tr("New name:"), QLineEdit::Normal, current, &ok);
        if (ok) {
            renameToolWindowLayout(current, name);
        }
    });

    QAction* deleteAction = m_layoutsMenu->addAction(tr("Delete Active Layout"));
    deleteAction->setEnabled(!settings.activeToolWindowLayout.isEmpty());
    connect(deleteAction, &QAction::triggered, this,
            [this] { deleteToolWindowLayout(SettingsService::instance().settings().activeToolWindowLayout); });

    QAction* defaultAction = m_layoutsMenu->addAction(tr("Restore Default Layout"));
    connect(defaultAction, &QAction::triggered, this, [this] {
        m_restoringToolWindowLayout = true;
        const QHash<QString, QString> defaults{
            {QStringLiteral("project"), QStringLiteral("left")},
            {QStringLiteral("structure"), QStringLiteral("left-split")},
            {QStringLiteral("assistant"), QStringLiteral("right")},
            {QStringLiteral("mcp"), QStringLiteral("right-split")},
        };
        const QVector<SideToolWindowEntry> entries = m_sideToolWindows;
        for (const SideToolWindowEntry& entry : entries) {
            const QString target = defaults.value(entry.id);
            if (!target.isEmpty() && target != entry.anchor) {
                moveToolWindow(entry.id, target);
            }
        }
        m_restoringToolWindowLayout = false;

        Settings updated = SettingsService::instance().settings();
        updated.activeToolWindowLayout.clear();
        SettingsService::instance().setSettings(updated);
        saveToolWindowLayout();
        rebuildLayoutsMenu();
    });
}

void MainWindow::openLayoutManager()
{
    LayoutManagerDialog dialog(SettingsService::instance().settings().toolWindowLayouts.keys(),
                               SettingsService::instance().settings().activeToolWindowLayout, this);

    const auto refresh = [this, &dialog] {
        const Settings& settings = SettingsService::instance().settings();
        dialog.setLayouts(settings.toolWindowLayouts.keys(), settings.activeToolWindowLayout);
    };

    connect(&dialog, &LayoutManagerDialog::saveRequested, this, [this, refresh](const QString& name) {
        saveToolWindowLayoutAs(name);
        refresh();
    });
    connect(&dialog, &LayoutManagerDialog::restoreRequested, this, [this, refresh](const QString& name) {
        restoreToolWindowLayout(name);
        refresh();
    });
    connect(&dialog, &LayoutManagerDialog::renameRequested, this,
            [this, refresh](const QString& from, const QString& to) {
                renameToolWindowLayout(from, to);
                refresh();
            });
    connect(&dialog, &LayoutManagerDialog::deleteRequested, this, [this, refresh](const QString& name) {
        deleteToolWindowLayout(name);
        refresh();
    });

    dialog.exec();
}

void MainWindow::rebuildStripeMoreMenu(QMenu* menu, const QString& side)
{
    if (!menu) {
        return;
    }

    menu->clear();
    const QString primaryAnchor = side == QStringLiteral("left") ? QStringLiteral("left") : QStringLiteral("right");

    for (const SideToolWindowEntry& entry : m_sideToolWindows) {
        QAction* action = menu->addAction(entry.title);
        action->setCheckable(true);
        action->setChecked(!entry.area->isHidden() && entry.area->currentWidget() == entry.panel);
        connect(action, &QAction::triggered, this, [this, id = entry.id, primaryAnchor] {
            SideToolWindowEntry* item = sideEntry(id);
            if (!item) {
                return;
            }
            if (!item->anchor.startsWith(primaryAnchor)) {
                moveToolWindow(id, primaryAnchor);
            }
            toggleToolWindow(id);
        });
    }
}

void MainWindow::applySavedToolWindowLayout()
{
    m_restoringToolWindowLayout = true;
    const QHash<QString, QString> anchors = SettingsService::instance().settings().toolWindowAnchors;
    const QVector<SideToolWindowEntry> entries = m_sideToolWindows;
    for (const SideToolWindowEntry& entry : entries) {
        const QString target = anchors.value(entry.id);
        if (!target.isEmpty() && target != entry.anchor) {
            moveToolWindow(entry.id, target);
        }
    }
    m_restoringToolWindowLayout = false;
}

QString MainWindow::anchorLabel(const QString& anchor) const
{
    if (anchor == QStringLiteral("left")) {
        return tr("Left Top");
    }
    if (anchor == QStringLiteral("left-split")) {
        return tr("Left Bottom");
    }
    if (anchor == QStringLiteral("right-split")) {
        return tr("Right Bottom");
    }
    if (anchor == QStringLiteral("right")) {
        return tr("Right Top");
    }
    return anchor;
}

MainWindow::SideToolWindowEntry* MainWindow::sideEntry(const QString& id)
{
    for (SideToolWindowEntry& entry : m_sideToolWindows) {
        if (entry.id == id) {
            return &entry;
        }
    }
    return nullptr;
}

void MainWindow::showToolWindow(QWidget* page)
{
    if (!page) {
        return;
    }

    for (const SideToolWindowEntry& entry : m_sideToolWindows) {
        if (entry.panel == page && entry.floating) {
            entry.floating->raise();
            entry.floating->activateWindow();
            return;
        }
    }

    for (QTabWidget* tabs : {m_bottomLeftTabs, m_toolWindowTabs}) {
        if (!tabs) {
            continue;
        }
        const int index = tabs->indexOf(page);
        if (index >= 0) {
            tabs->setCurrentIndex(index);
            tabs->show();
            updateStripeState();
            return;
        }
    }

    for (QStackedWidget* area : {m_leftTopArea, m_leftBottomArea, m_rightTopArea, m_rightBottomArea}) {
        if (!area) {
            continue;
        }
        const int index = area->indexOf(page);
        if (index >= 0) {
            area->setCurrentWidget(page);
            area->show();
            updateStripeState();
            return;
        }
    }
}

void MainWindow::updateStripeState()
{
    for (const SideToolWindowEntry& entry : m_sideToolWindows) {
        if (entry.button) {
            entry.button->setChecked(entry.floating ||
                                     (!entry.area->isHidden() && entry.area->currentWidget() == entry.panel));
        }
    }

    if (m_gitStripeButton) {
        m_gitStripeButton->setChecked(m_toolWindowTabs && m_toolWindowTabs->currentWidget() == m_gitPanel);
    }
}

void MainWindow::toggleMaximizeToolWindow(QStackedWidget* area, QWidget* panel, ToolWindowHeader* header)
{
    if (!area || !panel || !header || !m_mainSplitter || !m_centerSplitter) {
        return;
    }

    if (m_maximizedArea == area && m_maximizedPanel == panel) {
        restoreMaximizedToolWindow();
        return;
    }
    if (m_maximizedArea) {
        restoreMaximizedToolWindow();
    }

    m_savedMainSizes = m_mainSplitter->sizes();
    m_savedCenterSizes = m_centerSplitter->sizes();
    m_savedCenterHidden = m_centerSplitter->isHidden();
    m_savedBottomHidden = m_bottomSplitter && m_bottomSplitter->isHidden();
    m_savedAreaVisibility.clear();
    for (QStackedWidget* candidate : {m_leftTopArea, m_leftBottomArea, m_rightTopArea, m_rightBottomArea}) {
        if (candidate) {
            m_savedAreaVisibility.append({candidate, !candidate->isHidden()});
        }
    }

    m_maximizedArea = area;
    m_maximizedPanel = panel;
    m_maximizedHeader = header;
    header->setMaximized(true);

    for (const auto& saved : m_savedAreaVisibility) {
        saved.first->setVisible(saved.first == area);
    }
    area->setCurrentWidget(panel);
    area->show();

    m_centerSplitter->hide();

    const bool onLeft = area == m_leftTopArea || area == m_leftBottomArea;
    if (onLeft) {
        if (m_rightDock) {
            m_rightDock->hide();
        }
        if (m_leftDock) {
            m_leftDock->show();
        }
        m_mainSplitter->setSizes({1000, 0, 0});
    } else {
        if (m_leftDock) {
            m_leftDock->hide();
        }
        if (m_rightDock) {
            m_rightDock->show();
        }
        m_mainSplitter->setSizes({0, 0, 1000});
    }
}

void MainWindow::restoreMaximizedToolWindow()
{
    if (!m_maximizedArea) {
        return;
    }

    if (m_maximizedHeader) {
        m_maximizedHeader->setMaximized(false);
    }

    for (const auto& saved : m_savedAreaVisibility) {
        saved.first->setVisible(saved.second);
    }
    m_savedAreaVisibility.clear();

    if (m_centerSplitter) {
        m_centerSplitter->setVisible(!m_savedCenterHidden);
    }
    if (m_bottomSplitter) {
        m_bottomSplitter->setVisible(!m_savedBottomHidden);
    }
    if (m_leftDock) {
        m_leftDock->show();
    }
    if (m_rightDock) {
        m_rightDock->show();
    }

    if (m_mainSplitter && !m_savedMainSizes.isEmpty()) {
        m_mainSplitter->setSizes(m_savedMainSizes);
    }
    if (m_centerSplitter && !m_savedCenterSizes.isEmpty()) {
        m_centerSplitter->setSizes(m_savedCenterSizes);
    }

    m_maximizedArea = nullptr;
    m_maximizedPanel = nullptr;
    m_maximizedHeader = nullptr;
    m_savedMainSizes.clear();
    m_savedCenterSizes.clear();
}

void MainWindow::refreshPluginContributions()
{
    if (!m_pluginsMenu) {
        m_pluginsMenu = menuBar()->addMenu(tr("&Plugins"));
    }
    m_pluginsMenu->clear();

    bool anyCommands = false;
    for (const PluginInfo& plugin : m_pluginManager->plugins()) {
        if (!plugin.enabled) {
            continue;
        }
        for (const PluginCommand& command : plugin.commands) {
            QAction* action = m_pluginsMenu->addAction(command.title.isEmpty() ? command.id : command.title);
            connect(action, &QAction::triggered, this, [this, id = command.id] {
                m_pluginManager->executeCommand(id, [this](bool success, const QString& text) {
                    if (!success) {
                        NotificationService::instance().notify(QStringLiteral("error"), tr("Plugin"), text);
                    }
                    statusBar()->showMessage(success ? text : tr("Plugin error: %1").arg(text), 6000);
                });
            });
            action->setEnabled(!m_restrictedMode);
            anyCommands = true;
        }
    }

    if (!anyCommands) {
        QAction* empty = m_pluginsMenu->addAction(tr("No plugin commands"));
        empty->setEnabled(false);
    }

    m_pluginsMenu->addSeparator();
    QAction* manage = m_pluginsMenu->addAction(tr("Manage Plugins..."));
    connect(manage, &QAction::triggered, this, &MainWindow::openSettings);

    const auto applyIcon = [this](const QString& name, QAction* action, QStyle::StandardPixmap fallback) {
        QIcon icon = m_pluginManager->icon(name);
        if (icon.isNull()) {
            icon = style()->standardIcon(fallback);
        }
        action->setIcon(icon);
    };

    applyIcon(QStringLiteral("new"), m_newAction, QStyle::SP_FileIcon);
    applyIcon(QStringLiteral("open"), m_openAction, QStyle::SP_DialogOpenButton);
    applyIcon(QStringLiteral("save"), m_saveAction, QStyle::SP_DialogSaveButton);
    applyIcon(QStringLiteral("find"), m_findAction, QStyle::SP_FileDialogContentsView);
    applyIcon(QStringLiteral("run"), m_runAction, QStyle::SP_MediaPlay);
    applyIcon(QStringLiteral("debug"), m_startDebugAction, QStyle::SP_ComputerIcon);
    applyIcon(QStringLiteral("settings"), m_settingsAction, QStyle::SP_FileDialogDetailedView);

    if (m_toolWindowTabs) {
        const auto widgets = m_pluginToolWidgets;
        for (QWidget* widget : widgets) {
            const int index = m_toolWindowTabs->indexOf(widget);
            if (index >= 0) {
                m_toolWindowTabs->removeTab(index);
            }
            widget->deleteLater();
        }
        m_pluginToolWidgets.clear();

        for (const PluginInfo& plugin : m_pluginManager->plugins()) {
            if (!plugin.enabled) {
                continue;
            }
            for (const PluginToolWindow& toolWindow : plugin.toolWindows) {
                auto* widget = new PluginToolWindowWidget(m_pluginManager, toolWindow.commandId, m_toolWindowTabs);
                m_toolWindowTabs->addTab(widget, toolWindow.title.isEmpty() ? toolWindow.id : toolWindow.title);
                m_pluginToolWidgets.append(widget);
            }
        }
    }

    if (m_editorArea) {
        m_editorArea->refreshLanguageModes();
    }
    updateStatusBar();
}

} // namespace loom
