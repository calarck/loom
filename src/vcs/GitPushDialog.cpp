// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitPushDialog.h"

#include "vcs/DiffViewer.h"

#include "workbench/IconRegistry.h"
#include "workbench/Theme.h"
#include "workbench/components/Ui.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSet>
#include <QSplitter>
#include <QStyle>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWindow>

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
        const GitChangedFile file{QString::fromUtf8(fields.first()), QString::fromUtf8(fields.last())};
        if (!preview.commits.isEmpty()) {
            preview.commits.last().files.append(file);
        }
        if (seenPaths.contains(file.path)) {
            continue;
        }
        seenPaths.insert(file.path);
        preview.files.append(file);
    }

    return preview;
}

namespace {

QToolButton* toolbarButton(const QString& iconName, const QString& toolTip, QWidget* parent)
{
    auto* button = new QToolButton(parent);
    button->setIcon(IconRegistry::instance().icon(iconName));
    button->setIconSize(QSize(16, 16));
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setAutoRaise(true);
    button->setFixedSize(28, 28);
    button->setToolTip(toolTip);
    button->setAccessibleName(toolTip);
    return button;
}

QStringList directoryParts(const QString& path)
{
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    if (slash <= 0) {
        return {};
    }
    return path.left(slash).split(QLatin1Char('/'), Qt::SkipEmptyParts);
}

QString fileCountLabel(int count)
{
    return count == 1 ? QCoreApplication::translate("GitPushDialog", "1 file")
                      : QCoreApplication::translate("GitPushDialog", "%1 files").arg(count);
}

QString statusKind(const QString& status)
{
    if (status.startsWith(QLatin1Char('A'))) {
        return QStringLiteral("A");
    }
    if (status.startsWith(QLatin1Char('D'))) {
        return QStringLiteral("D");
    }
    return QStringLiteral("M");
}

QString statusLabel(const GitChangedFile& file)
{
    const QString kind = statusKind(file.status);
    if (kind == QStringLiteral("A")) {
        return QCoreApplication::translate("GitPushDialog", "Added");
    }
    if (kind == QStringLiteral("D")) {
        return QCoreApplication::translate("GitPushDialog", "Deleted");
    }
    return QCoreApplication::translate("GitPushDialog", "Modified");
}

QColor statusColor(const GitChangedFile& file, const ThemeTokens& tokens)
{
    const QString kind = statusKind(file.status);
    if (kind == QStringLiteral("A")) {
        return tokens.vcsAdded;
    }
    if (kind == QStringLiteral("D")) {
        return tokens.vcsDeleted;
    }
    return tokens.vcsModified;
}

} // namespace

