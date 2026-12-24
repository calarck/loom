// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitPanel.h"

#include "workbench/IconRegistry.h"
#include "workbench/Theme.h"
#include "workbench/components/Ui.h"

#include "acp/AcpClient.h"
#include "core/ConflictParser.h"
#include "core/DiffParser.h"
#include "editor/EditorTabBar.h"
#include "notifications/NotificationService.h"
#include "settings/Settings.h"
#include "vcs/CommitGraphList.h"
#include "vcs/CommitMessageDialog.h"
#include "vcs/ConflictResolutionDialog.h"
#include "vcs/DiffViewer.h"
#include "vcs/GitBranchWidget.h"
#include "vcs/GitCredentialDialog.h"
#include "vcs/GitPushDialog.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDialog>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFont>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace loom {

GitPanel::GitPanel(QWidget* parent) : QWidget(parent), m_service(new GitService(this))
{
    const auto iconButton = [](const QString& iconName, const QString& toolTip, QWidget* owner) {
        QToolButton* button = ui::toolButton({}, owner);
        button->setIcon(IconRegistry::instance().icon(iconName));
        button->setIconSize(QSize(16, 16));
        button->setToolTip(toolTip);
        return button;
    };

    // Auto-refresh of the change list: saves and external file system events
    // are coalesced into one status request.
    m_statusRefreshTimer = new QTimer(this);
    m_statusRefreshTimer->setSingleShot(true);
    m_statusRefreshTimer->setInterval(250);
    connect(m_statusRefreshTimer, &QTimer::timeout, this, [this] {
        if (!m_service->repositoryRoot().isEmpty()) {
            m_service->refreshStatus();
        }
    });

    m_fsWatcher = new QFileSystemWatcher(this);
    connect(m_fsWatcher, &QFileSystemWatcher::fileChanged, this, [this](const QString&) { scheduleStatusRefresh(); });
    connect(m_fsWatcher, &QFileSystemWatcher::directoryChanged, this,
            [this](const QString&) { scheduleStatusRefresh(); });

    // Branch widget. IntelliJ keeps it in the tool window title bar; the
    // MainWindow moves this widget into the tab bar's corner widget.
    m_branchWidget = new QWidget(this);
    auto* branchRow = new QHBoxLayout(m_branchWidget);
    branchRow->setContentsMargins(4, 0, 2, 0);
    branchRow->setSpacing(2);

    m_branches = ui::comboBox({}, m_branchWidget);
    m_branches->setMinimumWidth(120);
    m_branches->setMaximumWidth(220);
    branchRow->addWidget(m_branches, 1);

    auto* checkoutButton = iconButton(QStringLiteral("branch"), tr("Checkout"), m_branchWidget);
    branchRow->addWidget(checkoutButton);

    auto* newBranchButton = iconButton(QStringLiteral("new"), tr("New Branch"), m_branchWidget);
    branchRow->addWidget(newBranchButton);

    // The editor-top branch widget shares this panel's Git service so both
    // stay in sync without a second git process queue.
    m_editorBranchWidget = new GitBranchWidget(m_service, this);

    // Commit page: change tree with its diff on top, commit message and
    // actions at the bottom, mirroring IntelliJ's Commit tool window.
    m_commitPage = new QWidget(this);
    auto* commitPageLayout = new QVBoxLayout(m_commitPage);
    commitPageLayout->setContentsMargins(0, 0, 0, 0);
    commitPageLayout->setSpacing(0);

    auto* changesArea = new QWidget(m_commitPage);
    auto* changesAreaLayout = new QVBoxLayout(changesArea);
    changesAreaLayout->setContentsMargins(0, 0, 0, 0);
    changesAreaLayout->setSpacing(0);

    // Action toolbar above the change tree, ordered like IntelliJ's Commit
    // tool window.
    auto* changesToolbar = new QHBoxLayout;
    changesToolbar->setContentsMargins(4, 2, 4, 2);
    changesToolbar->setSpacing(2);

    auto* refreshButton = iconButton(QStringLiteral("refresh"), tr("Refresh"), changesArea);
    changesToolbar->addWidget(refreshButton);

    auto* rollbackButton = iconButton(QStringLiteral("undo"), tr("Rollback"), changesArea);
    changesToolbar->addWidget(rollbackButton);

    auto* groupButton = iconButton(QStringLiteral("structure"), tr("Group by Directory"), changesArea);
    groupButton->setCheckable(true);
    groupButton->setChecked(true);
    changesToolbar->addWidget(groupButton);

    changesToolbar->addStretch(1);
    changesAreaLayout->addLayout(changesToolbar);

    // Actions that apply to the selected file. The diff itself opens in the
    // editor on double-click, so the tool window keeps only the actions.
    auto* diffToolbar = new QHBoxLayout;
    diffToolbar->setContentsMargins(4, 0, 4, 2);
    diffToolbar->setSpacing(2);

    m_stagedCheck = ui::checkBox(tr("View staged"), false, changesArea);
    diffToolbar->addWidget(m_stagedCheck);

    auto* stageHunkButton = iconButton(QStringLiteral("up"), tr("Stage Hunk"), changesArea);
    diffToolbar->addWidget(stageHunkButton);

    auto* stageFileButton = iconButton(QStringLiteral("file"), tr("Stage File"), changesArea);
    diffToolbar->addWidget(stageFileButton);

    auto* markResolvedButton = iconButton(QStringLiteral("commit"), tr("Mark Resolved"), changesArea);
    diffToolbar->addWidget(markResolvedButton);
    diffToolbar->addStretch(1);
    changesAreaLayout->addLayout(diffToolbar);

    m_changes = ui::tree({tr("Changes")}, changesArea);
    m_changes->setObjectName(QStringLiteral("gitChangesTree"));
    m_changes->setHeaderHidden(true);
    m_changes->setUniformRowHeights(true);
    m_changes->setIconSize(QSize(16, 16));
    m_changes->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_changes->setMinimumWidth(220);
    changesAreaLayout->addWidget(m_changes, 1);

    // Hidden diff: it loads the selected file so the actions and the editor
    // tab work without a preview inside the tool window.
    m_diff = new DiffViewer(m_commitPage);
    m_diff->setObjectName(QStringLiteral("gitDiffViewer"));
    m_diff->hide();

    // Commit message, author and actions, like IntelliJ's commit panel.
    auto* messageArea = new QWidget(m_commitPage);
    auto* messageLayout = new QVBoxLayout(messageArea);
    messageLayout->setContentsMargins(4, 2, 4, 4);
    messageLayout->setSpacing(4);

    // Message bar, IntelliJ-style: amend and message history on the left,
    // AI actions and the included-changes legend on the right.
    auto* messageToolbar = new QHBoxLayout;
    messageToolbar->setContentsMargins(0, 0, 0, 0);
    messageToolbar->setSpacing(2);

    m_amendCheck = ui::checkBox(tr("Amend"), false, messageArea);
    m_amendCheck->setObjectName(QStringLiteral("amendCommitCheck"));
    messageToolbar->addWidget(m_amendCheck);

    m_messageHistoryButton = iconButton(QStringLiteral("back"), tr("Commit Message History"), messageArea);
    m_messageHistoryButton->setObjectName(QStringLiteral("commitMessageHistoryButton"));
    messageToolbar->addWidget(m_messageHistoryButton);

    messageToolbar->addStretch(1);

    m_aiModelLabel = ui::label({}, ui::LabelRole::Hint, messageArea);
    m_aiModelLabel->setObjectName(QStringLiteral("commitMessageModelLabel"));
    messageToolbar->addWidget(m_aiModelLabel);

    m_aiMessageButton = iconButton(QStringLiteral("ai"), tr("Generate Commit Message with AI"), messageArea);
    m_aiMessageButton->setObjectName(QStringLiteral("generateCommitMessageButton"));
    m_aiMessageButton->setEnabled(false);
    messageToolbar->addWidget(m_aiMessageButton);

    m_aiSettingsButton = iconButton(QStringLiteral("settings"), tr("Commit Message Settings"), messageArea);
    m_aiSettingsButton->setObjectName(QStringLiteral("generateCommitMessageSettingsButton"));
    messageToolbar->addWidget(m_aiSettingsButton);

    m_commitLegend = ui::label({}, ui::LabelRole::Hint, messageArea);
    m_commitLegend->setObjectName(QStringLiteral("commitLegendLabel"));
    m_commitLegend->setTextFormat(Qt::RichText);
    messageToolbar->addWidget(m_commitLegend);
    messageLayout->addLayout(messageToolbar);

    m_commitMessage = new QPlainTextEdit(messageArea);
    m_commitMessage->setObjectName(QStringLiteral("commitMessage"));
    m_commitMessage->setPlaceholderText(tr("Commit Message"));
    m_commitMessage->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_commitMessage->setMinimumHeight(40);
    messageLayout->addWidget(m_commitMessage, 1);

    m_authorLabel = ui::label({}, ui::LabelRole::Hint, messageArea);
    messageLayout->addWidget(m_authorLabel);

    auto* commitRow = new QHBoxLayout;
    commitRow->setContentsMargins(0, 0, 0, 0);
    commitRow->setSpacing(4);

    auto* commitButton = ui::button(tr("Commit"), ui::ButtonVariant::Primary, messageArea);
    commitButton->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    commitButton->setToolTip(tr("Commit (Ctrl+Enter)"));
    commitRow->addWidget(commitButton);

    auto* commitPushButton = ui::button(tr("Commit and Push..."), ui::ButtonVariant::Secondary, messageArea);
    commitRow->addWidget(commitPushButton);

    commitRow->addStretch(1);

    m_commitOptionsButton = iconButton(QStringLiteral("more"), tr("Commit Options"), messageArea);
    m_commitOptionsButton->setObjectName(QStringLiteral("commitOptionsButton"));
    m_commitOptionsButton->setPopupMode(QToolButton::InstantPopup);
    auto* commitOptionsMenu = ui::menu(messageArea);
    m_amendAction = commitOptionsMenu->addAction(tr("Amend Commit"));
    m_amendAction->setCheckable(true);
    m_signOffAction = commitOptionsMenu->addAction(tr("Sign Off"));
    m_signOffAction->setCheckable(true);
    m_commitOptionsButton->setMenu(commitOptionsMenu);
    commitRow->addWidget(m_commitOptionsButton);
    messageLayout->addLayout(commitRow);

    m_messageLabel = ui::label({}, ui::LabelRole::Hint, messageArea);
    m_messageLabel->setObjectName(QStringLiteral("commitMessageStatusLabel"));
    m_messageLabel->setWordWrap(true);
    messageLayout->addWidget(m_messageLabel);

    // A splitter lets the user resize the message editor against the change
    // list instead of a fixed height.
    auto* commitSplitter = new QSplitter(Qt::Vertical, m_commitPage);
    commitSplitter->addWidget(changesArea);
    commitSplitter->addWidget(messageArea);
    commitSplitter->setStretchFactor(0, 3);
    commitSplitter->setStretchFactor(1, 1);
    commitSplitter->setCollapsible(0, false);
    commitSplitter->setCollapsible(1, false);

    // Content tabs standing in for the tool window title, like IntelliJ's
    // Commit / Stash tabs.
    m_commitTabs = new WheelSafeTabWidget(m_commitPage);
    m_commitTabs->setObjectName(QStringLiteral("commitTabs"));

    auto* commitTab = new QWidget(m_commitTabs);
    auto* commitTabLayout = new QVBoxLayout(commitTab);
    commitTabLayout->setContentsMargins(0, 0, 0, 0);
    commitTabLayout->setSpacing(0);
    commitTabLayout->addWidget(commitSplitter, 1);
    m_commitTabs->addTab(commitTab, tr("Commit"));

    auto* stashTab = new QWidget(m_commitTabs);
    stashTab->setObjectName(QStringLiteral("commitStashPage"));
    auto* stashLayout = new QVBoxLayout(stashTab);
    stashLayout->setContentsMargins(0, 0, 0, 0);
    stashLayout->setSpacing(0);

    auto* stashToolbar = new QHBoxLayout;
    stashToolbar->setContentsMargins(4, 2, 4, 2);
    stashToolbar->setSpacing(2);
    auto* stashRefreshButton = iconButton(QStringLiteral("refresh"), tr("Refresh"), stashTab);
    stashToolbar->addWidget(stashRefreshButton);
    auto* stashPushButton = iconButton(QStringLiteral("commit"), tr("Stash Changes"), stashTab);
    stashToolbar->addWidget(stashPushButton);
    auto* stashPopButton = iconButton(QStringLiteral("up"), tr("Pop Stash"), stashTab);
    stashToolbar->addWidget(stashPopButton);
    auto* stashDropButton = iconButton(QStringLiteral("close"), tr("Drop Stash"), stashTab);
    stashToolbar->addWidget(stashDropButton);
    stashToolbar->addStretch(1);
    stashLayout->addLayout(stashToolbar);

    auto* stashSplitter = new QSplitter(Qt::Vertical, stashTab);
    m_stashList = ui::tree({tr("Stashes")}, stashSplitter);
    m_stashList->setObjectName(QStringLiteral("gitStashList"));
    m_stashList->setHeaderHidden(true);
    m_stashList->setUniformRowHeights(true);
    m_stashDiff = new DiffViewer(stashSplitter);
    m_stashDiff->setObjectName(QStringLiteral("gitStashDiff"));
    stashSplitter->addWidget(m_stashList);
    stashSplitter->addWidget(m_stashDiff);
    stashSplitter->setStretchFactor(0, 1);
    stashSplitter->setStretchFactor(1, 2);
    stashLayout->addWidget(stashSplitter, 1);

    m_commitTabs->addTab(stashTab, tr("Stash"));
    commitPageLayout->addWidget(m_commitTabs, 1);

    // Git page: commit history and blame, mirroring IntelliJ's Git tool
    // window.
    m_gitPage = new QWidget(this);
    auto* gitPageLayout = new QVBoxLayout(m_gitPage);
    gitPageLayout->setContentsMargins(0, 0, 0, 0);
    gitPageLayout->setSpacing(2);

    m_historyTabs = new WheelSafeTabWidget(m_gitPage);

    auto* logPage = new QWidget(m_historyTabs);
    auto* logLayout = new QVBoxLayout(logPage);
    logLayout->setContentsMargins(0, 0, 0, 0);
    logLayout->setSpacing(2);

    auto* logToolbar = new QHBoxLayout;
    logToolbar->setContentsMargins(4, 2, 4, 2);
    logToolbar->setSpacing(2);
    auto* refreshLogButton = iconButton(QStringLiteral("refresh"), tr("Refresh"), logPage);
    logToolbar->addWidget(refreshLogButton);
    logToolbar->addStretch(1);
    logLayout->addLayout(logToolbar);

    auto* logSplitter = new QSplitter(Qt::Horizontal, logPage);

    // Branch tree: local, remote and tag refs. Selecting one filters the log.
    m_branchTree = ui::tree({tr("Branches")}, logSplitter);
    m_branchTree->setObjectName(QStringLiteral("gitBranchTree"));
    m_branchTree->setHeaderHidden(true);
    m_branchTree->setMinimumWidth(140);

    m_commitGraph = new CommitGraphList(logSplitter);
    m_commitGraph->setObjectName(QStringLiteral("gitCommitGraph"));

    // Details pane: commit metadata and message, changed files and the diff.
    auto* detailsPane = new QWidget(logSplitter);
    auto* detailsLayout = new QVBoxLayout(detailsPane);
    detailsLayout->setContentsMargins(4, 2, 4, 2);
    detailsLayout->setSpacing(2);

    m_commitSubject = ui::label({}, ui::LabelRole::Title, detailsPane);
    m_commitSubject->setObjectName(QStringLiteral("commitDetailsSubject"));
    m_commitSubject->setWordWrap(true);
    detailsLayout->addWidget(m_commitSubject);

    m_commitMeta = ui::label({}, ui::LabelRole::Hint, detailsPane);
    m_commitMeta->setObjectName(QStringLiteral("commitDetailsMeta"));
    m_commitMeta->setWordWrap(true);
    detailsLayout->addWidget(m_commitMeta);

    m_commitMessageView = new QPlainTextEdit(detailsPane);
    m_commitMessageView->setObjectName(QStringLiteral("commitDetailsMessage"));
    m_commitMessageView->setReadOnly(true);
    m_commitMessageView->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_commitMessageView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_commitMessageView->document()->setDocumentMargin(0);
    detailsLayout->addWidget(m_commitMessageView);

    m_commitFiles = ui::tree({tr("Files")}, detailsPane);
    m_commitFiles->setObjectName(QStringLiteral("commitDetailsFiles"));
    m_commitFiles->setHeaderHidden(true);
    m_commitFiles->setUniformRowHeights(true);
    m_commitFiles->setIconSize(QSize(16, 16));
    detailsLayout->addWidget(m_commitFiles, 1);

    logSplitter->addWidget(m_branchTree);
    logSplitter->addWidget(m_commitGraph);
    logSplitter->addWidget(detailsPane);
    logSplitter->setStretchFactor(0, 1);
    logSplitter->setStretchFactor(1, 3);
    logSplitter->setStretchFactor(2, 3);
    logLayout->addWidget(logSplitter, 1);
    m_historyTabs->addTab(logPage, tr("Log"));

    m_blameView = new QPlainTextEdit(m_historyTabs);
    m_blameView->setReadOnly(true);
    m_blameView->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_blameView->setPlaceholderText(tr("Run Git Blame on a file."));
    m_historyTabs->addTab(m_blameView, tr("Blame"));

    gitPageLayout->addWidget(m_historyTabs, 1);

    connect(checkoutButton, &QToolButton::clicked, this, &GitPanel::checkoutSelectedBranch);
    connect(newBranchButton, &QToolButton::clicked, this, &GitPanel::createBranch);
    connect(refreshButton, &QToolButton::clicked, this, &GitPanel::refresh);
    connect(rollbackButton, &QToolButton::clicked, this, &GitPanel::rollbackSelected);
    connect(groupButton, &QToolButton::toggled, this, [this](bool grouped) {
        m_groupByDirectory = grouped;
        rebuildChangesTree();
    });
    connect(commitButton, &QPushButton::clicked, this, [this] { commitSelected(false); });
    connect(commitPushButton, &QPushButton::clicked, this, [this] { commitSelected(true); });
    connect(m_amendAction, &QAction::toggled, m_amendCheck, &QCheckBox::setChecked);
    connect(m_amendCheck, &QCheckBox::toggled, m_amendAction, &QAction::setChecked);
    connect(m_signOffAction, &QAction::toggled, this, [this](bool checked) { m_signOff = checked; });
    connect(m_messageHistoryButton, &QToolButton::clicked, this, &GitPanel::showMessageHistory);
    connect(m_commitTabs, &QTabWidget::currentChanged, this, [this](int) {
        if (m_commitTabs->currentWidget() &&
            m_commitTabs->currentWidget()->objectName() == QStringLiteral("commitStashPage")) {
            m_service->requestStashes();
        }
    });
    connect(stashRefreshButton, &QToolButton::clicked, m_service, &GitService::requestStashes);
    connect(stashPushButton, &QToolButton::clicked, this, &GitPanel::stashChanges);
    connect(stashPopButton, &QToolButton::clicked, this, &GitPanel::popSelectedStash);
    connect(stashDropButton, &QToolButton::clicked, this, &GitPanel::dropSelectedStash);
    connect(m_stashList, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem*, QTreeWidgetItem*) { showSelectedStash(); });
    connect(m_aiMessageButton, &QToolButton::clicked, this, &GitPanel::generateCommitMessage);
    connect(m_aiSettingsButton, &QToolButton::clicked, this, &GitPanel::openCommitMessageSettings);
    connect(&SettingsService::instance(), &SettingsService::changed, this, &GitPanel::updateCommitMessageModelLabel);
    updateCommitMessageModelLabel();
    connect(m_changes, &QTreeWidget::itemChanged, this, &GitPanel::onChangesItemChanged);
    connect(m_changes, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
        if (current) {
            openDiffInEditor(current->data(0, Qt::UserRole).toString());
        }
    });
    connect(m_changes, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (item) {
            openDiffInEditor(item->data(0, Qt::UserRole).toString());
        }
    });
    connect(refreshLogButton, &QToolButton::clicked, this, [this] {
        m_service->requestBranchTree();
        m_service->requestLog(200);
    });
    connect(m_commitGraph, &CommitGraphList::commitSelected, this,
            [this](const QString& hash) { m_service->requestCommitDetails(hash); });
    connect(m_commitGraph, &CommitGraphList::commitActivated, this, [this](const QString& hash) {
        m_pendingCommitDiffOpenHash = hash;
        m_service->requestCommitDiff(hash);
    });
    connect(m_branchTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) {
            return;
        }
        const QVariant revision = item->data(0, Qt::UserRole);
        if (!revision.isValid()) {
            return;
        }
        m_service->requestLog(200, revision.toString());
    });
    connect(m_commitFiles, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
        if (current) {
            openCommitFileDiff(current->data(0, Qt::UserRole).toString());
        }
    });
    connect(m_commitFiles, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (item) {
            openCommitFileDiff(item->data(0, Qt::UserRole).toString());
        }
    });
    connect(m_stagedCheck, &QCheckBox::toggled, this, [this](bool) {
        m_loadedDiffPath.clear();
        requestCurrentDiff();
    });
    connect(stageHunkButton, &QToolButton::clicked, this, &GitPanel::stageSelectedHunk);
    connect(stageFileButton, &QToolButton::clicked, this, &GitPanel::stageSelectedFile);
    connect(markResolvedButton, &QToolButton::clicked, this, &GitPanel::markResolved);

    connect(m_service, &GitService::statusReady, this, &GitPanel::updateStatus);
    connect(m_service, &GitService::fileAtHeadReady, this, &GitPanel::gutterBaseReady);
    connect(m_service, &GitService::branchesReady, this, &GitPanel::updateBranches);
    connect(m_service, &GitService::branchTreeReady, this, &GitPanel::updateBranchTree);
    connect(m_service, &GitService::logReady, this, &GitPanel::updateLog);
    connect(m_service, &GitService::diffReady, this, &GitPanel::handleLoadedDiff);
    connect(m_service, &GitService::commitDiffReady, this, [this](const QString& hash, const QString& diff) {
        if (hash == m_pendingCommitDiffOpenHash) {
            m_pendingCommitDiffOpenHash.clear();
            emit openDiffRequested(hash.left(8), diff);
        }
    });
    connect(m_service, &GitService::commitDetailsReady, this, &GitPanel::updateCommitDetails);
    connect(m_service, &GitService::stashesReady, this, &GitPanel::updateStashes);
    connect(m_service, &GitService::stashDiffReady, this,
            [this](const QString&, const QString& diff) { m_stashDiff->setDiff(diff); });
    connect(m_service, &GitService::commitFileDiffReady, this,
            [this](const QString& hash, const QString& path, const QString& diff) {
                if (hash == m_pendingCommitDiffHash && path == m_pendingCommitDiffPath) {
                    m_pendingCommitDiffHash.clear();
                    m_pendingCommitDiffPath.clear();
                    emit openDiffRequested(QStringLiteral("%1 %2").arg(hash.left(8), path),
                                           diff.isEmpty() ? tr("No textual changes for %1").arg(path) : diff);
                }
            });
    connect(m_service, &GitService::blameReady, this, [this](const QString&, const QVector<GitBlameLine>& lines) {
        QStringList output;
        for (const GitBlameLine& line : lines) {
            output.append(QStringLiteral("%1 %2 %3  %4")
                              .arg(line.line, 5)
                              .arg(line.hash)
                              .arg(line.author.left(16), -16)
                              .arg(line.text));
        }
        m_blameView->setPlainText(output.join(QLatin1Char('\n')));
    });
    connect(m_service, &GitService::operationFinished, this, [this](bool success, const QString& message) {
        m_messageLabel->setText(message);
        const bool committed = m_commitPending && success;
        const bool pushAfterCommit = committed && m_pushAfterCommit;
        m_commitPending = false;
        m_pushAfterCommit = false;
        if (committed) {
            m_commitMessage->clear();
            m_service->requestLog(200);
            if (pushAfterCommit) {
                // Defer the dialog so it does not run inside the git process's
                // finished handler.
                QTimer::singleShot(0, this, [this] { requestPush(); });
            }
        } else if (!success) {
            NotificationService::instance().notify(QStringLiteral("error"), tr("Git"), message);
        }
    });
}

