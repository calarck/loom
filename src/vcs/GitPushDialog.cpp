// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitPushDialog.h"

#include <QFont>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace loom {

GitPushPreview parsePushLog(const QByteArray& output)
{
    GitPushPreview preview;
    QSet<QString> seenPaths;

    for (QByteArray line : output.split('\n')) {
        if (line.endsWith('\r')) {
            line.chop(1);
        }
        if (line.isEmpty()) {
            continue;
        }

        const int separator = line.indexOf('\x1f');
        if (separator >= 0) {
            GitPushCommit commit;
            commit.hash = QString::fromUtf8(line.left(separator));
            commit.subject = QString::fromUtf8(line.mid(separator + 1));
            preview.commits.append(commit);
            continue;
        }

        // Name-status line: "M\tpath", or "R100\told\tnew" for renames.
        const QList<QByteArray> fields = line.split('\t');
        if (fields.size() < 2) {
            continue;
        }
        const QString path = QString::fromUtf8(fields.last());
        if (seenPaths.contains(path)) {
            continue;
        }
        seenPaths.insert(path);
        preview.files.append({QString::fromUtf8(fields.first()), path});
    }

    return preview;
}

GitPushDialog::GitPushDialog(GitService* service, const QString& branch, const QString& target, QWidget* parent)
    : QDialog(parent), m_service(service), m_branch(branch), m_target(target)
{
    setWindowTitle(tr("Push"));
    setModal(true);
    resize(640, 520);

    auto* layout = new QVBoxLayout(this);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_titleLabel->setWordWrap(true);
    QFont titleFont = m_titleLabel->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 1);
    m_titleLabel->setFont(titleFont);
    layout->addWidget(m_titleLabel);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setTextFormat(Qt::PlainText);
    m_summaryLabel->setWordWrap(true);
    layout->addWidget(m_summaryLabel);

    auto* splitter = new QSplitter(Qt::Vertical, this);

    auto* commitsBox = new QGroupBox(tr("Commits"), splitter);
    auto* commitsLayout = new QVBoxLayout(commitsBox);
    commitsLayout->setContentsMargins(6, 6, 6, 6);
    m_commits = new QTreeWidget(commitsBox);
    m_commits->setHeaderLabels({tr("Commit"), tr("Message")});
    m_commits->setRootIsDecorated(false);
    m_commits->setUniformRowHeights(true);
    m_commits->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_commits->header()->setStretchLastSection(true);
    commitsLayout->addWidget(m_commits);

    auto* filesBox = new QGroupBox(tr("Files"), splitter);
    auto* filesLayout = new QVBoxLayout(filesBox);
    filesLayout->setContentsMargins(6, 6, 6, 6);
    m_files = new QTreeWidget(filesBox);
    m_files->setHeaderLabels({tr("Status"), tr("File")});
    m_files->setRootIsDecorated(false);
    m_files->setUniformRowHeights(true);
    m_files->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_files->header()->setStretchLastSection(true);
    filesLayout->addWidget(m_files);

    splitter->addWidget(commitsBox);
    splitter->addWidget(filesBox);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    layout->addWidget(splitter, 1);

    m_warningLabel = new QLabel(this);
    m_warningLabel->setTextFormat(Qt::PlainText);
    m_warningLabel->setWordWrap(true);
    m_warningLabel->hide();
    layout->addWidget(m_warningLabel);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);
    auto* cancelButton = new QPushButton(tr("Cancel"), this);
    m_pushButton = new QPushButton(tr("Push"), this);
    m_pushButton->setDefault(true);
    m_pushButton->setEnabled(false);
    buttonRow->addWidget(cancelButton);
    buttonRow->addWidget(m_pushButton);
    layout->addLayout(buttonRow);

    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_pushButton, &QPushButton::clicked, this, &QDialog::accept);

    m_titleLabel->setText(tr("Loading..."));
    if (m_branch.isEmpty()) {
        resolveBranch();
    } else if (m_target.isEmpty()) {
        resolveTarget();
    } else {
        checkTarget();
    }
}

void GitPushDialog::resolveBranch()
{
    m_service->runCommand({QStringLiteral("rev-parse"), QStringLiteral("--abbrev-ref"), QStringLiteral("HEAD")},
                          [this](int code, const QByteArray& output, const QByteArray& error) {
                              if (code != 0) {
                                  showError(QString::fromUtf8(error).trimmed());
                                  return;
                              }
                              m_branch = QString::fromUtf8(output).trimmed();
                              if (m_target.isEmpty()) {
                                  resolveTarget();
                              } else {
                                  checkTarget();
                              }
                          });
}

