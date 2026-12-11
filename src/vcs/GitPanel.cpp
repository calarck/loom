// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitPanel.h"

#include "workbench/IconRegistry.h"
#include "workbench/components/Ui.h"

#include "core/ConflictParser.h"
#include "core/DiffParser.h"
#include "notifications/NotificationService.h"
#include "vcs/ConflictResolutionDialog.h"
#include "vcs/DiffHighlighter.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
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

    const auto iconButton = [](const QString& iconName, const QString& toolTip, QWidget* owner) {
        QToolButton* button = ui::toolButton({}, owner);
        button->setIcon(IconRegistry::instance().icon(iconName));
        button->setIconSize(QSize(16, 16));
        button->setToolTip(toolTip);
        return button;
    };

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

    root->addWidget(m_branchWidget);

    m_tabs = new QTabWidget(this);

    auto* changesPage = new QWidget(m_tabs);
    auto* changesLayout = new QVBoxLayout(changesPage);
    changesLayout->setContentsMargins(0, 0, 0, 0);
    changesLayout->setSpacing(2);

    // Action toolbar above the change list, ordered like IntelliJ's commit
    // tool window.
    auto* changesToolbar = new QHBoxLayout;
    changesToolbar->setContentsMargins(0, 0, 0, 0);
    changesToolbar->setSpacing(2);

    auto* refreshButton = iconButton(QStringLiteral("refresh"), tr("Refresh"), changesPage);
    changesToolbar->addWidget(refreshButton);

    auto* stageButton = iconButton(QStringLiteral("new"), tr("Stage All"), changesPage);
    changesToolbar->addWidget(stageButton);

    auto* commitToolButton = iconButton(QStringLiteral("commit"), tr("Commit"), changesPage);
    changesToolbar->addWidget(commitToolButton);

    changesToolbar->addStretch(1);
    changesLayout->addLayout(changesToolbar);

    auto* changesSplitter = new QSplitter(Qt::Horizontal, changesPage);
    m_changes = ui::list(changesSplitter);
    m_changes->setMinimumWidth(220);

    auto* diffPane = new QWidget(changesSplitter);
    auto* diffLayout = new QVBoxLayout(diffPane);
    diffLayout->setContentsMargins(0, 0, 0, 0);
    diffLayout->setSpacing(2);

    // Actions that apply to the selected file or hunk live above the diff.
    auto* diffToolbar = new QHBoxLayout;
    diffToolbar->setContentsMargins(0, 0, 0, 0);
    diffToolbar->setSpacing(2);

    m_stagedCheck = ui::checkBox(tr("View staged"), false, diffPane);
    diffToolbar->addWidget(m_stagedCheck);

    auto* stageHunkButton = iconButton(QStringLiteral("up"), tr("Stage Hunk"), diffPane);
    diffToolbar->addWidget(stageHunkButton);

    auto* stageFileButton = iconButton(QStringLiteral("file"), tr("Stage File"), diffPane);
    diffToolbar->addWidget(stageFileButton);

    auto* markResolvedButton = iconButton(QStringLiteral("commit"), tr("Mark Resolved"), diffPane);
    diffToolbar->addWidget(markResolvedButton);
    diffToolbar->addStretch(1);
    diffLayout->addLayout(diffToolbar);

    m_diff = new QPlainTextEdit(diffPane);
    m_diff->setReadOnly(true);
    m_diff->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_diff->setPlaceholderText(tr("Select a changed file to see its diff."));
    m_diffHighlighter = new DiffHighlighter(m_diff->document());
    diffLayout->addWidget(m_diff, 1);

    changesSplitter->addWidget(m_changes);
    changesSplitter->addWidget(diffPane);
    changesSplitter->setStretchFactor(0, 1);
    changesSplitter->setStretchFactor(1, 3);
    changesLayout->addWidget(changesSplitter);
    m_tabs->addTab(changesPage, tr("Changes"));

    auto* logPage = new QWidget(m_tabs);
    auto* logLayout = new QVBoxLayout(logPage);
    logLayout->setContentsMargins(0, 0, 0, 0);

    auto* logSplitter = new QSplitter(Qt::Horizontal, logPage);
    m_logList = ui::list(logSplitter);
    m_logList->setMinimumWidth(280);

    m_logDiff = new QPlainTextEdit(logSplitter);
    m_logDiff->setReadOnly(true);
    m_logDiff->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_logDiff->setPlaceholderText(tr("Select a commit to see its diff."));
    m_logDiffHighlighter = new DiffHighlighter(m_logDiff->document());

    logSplitter->addWidget(m_logList);
    logSplitter->addWidget(m_logDiff);
    logSplitter->setStretchFactor(0, 1);
    logSplitter->setStretchFactor(1, 3);
    logLayout->addWidget(logSplitter);
    m_tabs->addTab(logPage, tr("Log"));

    m_blameView = new QPlainTextEdit(m_tabs);
    m_blameView->setReadOnly(true);
    m_blameView->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_blameView->setPlaceholderText(tr("Run Git Blame on a file."));
    m_tabs->addTab(m_blameView, tr("Blame"));

    root->addWidget(m_tabs, 1);

    m_messageLabel = new QLabel(this);
    m_messageLabel->setObjectName(QStringLiteral("PanelHint"));
    root->addWidget(m_messageLabel);

    auto* commitRow = new QHBoxLayout;
    commitRow->setContentsMargins(0, 0, 0, 0);
    commitRow->setSpacing(4);

    m_commitMessage = ui::lineEdit(tr("Commit message"), this);
    commitRow->addWidget(m_commitMessage, 1);

    auto* commitButton = ui::button(tr("Commit"), ui::ButtonVariant::Primary, this);
    commitRow->addWidget(commitButton);

    root->addLayout(commitRow);

    connect(checkoutButton, &QToolButton::clicked, this, &GitPanel::checkoutSelectedBranch);
    connect(newBranchButton, &QToolButton::clicked, this, &GitPanel::createBranch);
    connect(refreshButton, &QToolButton::clicked, this, &GitPanel::refresh);
    connect(stageButton, &QToolButton::clicked, m_service, &GitService::stageAll);
    const auto commitNow = [this] {
        const QString message = m_commitMessage->text().trimmed();
        if (message.isEmpty()) {
            m_messageLabel->setText(tr("Commit message required"));
            return;
        }
        m_service->commit(message);
    };
    connect(commitButton, &QPushButton::clicked, this, commitNow);
    connect(commitToolButton, &QToolButton::clicked, this, commitNow);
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
    connect(m_stagedCheck, &QCheckBox::toggled, this, [this](bool) { requestCurrentDiff(); });
    connect(stageHunkButton, &QToolButton::clicked, this, &GitPanel::stageSelectedHunk);
    connect(stageFileButton, &QToolButton::clicked, this, &GitPanel::stageSelectedFile);
    connect(markResolvedButton, &QToolButton::clicked, this, &GitPanel::markResolved);

    connect(m_service, &GitService::statusReady, this, &GitPanel::updateStatus);
    connect(m_service, &GitService::branchesReady, this, &GitPanel::updateBranches);
    connect(m_service, &GitService::logReady, this, &GitPanel::updateLog);
    connect(m_service, &GitService::diffReady, this,
            [this](const QString&, const QString& diff) { m_diff->setPlainText(diff); });
    connect(m_service, &GitService::commitDiffReady, this,
            [this](const QString&, const QString& diff) { m_logDiff->setPlainText(diff); });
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