GitPanel::~GitPanel() { stopCommitMessageGeneration(false); }

QString GitPanel::repositoryRoot() const { return m_service->repositoryRoot(); }

const QVector<GitFileStatus>& GitPanel::fileStatuses() const { return m_files; }

void GitPanel::setProjectRoot(const QString& root)
{
    m_projectRoot = root;
    setRepositoryRoot(root);
}

void GitPanel::followFile(const QString& path)
{
    m_pendingFollowPath = path;
    if (!m_followTimer) {
        m_followTimer = new QTimer(this);
        m_followTimer->setSingleShot(true);
        m_followTimer->setInterval(120);
        connect(m_followTimer, &QTimer::timeout, this, [this] {
            const QString path = m_pendingFollowPath;
            const QString base = path.isEmpty() ? m_projectRoot : QFileInfo(path).absolutePath();
            if (base.isEmpty()) {
                return;
            }

            const int generation = ++m_followGeneration;
            m_service->runCommand(
                {QStringLiteral("-C"), base, QStringLiteral("rev-parse"), QStringLiteral("--show-toplevel")},
                [this, generation](int code, const QByteArray& output, const QByteArray&) {
                    if (generation != m_followGeneration || code != 0) {
                        return;
                    }
                    const QString root = QString::fromUtf8(output).trimmed();
                    if (!root.isEmpty() && root != m_service->repositoryRoot()) {
                        setRepositoryRoot(root);
                    }
                });
        });
    }
    m_followTimer->start();
}

