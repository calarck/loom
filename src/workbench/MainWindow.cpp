// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/MainWindow.h"

#include "acp/AcpPanel.h"
#include "core/LanguageDetector.h"
#include "core/NodeRuntime.h"
#include "dap/DebugPanel.h"
#include "editor/CodeEditor.h"
#include "editor/EditorAreaContainer.h"
#include "editor/EditorTabBar.h"
#include "java/JavaService.h"
#include "keymap/ActionRegistry.h"
#include "lsp/LanguageServerInstaller.h"
#include "lsp/LspManager.h"
#include "mcp/McpHttpServer.h"
#include "mcp/McpServer.h"
#include "mcp/McpService.h"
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
#include "vcs/DiffViewer.h"
#include "vcs/GitBranchWidget.h"
#include "vcs/GitCloneDialog.h"
#include "vcs/GitCredentialDialog.h"
#include "vcs/GitCredentials.h"
#include "vcs/GitPanel.h"
#include "vcs/GitService.h"
#include "workbench/BreadcrumbBar.h"
#include "workbench/CompactItemDelegate.h"
#include "workbench/IconRegistry.h"
#include "workbench/LayoutManagerDialog.h"
#include "workbench/Motion.h"
#include "workbench/ProjectFileSystemModel.h"
#include "workbench/PythonInterpreterDialog.h"
#include "workbench/RecentProjectsMenu.h"
#include "workbench/SettingsDialog.h"
#include "workbench/StripeButton.h"
#include "workbench/Theme.h"
#include "workbench/ToolWindowHeader.h"
#include "workbench/ToolWindowStripe.h"
#include "workbench/ToolWindowTabWidget.h"
#include "workbench/components/Ui.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QCursor>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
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
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPolygonF>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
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
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <QWindow>

#include <functional>

namespace {

constexpr int kBottomToolWindowMinHeight = 96;
constexpr int kRightStripeWidth = 32;
constexpr int kLeftStripeMinWidth = 40;
constexpr int kLeftStripeMaxWidth = 96;
constexpr int kCollapsedLeftStripeWidth = 28;
constexpr int kCollapsedLeftDockWidth = kCollapsedLeftStripeWidth + 1;

int bottomToolWindowDefaultHeight(int availableHeight) { return qMax(kBottomToolWindowMinHeight, availableHeight / 5); }

QFrame* makeIsland()
{
    auto* island = new QFrame;
    island->setObjectName(QStringLiteral("Island"));
    return island;
}

// Sessions are stored per project, but a file opened from another project can
// still end up in one (for example through File > Open). Restoring such an
// entry would silently carry the other project's documents into this one.
bool pathBelongsToProject(const QString& path, const QString& root)
{
    if (root.isEmpty()) {
        return true;
    }

    const QString canonicalRoot = QFileInfo(root).canonicalFilePath();
    const QString base = canonicalRoot.isEmpty() ? QDir::cleanPath(root) : canonicalRoot;
    const QString canonicalPath = QFileInfo(path).canonicalFilePath();
    const QString target = canonicalPath.isEmpty() ? QDir::cleanPath(path) : canonicalPath;
    return target == base || target.startsWith(base + QLatin1Char('/'));
}

// Languages that actually occur in the project, so the LSP menu does not
// offer Node servers for a Python-only project (or vice versa).
QSet<QString> projectLspLanguages(const QString& root)
{
    QSet<QString> languages;
    if (root.isEmpty() || !QFileInfo(root).isDir()) {
        return languages;
    }

    const QSet<QString> ignoredDirectories{
        QStringLiteral(".git"),  QStringLiteral(".hg"),    QStringLiteral(".svn"),   QStringLiteral("node_modules"),
        QStringLiteral(".venv"), QStringLiteral("venv"),   QStringLiteral("env"),    QStringLiteral("build"),
        QStringLiteral("dist"),  QStringLiteral("out"),    QStringLiteral("target"), QStringLiteral("__pycache__"),
        QStringLiteral(".idea"), QStringLiteral(".cache"), QStringLiteral(".tox"),   QStringLiteral("site-packages"),
    };

    QStringList pending{root};
    int scanned = 0;
    while (!pending.isEmpty() && scanned < 4000) {
        const QString directory = pending.takeFirst();
        const QFileInfoList entries =
            QDir(directory).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
        for (const QFileInfo& entry : entries) {
            if (++scanned > 4000) {
                break;
            }
            if (entry.isDir()) {
                if (!ignoredDirectories.contains(entry.fileName())) {
                    pending.append(entry.absoluteFilePath());
                }
                continue;
            }

            const QString languageId = loom::lspLanguageIdForPath(entry.absoluteFilePath());
            if (!languageId.isEmpty()) {
                languages.insert(languageId);
            }
        }
    }
    return languages;
}

bool copyPathRecursively(const QString& source, const QString& target, QString* error)
{
    const QFileInfo info(source);
    if (info.isDir()) {
        if (!QDir().mkpath(target)) {
            *error = QStringLiteral("Could not create %1").arg(target);
            return false;
        }
        const QFileInfoList entries =
            QDir(source).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden);
        for (const QFileInfo& entry : entries) {
            if (!copyPathRecursively(entry.absoluteFilePath(), target + QLatin1Char('/') + entry.fileName(), error)) {
                return false;
            }
        }
        return true;
    }

    if (!QFile::copy(source, target)) {
        *error = QStringLiteral("Could not copy %1 to %2").arg(source, target);
        return false;
    }
    QFile::setPermissions(target, info.permissions());
    return true;
}

QString uniqueDestination(const QString& directory, const QString& name)
{
    QString candidate = directory + QLatin1Char('/') + name;
    if (!QFileInfo::exists(candidate)) {
        return candidate;
    }

    const QFileInfo info(name);
    const QString suffix = info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix();
    const QString base = info.completeBaseName();
    for (int copy = 1;; ++copy) {
        candidate = QStringLiteral("%1/%2 (%3)%4").arg(directory, base).arg(copy).arg(suffix);
        if (!QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
}

QList<QUrl> clipboardFileUrls()
{
    QList<QUrl> urls;
    const QMimeData* mime = QApplication::clipboard()->mimeData();
    if (!mime) {
        return urls;
    }
    for (const QUrl& url : mime->urls()) {
        if (url.isLocalFile()) {
            urls.append(url);
        }
    }
    return urls;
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
    applyTheme(m_themeVariant);

    connect(m_pluginManager, &PluginManager::themeOverridesChanged, this,
            [this](const QHash<QString, QColor>&) { applyTheme(m_themeVariant); });

    createActions();
    createMenus();
    createCentralArea();
    createStatusBar();

    m_lspManager = new LspManager(this);
    m_lspManager->setWorkspaceRoot(m_projectRoot);

    m_javaService = new java::JavaService(this);
    connect(m_javaService, &java::JavaService::statusChanged, this,
            [this](const QString& status) { statusBar()->showMessage(status, 4000); });
    connect(m_javaService, &java::JavaService::decompiled, this,
            [this](const QString& path, bool success, const QString& message) {
                if (!success && !message.isEmpty()) {
                    statusBar()->showMessage(message, 4000);
                }
                openReadOnlyJavaSource(path, -1, 0, m_pendingJavaJumps.take(path));
            });
    connect(m_javaService, &java::JavaService::referencesFound, this,
            [this](const QString& path, const QVector<java::Location>& locations) {
                QVector<SourceLocation> converted;
                converted.reserve(locations.size());
                for (const java::Location& location : locations) {
                    converted.append(SourceLocation{location.path, location.line, location.column});
                }
                onReferencesReady(path, converted);
            });
    connect(m_javaService, &java::JavaService::navigationTargetsReady, this,
            [this](const QString&, const QVector<java::Location>& locations) {
                if (locations.isEmpty()) {
                    statusBar()->showMessage(tr("No Java definition or references found"), 3000);
                    return;
                }
                if (locations.size() == 1) {
                    openJavaLocation(locations.first());
                    return;
                }
                showLocationPicker(locations);
            });
    m_javaService->setProjectRoot(m_projectRoot);

    connect(m_editorArea, &EditorAreaContainer::documentOpened, m_lspManager, &LspManager::documentOpened);
    connect(m_editorArea, &EditorAreaContainer::documentChanged, m_lspManager, &LspManager::documentChanged);
    connect(m_editorArea, &EditorAreaContainer::documentSaved, m_lspManager, &LspManager::documentSaved);
    // Keep the Git change list current after saves without a manual refresh.
    connect(m_editorArea, &EditorAreaContainer::documentSaved, this, [this](const QString&, const QString&) {
        if (m_gitPanel) {
            m_gitPanel->scheduleStatusRefresh();
        }
    });
    // Editor gutter markers compare each open editor against its HEAD blob.
    connect(m_editorArea, &EditorAreaContainer::gitGutterRequested, this, [this](const QString& path) {
        if (m_gitPanel) {
            m_gitPanel->requestGutterBase(path);
        }
    });
    if (m_gitPanel) {
        connect(m_gitPanel, &GitPanel::gutterBaseReady, m_editorArea, &EditorAreaContainer::applyGitGutterBase);
        connect(m_gitPanel, &GitPanel::statusUpdated, m_editorArea, &EditorAreaContainer::refreshGitGutters);
    }
    connect(m_editorArea, &EditorAreaContainer::documentClosed, m_lspManager, &LspManager::documentClosed);
    connect(m_editorArea, &EditorAreaContainer::definitionRequested, this,
            [this](const QString&) { triggerNavigationChoice(); });
    connect(m_editorArea, &EditorAreaContainer::referencesRequested, this,
            [this](const QString&) { triggerReferences(); });
    connect(m_lspManager, &LspManager::diagnosticsReady, this, &MainWindow::onDiagnosticsReady);
    connect(m_lspManager, &LspManager::diagnosticsReady, m_editorArea, &EditorAreaContainer::applyDiagnostics);
    connect(m_lspManager, &LspManager::completionReady, this, &MainWindow::onCompletionReady);
    connect(m_lspManager, &LspManager::definitionReady, this, &MainWindow::onDefinitionReady);
    connect(m_lspManager, &LspManager::implementationReady, this, &MainWindow::onImplementationReady);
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
            updateLspLabelAffordance(path);
        }
    });
    connect(m_lspManager, &LspManager::languageServerMissing, this,
            [this](const QString&, const QString& languageId, const QStringList& candidates) {
                if (m_notifiedMissingLsp.contains(languageId)) {
                    return;
                }
                m_notifiedMissingLsp.insert(languageId);
                QPointer<MainWindow> self(this);
                NotificationService::instance().notify(
                    QStringLiteral("warning"), tr("Language server not found"),
                    tr("No %1 server was found for %2. Install it or set a path in Settings → Languages.")
                        .arg(candidates.value(0), languageId),
                    tr("Configure"), [self] {
                        if (self) {
                            self->openSettings(SettingsDialog::LanguagesCategory);
                        }
                    });
            });
    connect(m_lspManager, &LspManager::logMessage, this,
            [this](const QString& message) { statusBar()->showMessage(message, 4000); });

    if (m_terminal) {
        m_terminal->setWorkingDirectory(m_projectRoot);
    }
    if (m_gitPanel) {
        m_gitPanel->setProjectRoot(m_projectRoot);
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

    connect(m_editorArea, &EditorAreaContainer::welcomeOpenProjectRequested, this, &MainWindow::openProjectWithChoice);
    connect(m_editorArea, &EditorAreaContainer::welcomeRemoveRecentProjectRequested, this,
            &MainWindow::removeRecentProject);
    connect(m_editorArea, &EditorAreaContainer::welcomeOpenFolderRequested, this, &MainWindow::openFolder);
    connect(m_editorArea, &EditorAreaContainer::welcomeNewFileRequested, this, &MainWindow::newFile);
    connect(m_editorArea, &EditorAreaContainer::currentDocumentChanged, this, [this] {
        if (m_runPanel && m_editorArea) {
            m_runPanel->setCurrentFile(m_editorArea->currentPath());
        }
    });
    connect(m_editorArea, &EditorAreaContainer::runFileRequested, this, [this](const QString& path) {
        if (m_runPanel) {
            showToolWindow(m_runPanel);
            m_runPanel->runFile(path);
        }
    });
    connect(m_editorArea, &EditorAreaContainer::debugFileRequested, this, [this](const QString& path) {
        if (m_debugPanel) {
            showToolWindow(m_debugPanel);
            m_debugPanel->startDebugging(path);
        }
    });
    connect(m_editorArea, &EditorAreaContainer::addSelectionToContextRequested, this,
            [this](const QString& path, const QString& text, int startLine, int endLine) {
                if (m_acpPanel) {
                    showToolWindow(m_acpPanel);
                    m_acpPanel->addContextSnippet(path, text, startLine, endLine);
                }
            });
    connect(m_acpPanel, &AcpPanel::trustRequested, this, [this] { promptForTrust(m_projectRoot); });
    connect(m_acpPanel, &AcpPanel::openFileRequested, this, [this](const QString& path, int line, int column) {
        openLocation(path, qMax(0, line - 1), qMax(0, column - 1));
    });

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
            const bool hasProject = !SettingsService::instance().settings().lastProject.isEmpty();
            if (!lastFile.isEmpty() && QFileInfo::exists(lastFile) &&
                (!hasProject || pathBelongsToProject(lastFile, m_projectRoot))) {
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
    if (watched == m_lspLabel && event->type() == QEvent::MouseButtonRelease) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton) {
            showLspMenu();
            return true;
        }
    }

    if (watched == m_pythonLabel && event->type() == QEvent::MouseButtonRelease) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton) {
            selectPythonInterpreter();
            return true;
        }
    }

    if (watched == m_nodeLabel && event->type() == QEvent::MouseButtonRelease) {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton) {
            showNodeMenu();
            return true;
        }
    }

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
                    if (qobject_cast<QAbstractButton*>(current) || qobject_cast<QMenuBar*>(current)) {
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
        const int stripe = qBound(40, settings.leftStripeWidth, 96);
        m_leftDockSplitter->setSizes({stripe, qMax(0, total - stripe)});
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!maybeSave()) {
        event->ignore();
        return;
    }

    const bool runActive = m_runPanel && m_runPanel->isRunning();
    const bool terminalActive = m_terminal && m_terminal->hasRunningProcess();
    if (runActive || terminalActive) {
        QMessageBox box(this);
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(tr("Exit Loom"));
        box.setText(tr("A program is still running."));
        box.setInformativeText(tr("Exiting will stop it and the processes it started."));
        QPushButton* exitButton = box.addButton(tr("Exit and Stop"), QMessageBox::AcceptRole);
        box.addButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() != exitButton) {
            event->ignore();
            return;
        }
    }

    // Stop child processes before the application goes away so servers do not
    // keep running and holding their ports.
    if (m_terminal) {
        m_terminal->stopShell();
    }
    if (m_runPanel) {
        m_runPanel->stop();
    }

    if (m_sessionEnabled) {
        saveSession();
    }
    event->accept();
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

    m_findInFilesAction = new QAction(tr("Find in F&iles..."), this);
    m_findInFilesAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F")));
    connect(m_findInFilesAction, &QAction::triggered, this, &MainWindow::findInFiles);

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

    m_implementationAction = new QAction(tr("Go to &Implementation"), this);
    m_implementationAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+B")));
    connect(m_implementationAction, &QAction::triggered, this, &MainWindow::triggerImplementation);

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
            showToolWindow(m_runPanel);
            m_runPanel->runSelected();
        }
    });

    m_runFileAction = new QAction(tr("Run Current &File"), this);
    m_runFileAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+F10")));
    connect(m_runFileAction, &QAction::triggered, this, [this] {
        if (m_runPanel && m_editorArea) {
            showToolWindow(m_runPanel);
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
        showToolWindow(m_gitPanel->gitWidget());
        m_gitPanel->showBlame(path);
    });

    m_gitInitAction = new QAction(tr("&Init Repository"), this);
    connect(m_gitInitAction, &QAction::triggered, this, &MainWindow::initGitRepository);

    m_gitCloneAction = new QAction(tr("&Clone Repository..."), this);
    connect(m_gitCloneAction, &QAction::triggered, this, &MainWindow::cloneGitRepository);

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
    m_actionRegistry->registerAction(QStringLiteral("edit.findInFiles"), m_findInFilesAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+Shift+F"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.completion"), m_completionAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+Space"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.definition"), m_definitionAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+B"))});
    m_actionRegistry->registerAction(QStringLiteral("edit.implementation"), m_implementationAction, tr("Edit"),
                                     {QKeySequence(QStringLiteral("Ctrl+Alt+B"))});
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
    m_actionRegistry->registerAction(QStringLiteral("git.init"), m_gitInitAction, tr("Git"), {});
    m_actionRegistry->registerAction(QStringLiteral("git.clone"), m_gitCloneAction, tr("Git"), {});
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
    m_recentProjectsMenu = new RecentProjectsMenu(this);
    fileMenu->addMenu(m_recentProjectsMenu);
    connect(m_recentProjectsMenu, &RecentProjectsMenu::openProjectRequested, this, &MainWindow::openProjectWithChoice);
    connect(m_recentProjectsMenu, &RecentProjectsMenu::removeProjectRequested, this, &MainWindow::removeRecentProject);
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
    editMenu->addAction(m_findInFilesAction);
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
    editMenu->addAction(m_implementationAction);
    editMenu->addAction(m_hoverAction);
    editMenu->addAction(m_documentSymbolsAction);
    editMenu->addAction(m_workspaceSymbolsAction);
    editMenu->addAction(m_codeActionAction);
    editMenu->addAction(m_formatAction);
    editMenu->addAction(m_referencesAction);
    editMenu->addAction(m_renameAction);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    m_viewMenu = viewMenu;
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

    QMenu* gitMenu = menuBar()->addMenu(tr("&Git"));
    gitMenu->addAction(m_gitInitAction);
    gitMenu->addAction(m_gitCloneAction);

    if (!m_pluginsMenu) {
        m_pluginsMenu = menuBar()->addMenu(tr("&Plugins"));
    }
    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    // Plugins and Git belong directly left of Help, whichever order the menus were created in.
    menuBar()->insertMenu(helpMenu->menuAction(), m_pluginsMenu);
    menuBar()->insertMenu(helpMenu->menuAction(), gitMenu);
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
    auto* toolbarLayout = new QGridLayout(toolbarIsland);
    toolbarLayout->setContentsMargins(4, 2, 4, 2);
    toolbarLayout->setSpacing(0);

    auto* rightControls = new QWidget(toolbarIsland);
    auto* rightControlsLayout = new QHBoxLayout(rightControls);
    rightControlsLayout->setContentsMargins(0, 0, 0, 0);
    rightControlsLayout->setSpacing(2);

    auto* themeButton = new QToolButton(rightControls);
    themeButton->setObjectName(QStringLiteral("mainThemeButton"));
    themeButton->setDefaultAction(m_toggleThemeAction);

