// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitCredentialDialog.h"

#include "vcs/GitCredentials.h"
#include "vcs/GitService.h"
#include "workbench/components/Ui.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

namespace loom {

namespace {

QString credentialProjectName(const QString& projectRoot, const QString& remoteUrl)
{
    if (!projectRoot.isEmpty()) {
        const QString name = QFileInfo(projectRoot).fileName();
        if (!name.isEmpty()) {
            return name;
        }
    }
    const int slash = remoteUrl.lastIndexOf(QLatin1Char('/'));
    QString name = remoteUrl.mid(slash + 1);
    if (name.endsWith(QStringLiteral(".git"), Qt::CaseInsensitive)) {
        name.chop(4);
    }
    return name.isEmpty() ? QCoreApplication::translate("GitCredentialDialog", "repository") : name;
}

QString displayRemoteUrl(const QString& remoteUrl)
{
    QString url = remoteUrl.trimmed();
    const int scheme = url.indexOf(QStringLiteral("://"));
    if (scheme >= 0) {
        const int at = url.indexOf(QLatin1Char('@'), scheme + 3);
        const int slash = url.indexOf(QLatin1Char('/'), scheme + 3);
        if (at > scheme && (slash < 0 || at < slash)) {
            url.remove(scheme + 3, at - (scheme + 3) + 1);
        }
    }
    return url;
}

QString firstHttpUrl(const QStringList& urls)
{
    for (const QString& url : urls) {
        if (isHttpGitUrl(url)) {
            return url;
        }
    }
    return {};
}

bool hasHttpUrl(const QStringList& urls)
{
    for (const QString& url : urls) {
        if (isHttpGitUrl(url)) {
            return true;
        }
    }
    return false;
}

void queryRemoteUrls(GitService* service, const QString& remote, std::function<void(const QStringList&)> done)
{
    QPointer<GitService> guard(service);
    service->runCommand({QStringLiteral("remote"), QStringLiteral("-v")},
                        [guard, remote, done = std::move(done)](int code, const QByteArray& output, const QByteArray&) {
                            if (!guard) {
                                return;
                            }
                            QStringList urls;
                            if (code == 0) {
                                for (QByteArray raw : output.split('\n')) {
                                    raw = raw.trimmed();
                                    const int tab = raw.indexOf('\t');
                                    if (tab <= 0) {
                                        continue;
                                    }
                                    const QString name = QString::fromUtf8(raw.left(tab));
                                    if (!remote.isEmpty() && name != remote) {
                                        continue;
                                    }
                                    QString rest = QString::fromUtf8(raw.mid(tab + 1)).trimmed();
                                    if (rest.endsWith(QStringLiteral(" (fetch)")) ||
                                        rest.endsWith(QStringLiteral(" (push)"))) {
                                        rest.chop(8);
                                    }
                                    const QString url = rest.trimmed();
                                    if (!url.isEmpty() && !urls.contains(url)) {
                                        urls.append(url);
                                    }
                                }
                            }
                            done(urls);
                        });
}

void saveCredentialsForProject(const QString& projectRoot, const GitCredentials& credentials, bool remember,
                               bool hadStored)
{
    if (!remember && !hadStored) {
        return;
    }

    SettingsService& service = SettingsService::instance();
    Settings settings = service.settings();
    if (remember) {
        storeGitCredentials(settings, projectRoot, credentials);
    } else {
        storeGitCredentials(settings, projectRoot, {});
    }
    service.setSettings(settings);
    service.save();
}

} // namespace

GitCredentialDialog::GitCredentialDialog(const QString& projectName, const QString& remoteUrl,
                                         const GitCredentials& initial, bool rememberByDefault, QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("GitCredentialDialog"));
    setWindowTitle(tr("Git Authentication"));
    resize(460, 230);
    setModal(true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 12);
    layout->setSpacing(8);

    auto* title = ui::label(tr("Enter Git credentials for %1").arg(credentialProjectName(projectName, remoteUrl)),
                            ui::LabelRole::Title, this);
    title->setObjectName(QStringLiteral("gitCredentialTitleLabel"));
    title->setWordWrap(true);
    layout->addWidget(title);

    if (!remoteUrl.isEmpty()) {
        auto* remoteLabel = ui::label(displayRemoteUrl(remoteUrl), ui::LabelRole::Hint, this);
        remoteLabel->setObjectName(QStringLiteral("gitCredentialRemoteLabel"));
        remoteLabel->setTextFormat(Qt::PlainText);
        remoteLabel->setWordWrap(true);
        layout->addWidget(remoteLabel);
    }

    auto* form = new QFormLayout;
    form->setContentsMargins(0, 4, 0, 4);
    form->setSpacing(6);

    m_username = ui::lineEdit(tr("Username"), this);
    m_username->setObjectName(QStringLiteral("gitCredentialUsernameEdit"));
    m_username->setText(initial.username);
    form->addRow(tr("Username:"), m_username);

    m_password = ui::lineEdit(tr("Password or token"), this);
    m_password->setObjectName(QStringLiteral("gitCredentialPasswordEdit"));
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setText(initial.password);
    form->addRow(tr("Password or token:"), m_password);
    layout->addLayout(form);