void GitPanel::setRepositoryRoot(const QString& root)
{
    if (root != m_service->repositoryRoot()) {
        m_currentBranch.clear();
        m_statusBranch.clear();
        m_files.clear();
        if (m_editorBranchWidget) {
            m_editorBranchWidget->clear();
        }
    }
    m_service->setRepositoryRoot(root);
    refresh();
    watchRepositoryPaths();
    emit statusUpdated();
}

void GitPanel::scheduleStatusRefresh()
{
    if (m_statusRefreshTimer) {
        m_statusRefreshTimer->start();
    }
}

void GitPanel::requestGutterBase(const QString& path) { m_service->requestFileAtHead(path); }

void GitPanel::watchRepositoryPaths()
{
    if (!m_fsWatcher) {
        return;
    }

    QStringList desired;
    const QString root = m_service->repositoryRoot();
    if (!root.isEmpty() && QFileInfo(root).isDir()) {
        desired.append(root);

        QStringList directories;
        for (const GitFileStatus& file : m_files) {
            const QString absolute =
                QFileInfo(file.path).isAbsolute() ? file.path : root + QLatin1Char('/') + file.path;
            const QFileInfo info(absolute);
            if (!directories.contains(info.absolutePath())) {
                directories.append(info.absolutePath());
            }
            if (info.exists() && !desired.contains(info.absoluteFilePath())) {
                desired.append(info.absoluteFilePath());
            }
        }
        for (const QString& directory : directories) {
            if (QFileInfo(directory).isDir() && !desired.contains(directory)) {
                desired.append(directory);
            }
        }
    }

    const QStringList watched = m_fsWatcher->files() + m_fsWatcher->directories();
    for (const QString& path : watched) {
        if (!desired.contains(path)) {
            m_fsWatcher->removePath(path);
        }
    }

    const QStringList current = m_fsWatcher->files() + m_fsWatcher->directories();
    for (const QString& path : desired) {
        if (!current.contains(path)) {
            m_fsWatcher->addPath(path);
        }
    }
}

