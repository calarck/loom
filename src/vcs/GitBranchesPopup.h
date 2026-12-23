// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QFrame>
#include <QVector>

class QEvent;
class QHideEvent;
class QKeyEvent;
class QLineEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace loom {

/// Rebased-style branch popup: a search field, a fetch button and a tree of
/// top level Git actions, local/remote branches and tags. Selecting a branch
/// drills into the actions that can be run for it.
class GitBranchesPopup : public QFrame
{
    Q_OBJECT

public:
    explicit GitBranchesPopup(GitService* service, QWidget* parent = nullptr);

    void setBranchRefs(const QVector<GitBranchRef>& refs);
    void setCurrentBranch(const QString& branch);
    void popupAt(QWidget* anchor);
    void resetToDefaultPage();

signals:
    void openDiffRequested(const QString& title, const QString& diff);
    void commitRequested();
    void statusMessage(const QString& message);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    enum class Mode
    {
        Default,
        Actions,
        Merge,
        Rebase,
    };

    enum class Kind
    {
        Action,
        Group,
        Branch,
        Header,
        Separator,
    };

    enum class Action
    {
        None,
        Commit,
        NewBranch,
        UpdateProject,
        Push,
        Fetch,
        Merge,
        Rebase,
        CheckoutRevision,
        Checkout,
        CheckoutAsNewBranch,
        NewBranchFrom,
        CompareWithCurrent,
        ShowDiffWithWorkingTree,
        MergeIntoCurrent,
        RebaseCurrentOnto,
        UpdateSelected,
        PushSelected,
        PullIntoSelected,
        RenameBranch,
        DeleteBranch,
    };

    void rebuild();
    void addTopActions();
    void addGroup(const QString& title, const QString& icon, int group);
    void addBranch(QTreeWidgetItem* parent, const GitBranchRef& ref);
    void addSeparator();
    QTreeWidgetItem* addRow(QTreeWidgetItem* parent, const QString& text, Kind kind, Action action, const QString& icon,
                            const QString& secondary = {}, const QString& sync = {}, const QString& refName = {});
    void applyFilter(QTreeWidgetItem* item, const QString& filter);
    void updateHeader();
    void activate(QTreeWidgetItem* item);
    void runAction(Action action);
    void runBranchAction(Action action, const GitBranchRef& ref);
    void runMutation(const QStringList& arguments);
    void runCredentialedMutation(const QStringList& arguments, const QString& remote);
    void runCommandWithFeedback(const QStringList& arguments, const QString& label);
    void runCredentialedCommand(const QStringList& arguments, const QString& label, const QString& remote);
    void handleCommandFinished(const QString& label, int code, const QByteArray& error);
    void runDiff(const QStringList& arguments, const QString& title);
    void refreshRepository();
    void showError(const QString& message);
    void promptNewBranch(const QString& startPoint);
    void promptCheckoutRevision();
    void promptRename(const GitBranchRef& ref);
    void promptDelete(const GitBranchRef& ref);
    void pullCurrent();
    void pushCurrent();
    void fetchAll();
    QString currentUpstream() const;
    QString describeCommand(const QStringList& arguments) const;
    const GitBranchRef* findRef(const QString& name) const;
    QWidget* dialogParent() const;
    void closePopup();
    void openPickPage(Mode mode);
    void openActionPage(const GitBranchRef& ref);

    GitService* m_service = nullptr;
    QWidget* m_anchor = nullptr;
    QLineEdit* m_search = nullptr;
    QToolButton* m_backButton = nullptr;
    QToolButton* m_fetchButton = nullptr;
    QTreeWidget* m_tree = nullptr;
    QVector<GitBranchRef> m_refs;
    QString m_currentBranch;
    GitBranchRef m_selectedRef;
    Mode m_mode = Mode::Default;
    bool m_rebuilding = false;
};

} // namespace loom