GitPushDialog::GitPushDialog(GitService* service, const QString& branch, const QString& target, QWidget* parent)
    : QDialog(parent), m_service(service), m_branch(branch), m_target(target)
{
    setObjectName(QStringLiteral("GitPushDialog"));
    setModal(true);
    const QString root = m_service ? m_service->repositoryRoot() : QString();
    const QString repositoryName = root.isEmpty() ? tr("repository") : QFileInfo(root).fileName();
    const QString windowTitle = tr("Push Commits to %1").arg(repositoryName);
    setWindowTitle(windowTitle);
    resize(800, 516);
    setMinimumSize(640, 400);

#ifndef Q_OS_MACOS
    setWindowFlag(Qt::FramelessWindowHint, true);
#endif

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

#ifndef Q_OS_MACOS
    m_titleBar = new QWidget(this);
    m_titleBar->setObjectName(QStringLiteral("GitPushTitleBar"));
    m_titleBar->setFixedHeight(46);
    m_titleBar->installEventFilter(this);

    auto* titleLayout = new QHBoxLayout(m_titleBar);
    titleLayout->setContentsMargins(8, 0, 8, 0);
    titleLayout->setSpacing(0);
    titleLayout->addSpacing(28);
    titleLayout->addStretch(1);

    m_titleLabel = new QLabel(windowTitle, m_titleBar);
    m_titleLabel->setObjectName(QStringLiteral("GitPushTitleLabel"));
    m_titleLabel->setAlignment(Qt::AlignCenter);
    m_titleLabel->setTextFormat(Qt::PlainText);
    titleLayout->addWidget(m_titleLabel);
    titleLayout->addStretch(1);

    auto* closeButton = toolbarButton(QStringLiteral("close"), tr("Close"), m_titleBar);
    closeButton->setObjectName(QStringLiteral("GitPushCloseButton"));
    closeButton->setFixedSize(28, 28);
    closeButton->setFocusPolicy(Qt::NoFocus);
    titleLayout->addWidget(closeButton);
    connect(closeButton, &QToolButton::clicked, this, &QDialog::reject);
    rootLayout->addWidget(m_titleBar);
#endif

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setObjectName(QStringLiteral("GitPushSplitter"));
    splitter->setHandleWidth(1);
    splitter->setChildrenCollapsible(false);

    auto* commitsPane = new QWidget(splitter);
    commitsPane->setObjectName(QStringLiteral("GitPushCommitsPane"));
    auto* commitsLayout = new QVBoxLayout(commitsPane);
    commitsLayout->setContentsMargins(0, 0, 0, 0);
    commitsLayout->setSpacing(0);
    m_commits = new QListWidget(commitsPane);
    m_commits->setObjectName(QStringLiteral("pushCommitsList"));
    m_commits->setFrameShape(QFrame::NoFrame);
    m_commits->setSelectionMode(QAbstractItemView::SingleSelection);
    m_commits->setFocusPolicy(Qt::NoFocus);
    m_commits->setUniformItemSizes(false);
    commitsLayout->addWidget(m_commits, 1);

    auto* filesPane = new QWidget(splitter);
    filesPane->setObjectName(QStringLiteral("GitPushFilesPane"));
    auto* filesLayout = new QVBoxLayout(filesPane);
    filesLayout->setContentsMargins(0, 0, 0, 0);
    filesLayout->setSpacing(0);

    auto* fileToolbar = new QWidget(filesPane);
    fileToolbar->setObjectName(QStringLiteral("GitPushFileToolbar"));
    fileToolbar->setFixedHeight(34);
    auto* toolbarLayout = new QHBoxLayout(fileToolbar);
    toolbarLayout->setContentsMargins(4, 2, 4, 2);
    toolbarLayout->setSpacing(2);

    auto* groupButton = toolbarButton(QStringLiteral("structure"), tr("Group by Directory"), fileToolbar);
    groupButton->setFocusPolicy(Qt::NoFocus);
    groupButton->setObjectName(QStringLiteral("pushGroupButton"));
    groupButton->setCheckable(true);
    groupButton->setChecked(true);
    toolbarLayout->addWidget(groupButton);
    toolbarLayout->addStretch(1);

    auto* collapseButton = toolbarButton(QStringLiteral("down"), tr("Collapse All"), fileToolbar);
    collapseButton->setFocusPolicy(Qt::NoFocus);
    collapseButton->setObjectName(QStringLiteral("pushCollapseAllButton"));
    toolbarLayout->addWidget(collapseButton);

    auto* expandButton = toolbarButton(QStringLiteral("up"), tr("Expand All"), fileToolbar);
    expandButton->setFocusPolicy(Qt::NoFocus);
    expandButton->setObjectName(QStringLiteral("pushExpandAllButton"));
    toolbarLayout->addWidget(expandButton);

    filesLayout->addWidget(fileToolbar);

    m_files = new QTreeWidget(filesPane);
    m_files->setObjectName(QStringLiteral("pushFilesTree"));
    m_files->setColumnCount(1);
    m_files->setHeaderHidden(true);
    m_files->setRootIsDecorated(true);
    m_files->setUniformRowHeights(true);
    m_files->setIconSize(QSize(16, 16));
    m_files->setFrameShape(QFrame::NoFrame);
    filesLayout->addWidget(m_files, 1);

    splitter->addWidget(commitsPane);
    splitter->addWidget(filesPane);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({400, 400});
    rootLayout->addWidget(splitter, 1);

    m_warningLabel = new QLabel(this);
    m_warningLabel->setObjectName(QStringLiteral("pushWarningLabel"));
    m_warningLabel->setTextFormat(Qt::PlainText);
    m_warningLabel->setWordWrap(true);
    m_warningLabel->hide();
    rootLayout->addWidget(m_warningLabel);

    auto* footer = new QFrame(this);
    footer->setObjectName(QStringLiteral("GitPushFooter"));
    footer->setFixedHeight(48);
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(8, 6, 8, 6);
    footerLayout->setSpacing(8);

    auto* helpButton = new QToolButton(footer);
    helpButton->setObjectName(QStringLiteral("pushHelpButton"));
    helpButton->setIcon(IconRegistry::instance().icon(QStringLiteral("question")));
    helpButton->setIconSize(QSize(16, 16));
    helpButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    helpButton->setAutoRaise(true);
    helpButton->setFixedSize(24, 24);
    helpButton->setToolTip(tr("Push Dialog Help"));
    helpButton->setAccessibleName(tr("Push Dialog Help"));
    helpButton->setFocusPolicy(Qt::NoFocus);
    footerLayout->addWidget(helpButton);
    connect(helpButton, &QToolButton::clicked, this, [this] {
        QMessageBox::information(
            this, tr("Push Commits"),
            tr("The left side lists the commits that will be pushed. The right side groups their files by directory. "
               "Enable \"Push tags\" to also push all tags."));
    });

    m_pushTagsCheck = ui::checkBox(tr("Push tags:"), false, footer);
    m_pushTagsCheck->setObjectName(QStringLiteral("pushTagsCheck"));
    footerLayout->addWidget(m_pushTagsCheck);

    m_pushTagsCombo = ui::comboBox({tr("All")}, footer);
    m_pushTagsCombo->setObjectName(QStringLiteral("pushTagsCombo"));
    m_pushTagsCombo->setMinimumWidth(130);
    m_pushTagsCombo->setMaximumWidth(160);
    m_pushTagsCombo->setEnabled(false);
    footerLayout->addWidget(m_pushTagsCombo);
    connect(m_pushTagsCheck, &QCheckBox::toggled, m_pushTagsCombo, &QWidget::setEnabled);

    m_summaryLabel = new QLabel(footer);
    m_summaryLabel->setObjectName(QStringLiteral("pushStatusLabel"));
    m_summaryLabel->setTextFormat(Qt::PlainText);
    m_summaryLabel->setMinimumWidth(0);
    m_summaryLabel->hide();
    footerLayout->addWidget(m_summaryLabel, 1);

    footerLayout->addStretch(1);

    auto* pushButtons = new QHBoxLayout;
    pushButtons->setContentsMargins(0, 0, 0, 0);
    pushButtons->setSpacing(0);
    m_pushButton = ui::button(tr("Push"), ui::ButtonVariant::Primary, footer);
    m_pushButton->setProperty("pushSplit", true);
    m_pushButton->setFixedSize(78, 28);
    m_pushButton->setEnabled(false);
    pushButtons->addWidget(m_pushButton);

    m_pushArrowButton = new QToolButton(footer);
    m_pushArrowButton->setObjectName(QStringLiteral("pushConfirmArrow"));
    m_pushArrowButton->setText(QStringLiteral("\u25BE"));
    m_pushArrowButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    QFont arrowFont = m_pushArrowButton->font();
    arrowFont.setPointSizeF(arrowFont.pointSizeF() - 1.0);
    m_pushArrowButton->setFont(arrowFont);
    m_pushArrowButton->setFixedSize(22, 28);
    m_pushArrowButton->setPopupMode(QToolButton::InstantPopup);
    m_pushArrowButton->setToolTip(tr("Push Options"));
    m_pushArrowButton->setAccessibleName(tr("Push Options"));
    m_pushArrowButton->setFocusPolicy(Qt::NoFocus);
    m_pushArrowButton->setEnabled(false);
    auto* pushMenu = ui::menu(m_pushArrowButton);
    QAction* pushAction = pushMenu->addAction(tr("Push"));
    connect(pushAction, &QAction::triggered, this, [this] {
        if (m_pushButton && m_pushButton->isEnabled()) {
            accept();
        }
    });
    m_pushArrowButton->setMenu(pushMenu);
    pushButtons->addWidget(m_pushArrowButton);
    footerLayout->addLayout(pushButtons);

    auto* cancelButton = ui::button(tr("Cancel"), ui::ButtonVariant::Secondary, footer);
    cancelButton->setFixedSize(78, 28);
    footerLayout->addWidget(cancelButton);

    rootLayout->addWidget(footer);

    connect(m_commits, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_updatingCommits) {
            return;
        }
        const QListWidgetItem* item = m_commits->item(row);
        if (!item) {
            return;
        }
        const int commitIndex = item->data(Qt::UserRole).toInt();
        if (commitIndex < -1) {
            return;
        }
        m_selectedCommitIndex = commitIndex;
        updateFilesView();
    });
    connect(groupButton, &QToolButton::toggled, this, [this](bool checked) {
        m_groupByDirectory = checked;
        updateFilesView();
    });
    connect(collapseButton, &QToolButton::clicked, m_files, &QTreeWidget::collapseAll);
    connect(expandButton, &QToolButton::clicked, m_files, &QTreeWidget::expandAll);
    connect(m_files, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int) {
        if (!item) {
            return;
        }
        const QString path = item->data(0, Qt::UserRole).toString();
        if (!path.isEmpty()) {
            openFileDiff(path);
        }
    });
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_pushButton, &QPushButton::clicked, this, &QDialog::accept);

    updateCommitsView();
    updateFilesView();
    updateSummary();

    if (m_branch.isEmpty()) {
        resolveBranch();
    } else if (m_target.isEmpty()) {
        resolveTarget();
    } else {
        checkTarget();
    }
}