void GitPanel::refresh()
{
    m_messageLabel->clear();
    m_service->refreshStatus();
    m_service->requestBranches();
    m_service->requestBranchTree();
    m_service->requestLog(200);
    m_service->requestStashes();

    m_service->runCommand({QStringLiteral("config"), QStringLiteral("user.name")},
                          [this](int code, const QByteArray& output, const QByteArray&) {
                              m_authorName = code == 0 ? QString::fromUtf8(output).trimmed() : QString();
                              updateAuthorLabel();
                          });
    m_service->runCommand({QStringLiteral("config"), QStringLiteral("user.email")},
                          [this](int code, const QByteArray& output, const QByteArray&) {
                              m_authorEmail = code == 0 ? QString::fromUtf8(output).trimmed() : QString();
                              updateAuthorLabel();
                          });
}

void GitPanel::updateAuthorLabel()
{
    if (!m_authorLabel) {
        return;
    }

    QString author = m_authorName;
    if (!m_authorEmail.isEmpty()) {
        author = author.isEmpty() ? m_authorEmail : QStringLiteral("%1 <%2>").arg(author, m_authorEmail);
    }
    m_authorLabel->setText(author.isEmpty() ? QString() : tr("Author: %1").arg(author));
    m_authorLabel->setVisible(!author.isEmpty());
}

QWidget* GitPanel::branchWidget() const { return m_branchWidget; }

GitBranchWidget* GitPanel::editorBranchWidget() const { return m_editorBranchWidget; }

QWidget* GitPanel::commitWidget() const { return m_commitPage; }

QWidget* GitPanel::gitWidget() const { return m_gitPage; }

void GitPanel::showBlame(const QString& path)
{
    m_historyTabs->setCurrentWidget(m_blameView);
    m_blameView->setPlainText(tr("Loading blame for %1...").arg(path));
    m_service->requestBlame(path);
}

void GitPanel::openDiffInEditor(const QString& path)
{
    if (path.isEmpty()) {
        return;
    }

    // Only reuse the loaded diff when it belongs to this file, otherwise the
    // editor would show the previous file's content.
    m_pendingDiffPath = path;
    if (path == m_loadedDiffPath) {
        m_pendingDiffPath.clear();
        emit openDiffRequested(path, m_diff->diff());
    } else {
        showDiff(path);
    }
}

void GitPanel::openCommitFileDiff(const QString& path)
{
    if (path.isEmpty() || m_commitDetailsHash.isEmpty()) {
        return;
    }
    m_pendingCommitDiffHash = m_commitDetailsHash;
    m_pendingCommitDiffPath = path;
    m_service->requestCommitFileDiff(m_pendingCommitDiffHash, m_pendingCommitDiffPath);
}

void GitPanel::showDiff(const QString& path)
{
    m_currentDiffPath = path;
    m_currentDiffStaged = m_stagedCheck && m_stagedCheck->isChecked();

    // Untracked files have no git diff; show their content as an added file.
    if (!m_currentDiffStaged) {
        for (const GitFileStatus& file : m_files) {
            if (file.path == path && file.kind == QStringLiteral("Untracked")) {
                showUntrackedDiff(path);
                return;
            }
        }
    }

    // The commit page lists everything that can be committed, including files
    // whose changes are already staged. Comparing against HEAD keeps those
    // files visible instead of showing an empty worktree diff.
    m_service->requestDiff(path, m_currentDiffStaged, !m_currentDiffStaged);
}

void GitPanel::showUntrackedDiff(const QString& path)
{
    QFile file(m_service->repositoryRoot() + QLatin1Char('/') + path);
    if (!file.open(QIODevice::ReadOnly)) {
        handleLoadedDiff(path, tr("Cannot open %1").arg(path));
        return;
    }

    QStringList lines = QString::fromUtf8(file.read(200000)).split(QLatin1Char('\n'));
    if (!lines.isEmpty() && lines.last().isEmpty()) {
        lines.removeLast();
    }

    // Keep the git header: the side-by-side parser only starts a file on
    // "diff --git" and would otherwise render an empty comparison.
    QString diff = QStringLiteral("diff --git a/%1 b/%1\nnew file mode 100644\n--- /dev/null\n+++ b/%1\n"
                                  "@@ -0,0 +1,%2 @@\n")
                       .arg(path)
                       .arg(lines.size());
    for (const QString& line : lines) {
        diff += QLatin1Char('+') + line + QLatin1Char('\n');
    }
    handleLoadedDiff(path, diff);
}

void GitPanel::handleLoadedDiff(const QString& path, const QString& diff)
{
    m_loadedDiffPath = path;
    m_diff->setDiff(diff);
    if (path == m_pendingDiffPath) {
        m_pendingDiffPath.clear();
        emit openDiffRequested(path, diff.isEmpty() ? tr("No textual changes for %1").arg(path) : diff);
    }
}

void GitPanel::requestCurrentDiff()
{
    if (m_currentDiffPath.isEmpty()) {
        return;
    }

    m_currentDiffStaged = m_stagedCheck && m_stagedCheck->isChecked();
    m_service->requestDiff(m_currentDiffPath, m_currentDiffStaged, !m_currentDiffStaged);
}

