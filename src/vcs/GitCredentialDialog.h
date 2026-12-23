// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "settings/Settings.h"

#include <QByteArray>
#include <QDialog>
#include <QString>
#include <QStringList>

#include <functional>

class QCheckBox;
class QLineEdit;
class QPushButton;

namespace loom {

class GitService;

/// Collects a username and password/token for a project's HTTP(S) Git remote.
/// The password field is masked and can optionally be remembered per project.
class GitCredentialDialog : public QDialog
{
    Q_OBJECT

public:
    GitCredentialDialog(const QString& projectName, const QString& remoteUrl, const GitCredentials& initial,
                        bool rememberByDefault = true, QWidget* parent = nullptr);

    GitCredentials credentials() const;
    bool remember() const;

    void accept() override;

private:
    void updateState();

    QLineEdit* m_username = nullptr;
    QLineEdit* m_password = nullptr;
    QCheckBox* m_remember = nullptr;
    QPushButton* m_acceptButton = nullptr;
};

using GitCredentialCommandCallback =
    std::function<void(int exitCode, const QByteArray& output, const QByteArray& error)>;

/// Runs a Git command with the project's credentials for `remote`. Non-HTTP
/// remotes run unchanged. HTTP(S) remotes use saved credentials when present;
/// otherwise (or when saved credentials are rejected) the credential dialog is
/// shown. An empty `remote` checks every configured remote, which suits
/// commands such as `fetch --all`.
void runGitCommandWithCredentials(GitService* service, QWidget* parent, const QString& remote,
                                  const QStringList& arguments, GitCredentialCommandCallback callback);

/// Loads saved credentials for an HTTP(S) URL, prompting when none exist.
/// Used before clone, where the repository directory does not exist yet.
bool prepareGitCredentialsForUrl(QWidget* parent, const QString& projectRoot, const QString& remoteUrl,
                                 GitCredentials* credentials);

} // namespace loom