bool GitPushDialog::pushTags() const
{
    return m_pushTagsCheck && m_pushTagsCheck->isChecked() && m_pushTagsCombo && m_pushTagsCombo->currentIndex() >= 0;
}

bool GitPushDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_titleBar) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton) {
                if (windowHandle() && windowHandle()->startSystemMove()) {
                    return true;
                }
                m_draggingWindow = true;
                m_windowDragOffset = mouse->globalPosition().toPoint() - frameGeometry().topLeft();
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_draggingWindow) {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->buttons() & Qt::LeftButton) {
                move(mouse->globalPosition().toPoint() - m_windowDragOffset);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_draggingWindow = false;
        }
    }
    return QDialog::eventFilter(watched, event);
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
                              updateCommitsView();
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
                              updateCommitsView();
                              checkTarget();
                          });
}

void GitPushDialog::checkTarget()
{
    m_service->runCommand(
        {QStringLiteral("rev-parse"), QStringLiteral("--verify"), QStringLiteral("--quiet"), m_target},
        [this](int code, const QByteArray&, const QByteArray&) {
            m_targetExists = code == 0;
            updateCommitsView();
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

        m_loading = false;
        m_error = false;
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
    m_previewCommits = preview.commits;
    m_previewFiles = preview.files;
    m_selectedCommitIndex = -1;
    m_ahead = preview.commits.size();
    if (m_pushButton) {
        m_pushButton->setEnabled(m_ahead > 0);
    }
    if (m_pushArrowButton) {
        m_pushArrowButton->setEnabled(m_ahead > 0);
    }
    updateCommitsView();
    updateFilesView();
    updateSummary();
}

void GitPushDialog::updateCommitsView()
{
    if (!m_commits) {
        return;
    }
    m_updatingCommits = true;
    m_commits->clear();
    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    const auto addPlaceholder = [this, &tokens](const QString& text) {
        auto* item = new QListWidgetItem(text, m_commits);
        item->setFlags(Qt::ItemIsEnabled);
        item->setData(Qt::UserRole, -2);
        item->setForeground(tokens.textMuted);
        item->setSizeHint(QSize(0, 24));
    };

    if (m_branch.isEmpty() && m_target.isEmpty()) {
        addPlaceholder(tr("Loading..."));
        m_updatingCommits = false;
        return;
    }

    QString remote = m_target;
    QString remoteBranch = m_branch;
    const int slash = m_target.indexOf(QLatin1Char('/'));
    if (slash > 0) {
        remote = m_target.left(slash);
        remoteBranch = m_target.mid(slash + 1);
    }
    const QString branchLine = slash > 0 ? QStringLiteral("%1 \u2192 %2 : %3").arg(m_branch, remote, remoteBranch)
                                         : QStringLiteral("%1 \u2192 %2").arg(m_branch, m_target);
    auto* branchItem = new QListWidgetItem(branchLine, m_commits);
    branchItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    branchItem->setData(Qt::UserRole, -1);
    QFont branchFont = branchItem->font();
    branchFont.setBold(true);
    branchItem->setFont(branchFont);
    branchItem->setSizeHint(QSize(0, 28));

    if (m_loading) {
        addPlaceholder(tr("Loading..."));
    } else if (m_error) {
        // Keep only the branch row so the error stays visible in the footer.
    } else if (m_previewCommits.isEmpty()) {
        addPlaceholder(tr("Nothing to push"));
    } else {
        for (int index = 0; index < m_previewCommits.size(); ++index) {
            const GitPushCommit& commit = m_previewCommits.at(index);
            auto* item = new QListWidgetItem(commit.subject, m_commits);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            item->setData(Qt::UserRole, index);
            item->setToolTip(commit.hash);
            item->setForeground(tokens.text);
            item->setSizeHint(QSize(0, 24));
        }
    }

    m_commits->setCurrentRow(0);
    m_updatingCommits = false;
}

void GitPushDialog::updateFilesView()
{
    if (!m_files) {
        return;
    }
    m_files->clear();
    QVector<GitChangedFile> files = m_previewFiles;
    if (m_selectedCommitIndex >= 0 && m_selectedCommitIndex < m_previewCommits.size()) {
        files = m_previewCommits.at(m_selectedCommitIndex).files;
    }
    if (files.isEmpty()) {
        return;
    }

    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    auto* root = new QTreeWidgetItem(m_files);
    root->setText(0, fileCountLabel(files.size()));
    root->setIcon(0, IconRegistry::instance().icon(QStringLiteral("folder")));
    root->setFlags(Qt::ItemIsEnabled);

    const auto addFileItem = [&](QTreeWidgetItem* parent, const GitChangedFile& file) {
        auto* item = new QTreeWidgetItem(parent);
        item->setText(0, QStringLiteral("%1  %2").arg(QFileInfo(file.path).fileName(), statusLabel(file)));
        item->setIcon(0, IconRegistry::instance().fileIcon(file.path));
        item->setToolTip(0, QStringLiteral("%1\n%2").arg(file.path, file.status));
        item->setData(0, Qt::UserRole, file.path);
        item->setData(0, Qt::UserRole + 1, file.status);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        item->setForeground(0, statusColor(file, tokens));
    };

    if (!m_groupByDirectory) {
        for (const GitChangedFile& file : files) {
            addFileItem(root, file);
        }
        m_files->expandAll();
        return;
    }

    QHash<QString, int> directoryCounts;
    for (const GitChangedFile& file : files) {
        const QStringList parts = directoryParts(file.path);
        QString prefix;
        for (const QString& part : parts) {
            prefix = prefix.isEmpty() ? part : prefix + QLatin1Char('/') + part;
            ++directoryCounts[prefix];
        }
    }

    QHash<QString, QTreeWidgetItem*> directoryItems;
    for (const GitChangedFile& file : files) {
        QTreeWidgetItem* parent = root;
        QString prefix;
        for (const QString& part : directoryParts(file.path)) {
            prefix = prefix.isEmpty() ? part : prefix + QLatin1Char('/') + part;
            auto it = directoryItems.find(prefix);
            if (it == directoryItems.end()) {
                auto* node = new QTreeWidgetItem(parent);
                node->setText(0, QStringLiteral("%1  %2").arg(part, fileCountLabel(directoryCounts.value(prefix))));
                node->setIcon(0, IconRegistry::instance().icon(QStringLiteral("folder")));
                node->setFlags(Qt::ItemIsEnabled);
                directoryItems.insert(prefix, node);
                parent = node;
            } else {
                parent = it.value();
            }
        }
        addFileItem(parent, file);
    }
    m_files->expandAll();
}

void GitPushDialog::setStatusState(const QString& state)
{
    if (!m_summaryLabel) {
        return;
    }
    m_summaryLabel->setProperty("pushState", state);
    m_summaryLabel->style()->unpolish(m_summaryLabel);
    m_summaryLabel->style()->polish(m_summaryLabel);
}

void GitPushDialog::updateSummary()
{
    if (m_warningLabel) {
        if (m_behind > 0) {
            m_warningLabel->setText(tr("The remote branch has %n commit(s) that you do not have. "
                                       "The push may be rejected until you pull or rebase.",
                                       "", m_behind));
            m_warningLabel->show();
        } else {
            m_warningLabel->hide();
        }
    }
    if (!m_summaryLabel || m_error) {
        return;
    }

    setStatusState({});
    if (m_loading) {
        m_summaryLabel->setText(tr("Loading..."));
        m_summaryLabel->show();
    } else if (!m_targetExists) {
        m_summaryLabel->setText(m_createsUpstream ? tr("New remote branch, it will be tracked")
                                                  : tr("New remote branch"));
        m_summaryLabel->show();
    } else if (m_ahead == 0) {
        m_summaryLabel->setText(tr("Nothing to push"));
        m_summaryLabel->show();
    } else {
        m_summaryLabel->clear();
        m_summaryLabel->hide();
    }
}

void GitPushDialog::showError(const QString& message)
{
    m_loading = false;
    m_error = true;
    if (m_pushButton) {
        m_pushButton->setEnabled(false);
    }
    if (m_pushArrowButton) {
        m_pushArrowButton->setEnabled(false);
    }
    updateCommitsView();
    if (m_summaryLabel) {
        setStatusState(QStringLiteral("error"));
        m_summaryLabel->setText(message);
        m_summaryLabel->show();
    }
}

void GitPushDialog::showFileDiff(const QString& path, const QString& diff)
{
    if (!m_diffDialog || !m_diffViewer || !m_diffDialog->isVisible()) {
        return;
    }
    m_diffDialog->setWindowTitle(tr("Diff: %1").arg(path));
    m_diffViewer->setSideBySide(true);
    m_diffViewer->setDiff(diff.isEmpty() ? tr("No textual changes for %1").arg(path) : diff);
}

void GitPushDialog::openFileDiff(const QString& path)
{
    if (!m_service || path.isEmpty() || m_previewCommits.isEmpty() && m_selectedCommitIndex >= 0) {
        return;
    }

    if (!m_diffDialog) {
        auto* dialog = new QDialog(this);
        dialog->setObjectName(QStringLiteral("GitPushFileDiffDialog"));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setModal(true);
        dialog->resize(1040, 660);
        auto* layout = new QVBoxLayout(dialog);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto* viewer = new DiffViewer(dialog);
        viewer->setObjectName(QStringLiteral("pushFileDiffViewer"));
        viewer->setSideBySide(true);
        layout->addWidget(viewer, 1);
        m_diffDialog = dialog;
        m_diffViewer = viewer;
    }

    const int requestId = ++m_diffRequestId;
    m_diffDialog->setWindowTitle(tr("Diff: %1").arg(path));
    if (m_diffViewer) {
        m_diffViewer->setSideBySide(true);
        m_diffViewer->setDiff(tr("Loading..."));
    }
    m_diffDialog->show();
    m_diffDialog->raise();
    m_diffDialog->activateWindow();

    QPointer<GitPushDialog> self(this);
    const auto runDiff = [self, requestId, path](const QStringList& arguments) {
        if (!self || !self->m_service) {
            return;
        }
        self->m_service->runCommand(
            arguments, [self, requestId, path](int code, const QByteArray& output, const QByteArray& error) {
                if (!self || requestId != self->m_diffRequestId) {
                    return;
                }
                self->showFileDiff(path, code == 0 ? QString::fromUtf8(output) : QString::fromUtf8(error));
            });
    };

    if (m_selectedCommitIndex >= 0 && m_selectedCommitIndex < m_previewCommits.size()) {
        const QString hash = m_previewCommits.at(m_selectedCommitIndex).hash;
        runDiff({QStringLiteral("show"), QStringLiteral("--first-parent"), QStringLiteral("--no-color"),
                 QStringLiteral("--format="), hash, QStringLiteral("--"), path});
        return;
    }
    if (m_targetExists) {
        runDiff({QStringLiteral("diff"), QStringLiteral("--no-color"), m_target, m_branch, QStringLiteral("--"), path});
        return;
    }
    if (m_previewCommits.isEmpty()) {
        return;
    }

    const QString oldest = m_previewCommits.constLast().hash;
    m_service->runCommand(
        {QStringLiteral("diff"), QStringLiteral("--no-color"), oldest + QLatin1Char('^'), m_branch,
         QStringLiteral("--"), path},
        [self, requestId, path, oldest](int code, const QByteArray& output, const QByteArray& error) {
            if (!self || requestId != self->m_diffRequestId) {
                return;
            }
            if (code == 0) {
                self->showFileDiff(path, QString::fromUtf8(output));
                return;
            }
            // The oldest unpushed commit is the root commit: diff against the empty tree.
            QPointer<GitPushDialog> retry = self;
            self->m_service->runCommand(
                {QStringLiteral("diff"), QStringLiteral("--no-color"),
                 QStringLiteral("4b825dc642cb6eb9a060e54bf8d69288fbee4904"), self->m_branch, QStringLiteral("--"),
                 path},
                [retry, requestId, path](int retryCode, const QByteArray& retryOutput, const QByteArray& retryError) {
                    if (!retry || requestId != retry->m_diffRequestId) {
                        return;
                    }
                    retry->showFileDiff(path, retryCode == 0 ? QString::fromUtf8(retryOutput)
                                                             : QString::fromUtf8(retryError));
                });
        });
}

} // namespace loom