void GitPanel::stageSelectedHunk()
{
    if (m_currentDiffPath.isEmpty()) {
        return;
    }

    const QVector<FileDiff> files = parseUnifiedDiff(m_diff->diff());
    if (files.isEmpty() || files.first().hunks.isEmpty()) {
        m_messageLabel->setText(tr("No hunk to stage"));
        return;
    }

    const FileDiff& file = files.first();
    int hunkIndex = 0;
    if (file.hunks.size() > 1) {
        // Without a diff preview there is no cursor to pick a hunk from, so
        // offer the hunks in a menu.
        QMenu menu(this);
        for (int i = 0; i < file.hunks.size(); ++i) {
            menu.addAction(file.hunks.at(i).header)->setData(i);
        }
        QAction* chosen = menu.exec(QCursor::pos());
        if (!chosen) {
            return;
        }
        hunkIndex = chosen->data().toInt();
    }

    const QString patch = buildHunkPatch(file, {hunkIndex});
    if (patch.isEmpty()) {
        return;
    }

    QStringList arguments{QStringLiteral("apply"), QStringLiteral("--cached")};
    if (m_currentDiffStaged) {
        arguments.append(QStringLiteral("--reverse"));
    }

    m_service->runCommand(arguments, patch.toUtf8(), [this](int code, const QByteArray&, const QByteArray& error) {
        m_messageLabel->setText(code == 0 ? tr("Hunk applied") : QString::fromUtf8(error));
        if (code == 0) {
            m_service->refreshStatus();
            requestCurrentDiff();
        }
    });
}

void GitPanel::stageSelectedFile()
{
    if (m_currentDiffPath.isEmpty()) {
        return;
    }

    const QStringList arguments = m_currentDiffStaged
                                      ? QStringList{QStringLiteral("restore"), QStringLiteral("--staged"),
                                                    QStringLiteral("--"), m_currentDiffPath}
                                      : QStringList{QStringLiteral("add"), QStringLiteral("--"), m_currentDiffPath};

    m_service->runCommand(arguments, [this](int code, const QByteArray&, const QByteArray& error) {
        m_messageLabel->setText(code == 0 ? tr("File updated") : QString::fromUtf8(error));
        if (code == 0) {
            m_service->refreshStatus();
            requestCurrentDiff();
        }
    });
}

void GitPanel::markResolved()
{
    if (m_currentDiffPath.isEmpty()) {
        return;
    }

    bool conflict = false;
    for (const GitFileStatus& file : m_files) {
        if (file.path == m_currentDiffPath && file.kind == QStringLiteral("Conflict")) {
            conflict = true;
        }
    }

    const auto stage = [this] {
        m_service->runCommand({QStringLiteral("add"), QStringLiteral("--"), m_currentDiffPath},
                              [this](int code, const QByteArray&, const QByteArray& error) {
                                  m_messageLabel->setText(code == 0 ? tr("Marked resolved") : QString::fromUtf8(error));
                                  if (code == 0) {
                                      m_service->refreshStatus();
                                  }
                              });
    };

    if (!conflict) {
        stage();
        return;
    }

    const QString root = m_service->repositoryRoot();
    const QString absolute =
        QFileInfo(m_currentDiffPath).isAbsolute() ? m_currentDiffPath : root + QLatin1Char('/') + m_currentDiffPath;

    QFile file(absolute);
    if (!file.open(QIODevice::ReadOnly)) {
        m_messageLabel->setText(tr("Cannot open %1").arg(absolute));
        return;
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();

    const ConflictDocument document = parseConflicts(text);
    if (!document.conflicts.isEmpty()) {
        ConflictResolutionDialog dialog(m_currentDiffPath, document, this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }

        const QString resolved = resolveConflicts(document, dialog.choices());
        QFile output(absolute);
        if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            m_messageLabel->setText(tr("Cannot write %1").arg(absolute));
            return;
        }
        output.write(resolved.toUtf8());
        output.close();
    }

    stage();
}

void GitPanel::updateBranchWidgetCurrent()
{
    if (!m_editorBranchWidget) {
        return;
    }
    // `git branch` prints nothing in a repository without commits, so fall
    // back to the HEAD reported by `git status --branch`.
    const QString branch = !m_currentBranch.isEmpty() ? m_currentBranch : m_statusBranch;
    m_editorBranchWidget->setCurrentBranch(branch == QStringLiteral("(detached)") ? QString() : branch);
}

void GitPanel::updateStatus(const GitStatus& status)
{
    m_statusBranch = status.branch;
    updateBranchWidgetCurrent();
    m_files = status.files;
    m_loadedDiffPath.clear();
    rebuildChangesTree();
    watchRepositoryPaths();

    if (m_files.isEmpty()) {
        m_diff->setDiff(tr("Working tree clean."));
    }
    emit statusUpdated();
}

QColor GitPanel::colorForKind(const QString& kind) const
{
    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    if (kind == QStringLiteral("Added")) {
        return tokens.vcsAdded;
    }
    if (kind == QStringLiteral("Deleted")) {
        return tokens.vcsDeleted;
    }
    if (kind == QStringLiteral("Untracked")) {
        return tokens.vcsUntracked;
    }
    if (kind == QStringLiteral("Conflict")) {
        return tokens.vcsConflict;
    }
    if (kind == QStringLiteral("Renamed")) {
        return tokens.vcsRenamed;
    }
    if (kind == QStringLiteral("Ignored")) {
        return tokens.vcsIgnored;
    }
    return tokens.vcsModified;
}

QColor GitPanel::colorForStatusCode(const QString& status) const
{
    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    const QChar code = status.isEmpty() ? QLatin1Char('M') : status.at(0);
    switch (code.unicode()) {
    case 'A':
        return tokens.vcsAdded;
    case 'D':
        return tokens.vcsDeleted;
    case 'R':
    case 'C':
        return tokens.vcsRenamed;
    case 'U':
        return tokens.vcsConflict;
    default:
        return tokens.vcsModified;
    }
}

void GitPanel::rebuildChangesTree()
{
    if (!m_changes) {
        return;
    }

    const QHash<QString, bool> previous = m_included;
    m_updatingTree = true;
    m_changes->clear();
    m_included.clear();

    const auto addGroup = [this, &previous](const QString& title, const QVector<const GitFileStatus*>& groupFiles) {
        if (groupFiles.isEmpty()) {
            return;
        }

        auto* group = new QTreeWidgetItem(m_changes);
        group->setText(0, QStringLiteral("%1 (%2)").arg(title).arg(groupFiles.size()));
        group->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        group->setCheckState(0, Qt::Checked);
        group->setFirstColumnSpanned(true);

        QHash<QString, QTreeWidgetItem*> directories;
        for (const GitFileStatus* file : groupFiles) {
            QTreeWidgetItem* parent = group;
            if (m_groupByDirectory) {
                QString accumulated;
                const QString directory = QFileInfo(file->path).path();
                const QStringList parts = directory == QLatin1String(".")
                                              ? QStringList()
                                              : directory.split(QLatin1Char('/'), Qt::SkipEmptyParts);
                for (const QString& part : parts) {
                    accumulated = accumulated.isEmpty() ? part : accumulated + QLatin1Char('/') + part;
                    auto it = directories.find(accumulated);
                    if (it == directories.end()) {
                        auto* directory = new QTreeWidgetItem(parent);
                        directory->setText(0, part);
                        directory->setIcon(0, IconRegistry::instance().icon(QStringLiteral("folder")));
                        directory->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
                        directory->setCheckState(0, Qt::Checked);
                        directory->setFirstColumnSpanned(true);
                        directories.insert(accumulated, directory);
                        parent = directory;
                    } else {
                        parent = *it;
                    }
                }
            }

            auto* item = new QTreeWidgetItem(parent);
            item->setText(0, QFileInfo(file->path).fileName());
            item->setIcon(0, IconRegistry::instance().fileIcon(file->path));
            item->setToolTip(0, QStringLiteral("%1\n%2").arg(file->path, file->kind));
            item->setData(0, Qt::UserRole, file->path);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            item->setCheckState(0, previous.value(file->path, true) ? Qt::Checked : Qt::Unchecked);
            item->setForeground(0, colorForKind(file->kind));
            m_included.insert(file->path, item->checkState(0) == Qt::Checked);
        }
    };

    QVector<const GitFileStatus*> changes;
    QVector<const GitFileStatus*> untracked;
    for (const GitFileStatus& file : m_files) {
        (file.kind == QStringLiteral("Untracked") ? untracked : changes).append(&file);
    }
    addGroup(tr("Changes"), changes);
    addGroup(tr("Unversioned Files"), untracked);

    m_changes->expandAll();
    m_updatingTree = false;
    updateGenerateButton();
    updateCommitLegend();
}