#ifndef Q_OS_MACOS
    auto* windowControls = new QWidget(rightControls);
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

    connect(m_minimizeButton, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(m_maximizeButton, &QToolButton::clicked, this, [this] { isMaximized() ? showNormal() : showMaximized(); });
    connect(m_closeButton, &QToolButton::clicked, this, &QWidget::close);
#endif

    auto* runButton = new QToolButton(rightControls);
    runButton->setObjectName(QStringLiteral("mainRunButton"));
    runButton->setDefaultAction(m_runAction);
    runButton->setAutoRaise(true);
    runButton->setFixedSize(28, 28);
    runButton->setIconSize(QSize(20, 20));
    runButton->setToolButtonStyle(Qt::ToolButtonIconOnly);

    auto* debugButton = new QToolButton(rightControls);
    debugButton->setObjectName(QStringLiteral("mainDebugButton"));
    debugButton->setDefaultAction(m_startDebugAction);
    debugButton->setAutoRaise(true);
    debugButton->setFixedSize(28, 28);
    debugButton->setIconSize(QSize(20, 20));
    debugButton->setToolButtonStyle(Qt::ToolButtonIconOnly);

    // Only visible while a run process is active, like the Stop button in IDEA.
    m_stopRunButton = new QToolButton(rightControls);
    m_stopRunButton->setObjectName(QStringLiteral("mainStopButton"));
    m_stopRunButton->setDefaultAction(m_stopAction);
    m_stopRunButton->setAutoRaise(true);
    m_stopRunButton->setFixedSize(28, 28);
    m_stopRunButton->setIconSize(QSize(20, 20));
    m_stopRunButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_stopRunButton->setVisible(false);

    m_runConfigButton = new QToolButton(rightControls);
    m_runConfigButton->setObjectName(QStringLiteral("runConfigurationButton"));
    m_runConfigButton->setAutoRaise(true);
    m_runConfigButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_runConfigButton->setPopupMode(QToolButton::InstantPopup);
    m_runConfigButton->setVisible(false);
    m_runConfigMenu = new QMenu(m_runConfigButton);
    m_runConfigButton->setMenu(m_runConfigMenu);
    connect(m_runConfigMenu, &QMenu::triggered, this, [this](QAction* action) {
        if (m_runPanel && action) {
            m_runPanel->selectConfiguration(action->data().toString());
        }
    });

    rightControlsLayout->addWidget(m_runConfigButton);
    rightControlsLayout->addWidget(runButton);
    rightControlsLayout->addSpacing(4);
    rightControlsLayout->addWidget(debugButton);
    rightControlsLayout->addWidget(m_stopRunButton);
    rightControlsLayout->addSpacing(6);
    rightControlsLayout->addWidget(themeButton);
#ifndef Q_OS_MACOS
    // Window controls stay at the far right edge.
    rightControlsLayout->addWidget(windowControls);
#endif

#ifndef Q_OS_MACOS
    // IntelliJ-style single title row: menu, project name, ..., controls.
    if (QMenuBar* bar = menuBar()) {
        bar->setObjectName(QStringLiteral("mainMenuBar"));
        toolbarLayout->addWidget(bar, 0, 0, Qt::AlignLeft | Qt::AlignVCenter);
    }
#endif
    auto* titleGroup = new QWidget(toolbarIsland);
    auto* titleLayout = new QHBoxLayout(titleGroup);
    titleLayout->setContentsMargins(0, 0, 0, 0);
    titleLayout->setSpacing(6);

    m_titleLabel = new QLabel(QFileInfo(m_projectRoot).fileName(), titleGroup);
    m_titleLabel->setObjectName(QStringLiteral("projectTitle"));
    m_titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_titleLabel->setContentsMargins(10, 0, 0, 0);
    titleLayout->addWidget(m_titleLabel);

    toolbarLayout->addWidget(titleGroup, 0, 1, Qt::AlignLeft | Qt::AlignVCenter);

    toolbarLayout->addWidget(rightControls, 0, 3, Qt::AlignRight);
    toolbarLayout->setColumnStretch(2, 1);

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
    m_commitStripeButton = createStripeButton(QStringLiteral("commit"), tr("Commit"), leftStripe);
    m_commitStripeButton->setObjectName(QStringLiteral("commitStripeButton"));
    m_gitStripeButton = createStripeButton(QStringLiteral("git"), tr("Git"), leftStripe);
    m_gitStripeButton->setObjectName(QStringLiteral("gitStripeButton"));
    m_terminalStripeButton = createStripeButton(QStringLiteral("terminal"), tr("Terminal"), leftStripe);
    m_terminalStripeButton->setObjectName(QStringLiteral("terminalStripeButton"));
    m_runStripeButton = createStripeButton(QStringLiteral("run"), tr("Run"), leftStripe);
    m_runStripeButton->setObjectName(QStringLiteral("runStripeButton"));
    m_debugStripeButton = createStripeButton(QStringLiteral("debug"), tr("Debug"), leftStripe);
    m_debugStripeButton->setObjectName(QStringLiteral("debugStripeButton"));
    leftStripeLayout->addWidget(m_projectStripeButton);
    leftStripeLayout->addWidget(m_structureStripeButton);
    leftStripeLayout->addWidget(m_commitStripeButton);
    leftStripeLayout->addStretch(1);
    leftStripeLayout->addWidget(m_gitStripeButton);
    leftStripeLayout->addWidget(m_terminalStripeButton);
    leftStripeLayout->addWidget(m_runStripeButton);
    leftStripeLayout->addWidget(m_debugStripeButton);

    auto* leftMoreButton = new QToolButton(leftStripe);
    leftMoreButton->setIcon(IconRegistry::instance().icon(QStringLiteral("more")));
    leftMoreButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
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
    // Ignore hidden pages (Commit, etc.) that ask for a wide minimum; the
    // project tree must remain resizable down to a narrow dock.
    m_leftTopArea->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    auto* projectIsland = makeIsland();
    auto* projectLayout = new QVBoxLayout(projectIsland);
    projectLayout->setContentsMargins(0, 0, 0, 0);
    projectLayout->setSpacing(0);
    auto* projectHeader = new ToolWindowHeader(QStringLiteral("project"), tr("Project"), projectIsland);
    projectHeader->setMaximizeVisible(false);
    projectHeader->setHideVisible(false);
    projectLayout->addWidget(projectHeader);
    m_projectHiddenCheck =
        ui::checkBox(tr("Show hidden"), SettingsService::instance().settings().showHiddenFiles, projectHeader);
    m_projectHiddenCheck->setObjectName(QStringLiteral("projectHiddenFilesCheck"));
    m_projectHiddenCheck->setToolTip(tr("Show hidden files and folders in the project tree"));
    projectHeader->addTrailingWidget(m_projectHiddenCheck);
    connect(m_projectHiddenCheck, &QCheckBox::toggled, this,
            [this](bool enabled) { setProjectTreeShowHiddenFiles(enabled); });
    connect(projectHeader, &ToolWindowHeader::hideRequested, this, [this] {
        if (m_leftTopArea) {
            m_leftTopArea->hide();
        }
        updateStripeState();
    });
    connect(projectHeader, &ToolWindowHeader::maximizeRequested, this,
            [this, projectHeader] { toggleMaximizeToolWindow(m_leftTopArea, m_projectPanel, projectHeader); });

    m_projectModel = new ProjectFileSystemModel(this);
    m_projectModel->setRootPath(m_projectRoot);
    QDir::Filters projectFilters = QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot;
    if (SettingsService::instance().settings().showHiddenFiles) {
        projectFilters |= QDir::Hidden;
    }
    m_projectModel->setFilter(projectFilters);

    m_projectTree = new QTreeView(projectIsland);
    m_projectTree->setObjectName(QStringLiteral("projectTree"));
    m_projectTree->setItemDelegate(new CompactItemDelegate(m_projectTree));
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
    m_projectTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_projectTree, &QTreeView::customContextMenuRequested, this, &MainWindow::showProjectTreeContextMenu);
    for (int column = 1; column < m_projectModel->columnCount(); ++column) {
        m_projectTree->hideColumn(column);
    }
    projectLayout->addWidget(m_projectTree, 1);
    m_leftTopArea->addWidget(projectIsland);
    m_projectPanel = projectIsland;
    m_projectPanel->setObjectName(QStringLiteral("projectPanel"));

    m_leftBottomArea = new QStackedWidget(leftSplitter);
    m_leftBottomArea->setObjectName(QStringLiteral("leftSplitToolArea"));
    m_leftBottomArea->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    auto* structureIsland = makeIsland();
    auto* structureLayout = new QVBoxLayout(structureIsland);
    structureLayout->setContentsMargins(0, 0, 0, 0);
    structureLayout->setSpacing(0);
    auto* structureHeader = new ToolWindowHeader(QStringLiteral("structure"), tr("Structure"), structureIsland);
    structureHeader->setMaximizeVisible(false);
    structureHeader->setHideVisible(false);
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
    m_leftDockSplitter->setHandleWidth(1);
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
        settings.leftStripeWidth = qBound(40, m_leftDockSplitter->sizes().first(), 96);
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
        if (m_acpPanel) {
            m_acpPanel->setActiveFile(m_editorArea ? m_editorArea->currentPath() : QString());
        }
        if (m_gitPanel) {
            m_gitPanel->followFile(m_editorArea ? m_editorArea->currentPath() : QString());
        }
    });
    connect(m_editorArea, &EditorAreaContainer::documentModified, this,
            [this](CodeEditor*, bool) { updateWindowTitle(); });
    connect(m_editorArea, &EditorAreaContainer::statusMessage, this,
            [this](const QString& message) { statusBar()->showMessage(message, 3000); });

    m_bottomTabs = new ToolWindowTabWidget(QStringLiteral("bottom"), m_centerSplitter);
    m_bottomTabs->setObjectName(QStringLiteral("bottomTabs"));

    const auto addToolTab = [](QTabWidget* tabs, QWidget* page, const QString& id, const QString& title) {
        page->setProperty("loomToolWindowId", id);
        page->setProperty("loomToolWindowTitle", title);
        tabs->addTab(page, title);
    };

    m_problemsTree = new QTreeWidget(m_bottomTabs);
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

    auto* terminal = new TerminalPanel(m_bottomTabs);
    m_terminal = terminal;

    m_runPanel = new RunPanel(m_bottomTabs);
    connect(m_runPanel, &RunPanel::openLocationRequested, this, &MainWindow::openLocation);
    connect(m_runPanel, &RunPanel::runningChanged, this, [this](bool running) {
        if (m_stopRunButton) {
            m_stopRunButton->setVisible(running);
        }
    });
    connect(m_runPanel, &RunPanel::currentConfigurationChanged, this, [this](const QString& name) {
        if (m_runAction) {
            m_runAction->setToolTip(name.isEmpty() ? tr("Run") : tr("Run %1").arg(name));
        }
        updateRunConfigurationLabel(name);
    });

    addToolTab(m_bottomTabs, m_problemsTree, QStringLiteral("problems"), tr("Problems"));

    m_referencesList = new QListWidget(m_bottomTabs);
    connect(m_referencesList, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        const QString path = item->data(Qt::UserRole).toString();
        if (!path.isEmpty()) {
            openLocation(path, item->data(Qt::UserRole + 1).toInt(), item->data(Qt::UserRole + 2).toInt());
        }
    });
    addToolTab(m_bottomTabs, m_referencesList, QStringLiteral("references"), tr("References"));

    m_searchPanel = new SearchPanel(m_bottomTabs);
    connect(m_searchPanel, &SearchPanel::openRequested, this, &MainWindow::openLocation);
    connect(m_searchPanel, &SearchPanel::applyEditsRequested, this, [this](const WorkspaceEdit& edit) {
        if (m_editorArea) {
            m_editorArea->applyWorkspaceEdit(edit);
        }
    });
    addToolTab(m_bottomTabs, m_searchPanel, QStringLiteral("search"), tr("Search"));

    addToolTab(m_bottomTabs, terminal, QStringLiteral("terminal"), tr("Terminal"));
    addToolTab(m_bottomTabs, m_runPanel, QStringLiteral("run"), tr("Run"));

    m_gitPanel = new GitPanel(m_bottomTabs);
    connect(m_gitPanel, &GitPanel::openDiffRequested, this, &MainWindow::showDiff);
    // Mirror the Git change list onto the project tree so files are tinted by
    // their working tree status.
    connect(m_gitPanel, &GitPanel::statusUpdated, this, [this] {
        if (m_projectModel && m_gitPanel) {
            m_projectModel->setGitStatus(m_gitPanel->repositoryRoot(), m_gitPanel->fileStatuses());
        }
    });
    connect(m_gitPanel, &GitPanel::branchChanged, this, [this](const QString& branch) {
        if (!m_vcsLabel) {
            return;
        }
        m_vcsLabel->setText(branch.isEmpty() ? QString() : tr("Git: %1").arg(branch));
        m_vcsLabel->setVisible(!branch.isEmpty());
    });
    addToolTab(m_bottomTabs, m_gitPanel->gitWidget(), QStringLiteral("git"), tr("Git"));

    // Rebased-style Git branch widget next to the project title.
    m_gitBranchWidget = m_gitPanel->editorBranchWidget();
    if (m_gitBranchWidget) {
        titleLayout->addWidget(m_gitBranchWidget, 0, Qt::AlignVCenter);
        connect(m_gitBranchWidget, &GitBranchWidget::openDiffRequested, this, &MainWindow::showDiff);
        connect(m_gitBranchWidget, &GitBranchWidget::commitRequested, this, [this] {
            if (m_commitPanel) {
                showToolWindow(m_commitPanel);
            }
        });
        connect(m_gitBranchWidget, &GitBranchWidget::statusMessage, this,
                [this](const QString& message) { statusBar()->showMessage(message, 6000); });
    }

    // Commit lives on the left like the Project tool window, matching
    // IntelliJ's default dock layout.
    auto* commitIsland = makeIsland();
    auto* commitIslandLayout = new QVBoxLayout(commitIsland);
    commitIslandLayout->setContentsMargins(0, 0, 0, 0);
    commitIslandLayout->setSpacing(0);
    auto* commitHeader = new ToolWindowHeader(QStringLiteral("commit"), tr("Commit"), commitIsland);
    commitHeader->setMaximizeVisible(false);
    commitHeader->setHideVisible(false);
    commitIslandLayout->addWidget(commitHeader);
    connect(commitHeader, &ToolWindowHeader::hideRequested, this, [this] {
        if (m_leftTopArea) {
            m_leftTopArea->hide();
        }
        updateStripeState();
    });
    connect(commitHeader, &ToolWindowHeader::maximizeRequested, this, [this, commitIsland, commitHeader] {
        toggleMaximizeToolWindow(m_leftTopArea, commitIsland, commitHeader);
    });
    commitIslandLayout->addWidget(m_gitPanel->commitWidget(), 1);
    commitIsland->setObjectName(QStringLiteral("commitPanel"));
    m_leftTopArea->addWidget(commitIsland);
    m_commitPanel = commitIsland;

    // IntelliJ keeps the branch widget in the tool window header; for the
    // bottom tab group that header is the tab bar, so dock it there and show
    // it only while the Git page is active.
    if (QWidget* branchWidget = m_gitPanel->branchWidget()) {
        m_bottomTabs->setCornerWidget(branchWidget, Qt::TopRightCorner);
        const auto updateBranchWidget = [this] {
            if (QWidget* branch = m_gitPanel ? m_gitPanel->branchWidget() : nullptr) {
                const QWidget* current = m_bottomTabs ? m_bottomTabs->currentWidget() : nullptr;
                branch->setVisible(m_gitPanel && current == m_gitPanel->gitWidget());
            }
        };
        connect(m_bottomTabs, &QTabWidget::currentChanged, this, updateBranchWidget);
        updateBranchWidget();
    }

    m_debugPanel = new DebugPanel(m_bottomTabs);
    addToolTab(m_bottomTabs, m_debugPanel, QStringLiteral("debug"), tr("Debug"));

    m_notificationsPanel = new NotificationsPanel(m_bottomTabs);
    addToolTab(m_bottomTabs, m_notificationsPanel, QStringLiteral("notifications"), tr("Notifications"));
    rebuildProblems();

    m_centerSplitter->addWidget(m_editorArea);
    m_centerSplitter->addWidget(m_bottomTabs);
    m_centerSplitter->setStretchFactor(0, 0);
    m_centerSplitter->setStretchFactor(1, 4);
    m_centerSplitter->setStretchFactor(2, 1);
    m_mainSplitter->addWidget(m_centerSplitter);

    // Right dock: AI assistant.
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
    assistantHeader->setMaximizeVisible(false);
    assistantHeader->setHideVisible(false);
    assistantLayout->addWidget(assistantHeader);

    m_useWorktreeCheck =
        ui::checkBox(tr("Use worktree"), SettingsService::instance().settings().agentUseWorktree, assistantHeader);
    m_useWorktreeCheck->setToolTip(tr("Run the agent in an isolated git worktree"));
    assistantHeader->addTrailingWidget(m_useWorktreeCheck);
    connect(m_useWorktreeCheck, &QCheckBox::toggled, this, [this](bool enabled) {
        Settings settings = SettingsService::instance().settings();
        settings.agentUseWorktree = enabled;
        SettingsService::instance().setSettings(settings);
        SettingsService::instance().save();
        if (m_acpPanel) {
            m_acpPanel->setUseWorktreeEnabled(enabled);
        }
    });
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

    rightSplitter->addWidget(m_rightTopArea);
    rightSplitter->addWidget(m_rightBottomArea);
    rightSplitter->setSizes({500, 300});
    m_rightBottomArea->hide();
    rightLayout->addWidget(rightSplitter, 1);

    auto* rightStripe = new ToolWindowStripe(QStringLiteral("right"), right);
    auto* rightStripeLayout = rightStripe->buttonLayout();

    m_aiStripeButton = createStripeButton(QStringLiteral("assistant"), tr("AI"), rightStripe);
    m_aiStripeButton->setObjectName(QStringLiteral("aiStripeButton"));
    rightStripeLayout->addWidget(m_aiStripeButton);
    rightStripeLayout->addStretch(1);
    rightStripe->setMinimumWidth(kRightStripeWidth);
    rightStripe->setMaximumWidth(96);

    m_stripeLayouts.insert(QStringLiteral("right"), rightStripeLayout);
    m_stripeLayouts.insert(QStringLiteral("right-split"), rightStripeLayout);
    m_rightDockSplitter = new QSplitter(Qt::Horizontal, right);
    m_rightDockSplitter->setObjectName(QStringLiteral("rightDockSplitter"));
    m_rightDockSplitter->setHandleWidth(1);
    m_rightDockSplitter->setChildrenCollapsible(false);
    m_rightDockSplitter->addWidget(rightSplitter);
    m_rightDockSplitter->addWidget(rightStripe);
    m_rightDockSplitter->setStretchFactor(0, 1);
    m_rightDockSplitter->setStretchFactor(1, 0);
    m_rightDockSplitter->setSizes({320, kRightStripeWidth});
    auto* dockSeparator = new QFrame(right);
    dockSeparator->setObjectName(QStringLiteral("DockSeparator"));
    dockSeparator->setFixedWidth(1);
    rightLayout->addWidget(dockSeparator);
    rightLayout->addWidget(m_rightDockSplitter, 1);
    m_sideAreas.insert(QStringLiteral("right"), m_rightTopArea);
    m_sideAreas.insert(QStringLiteral("right-split"), m_rightBottomArea);
    m_mainSplitter->addWidget(right);

    m_mainSplitter->setSizes({280, 900, 360});
    // Extra window width belongs to the editor; side docks keep their width.
    m_mainSplitter->setStretchFactor(1, 1);
    connect(m_mainSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        if (!m_leftDockCollapsed) {
            return;
        }
        const QList<int> sizes = m_mainSplitter->sizes();
        if (sizes.size() != 3 || sizes.at(0) <= kCollapsedLeftDockWidth) {
            return;
        }
        expandCollapsedLeftDock(sizes.at(0));
    });
    // The pages have tall minimum size hints (the Git panel alone asks for
    // ~194px). An explicit minimum lets the dock start at a fifth of the
    // window instead of being forced open; it can still be dragged.
    m_bottomTabs->setMinimumHeight(kBottomToolWindowMinHeight);
    const int bottomHeight = bottomToolWindowDefaultHeight(height());
    m_centerSplitter->setSizes({24, qMax(200, height() - 24 - bottomHeight), bottomHeight});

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
    m_lastLeftArea = m_leftTopArea;
    m_lastLeftPanel = m_projectPanel;

    const auto handleToolWindowDrop = [this](const QString& id, const QString& anchor, const QString& source) {
        if (source == QStringLiteral("bottom")) {
            // The tab that started the drag is still under the drag loop; move it once the drop finishes.
            QTimer::singleShot(0, this, [this, id, anchor] { moveToolWindow(id, anchor); });
        } else {
            moveToolWindow(id, anchor);
        }
    };

    connect(leftStripe, &ToolWindowStripe::toolWindowDropped, this, handleToolWindowDrop);
    connect(rightStripe, &ToolWindowStripe::toolWindowDropped, this, handleToolWindowDrop);
    if (auto* bottom = qobject_cast<ToolWindowTabWidget*>(m_bottomTabs)) {
        connect(bottom, &ToolWindowTabWidget::toolWindowDropped, this, handleToolWindowDrop);
    }
    connect(m_terminalStripeButton, &QToolButton::clicked, this, [this] { showToolWindow(m_terminal); });
    connect(m_runStripeButton, &QToolButton::clicked, this, [this] { showToolWindow(m_runPanel); });
    connect(m_debugStripeButton, &QToolButton::clicked, this, [this] { showToolWindow(m_debugPanel); });
    connect(m_bottomTabs, &QTabWidget::currentChanged, this, [this](int) { updateStripeState(); });

    setBottomToolWindowCollapsed(true);
    setCentralWidget(central);
}

