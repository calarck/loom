// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitCloneDialog.h"

#include "vcs/GitService.h"
#include "workbench/components/Ui.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace loom {

GitCloneDialog::GitCloneDialog(const QString& defaultDirectory, QWidget* parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("GitCloneDialog"));
    setWindowTitle(tr("Clone Git Repository"));
    resize(580, 240);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(8);

    auto* urlLabel = ui::label(tr("Repository URL:"), ui::LabelRole::Body, this);
    root->addWidget(urlLabel);

    m_urlEdit = ui::lineEdit(tr("https://github.com/user/repository.git"), this);
    m_urlEdit->setObjectName(QStringLiteral("gitCloneUrlEdit"));
    m_urlEdit->setClearButtonEnabled(true);
    root->addWidget(m_urlEdit);

    auto* directoryLabel = ui::label(tr("Directory:"), ui::LabelRole::Body, this);
    root->addWidget(directoryLabel);

    auto* directoryRow = new QHBoxLayout;
    directoryRow->setContentsMargins(0, 0, 0, 0);
    directoryRow->setSpacing(6);

    m_directoryEdit = ui::lineEdit(tr("Select a directory to clone into"), this);
    m_directoryEdit->setObjectName(QStringLiteral("gitCloneDirectoryEdit"));
    m_directoryEdit->setClearButtonEnabled(true);
    m_directoryEdit->setText(defaultDirectory);
    directoryRow->addWidget(m_directoryEdit, 1);

    auto* browseButton = ui::button(tr("Browse..."), ui::ButtonVariant::Secondary, this);
    browseButton->setObjectName(QStringLiteral("gitCloneBrowseButton"));
    directoryRow->addWidget(browseButton);
    root->addLayout(directoryRow);

    m_targetLabel = ui::label({}, ui::LabelRole::Hint, this);
    m_targetLabel->setObjectName(QStringLiteral("gitCloneTargetLabel"));
    m_targetLabel->setTextFormat(Qt::PlainText);
    m_targetLabel->setWordWrap(true);
    root->addWidget(m_targetLabel);

    m_statusLabel = ui::label({}, ui::LabelRole::Hint, this);
    m_statusLabel->setObjectName(QStringLiteral("gitCloneStatusLabel"));
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setWordWrap(true);
    root->addWidget(m_statusLabel);

    root->addStretch(1);

    auto* buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(8);
    buttons->addStretch(1);

    m_cloneButton = ui::button(tr("Clone"), ui::ButtonVariant::Primary, this);
    m_cloneButton->setObjectName(QStringLiteral("gitCloneConfirmButton"));
    m_cloneButton->setDefault(true);
    buttons->addWidget(m_cloneButton);

    auto* cancelButton = ui::button(tr("Cancel"), ui::ButtonVariant::Secondary, this);
    cancelButton->setObjectName(QStringLiteral("gitCloneCancelButton"));
    buttons->addWidget(cancelButton);
    root->addLayout(buttons);

    connect(browseButton, &QPushButton::clicked, this, &GitCloneDialog::browseDirectory);
    connect(m_cloneButton, &QPushButton::clicked, this, &GitCloneDialog::accept);
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_urlEdit, &QLineEdit::textChanged, this, [this] { updateState(); });
    connect(m_directoryEdit, &QLineEdit::textChanged, this, [this] { updateState(); });

    updateState();
}

QString GitCloneDialog::repositoryUrl() const { return m_urlEdit ? m_urlEdit->text().trimmed() : QString(); }

QString GitCloneDialog::directory() const { return m_directoryEdit ? m_directoryEdit->text().trimmed() : QString(); }

QString GitCloneDialog::targetPath() const { return cloneDestinationPath(repositoryUrl(), directory()); }

bool GitCloneDialog::targetExists() const
{
    const QString target = targetPath();
    return !target.isEmpty() && QFileInfo::exists(target);
}

void GitCloneDialog::accept()
{
    const QString url = repositoryUrl();
    const QString name = repositoryNameFromUrl(url);
    if (name.isEmpty()) {
        updateState();
        m_urlEdit->setFocus();
        return;
    }

    const QFileInfo directoryInfo(directory());
    if (!directoryInfo.isDir()) {
        updateState();
        m_directoryEdit->setFocus();
        return;
    }

    const QString target = cloneDestinationPath(url, directory());
    if (QFileInfo::exists(target)) {
        setStatus(tr("Project \"%1\" already exists in this directory.").arg(name), true);
        QMessageBox::warning(
            this, tr("Project Already Exists"),
            tr("A project named \"%1\" already exists in \"%2\".").arg(name, QDir::toNativeSeparators(directory())));
        return;
    }

    QDialog::accept();
}

void GitCloneDialog::browseDirectory()
{
    const QString current = directory();
    const QString start = QFileInfo(current).isDir() ? current : QDir::homePath();
    const QString chosen = QFileDialog::getExistingDirectory(this, tr("Select Directory"), start);
    if (!chosen.isEmpty()) {
        m_directoryEdit->setText(QDir::cleanPath(chosen));
    }
}

void GitCloneDialog::updateState()
{
    const QString url = repositoryUrl();
    const QString destination = directory();
    const QString name = repositoryNameFromUrl(url);
    const bool validDirectory = !destination.isEmpty() && QFileInfo(destination).isDir();
    const bool validTarget = !name.isEmpty() && validDirectory;
    const QString target = validTarget ? cloneDestinationPath(url, destination) : QString();

    m_targetLabel->clear();
    if (url.isEmpty()) {
        setStatus(tr("Enter a Git repository URL."), false);
    } else if (name.isEmpty()) {
        setStatus(tr("Could not determine a project name from the URL."), true);
    } else if (destination.isEmpty()) {
        setStatus(tr("Choose a destination directory."), false);
    } else if (!validDirectory) {
        setStatus(tr("Destination directory does not exist: %1").arg(QDir::toNativeSeparators(destination)), true);
    } else {
        m_targetLabel->setText(tr("Target: %1").arg(QDir::toNativeSeparators(target)));
        if (QFileInfo::exists(target)) {
            setStatus(tr("Project \"%1\" already exists in this directory.").arg(name), true);
        } else {
            setStatus(tr("Ready to clone into %1").arg(QDir::toNativeSeparators(target)), false);
        }
    }

    m_cloneButton->setEnabled(!url.isEmpty() && !name.isEmpty() && validDirectory);
}

void GitCloneDialog::setStatus(const QString& message, bool error)
{
    m_statusLabel->setText(message);
    m_statusLabel->setProperty("cloneState", error ? QStringLiteral("error") : QString());
    if (m_statusLabel->style()) {
        m_statusLabel->style()->unpolish(m_statusLabel);
        m_statusLabel->style()->polish(m_statusLabel);
    }
}

} // namespace loom