QWidget* GitPanel::branchWidget() const { return m_branchWidget; }

void GitPanel::showBlame(const QString& path)
{
    m_tabs->setCurrentWidget(m_blameView);
    m_blameView->setPlainText(tr("Loading blame for %1...").arg(path));
    m_service->requestBlame(path);
}

void GitPanel::showDiff(const QString& path)
{
    m_currentDiffPath = path;
    requestCurrentDiff();
}

void GitPanel::requestCurrentDiff()
{
    if (m_currentDiffPath.isEmpty()) {
        return;
    }

    m_currentDiffStaged = m_stagedCheck && m_stagedCheck->isChecked();
    m_service->requestDiff(m_currentDiffPath, m_currentDiffStaged);
}

void GitPanel::stageSelectedHunk()
{
    if (m_currentDiffPath.isEmpty()) {
        return;
    }

    const QString text = m_diff->toPlainText();
    const QVector<FileDiff> files = parseUnifiedDiff(text);
    if (files.isEmpty()) {
        m_messageLabel->setText(tr("No hunk to stage"));
        return;
    }

    const int cursorLine = m_diff->textCursor().blockNumber();
    const QStringList lines = text.split(QLatin1Char('\n'));
    int hunkIndex = -1;
    for (int i = 0; i <= cursorLine && i < lines.size(); ++i) {
        if (lines.at(i).startsWith(QStringLiteral("@@"))) {
            ++hunkIndex;
        }
    }

    if (hunkIndex < 0 || hunkIndex >= files.first().hunks.size()) {
        m_messageLabel->setText(tr("Place the cursor inside a hunk"));
        return;
    }

    const QString patch = buildHunkPatch(files.first(), {hunkIndex});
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
    emit branchChanged(current);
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

void GitPanel::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::PaletteChange) {
        return;
    }
    if (m_diffHighlighter) {
        m_diffHighlighter->refreshColors();
        m_diffHighlighter->rehighlight();
    }
    if (m_logDiffHighlighter) {
        m_logDiffHighlighter->refreshColors();
        m_logDiffHighlighter->rehighlight();
    }
}

} // namespace loom
