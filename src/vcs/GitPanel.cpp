// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitPanel.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QColor colorForKind(const QString& kind)
{
    if (kind == QStringLiteral("Added") || kind == QStringLiteral("Untracked")) {
        return QColor(QStringLiteral("#73bd79"));
    }
    if (kind == QStringLiteral("Deleted") || kind == QStringLiteral("Conflict")) {
        return QColor(QStringLiteral("#f14c4c"));
    }
    if (kind == QStringLiteral("Renamed")) {
        return QColor(QStringLiteral("#d59637"));
    }
    return QColor(QStringLiteral("#70aeff"));
}

} // namespace

namespace loom {

GitPanel::GitPanel(QWidget* parent) : QWidget(parent), m_service(new GitService(this))
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* topRow = new QHBoxLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(4);

    m_branchLabel = new QLabel(tr("Branch: -"), this);
    topRow->addWidget(m_branchLabel);
    topRow->addStretch(1);

    m_messageLabel = new QLabel(this);
    m_messageLabel->setObjectName(QStringLiteral("PanelHint"));
    topRow->addWidget(m_messageLabel);

    auto* refreshButton = new QToolButton(this);
    refreshButton->setText(tr("Refresh"));
    topRow->addWidget(refreshButton);

    auto* stageButton = new QToolButton(this);
    stageButton->setText(tr("Stage All"));
    topRow->addWidget(stageButton);

    root->addLayout(topRow);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    m_changes = new QListWidget(splitter);
    m_changes->setMinimumWidth(200);

    m_diff = new QPlainTextEdit(splitter);
    m_diff->setReadOnly(true);
    m_diff->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_diff->setPlaceholderText(tr("Select a changed file to see its diff."));

    splitter->addWidget(m_changes);
    splitter->addWidget(m_diff);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    root->addWidget(splitter, 1);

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

    connect(m_service, &GitService::statusReady, this, &GitPanel::updateStatus);
    connect(m_service, &GitService::diffReady, this,
            [this](const QString&, const QString& diff) { m_diff->setPlainText(diff); });
    connect(m_service, &GitService::operationFinished, this, [this](bool success, const QString& message) {
        m_messageLabel->setText(message);
        if (success) {
            m_commitMessage->clear();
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
}

void GitPanel::showDiff(const QString& path) { m_service->requestDiff(path); }

void GitPanel::updateStatus(const GitStatus& status)
{
    m_branchLabel->setText(tr("Branch: %1").arg(status.branch.isEmpty() ? QStringLiteral("-") : status.branch));
    m_files = status.files;
    m_changes->clear();

    for (const GitFileStatus& file : m_files) {
        auto* item = new QListWidgetItem(QStringLiteral("%1  %2").arg(file.kind, file.path), m_changes);
        item->setData(Qt::UserRole, file.path);
        item->setForeground(colorForKind(file.kind));
    }

    if (m_files.isEmpty()) {
        m_diff->setPlainText(tr("Working tree clean."));
    }
}

} // namespace loom