void MainWindow::updateRunConfigurationLabel(const QString& name)
{
    if (!m_runConfigButton) {
        return;
    }

    const QFontMetrics metrics(m_runConfigButton->font());
    const QString elided = metrics.elidedText(name, Qt::ElideMiddle, 180);
    m_runConfigButton->setText(elided);
    m_runConfigButton->setVisible(!name.isEmpty());
    m_runConfigButton->setToolTip(name.isEmpty() ? tr("Run") : tr("Run %1").arg(name));

    if (m_runConfigMenu && m_runPanel) {
        m_runConfigMenu->clear();
        const QString currentId = m_runPanel->currentConfigurationId();
        if (!m_runPanel->currentFile().isEmpty()) {
            QAction* action = m_runConfigMenu->addAction(
                tr("Current File (%1)").arg(QFileInfo(m_runPanel->currentFile()).fileName()));
            action->setData(RunPanel::currentFileId());
            action->setCheckable(true);
            action->setChecked(RunPanel::currentFileId() == currentId);
            action->setToolTip(m_runPanel->currentFile());
        }
        for (const RunConfiguration& configuration : m_runPanel->configurations()) {
            QAction* action = m_runConfigMenu->addAction(configuration.name);
            action->setData(configuration.id);
            action->setCheckable(true);
            action->setChecked(configuration.id == currentId);
            action->setToolTip(
                QStringLiteral("%1 %2").arg(configuration.program, configuration.arguments.join(QLatin1Char(' '))));
        }
        m_runConfigMenu->addSeparator();
        QAction* configure = m_runConfigMenu->addAction(tr("Edit Configurations…"));
        configure->setData(RunPanel::configureId());
    }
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

    m_pythonLabel = new QLabel(bar);
    m_pythonLabel->setObjectName(QStringLiteral("StatusItem"));
    m_pythonLabel->setCursor(Qt::PointingHandCursor);

    m_nodeLabel = new QLabel(bar);
    m_nodeLabel->setObjectName(QStringLiteral("StatusItem"));
    m_nodeLabel->setCursor(Qt::PointingHandCursor);

    m_lspLabel = new QLabel(bar);
    m_lspLabel->setObjectName(QStringLiteral("StatusItem"));

    m_agentLabel = new QLabel(bar);
    m_agentLabel->setObjectName(QStringLiteral("StatusItem"));

    m_vcsLabel = new QLabel(bar);
    m_vcsLabel->setObjectName(QStringLiteral("StatusItem"));
    m_vcsLabel->hide();

    m_trustLabel = new QLabel(bar);
    m_trustLabel->setObjectName(QStringLiteral("StatusItem"));

    m_bottomToggleButton = new QToolButton(bar);
    m_bottomToggleButton->setObjectName(QStringLiteral("bottomToolWindowToggle"));
    m_bottomToggleButton->setAutoRaise(true);
    m_bottomToggleButton->setFixedSize(24, 24);
    connect(m_bottomToggleButton, &QToolButton::clicked, this,
            [this] { setBottomToolWindowCollapsed(!m_bottomCollapsed); });
    bar->addPermanentWidget(m_bottomToggleButton);
    updateBottomToggle();

    bar->addWidget(m_positionLabel);
    bar->addWidget(m_encodingLabel);
    bar->addWidget(m_lineEndingLabel);
    bar->addWidget(m_languageLabel);
    bar->addWidget(m_pythonLabel);
    bar->addWidget(m_nodeLabel);
    bar->addPermanentWidget(m_vcsLabel);
    bar->addPermanentWidget(m_lspLabel);
    bar->addPermanentWidget(m_agentLabel);
    bar->addPermanentWidget(m_trustLabel);

    updatePythonLabel();
    updateNodeLabel();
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

void MainWindow::showDiff(const QString& title, const QString& diff)
{
    if (!m_editorArea) {
        return;
    }

    if (!m_diffTab) {
        m_diffTab = new DiffViewer(m_editorArea->activeArea());
        m_diffTab->setObjectName(QStringLiteral("editorDiffTab"));
    }
    m_diffTab->setDiff(diff);
    m_editorArea->openWidgetTab(m_diffTab, tr("Diff: %1").arg(title));
}

void MainWindow::openProjectIndex(const QModelIndex& index)
{
    if (!index.isValid() || !m_projectModel || m_projectModel->isDir(index)) {
        return;
    }
    openPath(m_projectModel->filePath(index));
}

void MainWindow::showProjectTreeContextMenu(const QPoint& position)
{
    if (!m_projectTree || !m_projectModel) {
        return;
    }

    const QModelIndex index = m_projectTree->indexAt(position);
    const bool hasSelection = index.isValid();
    const QString path = hasSelection ? m_projectModel->filePath(index) : m_projectRoot;
    const bool isDirectory = hasSelection ? m_projectModel->isDir(index) : true;
    const QString targetDirectory = isDirectory ? path : QFileInfo(path).absolutePath();
    if (targetDirectory.isEmpty()) {
        return;
    }

    QMenu menu(this);
    QAction* openAction = nullptr;
    if (hasSelection && !isDirectory) {
        openAction = menu.addAction(tr("Open"));
        menu.addSeparator();
    }

    QAction* newFileAction = menu.addAction(tr("New File..."));
    QAction* newFolderAction = menu.addAction(tr("New Folder..."));
    menu.addSeparator();

    QAction* renameAction = menu.addAction(tr("Rename..."));
    QAction* deleteAction = menu.addAction(tr("Delete"));
    renameAction->setEnabled(hasSelection);
    deleteAction->setEnabled(hasSelection);
    menu.addSeparator();

    QAction* copyAction = menu.addAction(tr("Copy"));
    QAction* pasteAction = menu.addAction(tr("Paste"));
    copyAction->setEnabled(hasSelection);
    pasteAction->setEnabled(!clipboardFileUrls().isEmpty());
    menu.addSeparator();

    QAction* copyRelativeAction = menu.addAction(tr("Copy Relative Path"));
    QAction* copyAbsoluteAction = menu.addAction(tr("Copy Absolute Path"));
    copyRelativeAction->setEnabled(hasSelection);
    copyAbsoluteAction->setEnabled(hasSelection);
    menu.addSeparator();

    QAction* hiddenAction = menu.addAction(tr("Show Hidden Files"));
    hiddenAction->setCheckable(true);
    hiddenAction->setChecked(SettingsService::instance().settings().showHiddenFiles);

    QAction* chosen = menu.exec(m_projectTree->viewport()->mapToGlobal(position));
    if (!chosen) {
        return;
    }

    if (chosen == hiddenAction) {
        setProjectTreeShowHiddenFiles(hiddenAction->isChecked());
        return;
    }

    if (chosen == openAction) {
        openPath(path);
        return;
    }

    if (chosen == newFileAction) {
        bool ok = false;
        const QString name =
            QInputDialog::getText(this, tr("New File"), tr("File name:"), QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || name.isEmpty()) {
            return;
        }
        const QString newPath = targetDirectory + QLatin1Char('/') + name;
        if (QFileInfo::exists(newPath)) {
            QMessageBox::warning(this, tr("New File"), tr("\"%1\" already exists.").arg(newPath));
            return;
        }
        QFile file(newPath);
        if (!file.open(QIODevice::WriteOnly)) {
            QMessageBox::warning(this, tr("New File"), tr("Could not create \"%1\".").arg(newPath));
            return;
        }
        file.close();
        openPath(newPath);
        return;
    }

    if (chosen == newFolderAction) {
        bool ok = false;
        const QString name =
            QInputDialog::getText(this, tr("New Folder"), tr("Folder name:"), QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok || name.isEmpty()) {
            return;
        }
        if (!QDir(targetDirectory).mkdir(name)) {
            QMessageBox::warning(this, tr("New Folder"),
                                 tr("Could not create \"%1\".").arg(targetDirectory + QLatin1Char('/') + name));
        }
        return;
    }

    if (chosen == renameAction) {
        const QString oldName = QFileInfo(path).fileName();
        bool ok = false;
        const QString name =
            QInputDialog::getText(this, tr("Rename"), tr("New name:"), QLineEdit::Normal, oldName, &ok).trimmed();
        if (!ok || name.isEmpty() || name == oldName) {
            return;
        }
        const QString newPath = QFileInfo(path).absolutePath() + QLatin1Char('/') + name;
        if (QFileInfo::exists(newPath)) {
            QMessageBox::warning(this, tr("Rename"), tr("\"%1\" already exists.").arg(newPath));
            return;
        }
        if (!QDir().rename(path, newPath)) {
            QMessageBox::warning(this, tr("Rename"), tr("Could not rename \"%1\".").arg(path));
        }
        return;
    }

    if (chosen == deleteAction) {
        if (QMessageBox::question(this, tr("Delete"), tr("Delete \"%1\"?").arg(QFileInfo(path).fileName())) !=
            QMessageBox::Yes) {
            return;
        }
        if (!QFile::moveToTrash(path)) {
            QMessageBox::warning(this, tr("Delete"), tr("Could not move \"%1\" to the trash.").arg(path));
        }
        return;
    }

    if (chosen == copyAction) {
        auto* mime = new QMimeData;
        mime->setUrls({QUrl::fromLocalFile(path)});
        QApplication::clipboard()->setMimeData(mime);
        return;
    }

    if (chosen == pasteAction) {
        QStringList errors;
        for (const QUrl& url : clipboardFileUrls()) {
            const QString source = url.toLocalFile();
            if (source.isEmpty() || !QFileInfo::exists(source)) {
                continue;
            }
            const QString destination = uniqueDestination(targetDirectory, QFileInfo(source).fileName());
            QString error;
            if (!copyPathRecursively(source, destination, &error)) {
                errors.append(error);
            }
        }
        if (!errors.isEmpty()) {
            QMessageBox::warning(this, tr("Paste"), errors.join(QLatin1Char('\n')));
        }
        return;
    }

    if (chosen == copyRelativeAction) {
        QApplication::clipboard()->setText(QDir(m_projectRoot).relativeFilePath(path));
        return;
    }

    if (chosen == copyAbsoluteAction) {
        QApplication::clipboard()->setText(QFileInfo(path).absoluteFilePath());
    }
}

void MainWindow::openFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Open Folder"), m_projectRoot);
    if (dir.isEmpty()) {
        return;
    }

    openProjectWithChoice(dir);
}