    m_remember = ui::checkBox(tr("Remember for this project"), rememberByDefault, this);
    m_remember->setObjectName(QStringLiteral("gitCredentialRememberCheck"));
    m_remember->setChecked(rememberByDefault);
    layout->addWidget(m_remember);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->setObjectName(QStringLiteral("gitCredentialButtons"));
    m_acceptButton = buttons->button(QDialogButtonBox::Ok);
    if (m_acceptButton) {
        m_acceptButton->setObjectName(QStringLiteral("gitCredentialAcceptButton"));
        m_acceptButton->setText(tr("OK"));
    }
    if (QPushButton* cancel = buttons->button(QDialogButtonBox::Cancel)) {
        cancel->setObjectName(QStringLiteral("gitCredentialCancelButton"));
        cancel->setText(tr("Cancel"));
    }
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &GitCredentialDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_username, &QLineEdit::textChanged, this, [this] { updateState(); });
    connect(m_password, &QLineEdit::textChanged, this, [this] { updateState(); });

    updateState();
    m_username->setFocus();
    m_username->selectAll();
}

GitCredentials GitCredentialDialog::credentials() const
{
    return GitCredentials{m_username ? m_username->text().trimmed() : QString(),
                          m_password ? m_password->text() : QString()};
}

bool GitCredentialDialog::remember() const { return m_remember && m_remember->isChecked(); }

void GitCredentialDialog::accept()
{
    if (!credentials().isValid()) {
        if (m_username && m_username->text().trimmed().isEmpty()) {
            m_username->setFocus();
        } else if (m_password) {
            m_password->setFocus();
        }
        updateState();
        return;
    }
    QDialog::accept();
}

void GitCredentialDialog::updateState()
{
    if (m_acceptButton) {
        m_acceptButton->setEnabled(credentials().isValid());
    }
}

void runGitCommandWithCredentials(GitService* service, QWidget* parent, const QString& remote,
                                  const QStringList& arguments, GitCredentialCommandCallback callback)
{
    if (!service || !callback) {
        return;
    }

    QPointer<GitService> serviceGuard(service);
    QPointer<QWidget> parentGuard(parent);
    const QString projectRoot = normalizeProjectRoot(service->repositoryRoot());

    queryRemoteUrls(service, remote, [=](const QStringList& urls) mutable {
        if (!serviceGuard) {
            return;
        }

        if (!hasHttpUrl(urls)) {
            serviceGuard->setCredentials({});
            serviceGuard->runCommand(arguments, std::move(callback));
            return;
        }

        const QString remoteUrl = firstHttpUrl(urls);
        const auto promptParent = [&parentGuard] { return parentGuard ? parentGuard.data() : nullptr; };

        auto runWithRetry = [=](const GitCredentials& credentials, bool credentialsAreStored) mutable {
            if (!serviceGuard) {
                return;
            }
            serviceGuard->setCredentials(credentials);
            serviceGuard->runCommand(
                arguments, [=](int code, const QByteArray& output, const QByteArray& error) mutable {
                    if (code == 0 || !isGitAuthenticationError(error)) {
                        callback(code, output, error);
                        return;
                    }
                    if (!serviceGuard) {
                        return;
                    }
                    QTimer::singleShot(0, serviceGuard.data(), [=]() mutable {
                        if (!serviceGuard) {
                            return;
                        }
                        const QString projectName = credentialProjectName(projectRoot, remoteUrl);
                        GitCredentialDialog dialog(projectName, remoteUrl, credentials, credentialsAreStored,
                                                   promptParent());
                        if (dialog.exec() != QDialog::Accepted) {
                            callback(code, output, error);
                            return;
                        }
                        const GitCredentials updated = dialog.credentials();
                        const bool remember = dialog.remember();
                        saveCredentialsForProject(projectRoot, updated, remember, credentialsAreStored);
                        serviceGuard->setCredentials(updated);
                        serviceGuard->runCommand(arguments, callback);
                    });
                });
        };

        const GitCredentials stored = storedGitCredentials(SettingsService::instance().settings(), projectRoot);
        if (stored.isValid()) {
            runWithRetry(stored, true);
            return;
        }

        QTimer::singleShot(0, serviceGuard.data(), [=]() mutable {
            if (!serviceGuard) {
                return;
            }
            GitCredentials initial;
            initial.username = gitCredentialUsernameFromUrl(remoteUrl);
            const QString projectName = credentialProjectName(projectRoot, remoteUrl);
            GitCredentialDialog dialog(projectName, remoteUrl, initial, true, promptParent());
            if (dialog.exec() != QDialog::Accepted) {
                callback(-1, {},
                         QCoreApplication::translate("GitCredentialDialog", "Authentication cancelled").toUtf8());
                return;
            }
            const GitCredentials entered = dialog.credentials();
            const bool remember = dialog.remember();
            saveCredentialsForProject(projectRoot, entered, remember, false);
            runWithRetry(entered, remember);
        });
    });
}

bool prepareGitCredentialsForUrl(QWidget* parent, const QString& projectRoot, const QString& remoteUrl,
                                 GitCredentials* credentials)
{
    if (credentials) {
        *credentials = {};
    }
    if (!isHttpGitUrl(remoteUrl)) {
        return true;
    }

    const QString root = normalizeProjectRoot(projectRoot);
    const GitCredentials stored = storedGitCredentials(SettingsService::instance().settings(), root);
    if (stored.isValid()) {
        if (credentials) {
            *credentials = stored;
        }
        return true;
    }

    GitCredentials initial;
    initial.username = gitCredentialUsernameFromUrl(remoteUrl);
    GitCredentialDialog dialog(credentialProjectName(root, remoteUrl), remoteUrl, initial, true, parent);
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    const GitCredentials entered = dialog.credentials();
    saveCredentialsForProject(root, entered, dialog.remember(), false);
    if (credentials) {
        *credentials = entered;
    }
    return true;
}

} // namespace loom
