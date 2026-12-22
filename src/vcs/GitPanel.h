// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QPointer>
#include <QVector>
#include <QWidget>

class QAction;
class QCheckBox;
class QComboBox;
class QEvent;
class QFileSystemWatcher;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QTabWidget;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace loom {

class AcpClient;
class CommitGraphList;
class DiffViewer;
class GitBranchWidget;

class GitPanel : public QWidget
{
    Q_OBJECT

public:
    explicit GitPanel(QWidget* parent = nullptr);
    ~GitPanel() override;

    void setRepositoryRoot(const QString& root);
    /// Root of the workspace; the fallback repository when no file is active.
    void setProjectRoot(const QString& root);
    /// Repository root the latest change list was read from.
    QString repositoryRoot() const;
    /// Latest file statuses read from the repository.
    const QVector<GitFileStatus>& fileStatuses() const;
    /// Point the Git context at the repository that owns `path`, like
    /// Rebased's toolbar widget which follows the selected editor file.
    void followFile(const QString& path);
    void setRestricted(bool restricted);
    void showBlame(const QString& path);
    /// Re-read the working tree status after edits. Debounced so a burst of
    /// saves or file system events results in a single `git status`.
    void scheduleStatusRefresh();
    /// Read the HEAD copy of a file for editor line-change gutter markers.
    void requestGutterBase(const QString& path);

    /// Branch selector shown in the tool window header, IntelliJ-style.
    QWidget* branchWidget() const;

    /// Branch control for the top of the editor area, sharing this panel's
    /// Git service. Mirrors Rebased's Git toolbar widget.
    GitBranchWidget* editorBranchWidget() const;

    /// Pages mirroring IntelliJ's separate Commit and Git tool windows.
    QWidget* commitWidget() const;
    QWidget* gitWidget() const;

signals:
    /// Show a full diff in the editor area.
    void openDiffRequested(const QString& title, const QString& diff);
    void branchChanged(const QString& branch);
    void gutterBaseReady(const QString& path, bool inRepository, bool existsInHead, const QByteArray& data);
    void statusUpdated();

protected:
    void changeEvent(QEvent* event) override;

private:
    void refresh();
    void showDiff(const QString& path);
    void openDiffInEditor(const QString& path);
    void openCommitFileDiff(const QString& path);
    void showUntrackedDiff(const QString& path);
    void handleLoadedDiff(const QString& path, const QString& diff);
    void requestCurrentDiff();
    void stageSelectedHunk();
    void stageSelectedFile();
    void markResolved();
    void rebuildChangesTree();
    void onChangesItemChanged(QTreeWidgetItem* item, int column);
    void commitSelected(bool push);
    /// Confirm the pending commits and files with GitPushDialog, then push.
    void requestPush();
    void generateCommitMessage();
    void openCommitMessageSettings();
    void startCommitMessageGeneration(const QString& context, int generation);
    void stopCommitMessageGeneration(bool updateUi = true);
    void updateCommitMessageModelLabel();
    void updateGenerateButton();
    void rollbackSelected();
    void updateAuthorLabel();
    QStringList checkedPaths() const;
    QStringList selectedPaths() const;
    QColor colorForKind(const QString& kind) const;
    QColor colorForStatusCode(const QString& status) const;
    void updateStatus(const GitStatus& status);
    /// Keep file system watches on the repository root, changed files and
    /// their directories so external edits also refresh the change list.
    void watchRepositoryPaths();
    void updateBranchWidgetCurrent();
    void updateBranches(const QStringList& branches, const QString& current);
    void updateLog(const QVector<GitLogEntry>& entries);
    void updateLogRefs();
    void updateBranchTree(const QVector<GitBranchRef>& refs);
    void updateCommitDetails(const GitCommitDetails& details);
    void updateStashes(const QVector<GitStashEntry>& entries);
    void showSelectedStash();
    void stashChanges();
    void popSelectedStash();
    void dropSelectedStash();
    void showMessageHistory();
    void updateCommitLegend();
    void checkoutSelectedBranch();
    void createBranch();

    GitService* m_service = nullptr;
    QLabel* m_messageLabel = nullptr;
    QWidget* m_commitPage = nullptr;
    QWidget* m_gitPage = nullptr;
    QWidget* m_branchWidget = nullptr;
    QPointer<GitBranchWidget> m_editorBranchWidget;
    QComboBox* m_branches = nullptr;
    QTabWidget* m_historyTabs = nullptr;
    QTabWidget* m_commitTabs = nullptr;
    QTreeWidget* m_changes = nullptr;
    QTreeWidget* m_stashList = nullptr;
    DiffViewer* m_stashDiff = nullptr;
    QCheckBox* m_amendCheck = nullptr;
    QToolButton* m_messageHistoryButton = nullptr;
    QLabel* m_commitLegend = nullptr;
    QToolButton* m_commitOptionsButton = nullptr;
    QAction* m_amendAction = nullptr;
    QAction* m_signOffAction = nullptr;
    DiffViewer* m_diff = nullptr;
    CommitGraphList* m_commitGraph = nullptr;
    QTreeWidget* m_branchTree = nullptr;
    QLabel* m_commitSubject = nullptr;
    QLabel* m_commitMeta = nullptr;
    QPlainTextEdit* m_commitMessageView = nullptr;
    QTreeWidget* m_commitFiles = nullptr;
    QPlainTextEdit* m_blameView = nullptr;
    QCheckBox* m_stagedCheck = nullptr;
    QPlainTextEdit* m_commitMessage = nullptr;
    QLabel* m_authorLabel = nullptr;
    QToolButton* m_aiMessageButton = nullptr;
    QToolButton* m_aiSettingsButton = nullptr;
    QLabel* m_aiModelLabel = nullptr;
    AcpClient* m_aiClient = nullptr;
    QString m_aiBuffer;
    QString m_aiContext;
    int m_aiGeneration = 0;
    bool m_aiGenerating = false;
    QVector<GitFileStatus> m_files;
    QVector<GitLogEntry> m_logEntries;
    QVector<GitBranchRef> m_branchRefs;
    QVector<GitStashEntry> m_stashes;
    QHash<QString, bool> m_included;
    QString m_commitDetailsHash;
    QString m_pendingDiffPath;
    QString m_pendingCommitDiffHash;
    QString m_pendingCommitDiffPath;
    QString m_pendingCommitDiffOpenHash;
    QString m_authorName;
    QString m_authorEmail;
    QString m_currentBranch;
    QString m_statusBranch;
    QString m_projectRoot;
    QString m_pendingFollowPath;
    QTimer* m_followTimer = nullptr;
    QFileSystemWatcher* m_fsWatcher = nullptr;
    QTimer* m_statusRefreshTimer = nullptr;
    int m_followGeneration = 0;
    QString m_currentDiffPath;
    QString m_loadedDiffPath;
    bool m_currentDiffStaged = false;
    bool m_commitPending = false;
    bool m_pushAfterCommit = false;
    bool m_groupByDirectory = true;
    bool m_updatingTree = false;
    bool m_signOff = false;
    bool m_restricted = false;
};

} // namespace loom