void MainWindow::openProjectWithChoice(const QString& path)
{
    const QString canonicalPath = QFileInfo(path).canonicalFilePath();
    const bool sameProject = !canonicalPath.isEmpty() && canonicalPath == QFileInfo(m_projectRoot).canonicalFilePath();
    const bool hasWorkspace = !m_projectRoot.isEmpty() || (m_editorArea && !m_editorArea->openPaths().isEmpty());

    if (sameProject || !hasWorkspace) {
        openFolderPath(path);
        return;
    }

    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("Open Project"));
    box.setText(tr("Open \"%1\"?").arg(QFileInfo(path).fileName()));
    box.setInformativeText(tr("Open it in a new window or replace the current workspace?"));
    QPushButton* newWindowButton = box.addButton(tr("New Window"), QMessageBox::AcceptRole);
    QPushButton* currentWindowButton = box.addButton(tr("Current Window"), QMessageBox::ActionRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(currentWindowButton);
    box.exec();

    if (box.clickedButton() == newWindowButton) {
        openFolderInNewWindow(path);
    } else if (box.clickedButton() == currentWindowButton) {
        openFolderPath(path);
    }
}

void MainWindow::openFolderInNewWindow(const QString& path)
{
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), QStringList{path})) {
        statusBar()->showMessage(tr("Could not open a new window"), 5000);
    }
}

void MainWindow::initGitRepository()
{
    if (m_projectRoot.isEmpty() || !QFileInfo(m_projectRoot).isDir()) {
        QMessageBox::warning(this, tr("Git Init"), tr("Open a project folder before initializing Git."));
        return;
    }

    const QString root = QFileInfo(m_projectRoot).absoluteFilePath();
    if (QFileInfo::exists(QDir(root).filePath(QStringLiteral(".git")))) {
        QMessageBox::information(this, tr("Git Init"), tr("This project is already a Git repository."));
        return;
    }

    statusBar()->showMessage(tr("Initializing Git repository..."));
    auto* service = new GitService(this);
    connect(service, &GitService::operationFinished, this, [this, service, root](bool success, const QString& message) {
        service->deleteLater();
        if (success) {
            statusBar()->showMessage(message, 5000);
            if (m_gitPanel) {
                m_gitPanel->setProjectRoot(root);
            }
        } else {
            statusBar()->clearMessage();
            QMessageBox::warning(this, tr("Git Init"), message);
        }
    });
    service->initRepository(root);
}