void GitPanel::onChangesItemChanged(QTreeWidgetItem* item, int column)
{
    if (m_updatingTree || column != 0 || !item) {
        return;
    }

    const bool checked = item->checkState(0) == Qt::Checked;
    m_updatingTree = true;

    const auto apply = [&](auto&& self, QTreeWidgetItem* node) -> void {
        for (int i = 0; i < node->childCount(); ++i) {
            QTreeWidgetItem* child = node->child(i);
            child->setCheckState(0, checked ? Qt::Checked : Qt::Unchecked);
            const QString path = child->data(0, Qt::UserRole).toString();
            if (path.isEmpty()) {
                self(self, child);
            } else {
                m_included[path] = checked;
            }
        }
    };

    const QString path = item->data(0, Qt::UserRole).toString();
    if (path.isEmpty()) {
        apply(apply, item);
    } else {
        m_included[path] = checked;
    }

    m_updatingTree = false;
    updateGenerateButton();
    updateCommitLegend();
}

QStringList GitPanel::checkedPaths() const
{
    QStringList paths;
    for (auto it = m_included.cbegin(); it != m_included.cend(); ++it) {
        if (it.value()) {
            paths.append(it.key());
        }
    }
    paths.sort();
    return paths;
}

QStringList GitPanel::selectedPaths() const
{
    QStringList paths;
    if (!m_changes) {
        return paths;
    }
    for (QTreeWidgetItem* item : m_changes->selectedItems()) {
        const QString path = item->data(0, Qt::UserRole).toString();
        if (!path.isEmpty()) {
            paths.append(path);
        }
    }
    paths.sort();
    return paths;
}

void GitPanel::commitSelected(bool push)
{
    const QString message = m_commitMessage->toPlainText().trimmed();
    if (message.isEmpty()) {
        m_messageLabel->setText(tr("Commit message required"));
        m_commitMessage->setFocus();
        return;
    }

    const QStringList paths = checkedPaths();
    if (paths.isEmpty()) {
        m_messageLabel->setText(tr("Select at least one file"));
        return;
    }

    m_commitPending = true;
    m_pushAfterCommit = push;
    // The push runs after the commit through requestPush(), which confirms the
    // target branch and the outgoing files first.
    const bool amend = m_amendCheck && m_amendCheck->isChecked();
    m_service->commit(message, paths, amend, m_signOff, false);
}

