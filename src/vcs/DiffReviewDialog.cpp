// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/DiffReviewDialog.h"

#include "workbench/components/Ui.h"

#include "core/DiffParser.h"

#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

namespace loom {

DiffReviewDialog::DiffReviewDialog(const QString& repositoryRoot, bool allowRevert, QWidget* parent)
    : QDialog(parent), m_git(new GitService(this)), m_root(repositoryRoot), m_allowRevert(allowRevert)
{
    setWindowTitle(tr("Review Agent Changes"));
    resize(1000, 700);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    auto* header = new QLabel(tr("Repository: %1").arg(repositoryRoot), this);
    root->addWidget(header);

    if (!m_allowRevert) {
        auto* warning = new QLabel(tr("Local checkout: changes are shown for review only. Revert is disabled."), this);
        warning->setWordWrap(true);
        root->addWidget(warning);
    }

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    m_files = ui::list(splitter);
    m_files->setMinimumWidth(240);

    auto* rightSplitter = new QSplitter(Qt::Vertical, splitter);

    m_diff = new QPlainTextEdit(rightSplitter);
    m_diff->setReadOnly(true);
    m_diff->setLineWrapMode(QPlainTextEdit::NoWrap);

    m_hunks = ui::list(rightSplitter);
    m_hunks->setMaximumHeight(150);

    rightSplitter->addWidget(m_diff);
    rightSplitter->addWidget(m_hunks);

    splitter->addWidget(m_files);
    splitter->addWidget(rightSplitter);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    root->addWidget(splitter, 1);

    auto* footer = new QHBoxLayout;
    footer->setContentsMargins(0, 0, 0, 0);
    footer->setSpacing(6);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("PanelHint"));
    footer->addWidget(m_status, 1);

    m_applyHunksButton = new QPushButton(tr("Apply Selected Hunks"), this);
    m_applyHunksButton->setEnabled(m_allowRevert);
    footer->addWidget(m_applyHunksButton);

    m_revertFileButton = new QPushButton(tr("Revert File"), this);
    m_revertFileButton->setEnabled(m_allowRevert);
    footer->addWidget(m_revertFileButton);

    m_revertAllButton = new QPushButton(tr("Revert All"), this);
    m_revertAllButton->setEnabled(m_allowRevert);
    footer->addWidget(m_revertAllButton);

    auto* keepButton = new QPushButton(tr("Keep Changes"), this);
    footer->addWidget(keepButton);

    root->addLayout(footer);

    connect(m_files, &QListWidget::currentRowChanged, this, [this](int) { showSelectedDiff(); });
    connect(m_applyHunksButton, &QPushButton::clicked, this, &DiffReviewDialog::applySelectedHunks);
    connect(m_revertFileButton, &QPushButton::clicked, this, &DiffReviewDialog::revertSelected);
    connect(m_revertAllButton, &QPushButton::clicked, this, &DiffReviewDialog::revertAll);
    connect(keepButton, &QPushButton::clicked, this, &QDialog::accept);

    connect(m_git, &GitService::statusReady, this, [this](const GitStatus& status) {
        m_statusFiles = status.files;
        m_files->clear();

        for (const GitFileStatus& file : m_statusFiles) {
            auto* item = new QListWidgetItem(QStringLiteral("%1  %2").arg(file.kind, file.path), m_files);
            item->setData(Qt::UserRole, file.path);
        }

        m_status->setText(m_statusFiles.isEmpty() ? tr("Working tree clean.")
                                                  : tr("%1 changed file(s).").arg(m_statusFiles.size()));
        if (!m_statusFiles.isEmpty()) {
            m_files->setCurrentRow(0);
        } else {
            m_diff->clear();
        }
    });
    connect(m_git, &GitService::diffReady, this, [this](const QString& path, const QString& diff) {
        if (path != m_currentPath) {
            return;
        }
        m_diff->setPlainText(diff);
        populateHunks(diff);
    });
    connect(m_git, &GitService::operationFinished, this, [this](bool success, const QString& message) {
        m_status->setText(message);
        if (success) {
            refresh();
        }
    });

    m_git->setRepositoryRoot(m_root);
    refresh();
}

void DiffReviewDialog::refresh()
{
    m_status->setText(tr("Loading changes..."));
    m_git->refreshStatus();
}

