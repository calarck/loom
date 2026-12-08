// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitPanel.h"

#include "notifications/NotificationService.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace loom {

GitPanel::GitPanel(QWidget* parent) : QWidget(parent), m_service(new GitService(this))
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* topRow = new QHBoxLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(4);

    m_branches = new QComboBox(this);
    topRow->addWidget(m_branches, 1);

    auto* checkoutButton = new QToolButton(this);
    checkoutButton->setText(tr("Checkout"));
    topRow->addWidget(checkoutButton);

    auto* newBranchButton = new QToolButton(this);
    newBranchButton->setText(tr("New Branch"));
    topRow->addWidget(newBranchButton);

    auto* refreshButton = new QToolButton(this);
    refreshButton->setText(tr("Refresh"));
    topRow->addWidget(refreshButton);

    auto* stageButton = new QToolButton(this);
    stageButton->setText(tr("Stage All"));
    topRow->addWidget(stageButton);

    root->addLayout(topRow);

    m_messageLabel = new QLabel(this);
    m_messageLabel->setObjectName(QStringLiteral("PanelHint"));
    root->addWidget(m_messageLabel);

    m_tabs = new QTabWidget(this);

    auto* changesPage = new QWidget(m_tabs);
    auto* changesLayout = new QVBoxLayout(changesPage);
    changesLayout->setContentsMargins(0, 0, 0, 0);

    auto* changesSplitter = new QSplitter(Qt::Horizontal, changesPage);
    m_changes = new QListWidget(changesSplitter);
    m_changes->setMinimumWidth(220);

    m_diff = new QPlainTextEdit(changesSplitter);
    m_diff->setReadOnly(true);
    m_diff->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_diff->setPlaceholderText(tr("Select a changed file to see its diff."));

    changesSplitter->addWidget(m_changes);
    changesSplitter->addWidget(m_diff);
    changesSplitter->setStretchFactor(0, 1);
    changesSplitter->setStretchFactor(1, 3);
    changesLayout->addWidget(changesSplitter);
    m_tabs->addTab(changesPage, tr("Changes"));

    auto* logPage = new QWidget(m_tabs);
    auto* logLayout = new QVBoxLayout(logPage);
    logLayout->setContentsMargins(0, 0, 0, 0);

    auto* logSplitter = new QSplitter(Qt::Horizontal, logPage);
    m_logList = new QListWidget(logSplitter);
    m_logList->setMinimumWidth(280);

    m_logDiff = new QPlainTextEdit(logSplitter);
    m_logDiff->setReadOnly(true);
    m_logDiff->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_logDiff->setPlaceholderText(tr("Select a commit to see its diff."));

    logSplitter->addWidget(m_logList);
    logSplitter->addWidget(m_logDiff);
    logSplitter->setStretchFactor(0, 1);
    logSplitter->setStretchFactor(1, 3);
    logLayout->addWidget(logSplitter);
    m_tabs->addTab(logPage, tr("Log"));

    root->addWidget(m_tabs, 1);

    auto* commitRow = new QHBoxLayout;
    commitRow->setContentsMargins(0, 0, 0, 0);
    commitRow->setSpacing(4);

    m_commitMessage = new QLineEdit(this);
    m_commitMessage->setPlaceholderText(tr("Commit message"));
    commitRow->addWidget(m_commitMessage, 1);

    auto* commitButton = new QToolButton(this);
    commitButton->setText(tr("Commit"));
    commitRow->addWidget(commitButton);

    root->addLayout(commitRow);

    connect(checkoutButton, &QToolButton::clicked, this, &GitPanel::checkoutSelectedBranch);
    connect(newBranchButton, &QToolButton::clicked, this, &GitPanel::createBranch);
    connect(refreshButton, &QToolButton::clicked, this, &GitPanel::refresh);
    connect(stageButton, &QToolButton::clicked, m_service, &GitService::stageAll);
    connect(commitButton, &QToolButton::clicked, this, [this] {
        const QString message = m_commitMessage->text().trimmed();
        if (message.isEmpty()) {
            m_messageLabel->setText(tr("Commit message required"));
            return;
        }
        m_service->commit(message);
    });
    connect(m_changes, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && row < m_files.size()) {
            showDiff(m_files.at(row).path);
        }
    });
    connect(m_changes, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (item) {
            emit openFileRequested(item->data(Qt::UserRole).toString());
        }
    });
    connect(m_logList, &QListWidget::currentRowChanged, this, [this](int) { showSelectedCommit(); });

    connect(m_service, &GitService::statusReady, this, &GitPanel::updateStatus);
    connect(m_service, &GitService::branchesReady, this, &GitPanel::updateBranches);
    connect(m_service, &GitService::logReady, this, &GitPanel::updateLog);
    connect(m_service, &GitService::diffReady, this,
            [this](const QString&, const QString& diff) { m_diff->setPlainText(diff); });
    connect(m_service, &GitService::commitDiffReady, this,
            [this](const QString&, const QString& diff) { m_logDiff->setPlainText(diff); });
    connect(m_service, &GitService::operationFinished, this, [this](bool success, const QString& message) {
        m_messageLabel->setText(message);
        if (success) {
            m_commitMessage->clear();
        } else {
            NotificationService::instance().notify(QStringLiteral("error"), tr("Git"), message);
        }
    });
}

void GitPanel::setRepositoryRoot(const QString& root)
{
    m_service->setRepositoryRoot(root);
    refresh();
}

void GitPanel::refresh()
{
    m_messageLabel->clear();
    m_service->refreshStatus();
    m_service->requestBranches();
    m_service->requestLog(200);
}

void GitPanel::showDiff(const QString& path) { m_service->requestDiff(path); }

void GitPanel::updateStatus(const GitStatus& status)
{
    m_files = status.files;
    m_changes->clear();

    for (const GitFileStatus& file : m_files) {
        auto* item = new QListWidgetItem(QStringLiteral("%1  %2").arg(file.kind, file.path), m_changes);
        item->setData(Qt::UserRole, file.path);
    }

    if (m_files.isEmpty()) {
        m_diff->setPlainText(tr("Working tree clean."));
    }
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
}

void GitPanel::updateLog(const QVector<GitLogEntry>& entries)
{
    m_logEntries = entries;
    m_logList->clear();

    for (const GitLogEntry& entry : entries) {
        auto* item = new QListWidgetItem(QStringLiteral("%1  %2").arg(entry.hash.left(8), entry.subject), m_logList);
        item->setToolTip(QStringLiteral("%1\n%2  %3").arg(entry.hash, entry.author, entry.date));
        item->setData(Qt::UserRole, entry.hash);
    }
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

void GitPanel::showSelectedCommit()
{
    QListWidgetItem* item = m_logList->currentItem();
    if (!item) {
        return;
    }
    m_service->requestCommitDiff(item->data(Qt::UserRole).toString());
}

} // namespace loom