void GitPanel::requestPush()
{
    GitPushDialog dialog(m_service, m_currentBranch, {}, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    QStringList arguments{QStringLiteral("push")};
    if (dialog.createsUpstream()) {
        arguments << QStringLiteral("-u") << QStringLiteral("origin") << dialog.branch();
    }
    if (dialog.pushTags()) {
        arguments << QStringLiteral("--tags");
    }

    QString remote = QStringLiteral("origin");
    if (!dialog.createsUpstream()) {
        for (const GitBranchRef& ref : m_branchRefs) {
            if (!ref.remote && !ref.tag && ref.name == dialog.branch() && !ref.upstream.isEmpty()) {
                remote = ref.upstream.section(QLatin1Char('/'), 0, 0);
                break;
            }
        }
    }

    m_messageLabel->setText(tr("Pushing..."));
    runGitCommandWithCredentials(
        m_service, this, remote, arguments, [this](int code, const QByteArray&, const QByteArray& error) {
            const QString message = code == 0 ? tr("Pushed") : QString::fromUtf8(error).trimmed();
            m_messageLabel->setText(message);
            if (code != 0) {
                NotificationService::instance().notify(QStringLiteral("error"), tr("Git"), message);
            }
            m_service->refreshStatus();
            m_service->requestLog(200);
        });
}

void GitPanel::setRestricted(bool restricted)
{
    m_restricted = restricted;
    updateGenerateButton();
}

void GitPanel::updateGenerateButton()
{
    if (!m_aiMessageButton) {
        return;
    }

    const bool hasModel = !SettingsService::instance().settings().commitMessageModel.isEmpty();
    const QString iconName = m_aiGenerating ? QStringLiteral("stop") : QStringLiteral("ai");
    m_aiMessageButton->setIcon(IconRegistry::instance().icon(iconName));
    m_aiMessageButton->setEnabled(m_aiGenerating || (!m_restricted && hasModel && !checkedPaths().isEmpty()));
    if (m_aiGenerating) {
        m_aiMessageButton->setToolTip(tr("Stop Commit Message Generation"));
    } else if (m_restricted) {
        m_aiMessageButton->setToolTip(tr("Trust the project to use AI agents"));
    } else if (!hasModel) {
        m_aiMessageButton->setToolTip(tr("Configure a commit message model first"));
    } else {
        m_aiMessageButton->setToolTip(tr("Generate Commit Message with AI"));
    }
    if (m_aiSettingsButton) {
        m_aiSettingsButton->setEnabled(!m_restricted);
        m_aiSettingsButton->setToolTip(m_restricted ? tr("Trust the project to use AI agents")
                                                    : tr("Commit Message Settings"));
    }
}

void GitPanel::openCommitMessageSettings()
{
    const QString root = m_service->repositoryRoot().isEmpty() ? m_projectRoot : m_service->repositoryRoot();
    CommitMessageSettingsDialog dialog(root, this);
    dialog.exec();
    updateCommitMessageModelLabel();
}

void GitPanel::updateCommitMessageModelLabel()
{
    if (!m_aiModelLabel) {
        return;
    }

    const Settings& settings = SettingsService::instance().settings();
    const QString label = commitMessageModelLabel(settings);
    m_aiModelLabel->setText(label);
    m_aiModelLabel->setVisible(!label.isEmpty());
    m_aiModelLabel->setToolTip(settings.commitMessageModel);
    updateGenerateButton();
}

void GitPanel::generateCommitMessage()
{
    if (m_aiGenerating) {
        stopCommitMessageGeneration();
        m_messageLabel->setText(tr("Commit message generation stopped"));
        return;
    }

    const QStringList paths = checkedPaths();
    if (paths.isEmpty()) {
        m_messageLabel->setText(tr("Select at least one file"));
        return;
    }

    if (SettingsService::instance().settings().commitMessageModel.isEmpty()) {
        m_messageLabel->setText(tr("Configure a commit message model first"));
        return;
    }

    QStringList tracked;
    QStringList untracked;
    for (const GitFileStatus& file : m_files) {
        if (paths.contains(file.path)) {
            (file.kind == QStringLiteral("Untracked") ? untracked : tracked).append(file.path);
        }
    }

    const int generation = ++m_aiGeneration;
    m_aiGenerating = true;
    m_aiBuffer.clear();
    updateGenerateButton();

    const auto startGeneration = [this, untracked, generation](const QString& diff) {
        if (generation != m_aiGeneration) {
            return;
        }
        QString context = diff;
        for (const QString& path : untracked) {
            QFile file(m_service->repositoryRoot() + QLatin1Char('/') + path);
            if (!file.open(QIODevice::ReadOnly)) {
                continue;
            }
            context +=
                QStringLiteral("\n--- unversioned file: %1 ---\n%2").arg(path, QString::fromUtf8(file.read(20000)));
        }

        if (context.trimmed().isEmpty()) {
            m_messageLabel->setText(tr("No changes to describe"));
            stopCommitMessageGeneration();
            return;
        }

        startCommitMessageGeneration(context, generation);
    };

    if (tracked.isEmpty()) {
        startGeneration({});
        return;
    }

    QStringList arguments{QStringLiteral("diff"), QStringLiteral("HEAD"), QStringLiteral("--")};
    arguments.append(tracked);
    m_service->runCommand(
        arguments, [this, startGeneration, generation](int code, const QByteArray& output, const QByteArray& error) {
            if (generation != m_aiGeneration) {
                return;
            }
            if (code != 0) {
                m_messageLabel->setText(QString::fromUtf8(error).trimmed());
                stopCommitMessageGeneration();
                return;
            }
            startGeneration(QString::fromUtf8(output));
        });
}

void GitPanel::startCommitMessageGeneration(const QString& context, int generation)
{
    const Settings& settings = SettingsService::instance().settings();
    if (settings.commitMessageModel.isEmpty()) {
        m_messageLabel->setText(tr("Configure a commit message model first"));
        stopCommitMessageGeneration();
        return;
    }

    const QVector<AcpAgentConfig> configs = commitMessageAgentConfigs();
    int index = 0;
    for (int i = 0; i < configs.size(); ++i) {
        if (configs.at(i).id == settings.commitMessageAgent) {
            index = i;
            break;
        }
    }
    if (configs.isEmpty()) {
        m_messageLabel->setText(tr("No ACP agent available"));
        stopCommitMessageGeneration();
        return;
    }

    AcpAgentConfig config = configs.at(index);
    config.workingDirectory = m_service->repositoryRoot().isEmpty() ? m_projectRoot : m_service->repositoryRoot();

    m_aiContext = context;
    m_aiBuffer.clear();
    m_aiClient = new AcpClient(this);

    connect(m_aiClient, &AcpClient::ready, this, [this, generation, settings](const QString&) {
        if (generation != m_aiGeneration || !m_aiClient) {
            return;
        }
        m_messageLabel->setText(tr("Generating commit message..."));
        m_aiClient->setModel(settings.commitMessageModel);
        // Switching models can reset the effort level, so set the cheapest one
        // after the model and before the prompt.
        const QString lowestId = lowestThoughtLevelId(m_aiClient->availableThoughtLevels());
        if (!lowestId.isEmpty()) {
            m_aiClient->setThoughtLevel(lowestId, true);
        }
        m_aiClient->sendPrompt(buildCommitMessagePrompt(settings.commitMessagePrompt, m_aiContext));
    });
    connect(m_aiClient, &AcpClient::messageChunk, this, [this, generation](const QString& text) {
        if (generation == m_aiGeneration) {
            m_aiBuffer.append(text);
        }
    });
    connect(m_aiClient, &AcpClient::promptFinished, this, [this, generation](const QString&) {
        if (generation != m_aiGeneration) {
            return;
        }
        const QString message = cleanCommitMessage(m_aiBuffer);
        m_aiBuffer.clear();
        stopCommitMessageGeneration();
        if (message.isEmpty()) {
            m_messageLabel->setText(tr("The agent returned an empty message"));
            return;
        }
        m_commitMessage->setPlainText(message);
        m_messageLabel->setText(tr("Commit message generated"));
    });
    connect(m_aiClient, &AcpClient::permissionRequested, this,
            [this, generation](const QJsonValue& requestId, const QJsonObject& toolCall, const QJsonArray& options) {
                if (generation != m_aiGeneration) {
                    return;
                }
                // Generation must not touch the project, so deny any tool request.
                QString optionId;
                for (const QJsonValue& value : options) {
                    const QJsonObject option = value.toObject();
                    const QString id = option.value(QStringLiteral("optionId")).toString();
                    const QString kind = option.value(QStringLiteral("kind")).toString();
                    const QString name = option.value(QStringLiteral("name")).toString();
                    if (kind.startsWith(QStringLiteral("reject")) ||
                        id.contains(QStringLiteral("reject"), Qt::CaseInsensitive) ||
                        name.contains(QStringLiteral("reject"), Qt::CaseInsensitive) ||
                        name.contains(QStringLiteral("deny"), Qt::CaseInsensitive)) {
                        optionId = id;
                        break;
                    }
                }
                m_messageLabel->setText(
                    tr("Denied a tool request: %1").arg(toolCall.value(QStringLiteral("title")).toString()));
                if (!m_aiClient) {
                    return;
                }
                if (optionId.isEmpty()) {
                    m_aiClient->cancelTurn();
                } else {
                    m_aiClient->respondPermission(requestId, optionId);
                }
            });
    connect(m_aiClient, &AcpClient::stateChanged, this, [this, generation](const QString& state) {
        if (generation == m_aiGeneration && (state == QStringLiteral("error") || state == QStringLiteral("stopped"))) {
            stopCommitMessageGeneration();
            m_messageLabel->setText(tr("The agent stopped unexpectedly"));
        }
    });
    connect(m_aiClient, &AcpClient::logMessage, this, [this, generation](const QString& message) {
        if (generation == m_aiGeneration && !message.isEmpty()) {
            m_messageLabel->setText(message);
        }
    });

    QString error;
    if (!m_aiClient->start(config, &error)) {
        m_messageLabel->setText(error.isEmpty() ? tr("Could not start %1").arg(config.name) : error);
        stopCommitMessageGeneration();
        return;
    }

    m_messageLabel->setText(tr("Starting %1...").arg(config.name));
}

void GitPanel::stopCommitMessageGeneration(bool updateUi)
{
    ++m_aiGeneration;
    m_aiGenerating = false;
    if (m_aiClient) {
        m_aiClient->stop();
        m_aiClient->deleteLater();
        m_aiClient = nullptr;
    }
    if (updateUi) {
        updateGenerateButton();
    }
}

void GitPanel::rollbackSelected()
{
    QStringList paths = selectedPaths();
    if (paths.isEmpty()) {
        paths = checkedPaths();
    }
    if (paths.isEmpty()) {
        m_messageLabel->setText(tr("Select files to roll back"));
        return;
    }

    if (QMessageBox::question(this, tr("Rollback Changes"),
                              tr("Revert %n file(s) to the last committed state?\n"
                                 "Unversioned files are deleted.",
                                 "", paths.size()),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    QStringList tracked;
    QStringList untracked;
    for (const GitFileStatus& file : m_files) {
        if (!paths.contains(file.path)) {
            continue;
        }
        (file.kind == QStringLiteral("Untracked") ? untracked : tracked).append(file.path);
    }

    QStringList cleanArguments;
    if (!untracked.isEmpty()) {
        cleanArguments = {QStringLiteral("clean"), QStringLiteral("-f"), QStringLiteral("--")};
        cleanArguments.append(untracked);
    }

    const auto runClean = [this, cleanArguments] {
        if (cleanArguments.isEmpty()) {
            m_service->refreshStatus();
            return;
        }
        m_service->runCommand(cleanArguments, [this](int code, const QByteArray&, const QByteArray& error) {
            if (code != 0) {
                NotificationService::instance().notify(QStringLiteral("error"), tr("Git"),
                                                       QString::fromUtf8(error).trimmed());
            }
            m_service->refreshStatus();
        });
    };

    if (tracked.isEmpty()) {
        runClean();
        return;
    }

    QStringList restoreArguments{QStringLiteral("restore"), QStringLiteral("--staged"), QStringLiteral("--worktree"),
                                 QStringLiteral("--")};
    restoreArguments.append(tracked);
    m_service->runCommand(restoreArguments, [this, runClean](int code, const QByteArray&, const QByteArray& error) {
        if (code != 0) {
            NotificationService::instance().notify(QStringLiteral("error"), tr("Git"),
                                                   QString::fromUtf8(error).trimmed());
            m_service->refreshStatus();
            return;
        }
        runClean();
    });
}

void GitPanel::updateBranches(const QStringList& branches, const QString& current)
{
    const QSignalBlocker blocker(m_branches);
    m_branches->clear();
    m_branches->addItems(branches);
    m_currentBranch = current;

    const int index = m_branches->findText(current);
    if (index >= 0) {
        m_branches->setCurrentIndex(index);
    }
    m_service->requestBranchTree();
    updateBranchWidgetCurrent();
    emit branchChanged(current);
}

void GitPanel::updateLog(const QVector<GitLogEntry>& entries)
{
    m_logEntries = entries;
    if (m_commitGraph) {
        m_commitGraph->setEntries(entries);
    }
    updateLogRefs();
}

void GitPanel::updateLogRefs()
{
    if (!m_commitGraph) {
        return;
    }

    QHash<QString, QVector<GitBranchRef>> refs;
    for (const GitBranchRef& ref : m_branchRefs) {
        refs[ref.hash].append(ref);
    }
    m_commitGraph->setRefs(refs);
}

void GitPanel::updateBranchTree(const QVector<GitBranchRef>& refs)
{
    m_branchRefs = refs;
    if (m_editorBranchWidget) {
        m_editorBranchWidget->setBranchRefs(refs);
    }
    if (!m_branchTree) {
        return;
    }

    m_branchTree->clear();

    auto* all = new QTreeWidgetItem(m_branchTree);
    all->setText(0, tr("All Branches"));
    all->setData(0, Qt::UserRole, QString());

    const auto addGroup = [this](const QString& title, bool remote, bool tag) {
        const QStringList names = [&] {
            QStringList result;
            for (const GitBranchRef& ref : m_branchRefs) {
                if (ref.remote == remote && ref.tag == tag) {
                    result.append(ref.name);
                }
            }
            return result;
        }();
        if (names.isEmpty()) {
            return;
        }

        auto* group = new QTreeWidgetItem(m_branchTree);
        group->setText(0, title);
        for (const QString& name : names) {
            auto* item = new QTreeWidgetItem(group);
            item->setText(0, name);
            item->setData(0, Qt::UserRole, name);
            if (name == m_currentBranch) {
                QFont font = item->font(0);
                font.setBold(true);
                item->setFont(0, font);
            }
        }
    };

    addGroup(tr("Local"), false, false);
    addGroup(tr("Remote"), true, false);
    addGroup(tr("Tags"), false, true);
    m_branchTree->expandAll();

    updateLogRefs();
}

void GitPanel::updateCommitDetails(const GitCommitDetails& details)
{
    m_commitDetailsHash = details.hash;

    const QString subject = details.message.section(QLatin1Char('\n'), 0, 0);
    if (m_commitSubject) {
        m_commitSubject->setText(subject);
    }
    if (m_commitMeta) {
        m_commitMeta->setText(QStringLiteral("%1 · %2 · %3").arg(details.hash.left(10), details.author, details.date));
    }
    if (m_commitMessageView) {
        // The subject is already the title, so show only the message body and
        // size the view to it. This keeps the change tree close to the header.
        QString body = details.message;
        if (body.startsWith(subject)) {
            body = body.mid(subject.size());
        }
        body = body.trimmed();
        m_commitMessageView->setPlainText(body);
        m_commitMessageView->setVisible(!body.isEmpty());
        if (!body.isEmpty()) {
            const int lines = body.count(QLatin1Char('\n')) + 1;
            const int height = lines * m_commitMessageView->fontMetrics().lineSpacing() + 6;
            m_commitMessageView->setFixedHeight(qMin(64, height));
        }
    }
    if (m_commitFiles) {
        const QSignalBlocker blocker(m_commitFiles);
        m_commitFiles->clear();

        auto* group = new QTreeWidgetItem(m_commitFiles);
        group->setText(0, tr("Changes (%1)").arg(details.files.size()));
        group->setFirstColumnSpanned(true);
        group->setFlags(Qt::ItemIsEnabled);

        QHash<QString, QTreeWidgetItem*> directories;
        for (const GitChangedFile& file : details.files) {
            QTreeWidgetItem* parent = group;
            QString accumulated;
            const QString directory = QFileInfo(file.path).path();
            const QStringList parts =
                directory == QLatin1String(".") ? QStringList() : directory.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            for (const QString& part : parts) {
                accumulated = accumulated.isEmpty() ? part : accumulated + QLatin1Char('/') + part;
                auto it = directories.find(accumulated);
                if (it == directories.end()) {
                    auto* node = new QTreeWidgetItem(parent);
                    node->setText(0, part);
                    node->setIcon(0, IconRegistry::instance().icon(QStringLiteral("folder")));
                    node->setFlags(Qt::ItemIsEnabled);
                    directories.insert(accumulated, node);
                    parent = node;
                } else {
                    parent = *it;
                }
            }

            auto* item = new QTreeWidgetItem(parent);
            item->setText(0, QStringLiteral("%1  %2").arg(file.status, QFileInfo(file.path).fileName()));
            item->setToolTip(0, file.path);
            item->setData(0, Qt::UserRole, file.path);
            item->setIcon(0, IconRegistry::instance().fileIcon(file.path));
            item->setForeground(0, colorForStatusCode(file.status));
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        }
        m_commitFiles->expandAll();
    }
}

void GitPanel::updateStashes(const QVector<GitStashEntry>& entries)
{
    m_stashes = entries;

    const QString previous =
        m_stashList->currentItem() ? m_stashList->currentItem()->data(0, Qt::UserRole).toString() : QString();
    const QSignalBlocker blocker(m_stashList);
    m_stashList->clear();
    for (const GitStashEntry& entry : entries) {
        auto* item = new QTreeWidgetItem(m_stashList);
        item->setText(0, entry.message);
        item->setToolTip(0, QStringLiteral("%1  %2").arg(entry.ref, entry.hash.left(8)));
        item->setData(0, Qt::UserRole, entry.ref);
    }

    if (!previous.isEmpty()) {
        for (int i = 0; i < m_stashList->topLevelItemCount(); ++i) {
            QTreeWidgetItem* item = m_stashList->topLevelItem(i);
            if (item->data(0, Qt::UserRole).toString() == previous) {
                m_stashList->setCurrentItem(item);
                break;
            }
        }
    } else if (m_stashList->topLevelItemCount() > 0) {
        m_stashList->setCurrentItem(m_stashList->topLevelItem(0));
    }
}

void GitPanel::showSelectedStash()
{
    QTreeWidgetItem* item = m_stashList->currentItem();
    if (!item) {
        return;
    }
    m_service->requestStashDiff(item->data(0, Qt::UserRole).toString());
}

void GitPanel::stashChanges() { m_service->stashPush(m_commitMessage->toPlainText()); }

void GitPanel::popSelectedStash()
{
    QTreeWidgetItem* item = m_stashList->currentItem();
    if (!item) {
        return;
    }
    m_service->stashPop(item->data(0, Qt::UserRole).toString());
}

void GitPanel::dropSelectedStash()
{
    QTreeWidgetItem* item = m_stashList->currentItem();
    if (!item) {
        return;
    }
    m_service->stashDrop(item->data(0, Qt::UserRole).toString());
}

void GitPanel::showMessageHistory()
{
    m_service->runCommand(
        {QStringLiteral("log"), QStringLiteral("-n"), QStringLiteral("20"), QStringLiteral("--format=%B%x00")},
        [this](int code, const QByteArray& output, const QByteArray&) {
            if (code != 0) {
                return;
            }

            QStringList messages;
            const QList<QByteArray> raw = output.split('\0');
            for (const QByteArray& entry : raw) {
                const QString message = QString::fromUtf8(entry).trimmed();
                if (!message.isEmpty() && !messages.contains(message)) {
                    messages.append(message);
                }
            }
            if (messages.isEmpty()) {
                m_messageLabel->setText(tr("No commit message history"));
                return;
            }

            QMenu menu(this);
            for (const QString& message : messages) {
                QAction* action = menu.addAction(message.section(QLatin1Char('\n'), 0, 0));
                action->setData(message);
            }
            QAction* chosen = menu.exec(QCursor::pos());
            if (chosen) {
                m_commitMessage->setPlainText(chosen->data().toString());
            }
        });
}

void GitPanel::updateCommitLegend()
{
    if (!m_commitLegend) {
        return;
    }

    int added = 0;
    int modified = 0;
    int deleted = 0;
    for (const GitFileStatus& file : m_files) {
        if (!m_included.value(file.path, true)) {
            continue;
        }
        if (file.kind == QStringLiteral("Added") || file.kind == QStringLiteral("Untracked")) {
            ++added;
        } else if (file.kind == QStringLiteral("Deleted")) {
            ++deleted;
        } else {
            ++modified;
        }
    }

    if (added + modified + deleted == 0) {
        m_commitLegend->clear();
        return;
    }

    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    const auto span = [](const QColor& color, const QString& text) {
        return QStringLiteral("<span style=\"color:%1\">%2</span>").arg(color.name(), text.toHtmlEscaped());
    };
    QStringList parts;
    if (added) {
        parts.append(span(tokens.vcsAdded, QStringLiteral("+%1").arg(added)));
    }
    if (modified) {
        parts.append(span(tokens.vcsModified, QStringLiteral("~%1").arg(modified)));
    }
    if (deleted) {
        parts.append(span(tokens.vcsDeleted, QStringLiteral("-%1").arg(deleted)));
    }
    m_commitLegend->setText(parts.join(QLatin1Char(' ')));
}

void GitPanel::checkoutSelectedBranch()
{
    const QString branch = m_branches->currentText();
    if (branch.isEmpty() || branch == m_currentBranch) {
        return;
    }

    if (QMessageBox::question(this, tr("Checkout Branch"), tr("Check out '%1'?").arg(branch),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    m_service->checkoutBranch(branch);
}

void GitPanel::createBranch()
{
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New Branch"), tr("Branch name:"), QLineEdit::Normal, {}, &ok);
    if (!ok || name.trimmed().isEmpty()) {
        return;
    }

    m_service->createBranch(name.trimmed());
}

void GitPanel::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::PaletteChange) {
        return;
    }
    if (m_diff) {
        m_diff->refreshColors();
    }
}

} // namespace loom
