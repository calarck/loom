// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "vcs/GitService.h"

#include <QFrame>
#include <QVector>

class QEnterEvent;
class QLabel;
class QKeyEvent;
class QMouseEvent;

namespace loom {

class GitBranchesPopup;

/// Branch control shown at the top of the editor area. It mirrors Rebased's
/// Git toolbar widget: branch icon, current branch name, incoming/outgoing
/// arrows and a popup with the branch tree.
class GitBranchWidget : public QFrame
{
    Q_OBJECT

public:
    explicit GitBranchWidget(GitService* service, QWidget* parent = nullptr);

    void setCurrentBranch(const QString& branch);
    void setBranchRefs(const QVector<GitBranchRef>& refs);
    void clear();

signals:
    void openDiffRequested(const QString& title, const QString& diff);
    void commitRequested();
    void statusMessage(const QString& message);

protected:
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    void updatePresentation();
    void showPopup();
    const GitBranchRef* currentRef() const;

    GitService* m_service = nullptr;
    GitBranchesPopup* m_popup = nullptr;
    QLabel* m_icon = nullptr;
    QLabel* m_name = nullptr;
    QLabel* m_incoming = nullptr;
    QLabel* m_outgoing = nullptr;
    QLabel* m_arrow = nullptr;
    QVector<GitBranchRef> m_refs;
    QString m_currentBranch;
};

} // namespace loom