void MainWindow::cloneGitRepository()
{
    GitCloneDialog dialog(m_projectRoot, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QString url = dialog.repositoryUrl();
    const QString directory = dialog.directory();
    const QString target = dialog.targetPath();
    if (target.isEmpty()) {
        return;
    }
    if (QFileInfo::exists(target)) {
        QMessageBox::warning(this, tr("Project Already Exists"),
                             tr("A project named \"%1\" already exists in \"%2\".")
                                 .arg(QFileInfo(target).fileName(), QDir::toNativeSeparators(directory)));
        return;
    }

    GitCredentials credentials;
    if (!prepareGitCredentialsForUrl(this, target, url, &credentials)) {
        return;
    }

    statusBar()->showMessage(tr("Cloning %1...").arg(url));
    auto* service = new GitService(this);
    service->setCredentials(credentials);
    connect(service, &GitService::operationFinished, this,
            [this, service, target, url](bool success, const QString& message) {
                service->deleteLater();
                if (success) {
                    statusBar()->showMessage(message, 5000);
                    openProjectWithChoice(target);
                } else {
                    if (isHttpGitUrl(url) && isGitAuthenticationError(message.toUtf8())) {
                        SettingsService& settingsService = SettingsService::instance();
                        Settings settings = settingsService.settings();
                        storeGitCredentials(settings, target, {});
                        settingsService.setSettings(settings);
                        settingsService.save();
                    }
                    statusBar()->clearMessage();
                    QMessageBox::warning(this, tr("Git Clone"), message);
                }
            });
    service->cloneRepository(url, directory);
}

void MainWindow::openFolderPath(const QString& dir)
{
    const QString canonicalDir = QFileInfo(dir).canonicalFilePath();
    const bool sameProject = !canonicalDir.isEmpty() && canonicalDir == QFileInfo(m_projectRoot).canonicalFilePath();

    if (m_sessionEnabled && m_editorArea && !m_editorArea->openPaths().isEmpty()) {
        if (sameProject) {
            return;
        }
        saveSession();
    }

    // Drop the documents of the previous workspace before restoring the new
    // project's session; otherwise both projects' files end up in the tabs.
    if (m_editorArea && !m_editorArea->closeAll()) {
        return;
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
    updatePythonLabel();
    updateNodeLabel();
    m_projectModel->setRootPath(dir);
    m_projectTree->setRootIndex(m_projectModel->index(dir));
    if (m_lspManager) {
        m_lspManager->setWorkspaceRoot(dir);
    }
    if (m_javaService) {
        m_javaService->setProjectRoot(dir);
    }
    if (m_terminal) {
        m_terminal->setWorkingDirectory(dir);
    }
    if (m_gitPanel) {
        m_gitPanel->setProjectRoot(dir);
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
    if (m_mcpService) {
        m_mcpService->server()->setWorkspaceRoot(dir);
    }
    if (m_pluginManager) {
        m_pluginManager->setProjectRoot(dir);
        applyTheme(m_themeVariant);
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

void MainWindow::findInFiles()
{
    if (!m_searchPanel) {
        return;
    }
    showToolWindow(m_searchPanel);
    m_searchPanel->focusQuery();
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

    QHash<QString, QColor> overrides;
    for (auto it = SettingsService::instance().settings().themeOverrides.cbegin();
         it != SettingsService::instance().settings().themeOverrides.cend(); ++it) {
        const QColor color(it.value());
        if (color.isValid()) {
            overrides.insert(it.key(), color);
        }
    }
    if (m_pluginManager) {
        const QHash<QString, QColor> pluginOverrides = m_pluginManager->activeThemeOverrides();
        for (auto it = pluginOverrides.cbegin(); it != pluginOverrides.cend(); ++it) {
            overrides.insert(it.key(), it.value());
        }
    }

    Theme::setTokenOverrides(overrides);
    Theme::apply(*qApp, variant);
    if (m_projectModel) {
        m_projectModel->refreshTheme();
    }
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
    applyTheme(m_themeVariant);

    Settings settings = SettingsService::instance().settings();
    settings.theme = Theme::name(m_themeVariant);
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();
}

void MainWindow::openSettings(int category)
{
    const QString oldLanguage = SettingsService::instance().settings().language;
    const QString oldNode = projectNodeExecutable(SettingsService::instance().settings(), m_projectRoot);
    const QString oldJavaServer =
        SettingsService::instance().settings().lspServerOverrides.value(QStringLiteral("java"));

    SettingsDialog dialog(m_actionRegistry, m_pluginManager, m_projectRoot, this);
    dialog.setMcpController(
        [this] {
            return SettingsDialog::McpServerStatus{m_mcpService && m_mcpService->isRunning(),
                                                   m_mcpService ? m_mcpService->port() : quint16(0)};
        },
        [this](bool start, int port, QString* error) {
            if (start) {
                return startMcpServer(port, error);
            }
            stopMcpServer();
            return true;
        });
    dialog.selectCategory(category);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const Settings& settings = SettingsService::instance().settings();
    applyTheme(Theme::fromName(settings.theme));
    applyEditorSettings();
    updateStatusBar();

    updateNodeLabel();
    if (m_lspManager && projectNodeExecutable(settings, m_projectRoot) != oldNode) {
        m_lspManager->restartLanguage(QStringLiteral("javascript"));
    }
    if (m_lspManager && settings.lspServerOverrides.value(QStringLiteral("java")) != oldJavaServer) {
        m_lspManager->restartLanguage(QStringLiteral("java"));
    }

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

void MainWindow::setProjectTreeShowHiddenFiles(bool show)
{
    if (m_projectModel) {
        QDir::Filters filters = QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot;
        if (show) {
            filters |= QDir::Hidden;
        }
        m_projectModel->setFilter(filters);
    }
    if (m_projectHiddenCheck) {
        const QSignalBlocker blocker(m_projectHiddenCheck);
        m_projectHiddenCheck->setChecked(show);
    }

    SettingsService& service = SettingsService::instance();
    if (service.settings().showHiddenFiles != show) {
        Settings settings = service.settings();
        settings.showHiddenFiles = show;
        service.setSettings(settings);
        service.save();
    }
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
    if (m_projectHiddenCheck && m_projectHiddenCheck->isChecked() != settings.showHiddenFiles) {
        setProjectTreeShowHiddenFiles(settings.showHiddenFiles);
    }
    if (m_acpPanel) {
        if (m_useWorktreeCheck) {
            const QSignalBlocker blocker(m_useWorktreeCheck);
            m_useWorktreeCheck->setChecked(settings.agentUseWorktree);
        }
        m_acpPanel->setUseWorktreeEnabled(settings.agentUseWorktree);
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

    QString error;
    if (!startMcpServer(settings.mcpPort, &error)) {
        qWarning() << "MCP HTTP server failed:" << error;
    }
}

bool MainWindow::startMcpServer(int preferredPort, QString* errorMessage)
{
    if (!m_startServices) {
        if (errorMessage) {
            *errorMessage = tr("MCP server is disabled in this window.");
        }
        return false;
    }

    if (!m_mcpService) {
        m_mcpService = new McpService(this);
        registerIdeTools();
    }
    if (m_mcpService->isRunning()) {
        return true;
    }

    const int configuredPort = preferredPort > 0 ? preferredPort : SettingsService::instance().settings().mcpPort;
    const quint16 port = quint16(qBound(1024, configuredPort, 65535));
    QString error;
    if (!m_mcpService->start(m_projectRoot, port, &error)) {
        if (errorMessage) {
            *errorMessage = error;
        }
        return false;
    }

    if (!m_mcpNotificationConnection) {
        m_mcpNotificationConnection =
            connect(&NotificationService::instance(), &NotificationService::changed, this, [this] {
                if (!m_mcpService) {
                    return;
                }
                McpHttpServer* httpServer = m_mcpService->httpServer();
                if (!httpServer) {
                    return;
                }
                const QVector<Notification> history = NotificationService::instance().history();
                if (history.isEmpty()) {
                    return;
                }
                const Notification& notification = history.first();
                httpServer->broadcastNotification(QJsonObject{
                    {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                    {QStringLiteral("method"), QStringLiteral("notifications/message")},
                    {QStringLiteral("params"), QJsonObject{{QStringLiteral("level"), notification.severity},
                                                           {QStringLiteral("logger"), notification.title},
                                                           {QStringLiteral("data"), notification.message}}}});
            });
    }
    return true;
}

void MainWindow::stopMcpServer()
{
    if (m_mcpNotificationConnection) {
        QObject::disconnect(m_mcpNotificationConnection);
        m_mcpNotificationConnection = QMetaObject::Connection();
    }
    if (m_mcpService) {
        m_mcpService->stop();
    }
}

void MainWindow::registerIdeTools()
{
    McpServer* server = m_mcpService ? m_mcpService->server() : nullptr;
    if (!server) {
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

    server->registerTool(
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

    server->registerTool(QStringLiteral("get_all_open_file_paths"),
                         QStringLiteral("List every file open in the editor."), schema({}),
                         [this](const QJsonObject&, bool* isError) {
                             if (!m_editorArea) {
                                 *isError = true;
                                 return QStringLiteral("No editor area");
                             }
                             return m_editorArea->openPaths().join(QLatin1Char('\n'));
                         });

    server->registerTool(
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

    server->registerTool(
        QStringLiteral("get_file_problems"), QStringLiteral("Return diagnostics for one file."),
        schema(QJsonObject{{QStringLiteral("path"), property(QStringLiteral("string"), QStringLiteral("File path"))}},
               QJsonArray{QStringLiteral("path")}),
        [this, normalizePath, formatProblems](const QJsonObject& arguments, bool*) {
            return formatProblems(
                m_diagnostics.value(normalizePath(arguments.value(QStringLiteral("path")).toString())));
        });

    server->registerTool(QStringLiteral("get_project_problems"), QStringLiteral("Return diagnostics for every file."),
                         schema({}), [this, formatProblems](const QJsonObject&, bool*) {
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
    // Keep the project name in the title so windows of different projects are
    // distinguishable in the taskbar, even when the Welcome tab is active.
    const QString project = QFileInfo(m_projectRoot).fileName();
    QString tab = m_editorArea ? m_editorArea->currentTabText() : QString();
    if (tab == tr("Welcome")) {
        tab.clear();
    }

    QStringList parts;
    if (!tab.isEmpty()) {
        parts.append(tab);
    }
    if (!project.isEmpty()) {
        parts.append(project);
    }
    parts.append(tr("Loom"));
    setWindowTitle(parts.join(QStringLiteral(" - ")));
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
        updateLspLabelAffordance({});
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
        updateLspLabelAffordance({});
    } else {
        m_languageLabel->setText(languageForPath(m_editorArea->currentPath()));
        m_lspLabel->setText(m_lspManager ? m_lspManager->statusForPath(m_editorArea->currentPath()) : tr("LSP: off"));
        updateLspLabelAffordance(m_editorArea->currentPath());
    }
    m_agentLabel->setText(tr("ACP: idle"));
}

void MainWindow::updateLspLabelAffordance(const QString& path)
{
    if (!m_lspLabel) {
        return;
    }

    const bool missing = !path.isEmpty() && m_lspManager && m_lspManager->isServerMissing(path);
    m_lspLabel->setCursor(Qt::PointingHandCursor);
    m_lspLabel->setToolTip(missing ? tr("No language server found. Click to configure or install one.")
                                   : tr("Language servers. Click to enable or disable them."));
}

void MainWindow::showLspMenu()
{
    if (!m_lspLabel) {
        return;
    }

    QMenu menu(this);
    const QStringList disabled = SettingsService::instance().settings().disabledLspLanguages;
    const QSet<QString> projectLanguages = projectLspLanguages(m_projectRoot);
    const QStringList activeLanguages = m_lspManager ? m_lspManager->activeLanguages() : QStringList{};

    const auto isRelevant = [&](const QString& languageId) {
        if (activeLanguages.contains(languageId) || projectLanguages.contains(languageId)) {
            return true;
        }
        // vtsls serves both JavaScript and TypeScript.
        return languageId == QStringLiteral("javascript") && (activeLanguages.contains(QStringLiteral("typescript")) ||
                                                              projectLanguages.contains(QStringLiteral("typescript")));
    };

    for (const LanguageServerInstaller::Target& target : LanguageServerInstaller::targets()) {
        if (!isRelevant(target.languageId)) {
            continue;
        }

        const QString executable = LanguageServerInstaller::detectedExecutable(target.languageId);
        const QString text = executable.isEmpty()
                                 ? tr("%1 (not installed)").arg(target.displayName)
                                 : tr("%1 (%2)").arg(target.displayName, QFileInfo(executable).fileName());

        QAction* action = menu.addAction(text);
        action->setCheckable(true);
        bool targetDisabled = false;
        for (const QString& serverLanguage : LspManager::serverLanguageIds(target.languageId)) {
            targetDisabled = targetDisabled || disabled.contains(serverLanguage);
        }
        action->setChecked(!targetDisabled);
        connect(action, &QAction::toggled, this, [this, languageId = target.languageId](bool enabled) {
            Settings settings = SettingsService::instance().settings();
            for (const QString& serverLanguage : LspManager::serverLanguageIds(languageId)) {
                settings.disabledLspLanguages.removeAll(serverLanguage);
            }
            if (!enabled) {
                settings.disabledLspLanguages.append(languageId);
            }
            SettingsService::instance().setSettings(settings);
            SettingsService::instance().save();
            if (m_lspManager) {
                m_lspManager->setLanguageEnabled(languageId, enabled);
            }
            updateStatusBar();
        });
    }

    menu.addSeparator();
    QAction* configure = menu.addAction(tr("Configure Language Servers..."));
    connect(configure, &QAction::triggered, this, [this] { openSettings(SettingsDialog::LanguagesCategory); });

    menu.exec(m_lspLabel->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
}

void MainWindow::updatePythonLabel()
{
    if (!m_pythonLabel) {
        return;
    }

    const QString interpreter =
        SettingsService::instance().settings().projectInterpreters.value(QFileInfo(m_projectRoot).canonicalFilePath());
    if (interpreter.isEmpty()) {
        // Only show the interpreter picker when the project actually contains
        // Python sources. It stays visible for projects that have an
        // interpreter configured explicitly.
        const bool hasPython = projectLspLanguages(m_projectRoot).contains(QStringLiteral("python"));
        m_pythonLabel->setVisible(hasPython);
        m_pythonLabel->setText(tr("Python: auto"));
        m_pythonLabel->setToolTip(tr("Click to select the Python interpreter for this project"));
        return;
    }

    m_pythonLabel->setVisible(true);

    QString environmentRoot = QFileInfo(interpreter).absolutePath();
    const QString leaf = QFileInfo(environmentRoot).fileName();
    if (leaf.compare(QStringLiteral("bin"), Qt::CaseInsensitive) == 0 ||
        leaf.compare(QStringLiteral("Scripts"), Qt::CaseInsensitive) == 0) {
        environmentRoot = QFileInfo(environmentRoot).absolutePath();
    }
    m_pythonLabel->setText(tr("Python: %1").arg(QFileInfo(environmentRoot).fileName()));
    m_pythonLabel->setToolTip(interpreter);
}

void MainWindow::selectPythonInterpreter()
{
    const QString projectRoot = QFileInfo(m_projectRoot).canonicalFilePath();
    if (projectRoot.isEmpty()) {
        return;
    }

    const QString current = SettingsService::instance().settings().projectInterpreters.value(projectRoot);
    PythonInterpreterDialog dialog(m_projectRoot, current, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    Settings settings = SettingsService::instance().settings();
    const QString selected = dialog.selectedInterpreter();
    if (selected.isEmpty()) {
        settings.projectInterpreters.remove(projectRoot);
    } else {
        settings.projectInterpreters.insert(projectRoot, selected);
    }
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();

    updatePythonLabel();
    if (m_lspManager) {
        m_lspManager->restartLanguage(QStringLiteral("python"));
    }
    if (m_runPanel) {
        m_runPanel->setProjectRoot(m_projectRoot);
    }
}

void MainWindow::updateNodeLabel()
{
    if (!m_nodeLabel) {
        return;
    }

    const QString node = projectNodeExecutable(SettingsService::instance().settings(), m_projectRoot);
    const QSet<QString> languages = projectLspLanguages(m_projectRoot);
    const bool isNodeProject =
        languages.contains(QStringLiteral("javascript")) || languages.contains(QStringLiteral("typescript"));
    m_nodeLabel->setVisible(isNodeProject || !node.isEmpty());

    if (node.isEmpty()) {
        m_nodeLabel->setText(tr("Node: auto"));
        m_nodeLabel->setToolTip(tr("Click to select the Node.js version for this project"));
        return;
    }

    QString version;
    for (const NodeInstallation& installation : detectNodeInstallations(QDir::homePath())) {
        if (installation.executable == node) {
            version = installation.version;
            break;
        }
    }
    if (version.isEmpty()) {
        version = QFileInfo(node).absolutePath();
    }
    m_nodeLabel->setText(tr("Node: %1").arg(version));
    m_nodeLabel->setToolTip(node);
}

void MainWindow::showNodeMenu()
{
    if (!m_nodeLabel) {
        return;
    }

    const QString projectRoot = QFileInfo(m_projectRoot).canonicalFilePath();
    if (projectRoot.isEmpty()) {
        return;
    }

    const QString current = projectNodeExecutable(SettingsService::instance().settings(), m_projectRoot);

    QMenu menu(this);
    QAction* autoAction = menu.addAction(tr("Auto (system / Loom runtime)"));
    autoAction->setCheckable(true);
    autoAction->setChecked(current.isEmpty());
    menu.addSeparator();

    QHash<QAction*, QString> executables;
    for (const NodeInstallation& installation : detectNodeInstallations(QDir::homePath())) {
        QAction* action = menu.addAction(tr("%1  (%2)").arg(installation.version, installation.executable));
        action->setCheckable(true);
        action->setChecked(installation.executable == current);
        executables.insert(action, installation.executable);
    }
    if (!current.isEmpty() && !executables.values().contains(current)) {
        QAction* action = menu.addAction(tr("%1 (configured)").arg(current));
        action->setCheckable(true);
        action->setChecked(true);
        executables.insert(action, current);
    }

    QAction* chosen = menu.exec(m_nodeLabel->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
    if (!chosen) {
        return;
    }

    Settings settings = SettingsService::instance().settings();
    if (chosen == autoAction) {
        settings.projectNodeVersions.remove(projectRoot);
    } else if (executables.contains(chosen)) {
        settings.projectNodeVersions.insert(projectRoot, executables.value(chosen));
    }
    SettingsService::instance().setSettings(settings);
    SettingsService::instance().save();

    updateNodeLabel();
    if (m_lspManager) {
        m_lspManager->restartLanguage(QStringLiteral("javascript"));
    }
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

bool MainWindow::usesJavaLanguageServer(const QString& path) const
{
    return path.endsWith(QStringLiteral(".java"), Qt::CaseInsensitive) && m_lspManager &&
           m_lspManager->isLanguageServerActive(path);
}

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
    if (!editor || !m_editorArea) {
        return;
    }

    const QString path = m_editorArea->currentPath();
    if (path.isEmpty()) {
        return;
    }

    const QTextCursor cursor = editor->textCursor();
    if (m_javaService && path.endsWith(QStringLiteral(".java"), Qt::CaseInsensitive) && !usesJavaLanguageServer(path)) {
        const java::Location location =
            m_javaService->findDefinition(path, editor->toPlainText(), cursor.blockNumber(), cursor.positionInBlock());
        if (location.isValid()) {
            openJavaLocation(location);
            return;
        }
        if (!m_javaService->isIndexReady()) {
            statusBar()->showMessage(tr("Java index is still being built"), 3000);
        } else {
            statusBar()->showMessage(tr("No Java definition found"), 3000);
        }
        return;
    }

    if (!m_lspManager) {
        return;
    }
    m_lspManager->requestDefinition(path, cursor.blockNumber(), cursor.positionInBlock());
}

void MainWindow::triggerNavigationChoice()
{
    CodeEditor* editor = currentEditor();
    if (!editor || !m_editorArea) {
        return;
    }
    const QString path = m_editorArea->currentPath();
    if (path.isEmpty()) {
        return;
    }

    if (m_javaService && path.endsWith(QStringLiteral(".java"), Qt::CaseInsensitive) && !usesJavaLanguageServer(path)) {
        if (!m_javaService->isIndexReady()) {
            statusBar()->showMessage(tr("Java index is still being built"), 3000);
            return;
        }
        const QTextCursor cursor = editor->textCursor();
        m_javaService->requestNavigationTargets(path, editor->toPlainText(), cursor.blockNumber(),
                                                cursor.positionInBlock());
        return;
    }

    triggerDefinition();
}

void MainWindow::triggerImplementation()
{
    CodeEditor* editor = currentEditor();
    if (!editor || !m_editorArea || !m_javaService) {
        return;
    }
    const QString path = m_editorArea->currentPath();
    if (!path.endsWith(QStringLiteral(".java"), Qt::CaseInsensitive)) {
        return;
    }
    if (usesJavaLanguageServer(path)) {
        const QTextCursor cursor = editor->textCursor();
        m_lspManager->requestImplementation(path, cursor.blockNumber(), cursor.positionInBlock());
        return;
    }
    if (!m_javaService->isIndexReady()) {
        statusBar()->showMessage(tr("Java index is still being built"), 3000);
        return;
    }

    const QTextCursor cursor = editor->textCursor();
    const QString text = editor->toPlainText();
    const int line = cursor.blockNumber();
    const int character = cursor.positionInBlock();

    QVector<java::Location> locations = m_javaService->findImplementations(path, text, line, character);
    const QVector<java::Location> beans = m_javaService->findSpringBeans(path, text, line, character);
    for (const java::Location& bean : beans) {
        bool duplicate = false;
        for (const java::Location& existing : locations) {
            if (existing.path == bean.path && existing.entry == bean.entry && existing.line == bean.line) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate) {
            locations.append(bean);
        }
    }

    if (locations.isEmpty()) {
        statusBar()->showMessage(tr("No implementation or bean found"), 3000);
        return;
    }
    if (locations.size() == 1) {
        openJavaLocation(locations.first());
        return;
    }
    showLocationPicker(locations);
}

void MainWindow::showLocationPicker(const QVector<java::Location>& locations)
{
    QMenu menu(this);
    QVector<QAction*> actions;
    for (const java::Location& location : locations) {
        const QString detail = QStringLiteral("%1:%2").arg(QFileInfo(location.path).fileName()).arg(location.line + 1);
        const QString label =
            location.label.isEmpty() ? detail : location.label + QStringLiteral("  (") + detail + QLatin1Char(')');
        actions.append(menu.addAction(label));
    }

    QPoint position = QCursor::pos();
    if (CodeEditor* editor = currentEditor()) {
        const QSize size = menu.sizeHint();
        position = editor->mapToGlobal(editor->rect().center()) - QPoint(size.width() / 2, size.height() / 2);
    }
    QAction* chosen = menu.exec(position);
    if (!chosen) {
        return;
    }
    const int index = actions.indexOf(chosen);
    if (index >= 0) {
        openJavaLocation(locations[index]);
    }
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

void MainWindow::onImplementationReady(const QString& path, const QVector<SourceLocation>& locations)
{
    Q_UNUSED(path);
    if (locations.isEmpty()) {
        statusBar()->showMessage(tr("No implementation found"), 3000);
        return;
    }

    QVector<java::Location> converted;
    converted.reserve(locations.size());
    for (const SourceLocation& location : locations) {
        java::Location target;
        target.path = location.path;
        target.line = location.line;
        target.column = location.column;
        converted.append(target);
    }

    if (converted.size() == 1) {
        openJavaLocation(converted.first());
        return;
    }
    showLocationPicker(converted);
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

void MainWindow::openJavaLocation(const java::Location& location)
{
    if (!location.isValid()) {
        return;
    }
    if (!location.isArchiveEntry()) {
        CodeEditor* editor = m_editorArea ? m_editorArea->openFile(location.path) : nullptr;
        if (!editor) {
            statusBar()->showMessage(tr("Cannot open %1").arg(QDir::toNativeSeparators(location.path)), 5000);
            return;
        }
        editor->jumpTo(location.line, location.column);
        return;
    }

    const QString cacheDir =
        QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).filePath(QStringLiteral("java-src"));
    const QByteArray key =
        QCryptographicHash::hash((location.path + QLatin1Char('!') + location.entry).toUtf8(), QCryptographicHash::Sha1)
            .toHex();
    const QString directory = QDir(cacheDir).filePath(QString::fromUtf8(key));
    QDir().mkpath(directory);
    QString fileName = QFileInfo(location.entry).fileName();
    if (fileName.endsWith(QStringLiteral(".class"))) {
        fileName.chop(int(QStringLiteral(".class").size()));
    }
    fileName += QStringLiteral(".java");
    const QString target = QDir(directory).filePath(fileName);

    QString error;
    const QString source = m_javaService ? m_javaService->readSource(location, &error) : QString();
    if (!source.isEmpty()) {
        QFile file(target);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            statusBar()->showMessage(tr("Cannot write %1").arg(target), 5000);
            return;
        }
        file.write(source.toUtf8());
        file.close();
        openReadOnlyJavaSource(target, location.line, location.column, QString());
        return;
    }

    if (!m_javaService) {
        statusBar()->showMessage(error, 5000);
        return;
    }

    const QString member = location.label.section(QLatin1Char('#'), 1).section(QLatin1Char('('), 0, 0).trimmed();
    m_pendingJavaJumps.insert(target, member);
    if (QFileInfo(target).size() > 0) {
        openReadOnlyJavaSource(target, -1, 0, member);
        return;
    }
    statusBar()->showMessage(tr("Decompiling %1...").arg(location.label), 3000);
    m_javaService->decompile(location, target);
}

void MainWindow::openReadOnlyJavaSource(const QString& path, int line, int column, const QString& member)
{
    if (!m_editorArea) {
        return;
    }
    CodeEditor* editor = m_editorArea->openFile(path);
    if (!editor) {
        statusBar()->showMessage(tr("Cannot open %1").arg(QDir::toNativeSeparators(path)), 5000);
        return;
    }
    editor->setReadOnly(true);
    if (line < 0 && !member.isEmpty()) {
        const QString content = editor->toPlainText();
        const QRegularExpression pattern(QStringLiteral("\\b") + QRegularExpression::escape(member) +
                                         QStringLiteral("\\b"));
        const QRegularExpressionMatch match = pattern.match(content);
        if (match.hasMatch()) {
            line = content.left(match.capturedStart()).count(QLatin1Char('\n'));
        }
    }
    editor->jumpTo(qMax(0, line), column);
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
    if (!editor || !m_editorArea) {
        return;
    }

    const QString path = m_editorArea->currentPath();
    if (path.isEmpty()) {
        return;
    }

    const QTextCursor cursor = editor->textCursor();
    if (m_javaService && path.endsWith(QStringLiteral(".java"), Qt::CaseInsensitive) && !usesJavaLanguageServer(path)) {
        if (!m_javaService->isIndexReady()) {
            statusBar()->showMessage(tr("Java index is still being built"), 3000);
            return;
        }
        m_javaService->requestReferences(path, editor->toPlainText(), cursor.blockNumber(), cursor.positionInBlock());
        return;
    }

    if (!m_lspManager) {
        return;
    }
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
    if (!m_referencesList || !m_bottomTabs) {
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
    if (m_gitPanel) {
        m_gitPanel->setRestricted(m_restrictedMode);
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
    const bool limitToProject = !SettingsService::instance().settings().lastProject.isEmpty();

    int opened = 0;
    for (const QString& path : session.openFiles) {
        if (opened >= 40) {
            break;
        }
        if (limitToProject && !pathBelongsToProject(path, m_projectRoot)) {
            continue;
        }
        if (QFileInfo::exists(path) && m_editorArea->openFile(path)) {
            ++opened;
        }
    }

    if (!session.activeFile.isEmpty() && (!limitToProject || pathBelongsToProject(session.activeFile, m_projectRoot))) {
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

void MainWindow::removeRecentProject(const QString& path)
{
    Settings settings = SettingsService::instance().settings();
    if (settings.recentProjects.removeAll(path) == 0) {
        return;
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

    m_recentProjectsMenu->setProjects(SettingsService::instance().settings().recentProjects);
}

QToolButton* MainWindow::createStripeButton(const QString& id, const QString& text, QWidget* parent)
{
    auto* button = new StripeButton(id, parent);
    // The Commit tool window uses the IntelliJ commit glyph (a dot on a
    // line); "commit" itself stays the checkmark used by commit actions.
    const QString iconName = id == QStringLiteral("assistant")
                                 ? QStringLiteral("ai")
                                 : (id == QStringLiteral("project")
                                        ? QStringLiteral("folder")
                                        : (id == QStringLiteral("commit") ? QStringLiteral("commitToolwindow") : id));
    button->setIcon(IconRegistry::instance().icon(iconName));
    // The AI assistant entry is the primary action of the right stripe, so it
    // gets a slightly larger glyph and hit area than the other entries.
    const bool isAssistant = id == QStringLiteral("assistant");
    button->setIconSize(isAssistant ? QSize(20, 20) : QSize(16, 16));
    button->setToolTip(text);
    button->setAccessibleName(text);
    button->setCheckable(true);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setFixedHeight(isAssistant ? 36 : 32);
    return button;
}

void MainWindow::setupSideToolWindows()
{
    m_sideToolWindows = {
        {QStringLiteral("project"), tr("Project"), m_projectPanel, m_projectStripeButton, m_leftTopArea, nullptr,
         QStringLiteral("left")},
        {QStringLiteral("structure"), tr("Structure"), m_structurePanel, m_structureStripeButton, m_leftBottomArea,
         nullptr, QStringLiteral("left-split")},
        {QStringLiteral("assistant"), tr("AI Assistant"), m_assistantPanel, m_aiStripeButton, m_rightTopArea, nullptr,
         QStringLiteral("right")},
        {QStringLiteral("commit"), tr("Commit"), m_commitPanel, m_commitStripeButton, m_leftTopArea, nullptr,
         QStringLiteral("left")},
        {QStringLiteral("git"), tr("Git"), m_gitPanel ? m_gitPanel->gitWidget() : nullptr, m_gitStripeButton, nullptr,
         m_bottomTabs, QStringLiteral("bottom")},
    };

    for (SideToolWindowEntry& entry : m_sideToolWindows) {
        connect(entry.button, &QToolButton::clicked, this, [this, id = entry.id] { toggleToolWindow(id); });

        auto* menu = new QMenu(entry.button);
        for (const QString& anchor :
             {QStringLiteral("left"), QStringLiteral("left-split"), QStringLiteral("bottom"),
              QStringLiteral("bottom-split"), QStringLiteral("right-split"), QStringLiteral("right")}) {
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

    if (m_viewMenu) {
        QMenu* toolWindowsMenu = m_viewMenu->addMenu(tr("Tool Windows"));
        for (const SideToolWindowEntry& entry : m_sideToolWindows) {
            QAction* action = toolWindowsMenu->addAction(entry.title);
            action->setCheckable(true);
            m_toolWindowActions.insert(entry.id, action);
            connect(action, &QAction::triggered, this, [this, id = entry.id] { toggleToolWindow(id); });
        }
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

    if (entry->tabs) {
        if (entry->tabs->currentWidget() == entry->panel && entry->tabs->isVisible()) {
            if (entry->tabs->count() > 1) {
                const int current = entry->tabs->currentIndex();
                entry->tabs->setCurrentIndex(current == 0 ? 1 : 0);
            } else {
                entry->tabs->hide();
            }
        } else {
            entry->tabs->setCurrentWidget(entry->panel);
            Motion::fadeIn(entry->tabs, Motion::Duration::Fast);
        }
    } else if (entry->area) {
        if (!entry->area->isHidden() && entry->area->currentWidget() == entry->panel) {
            entry->area->hide();
        } else {
            entry->area->setCurrentWidget(entry->panel);
            if (entry->area == m_leftTopArea || entry->area == m_leftBottomArea) {
                m_lastLeftArea = entry->area;
                m_lastLeftPanel = entry->panel;
            }
            Motion::fadeIn(entry->area, Motion::Duration::Fast);
        }
    }
    updateStripeState();
}

void MainWindow::moveToolWindow(const QString& id, const QString& anchor)
{
    SideToolWindowEntry* entry = ensureToolWindowEntry(id);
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

    QStackedWidget* targetArea = m_sideAreas.value(anchor);
    QTabWidget* targetTabs = tabsForAnchor(anchor);
    if (!targetArea && !targetTabs) {
        return;
    }

    QStackedWidget* previousArea = entry->area;
    QTabWidget* previousTabs = entry->tabs;

    if (previousTabs) {
        const int index = previousTabs->indexOf(entry->panel);
        if (index >= 0) {
            previousTabs->removeTab(index);
        }
    }
    if (previousArea) {
        previousArea->removeWidget(entry->panel);
    }

    if (entry->button) {
        for (QVBoxLayout* layout : m_stripeLayouts) {
            if (layout) {
                layout->removeWidget(entry->button);
            }
        }
    }

    if (targetArea) {
        targetArea->addWidget(entry->panel);
        entry->area = targetArea;
        entry->tabs = nullptr;
        if (entry->button) {
            if (QVBoxLayout* targetLayout = m_stripeLayouts.value(anchor)) {
                targetLayout->insertWidget(0, entry->button);
            }
            entry->button->show();
        } else {
            ensureStripeButton(*entry, anchor);
        }
        targetArea->setCurrentWidget(entry->panel);
        if (targetArea == m_leftTopArea || targetArea == m_leftBottomArea) {
            m_lastLeftArea = targetArea;
            m_lastLeftPanel = entry->panel;
        }
        Motion::fadeIn(targetArea, Motion::Duration::Fast);
    } else {
        entry->area = nullptr;
        entry->tabs = targetTabs;
        if (entry->button) {
            entry->button->hide();
        }
        targetTabs->addTab(entry->panel, entry->title);
        targetTabs->setCurrentWidget(entry->panel);
        Motion::fadeIn(targetTabs, Motion::Duration::Fast);
        if (m_bottomTabs) {
            m_bottomTabs->show();
        }
    }

    entry->anchor = anchor;
    if (previousArea && previousArea->count() == 0) {
        previousArea->hide();
    }
    if (previousTabs && previousTabs->count() == 0) {
        previousTabs->hide();
    }

    updateStripeState();
    if (!m_restoringToolWindowLayout) {
        saveToolWindowLayout();
    }
}

QTabWidget* MainWindow::tabsForAnchor(const QString& anchor) const
{
    if (anchor == QStringLiteral("bottom")) {
        return m_bottomTabs;
    }
    if (anchor == QStringLiteral("bottom-split")) {
        return m_bottomTabs;
    }
    return nullptr;
}

QString MainWindow::anchorForTabs(QTabWidget* tabs) const
{
    if (tabs && tabs == m_bottomTabs) {
        return QStringLiteral("bottom");
    }
    return {};
}

MainWindow::SideToolWindowEntry* MainWindow::ensureToolWindowEntry(const QString& id)
{
    if (SideToolWindowEntry* existing = sideEntry(id)) {
        return existing;
    }

    {
        QTabWidget* tabs = m_bottomTabs;
        if (!tabs) {
            return nullptr;
        }
        for (int index = 0; index < tabs->count(); ++index) {
            QWidget* page = tabs->widget(index);
            if (!page || page->property("loomToolWindowId").toString() != id) {
                continue;
            }

            SideToolWindowEntry entry;
            entry.id = id;
            entry.title = page->property("loomToolWindowTitle").toString();
            entry.panel = page;
            if (id == QStringLiteral("git")) {
                entry.button = m_gitStripeButton;
            } else if (id == QStringLiteral("commit")) {
                entry.button = m_commitStripeButton;
            }
            entry.tabs = tabs;
            entry.anchor = anchorForTabs(tabs);
            m_sideToolWindows.append(entry);
            return &m_sideToolWindows.last();
        }
    }
    return nullptr;
}

QToolButton* MainWindow::ensureStripeButton(MainWindow::SideToolWindowEntry& entry, const QString& anchor)
{
    QVBoxLayout* layout = m_stripeLayouts.value(anchor);
    if (!layout || !layout->parentWidget()) {
        return nullptr;
    }

    if (!entry.button) {
        auto* button = createStripeButton(entry.id, entry.title, layout->parentWidget());
        button->setObjectName(entry.id + QStringLiteral("StripeButton"));
        connect(button, &QToolButton::clicked, this, [this, id = entry.id] { toggleToolWindow(id); });
        entry.button = button;
    }

    layout->insertWidget(0, entry.button);
    entry.button->show();
    return entry.button;
}

bool MainWindow::isToolWindowActive(const MainWindow::SideToolWindowEntry& entry) const
{
    if (entry.floating) {
        return true;
    }
    if (entry.tabs) {
        return entry.tabs->isVisible() && entry.tabs->currentWidget() == entry.panel;
    }
    if (entry.area) {
        return !entry.area->isHidden() && entry.area->currentWidget() == entry.panel;
    }
    return false;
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

    if (entry->tabs) {
        const int index = entry->tabs->indexOf(entry->panel);
        if (index >= 0) {
            entry->tabs->removeTab(index);
        }
        if (entry->tabs->count() == 0) {
            entry->tabs->hide();
        }
    } else if (entry->area) {
        entry->area->removeWidget(entry->panel);
        if (entry->area->count() == 0) {
            entry->area->hide();
        }
    }
    layout->addWidget(entry->panel);
    entry->floating = dialog;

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
    if (entry->tabs) {
        entry->tabs->addTab(entry->panel, entry->title);
        entry->tabs->setCurrentWidget(entry->panel);
        entry->tabs->show();
    } else if (entry->area) {
        entry->area->addWidget(entry->panel);
        entry->area->setCurrentWidget(entry->panel);
        entry->area->show();
    }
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
    for (auto it = anchors.cbegin(); it != anchors.cend(); ++it) {
        SideToolWindowEntry* entry = ensureToolWindowEntry(it.key());
        if (entry && entry->anchor != it.value()) {
            moveToolWindow(it.key(), it.value());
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
        action->setChecked(isToolWindowActive(entry));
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

    if (side == QStringLiteral("left")) {
        menu->addSeparator();
        const QVector<QPair<QString, QWidget*>> bottomPages{
            {tr("Problems"), m_problemsTree},
            {tr("References"), m_referencesList},
            {tr("Search"), m_searchPanel},
            {tr("Notifications"), m_notificationsPanel},
        };
        for (const auto& [title, page] : bottomPages) {
            if (!page) {
                continue;
            }
            QAction* action = menu->addAction(title);
            action->setCheckable(true);
            action->setChecked(m_bottomTabs && !m_bottomTabs->isHidden() && !m_bottomCollapsed &&
                               m_bottomTabs->currentWidget() == page);
            connect(action, &QAction::triggered, this, [this, page] { showToolWindow(page); });
        }
    }
}

void MainWindow::applySavedToolWindowLayout()
{
    m_restoringToolWindowLayout = true;
    const QHash<QString, QString> anchors = SettingsService::instance().settings().toolWindowAnchors;
    for (auto it = anchors.cbegin(); it != anchors.cend(); ++it) {
        SideToolWindowEntry* entry = ensureToolWindowEntry(it.key());
        if (entry && entry->anchor != it.value()) {
            moveToolWindow(it.key(), it.value());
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
    if (anchor == QStringLiteral("bottom")) {
        return tr("Bottom Left");
    }
    if (anchor == QStringLiteral("bottom-split")) {
        return tr("Bottom Right");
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

    if (m_bottomTabs) {
        const int index = m_bottomTabs->indexOf(page);
        if (index >= 0) {
            setBottomToolWindowCollapsed(false);
            m_bottomTabs->setCurrentIndex(index);
            m_bottomTabs->show();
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
            if (area == m_leftTopArea || area == m_leftBottomArea) {
                m_lastLeftArea = area;
                m_lastLeftPanel = page;
            }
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
            entry.button->setChecked(isToolWindowActive(entry));
        }
        if (QAction* action = m_toolWindowActions.value(entry.id)) {
            action->setChecked(entry.button && entry.button->isChecked());
        }
    }

    const bool bottomVisible = m_bottomTabs && !m_bottomTabs->isHidden() && !m_bottomCollapsed;
    const auto setBottomButtonChecked = [this, bottomVisible](QToolButton* button, QWidget* page) {
        if (button) {
            button->setChecked(bottomVisible && m_bottomTabs && page && m_bottomTabs->currentWidget() == page);
        }
    };
    if (m_gitStripeButton && !sideEntry(QStringLiteral("git"))) {
        setBottomButtonChecked(m_gitStripeButton, m_gitPanel ? m_gitPanel->gitWidget() : nullptr);
    }
    if (m_commitStripeButton && !sideEntry(QStringLiteral("commit"))) {
        setBottomButtonChecked(m_commitStripeButton, m_gitPanel ? m_gitPanel->commitWidget() : nullptr);
    }
    setBottomButtonChecked(m_terminalStripeButton, m_terminal);
    setBottomButtonChecked(m_runStripeButton, m_runPanel);
    setBottomButtonChecked(m_debugStripeButton, m_debugPanel);

    updateLeftDockCollapseState();
    updateDockCollapseState();
}

void MainWindow::setBottomToolWindowCollapsed(bool collapsed)
{
    if (!m_bottomTabs || !m_centerSplitter || collapsed == m_bottomCollapsed) {
        return;
    }

    QList<int> sizes = m_centerSplitter->sizes();
    if (sizes.size() != 3) {
        return;
    }

    m_bottomCollapsed = collapsed;
    if (collapsed) {
        // Before the first show the splitter has no meaningful geometry yet,
        // so its sizes must not be remembered as the size to restore later.
        if (m_centerSplitter->isVisible()) {
            m_savedCenterSizesBeforeBottomCollapse = sizes;
        }
        m_bottomTabs->hide();
        sizes[1] = qMax(200, sizes.at(1) + sizes.at(2));
        sizes[2] = 0;
        m_centerSplitter->setSizes(sizes);
    } else {
        m_bottomTabs->show();
        if (!m_savedCenterSizesBeforeBottomCollapse.isEmpty()) {
            m_centerSplitter->setSizes(m_savedCenterSizesBeforeBottomCollapse);
        } else {
            QList<int> current = m_centerSplitter->sizes();
            if (current.size() == 3) {
                const int total = current.at(0) + current.at(1) + current.at(2);
                const int bottom = qMin(bottomToolWindowDefaultHeight(total), total / 2);
                current[2] = bottom;
                current[1] = qMax(100, total - current.at(0) - bottom);
                m_centerSplitter->setSizes(current);
            }
        }
    }

    updateBottomToggle();
    updateStripeState();
}

void MainWindow::updateBottomToggle()
{
    if (!m_bottomToggleButton) {
        return;
    }
    m_bottomToggleButton->setIcon(
        IconRegistry::instance().icon(m_bottomCollapsed ? QStringLiteral("up") : QStringLiteral("down")));
    m_bottomToggleButton->setToolTip(m_bottomCollapsed ? tr("Show Bottom Tool Windows")
                                                       : tr("Hide Bottom Tool Windows"));
    m_bottomToggleButton->setAccessibleName(m_bottomToggleButton->toolTip());
}

void MainWindow::updateLeftDockCollapseState()
{
    if (!m_leftDockSplitter || !m_mainSplitter) {
        return;
    }

    const bool leftEmpty =
        (!m_leftTopArea || m_leftTopArea->isHidden()) && (!m_leftBottomArea || m_leftBottomArea->isHidden());
    if (leftEmpty == m_leftDockCollapsed) {
        return;
    }

    QWidget* leftSplitter = m_leftDockSplitter->widget(1);
    QList<int> mainSizes = m_mainSplitter->sizes();
    if (mainSizes.size() != 3) {
        return;
    }

    QWidget* leftStripe = m_leftDockSplitter->widget(0);
    QVBoxLayout* stripeLayout = m_stripeLayouts.value(QStringLiteral("left"));

    if (leftEmpty) {
        m_savedLeftDockSizes = m_leftDockSplitter->sizes();
        m_savedMainSizesForLeft = mainSizes;
        if (leftSplitter) {
            leftSplitter->hide();
            leftSplitter->setMinimumWidth(0);
            leftSplitter->setMaximumWidth(0);
        }
        m_leftDockSplitter->setChildrenCollapsible(true);

        if (m_leftDock) {
            m_leftDock->setMinimumWidth(kCollapsedLeftDockWidth);
            m_leftDock->setSizePolicy(QSizePolicy::Ignored, m_leftDock->sizePolicy().verticalPolicy());
        }
        if (leftStripe) {
            leftStripe->setMinimumWidth(kCollapsedLeftStripeWidth);
            leftStripe->setMaximumWidth(kCollapsedLeftStripeWidth);
        }
        if (stripeLayout) {
            stripeLayout->setContentsMargins(0, 4, 2, 4);
            for (int index = 0; index < stripeLayout->count(); ++index) {
                if (QWidget* item = stripeLayout->itemAt(index)->widget()) {
                    stripeLayout->setAlignment(item, Qt::AlignLeft);
                }
            }
        }
        m_leftDockSplitter->setSizes({kCollapsedLeftStripeWidth, 0});

        const int delta = mainSizes.at(0) - kCollapsedLeftDockWidth;
        mainSizes[0] = kCollapsedLeftDockWidth;
        mainSizes[1] = qMax(200, mainSizes.at(1) + delta);
        m_mainSplitter->setSizes(mainSizes);
        m_leftDockCollapsed = true;
        return;
    }

    restoreLeftDockChrome();
    if (!m_savedLeftDockSizes.isEmpty()) {
        m_leftDockSplitter->setSizes(m_savedLeftDockSizes);
    }

    const int savedLeft = m_savedMainSizesForLeft.value(0, mainSizes.at(0));
    const int delta = savedLeft - mainSizes.at(0);
    mainSizes[0] = savedLeft;
    mainSizes[1] = qMax(200, mainSizes.at(1) - delta);
    m_mainSplitter->setSizes(mainSizes);
    m_leftDockCollapsed = false;
}

void MainWindow::restoreLeftDockChrome()
{
    if (!m_leftDockSplitter) {
        return;
    }
    m_leftDockSplitter->setChildrenCollapsible(false);
    QWidget* leftSplitter = m_leftDockSplitter->widget(1);
    QWidget* leftStripe = m_leftDockSplitter->widget(0);
    QVBoxLayout* stripeLayout = m_stripeLayouts.value(QStringLiteral("left"));

    if (m_leftDock) {
        m_leftDock->setMinimumWidth(0);
        m_leftDock->setMaximumWidth(QWIDGETSIZE_MAX);
        m_leftDock->setSizePolicy(QSizePolicy::Preferred, m_leftDock->sizePolicy().verticalPolicy());
    }
    if (leftSplitter) {
        leftSplitter->setMaximumWidth(QWIDGETSIZE_MAX);
        leftSplitter->show();
    }
    if (leftStripe) {
        leftStripe->setMinimumWidth(kLeftStripeMinWidth);
        leftStripe->setMaximumWidth(kLeftStripeMaxWidth);
    }
    if (stripeLayout) {
        stripeLayout->setContentsMargins(4, 4, 4, 4);
        for (int index = 0; index < stripeLayout->count(); ++index) {
            if (QWidget* item = stripeLayout->itemAt(index)->widget()) {
                stripeLayout->setAlignment(item, {});
            }
        }
    }
}

void MainWindow::expandCollapsedLeftDock(int width)
{
    if (!m_leftDockCollapsed || !m_leftDockSplitter) {
        return;
    }

    QStackedWidget* area = m_lastLeftArea;
    QWidget* panel = m_lastLeftPanel;
    if (!area || !panel || area->indexOf(panel) < 0) {
        area = nullptr;
        panel = nullptr;
        for (QStackedWidget* candidate : {m_leftTopArea, m_leftBottomArea}) {
            if (!candidate || candidate->count() == 0) {
                continue;
            }
            area = candidate;
            panel = candidate->currentWidget();
            break;
        }
    }
    if (!area || !panel) {
        return;
    }

    restoreLeftDockChrome();
    area->setCurrentWidget(panel);
    area->show();
    m_lastLeftArea = area;
    m_lastLeftPanel = panel;
    m_leftDockCollapsed = false;

    const int stripe =
        qBound(kLeftStripeMinWidth, SettingsService::instance().settings().leftStripeWidth, kLeftStripeMaxWidth);
    m_leftDockSplitter->setSizes({stripe, qMax(0, width - stripe - m_leftDockSplitter->handleWidth())});
    updateStripeState();
}

void MainWindow::updateDockCollapseState()
{
    if (!m_rightDockSplitter || !m_mainSplitter) {
        return;
    }

    const bool rightEmpty =
        (!m_rightTopArea || m_rightTopArea->isHidden()) && (!m_rightBottomArea || m_rightBottomArea->isHidden());
    if (rightEmpty == m_rightDockCollapsed) {
        return;
    }

    QWidget* rightSplitter = m_rightDockSplitter->widget(0);
    QList<int> mainSizes = m_mainSplitter->sizes();
    if (mainSizes.size() != 3) {
        return;
    }

    QWidget* rightStripe = m_rightDockSplitter->widget(1);
    QVBoxLayout* stripeLayout = m_stripeLayouts.value(QStringLiteral("right"));

    if (rightEmpty) {
        m_savedRightDockSizes = m_rightDockSplitter->sizes();
        m_savedMainSizesForRight = mainSizes;
        if (rightSplitter) {
            rightSplitter->hide();
            rightSplitter->setMinimumWidth(0);
        }
        m_rightDockSplitter->setChildrenCollapsible(true);

        constexpr int kCollapsedStripeWidth = kRightStripeWidth;
        if (m_rightDock) {
            m_rightDock->setMaximumWidth(kCollapsedStripeWidth + 1);
        }
        if (rightStripe) {
            rightStripe->setMinimumWidth(kCollapsedStripeWidth);
            rightStripe->setMaximumWidth(kCollapsedStripeWidth);
        }
        if (stripeLayout) {
            stripeLayout->setContentsMargins(2, 4, 0, 4);
            for (int index = 0; index < stripeLayout->count(); ++index) {
                if (QWidget* item = stripeLayout->itemAt(index)->widget()) {
                    stripeLayout->setAlignment(item, Qt::AlignRight);
                }
            }
        }
        m_rightDockSplitter->setSizes({0, kCollapsedStripeWidth});

        const int target = kCollapsedStripeWidth + 1;
        const int delta = mainSizes.at(2) - target;
        mainSizes[2] = target;
        mainSizes[1] = qMax(200, mainSizes.at(1) + delta);
        m_mainSplitter->setSizes(mainSizes);
        m_rightDockCollapsed = true;
        return;
    }

    if (m_rightDock) {
        m_rightDock->setMaximumWidth(QWIDGETSIZE_MAX);
    }
    if (rightSplitter) {
        rightSplitter->show();
    }
    if (rightStripe) {
        rightStripe->setMinimumWidth(kRightStripeWidth);
        rightStripe->setMaximumWidth(96);
    }
    if (stripeLayout) {
        stripeLayout->setContentsMargins(4, 4, 4, 4);
        for (int index = 0; index < stripeLayout->count(); ++index) {
            if (QWidget* item = stripeLayout->itemAt(index)->widget()) {
                stripeLayout->setAlignment(item, {});
            }
        }
    }
    if (!m_savedRightDockSizes.isEmpty()) {
        m_rightDockSplitter->setSizes(m_savedRightDockSizes);
    }

    const int savedRight = m_savedMainSizesForRight.value(2, mainSizes.at(2));
    const int delta = savedRight - mainSizes.at(2);
    mainSizes[2] = savedRight;
    mainSizes[1] = qMax(200, mainSizes.at(1) - delta);
    m_mainSplitter->setSizes(mainSizes);
    m_rightDockCollapsed = false;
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
    m_savedBottomHidden = m_bottomTabs && m_bottomTabs->isHidden();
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
    if (m_bottomTabs) {
        m_bottomTabs->setVisible(!m_savedBottomHidden);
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

    const QPointer<MainWindow> window(this);
    IconRegistry::instance().setPluginIconResolver([window](const QString& name) {
        return window && window->m_pluginManager ? window->m_pluginManager->icon(name) : QIcon();
    });

    const auto applyIcon = [](const QString& name, QAction* action, QStyle::StandardPixmap fallback) {
        action->setIcon(IconRegistry::instance().icon(name, fallback));
    };

    applyIcon(QStringLiteral("new"), m_newAction, QStyle::SP_FileIcon);
    applyIcon(QStringLiteral("open"), m_openAction, QStyle::SP_DialogOpenButton);
    applyIcon(QStringLiteral("openFolder"), m_openFolderAction, QStyle::SP_DirOpenIcon);
    applyIcon(QStringLiteral("save"), m_saveAction, QStyle::SP_DialogSaveButton);
    applyIcon(QStringLiteral("undo"), m_undoAction, QStyle::SP_ArrowBack);
    applyIcon(QStringLiteral("redo"), m_redoAction, QStyle::SP_ArrowForward);
    applyIcon(QStringLiteral("find"), m_findAction, QStyle::SP_FileDialogContentsView);
    applyIcon(QStringLiteral("find"), m_findInFilesAction, QStyle::SP_FileDialogContentsView);
    if (m_runAction) {
        applyIcon(QStringLiteral("run"), m_runAction, QStyle::SP_MediaPlay);
    }
    if (m_startDebugAction) {
        applyIcon(QStringLiteral("debug"), m_startDebugAction, QStyle::SP_ComputerIcon);
    }
    if (m_stopAction) {
        applyIcon(QStringLiteral("stop"), m_stopAction, QStyle::SP_MediaStop);
    }
    applyIcon(QStringLiteral("settings"), m_settingsAction, QStyle::SP_FileDialogDetailedView);

    if (m_bottomTabs) {
        const auto widgets = m_pluginToolWidgets;
        for (QWidget* widget : widgets) {
            const int index = m_bottomTabs->indexOf(widget);
            if (index >= 0) {
                m_bottomTabs->removeTab(index);
            }
            widget->deleteLater();
        }
        m_pluginToolWidgets.clear();

        for (const PluginInfo& plugin : m_pluginManager->plugins()) {
            if (!plugin.enabled) {
                continue;
            }
            for (const PluginToolWindow& toolWindow : plugin.toolWindows) {
                auto* widget = new PluginToolWindowWidget(m_pluginManager, toolWindow.commandId, m_bottomTabs);
                m_bottomTabs->addTab(widget, toolWindow.title.isEmpty() ? toolWindow.id : toolWindow.title);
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