void GitPushDialog::resolveTarget()
{
    m_service->runCommand({QStringLiteral("rev-parse"), QStringLiteral("--abbrev-ref"),
                           QStringLiteral("--symbolic-full-name"), m_branch + QStringLiteral("@{u}")},
                          [this](int code, const QByteArray& output, const QByteArray&) {
                              const QString upstream = QString::fromUtf8(output).trimmed();
                              if (code == 0 && !upstream.isEmpty()) {
                                  m_target = upstream;
                                  m_createsUpstream = false;
                              } else {
                                  m_target = QStringLiteral("origin/") + m_branch;
                                  m_createsUpstream = true;
                              }
                              checkTarget();
                          });
}

void GitPushDialog::checkTarget()
{
    m_service->runCommand(
        {QStringLiteral("rev-parse"), QStringLiteral("--verify"), QStringLiteral("--quiet"), m_target},
        [this](int code, const QByteArray&, const QByteArray&) {
            m_targetExists = code == 0;
            loadPreview();
        });
}

void GitPushDialog::loadPreview()
{
    QStringList arguments{QStringLiteral("log"), QStringLiteral("--name-status"),
                          QStringLiteral("--pretty=format:%h%x1f%s")};
    if (m_targetExists) {
        arguments.append(QStringLiteral("%1..%2").arg(m_target, m_branch));
    } else {
        // A branch that is not on the remote yet: everything not pushed to any
        // remote is part of this push.
        arguments.append(m_branch);
        arguments.append(QStringLiteral("--not"));
        arguments.append(QStringLiteral("--remotes"));
    }

    m_service->runCommand(arguments, [this](int code, const QByteArray& output, const QByteArray& error) {
        if (code != 0) {
            showError(QString::fromUtf8(error).trimmed());
            return;
        }

        applyPreview(parsePushLog(output));
        if (!m_targetExists) {
            return;
        }

        m_service->runCommand(
            {QStringLiteral("rev-list"), QStringLiteral("--count"), m_branch + QStringLiteral("..") + m_target},
            [this](int countCode, const QByteArray& countOutput, const QByteArray&) {
                if (countCode == 0) {
                    m_behind = QString::fromUtf8(countOutput).trimmed().toInt();
                    updateSummary();
                }
            });
    });
}

void GitPushDialog::applyPreview(const GitPushPreview& preview)
{
    m_commits->clear();
    for (const GitPushCommit& commit : preview.commits) {
        auto* item = new QTreeWidgetItem(m_commits);
        item->setText(0, commit.hash);
        item->setText(1, commit.subject);
    }

    m_files->clear();
    for (const GitChangedFile& file : preview.files) {
        auto* item = new QTreeWidgetItem(m_files);
        item->setText(0, file.status);
        item->setText(1, file.path);
    }

    m_ahead = preview.commits.size();
    m_pushButton->setEnabled(m_ahead > 0);
    updateSummary();
}

void GitPushDialog::updateSummary()
{
    m_titleLabel->setText(tr("Push '%1' to '%2'").arg(m_branch, m_target));

    QStringList parts;
    if (!m_targetExists) {
        parts.append(m_createsUpstream ? tr("New remote branch, it will be tracked") : tr("New remote branch"));
    } else if (m_ahead == 0) {
        parts.append(tr("Nothing to push"));
    } else {
        parts.append(tr("%n commit(s)", "", m_ahead));
        parts.append(tr("%n file(s)", "", m_files->topLevelItemCount()));
    }
    m_summaryLabel->setText(parts.join(QStringLiteral(" - ")));

    if (m_behind > 0) {
        m_warningLabel->setText(tr("The remote branch has %n commit(s) that you do not have. "
                                   "The push may be rejected until you pull or rebase.",
                                   "", m_behind));
        m_warningLabel->show();
    } else {
        m_warningLabel->hide();
    }
}

void GitPushDialog::showError(const QString& message)
{
    m_titleLabel->setText(tr("Could not prepare the push"));
    m_summaryLabel->setText(message);
    m_pushButton->setEnabled(false);
}

} // namespace loom