void DiffReviewDialog::showSelectedDiff()
{
    QListWidgetItem* item = m_files->currentItem();
    if (!item) {
        return;
    }

    const QString path = item->data(Qt::UserRole).toString();
    m_currentPath = path;
    m_fileDiffs.clear();
    if (m_hunks) {
        m_hunks->clear();
    }

    for (const GitFileStatus& file : m_statusFiles) {
        if (file.path != path) {
            continue;
        }

        if (file.kind == QStringLiteral("Untracked")) {
            QFile untracked(m_root + QLatin1Char('/') + path);
            if (untracked.open(QIODevice::ReadOnly)) {
                m_diff->setPlainText(QStringLiteral("--- untracked: %1\n").arg(path) +
                                     QString::fromUtf8(untracked.readAll()));
            }
        } else {
            m_git->requestDiff(path);
        }
        return;
    }
}

void DiffReviewDialog::populateHunks(const QString& diff)
{
    m_fileDiffs = parseUnifiedDiff(diff);
    m_hunks->clear();
    if (m_fileDiffs.isEmpty()) {
        return;
    }

    const FileDiff& file = m_fileDiffs.first();
    for (int i = 0; i < file.hunks.size(); ++i) {
        auto* item = new QListWidgetItem(file.hunks.at(i).header, m_hunks);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        item->setData(Qt::UserRole, i);
    }
}

void DiffReviewDialog::applySelectedHunks()
{
    if (!m_allowRevert || m_currentPath.isEmpty() || m_fileDiffs.isEmpty() || !m_hunks) {
        return;
    }

    QVector<int> selected;
    for (int i = 0; i < m_hunks->count(); ++i) {
        QListWidgetItem* item = m_hunks->item(i);
        if (item->checkState() == Qt::Checked) {
            selected.append(item->data(Qt::UserRole).toInt());
        }
    }

    const QString patch = buildHunkPatch(m_fileDiffs.first(), selected);
    if (QMessageBox::question(this, tr("Apply Hunks"),
                              tr("Apply %1 selected hunk(s) to %2?").arg(selected.size()).arg(m_currentPath),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    m_git->runCommand({QStringLiteral("checkout"), QStringLiteral("--"), m_currentPath},
                      [this, patch](int code, const QByteArray&, const QByteArray& error) {
                          if (code != 0) {
                              m_status->setText(QString::fromUtf8(error));
                              return;
                          }
                          if (patch.isEmpty()) {
                              m_status->setText(tr("All hunks reverted"));
                              refresh();
                              return;
                          }
                          m_git->runCommand({QStringLiteral("apply")}, patch.toUtf8(),
                                            [this](int applyCode, const QByteArray&, const QByteArray& applyError) {
                                                m_status->setText(applyCode == 0 ? tr("Applied selected hunks")
                                                                                 : QString::fromUtf8(applyError));
                                                refresh();
                                            });
                      });
}

void DiffReviewDialog::revertSelected()
{
    if (!m_allowRevert) {
        return;
    }

    QListWidgetItem* item = m_files->currentItem();
    if (!item) {
        return;
    }

    const QString path = item->data(Qt::UserRole).toString();
    if (QMessageBox::question(this, tr("Revert File"), tr("Discard all changes to '%1'?").arg(path),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    bool untracked = false;
    for (const GitFileStatus& file : m_statusFiles) {
        if (file.path == path && file.kind == QStringLiteral("Untracked")) {
            untracked = true;
        }
    }

    if (untracked) {
        if (QFile::remove(m_root + QLatin1Char('/') + path)) {
            m_status->setText(tr("Deleted %1").arg(path));
        } else {
            m_status->setText(tr("Could not delete %1").arg(path));
        }
        refresh();
        return;
    }

    m_git->runCommand({QStringLiteral("checkout"), QStringLiteral("--"), path},
                      [this](int code, const QByteArray&, const QByteArray& error) {
                          if (code == 0) {
                              m_status->setText(tr("Reverted file"));
                          } else {
                              m_status->setText(QString::fromUtf8(error));
                          }
                          refresh();
                      });
}

void DiffReviewDialog::revertAll()
{
    if (!m_allowRevert) {
        return;
    }

    if (QMessageBox::warning(this, tr("Revert All"), tr("Discard every tracked and untracked change in this worktree?"),
                             QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    m_git->runCommand({QStringLiteral("checkout"), QStringLiteral("--"), QStringLiteral(".")},
                      [this](int code, const QByteArray&, const QByteArray& error) {
                          if (code != 0) {
                              m_status->setText(QString::fromUtf8(error));
                              return;
                          }
                          m_git->runCommand({QStringLiteral("clean"), QStringLiteral("-fd")},
                                            [this](int cleanCode, const QByteArray&, const QByteArray& cleanError) {
                                                m_status->setText(cleanCode == 0 ? tr("Reverted all changes")
                                                                                 : QString::fromUtf8(cleanError));
                                                refresh();
                                            });
                      });
}

} // namespace loom
