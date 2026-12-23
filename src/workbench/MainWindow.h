// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/EditorTypes.h"
#include "java/JavaTypes.h"
#include "workbench/Theme.h"

#include <QHash>
#include <QList>
#include <QMainWindow>
#include <QPair>
#include <QPointer>
#include <QSet>
#include <QString>

class QAction;
class QCloseEvent;
class QFrame;
class QCheckBox;
class QDialog;
class QLabel;
class QListWidget;
class QMenu;
class QModelIndex;
class QShowEvent;
class QSpacerItem;
class QSplitter;
class QStackedWidget;
class QTabWidget;
class QToolButton;
class QTreeView;
class QTreeWidget;
class QVBoxLayout;

namespace loom {

namespace java {
class JavaService;
struct Location;
} // namespace java

class AcpPanel;
class ActionRegistry;
class BreadcrumbBar;
class CodeEditor;
class DebugPanel;
class DiffViewer;
class EditorAreaContainer;
class GitBranchWidget;
class GitPanel;
class LspManager;
class McpService;
class NotificationsPanel;
class PluginManager;
class ProjectFileSystemModel;
class RecentProjectsMenu;
class RunPanel;
class SearchPanel;
class TerminalPanel;
class ToolWindowHeader;
class UpdateChecker;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(bool sessionEnabled = true, bool startServices = true, QWidget* parent = nullptr);
    ~MainWindow() override;
    void openPath(const QString& path);
    void openFolderPath(const QString& path);
    /// Show a unified or side-by-side diff in a reusable editor tab.
    void showDiff(const QString& title, const QString& diff);
    void applyTheme(Theme::Variant variant);
    void saveToolWindowLayoutAs(const QString& name);
    void restoreToolWindowLayout(const QString& name);
    void renameToolWindowLayout(const QString& from, const QString& to);
    void deleteToolWindowLayout(const QString& name);
    void openProjectIndex(const QModelIndex& index);
    void showProjectTreeContextMenu(const QPoint& position);
    void setProjectTreeShowHiddenFiles(bool show);

protected:
    void closeEvent(QCloseEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct SideToolWindowEntry;

    void createActions();
    void createMenus();
    void createCentralArea();
    void createStatusBar();
    void updateRunConfigurationLabel(const QString& name);

    CodeEditor* currentEditor() const;
    void newFile();
    void openFile();
    void openFolder();
    void openFolderInNewWindow(const QString& path);
    void openProjectWithChoice(const QString& path);
    void initGitRepository();
    void cloneGitRepository();
    bool saveFile();
    bool saveFileAs();
    bool maybeSave();
    void findText();
    void findInFiles();
    void changeEncoding();
    void toggleTheme();
    void showAbout();
    void openSettings(int category = 0);
    void applyEditorSettings();
    void openSearchEverywhere();
    void checkForUpdates();
    void setupMcpServer();
    bool startMcpServer(int preferredPort = -1, QString* errorMessage = nullptr);
    void stopMcpServer();
    void registerIdeTools();
    void refreshPluginContributions();
    void applyProjectTrust();
    void promptForTrust(const QString& path);
    QToolButton* createStripeButton(const QString& id, const QString& text, QWidget* parent);
    void setupSideToolWindows();
    void toggleToolWindow(const QString& id);
    void moveToolWindow(const QString& id, const QString& anchor);
    void floatToolWindow(const QString& id);
    void dockToolWindow(const QString& id);
    void saveToolWindowLayout();
    void applySavedToolWindowLayout();
    QString anchorLabel(const QString& anchor) const;
    SideToolWindowEntry* sideEntry(const QString& id);
    SideToolWindowEntry* ensureToolWindowEntry(const QString& id);
    QTabWidget* tabsForAnchor(const QString& anchor) const;
    QString anchorForTabs(QTabWidget* tabs) const;
    bool isToolWindowActive(const SideToolWindowEntry& entry) const;
    QToolButton* ensureStripeButton(SideToolWindowEntry& entry, const QString& anchor);
    void rebuildLayoutsMenu();
    void rebuildStripeMoreMenu(QMenu* menu, const QString& side);
    void applySavedStripeWidths();
    void openLayoutManager();
    void setupWindowChrome();
    void updateWindowControls();
    Qt::Edges resizeEdgesAt(const QPoint& position) const;
    void showToolWindow(QWidget* page);
    void updateStripeState();
    void updateDockCollapseState();
    void updateLeftDockCollapseState();
    void restoreLeftDockChrome();
    void expandCollapsedLeftDock(int width);
    void setBottomToolWindowCollapsed(bool collapsed);
    void updateBottomToggle();
    void toggleMaximizeToolWindow(QStackedWidget* area, QWidget* panel, ToolWindowHeader* header);
    void restoreMaximizedToolWindow();
    bool restoreSession();
    void saveSession();
    void addRecentProject(const QString& path);
    void removeRecentProject(const QString& path);
    void rebuildRecentProjectsMenu();
    void triggerCompletion();
    void triggerDefinition();
    void triggerNavigationChoice();
    void triggerImplementation();
    void showLocationPicker(const QVector<java::Location>& locations);
    void triggerHover();
    void triggerDocumentSymbols();
    void triggerWorkspaceSymbols();
    void triggerCodeActions();
    void triggerFormatting();
    void triggerReferences();
    void triggerRename();
    void onDiagnosticsReady(const QString& path, const QVector<Diagnostic>& diagnostics);
    void onCompletionReady(const QString& path, const QVector<CompletionItem>& items);
    void onDefinitionReady(const QString& path, int line, int character);
    void onImplementationReady(const QString& path, const QVector<SourceLocation>& locations);
    void onHoverReady(const QString& path, const QString& text, int startLine, int startColumn, int endLine,
                      int endColumn);
    void onDocumentSymbolsReady(const QString& path, const QVector<DocumentSymbol>& symbols);
    void onWorkspaceSymbolsReady(const QVector<WorkspaceSymbol>& symbols);
    void onCodeActionsReady(const QString& path, const QVector<CodeAction>& actions);
    void onFormattingReady(const QString& path, const WorkspaceEdit& edit);
    void onReferencesReady(const QString& path, const QVector<SourceLocation>& locations);
    void onRenameReady(const QString& path, const WorkspaceEdit& edit);
    void rebuildProblems();
    void openLocation(const QString& path, int line, int character);
    void openJavaLocation(const java::Location& location);
    void openReadOnlyJavaSource(const QString& path, int line, int column, const QString& member);

    void updateWindowTitle();
    void updateStatusBar();
    void updateLspLabelAffordance(const QString& path);
    void showLspMenu();
    bool usesJavaLanguageServer(const QString& path) const;
    void updatePythonLabel();
    void selectPythonInterpreter();
    void updateNodeLabel();
    void showNodeMenu();
    void updateBreadcrumb();
    QString languageForPath(const QString& path) const;

    EditorAreaContainer* m_editorArea = nullptr;
    BreadcrumbBar* m_breadcrumb = nullptr;
    ActionRegistry* m_actionRegistry = nullptr;
    PluginManager* m_pluginManager = nullptr;
    LspManager* m_lspManager = nullptr;
    java::JavaService* m_javaService = nullptr;
    QSet<QString> m_notifiedMissingLsp;
    TerminalPanel* m_terminal = nullptr;
    GitPanel* m_gitPanel = nullptr;
    QPointer<GitBranchWidget> m_gitBranchWidget;
    QPointer<DiffViewer> m_diffTab;
    RunPanel* m_runPanel = nullptr;
    AcpPanel* m_acpPanel = nullptr;
    DebugPanel* m_debugPanel = nullptr;
    SearchPanel* m_searchPanel = nullptr;
    McpService* m_mcpService = nullptr;
    QMetaObject::Connection m_mcpNotificationConnection;
    NotificationsPanel* m_notificationsPanel = nullptr;
    QMenu* m_pluginsMenu = nullptr;
    RecentProjectsMenu* m_recentProjectsMenu = nullptr;
    QMenu* m_viewMenu = nullptr;
    QHash<QString, QAction*> m_toolWindowActions;
    QMenu* m_layoutsMenu = nullptr;
    QVector<QWidget*> m_pluginToolWidgets;
    QStackedWidget* m_leftTopArea = nullptr;
    QStackedWidget* m_leftBottomArea = nullptr;
    QStackedWidget* m_rightTopArea = nullptr;
    QStackedWidget* m_rightBottomArea = nullptr;
    QSplitter* m_mainSplitter = nullptr;
    QSplitter* m_centerSplitter = nullptr;
    QWidget* m_leftDock = nullptr;
    QWidget* m_rightDock = nullptr;
    QStackedWidget* m_maximizedArea = nullptr;
    QWidget* m_maximizedPanel = nullptr;
    ToolWindowHeader* m_maximizedHeader = nullptr;
    QList<int> m_savedMainSizes;
    QList<int> m_savedCenterSizes;
    QVector<QPair<QStackedWidget*, bool>> m_savedAreaVisibility;
    bool m_savedCenterHidden = false;
    bool m_savedBottomHidden = false;

    struct SideToolWindowEntry
    {
        QString id;
        QString title;
        QWidget* panel = nullptr;
        QToolButton* button = nullptr;
        QStackedWidget* area = nullptr;
        QTabWidget* tabs = nullptr;
        QString anchor;
        QDialog* floating = nullptr;
    };
    QVector<SideToolWindowEntry> m_sideToolWindows;
    QHash<QString, QStackedWidget*> m_sideAreas;
    QHash<QString, QVBoxLayout*> m_stripeLayouts;
    bool m_restoringToolWindowLayout = false;
    QSplitter* m_leftDockSplitter = nullptr;
    QSplitter* m_rightDockSplitter = nullptr;
    bool m_stripeWidthsApplied = false;
    bool m_rightDockCollapsed = false;
    QList<int> m_savedRightDockSizes;
    QList<int> m_savedMainSizesForRight;
    bool m_leftDockCollapsed = false;
    QList<int> m_savedLeftDockSizes;
    QList<int> m_savedMainSizesForLeft;
    QStackedWidget* m_lastLeftArea = nullptr;
    QWidget* m_lastLeftPanel = nullptr;
    QWidget* m_titleBar = nullptr;
    QLabel* m_titleLabel = nullptr;
    QToolButton* m_minimizeButton = nullptr;
    QToolButton* m_maximizeButton = nullptr;
    QToolButton* m_closeButton = nullptr;
    bool m_draggingWindow = false;
    QPoint m_windowDragOffset;
    QTabWidget* m_bottomTabs = nullptr;
    QToolButton* m_bottomToggleButton = nullptr;
    QList<int> m_savedCenterSizesBeforeBottomCollapse;
    bool m_bottomCollapsed = false;
    QWidget* m_projectPanel = nullptr;
    QWidget* m_structurePanel = nullptr;
    QWidget* m_commitPanel = nullptr;
    QWidget* m_assistantPanel = nullptr;
    QToolButton* m_projectStripeButton = nullptr;
    QToolButton* m_structureStripeButton = nullptr;
    QToolButton* m_commitStripeButton = nullptr;
    QToolButton* m_gitStripeButton = nullptr;
    QToolButton* m_terminalStripeButton = nullptr;
    QToolButton* m_runStripeButton = nullptr;
    QToolButton* m_debugStripeButton = nullptr;
    QToolButton* m_aiStripeButton = nullptr;
    QFrame* m_restrictedBanner = nullptr;
    QLabel* m_restrictedLabel = nullptr;
    QLabel* m_trustLabel = nullptr;
    QAction* m_trustAction = nullptr;
    bool m_restrictedMode = false;
    bool m_sessionEnabled = true;
    bool m_startServices = true;
    QTreeView* m_projectTree = nullptr;
    ProjectFileSystemModel* m_projectModel = nullptr;
    QTreeWidget* m_problemsTree = nullptr;
    QTreeWidget* m_structureTree = nullptr;
    QListWidget* m_referencesList = nullptr;
    QHash<QString, QVector<Diagnostic>> m_diagnostics;

    QCheckBox* m_useWorktreeCheck = nullptr;
    QCheckBox* m_projectHiddenCheck = nullptr;

    QLabel* m_positionLabel = nullptr;
    QLabel* m_encodingLabel = nullptr;
    QLabel* m_lineEndingLabel = nullptr;
    QLabel* m_languageLabel = nullptr;
    QLabel* m_pythonLabel = nullptr;
    QLabel* m_nodeLabel = nullptr;
    QLabel* m_lspLabel = nullptr;
    QLabel* m_agentLabel = nullptr;
    QLabel* m_vcsLabel = nullptr;

    QAction* m_newAction = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_openFolderAction = nullptr;
    QAction* m_saveAction = nullptr;
    QAction* m_undoAction = nullptr;
    QAction* m_redoAction = nullptr;
    QAction* m_findAction = nullptr;
    QAction* m_findInFilesAction = nullptr;
    QAction* m_encodingAction = nullptr;
    QAction* m_toggleThemeAction = nullptr;
    QAction* m_completionAction = nullptr;
    QAction* m_definitionAction = nullptr;
    QAction* m_implementationAction = nullptr;
    QAction* m_hoverAction = nullptr;
    QHash<QString, QString> m_pendingJavaJumps;
    QAction* m_documentSymbolsAction = nullptr;
    QAction* m_workspaceSymbolsAction = nullptr;
    QAction* m_codeActionAction = nullptr;
    QAction* m_formatAction = nullptr;
    QAction* m_referencesAction = nullptr;
    QAction* m_renameAction = nullptr;
    QAction* m_runAction = nullptr;
    QAction* m_runFileAction = nullptr;
    QAction* m_stopAction = nullptr;
    QToolButton* m_stopRunButton = nullptr;
    QToolButton* m_runConfigButton = nullptr;
    QMenu* m_runConfigMenu = nullptr;
    QAction* m_settingsAction = nullptr;
    QAction* m_searchEverywhereAction = nullptr;
    QAction* m_checkUpdatesAction = nullptr;
    QAction* m_gitBlameAction = nullptr;
    QAction* m_gitInitAction = nullptr;
    QAction* m_gitCloneAction = nullptr;
    UpdateChecker* m_updateChecker = nullptr;
    QAction* m_toggleBreakpointAction = nullptr;
    QAction* m_startDebugAction = nullptr;
    QAction* m_stopDebugAction = nullptr;
    QAction* m_splitRightAction = nullptr;
    QAction* m_splitDownAction = nullptr;
    QAction* m_closeSplitAction = nullptr;

    QString m_projectRoot;
    Theme::Variant m_themeVariant = Theme::Variant::Dark;
};

} // namespace loom
