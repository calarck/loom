// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "settings/Settings.h"

#include <QByteArray>
#include <QString>

namespace loom {

/// True for remotes that authenticate with an HTTP(S) username and password
/// or token. SSH, local and file remotes are left to their own mechanisms.
bool isHttpGitUrl(const QString& url);

/// Canonical key used to store credentials per project. For a path that does
/// not exist yet (a clone destination) the existing parent is resolved.
QString normalizeProjectRoot(const QString& root);

/// Saved credentials for `projectRoot`, or empty credentials when none exist.
GitCredentials storedGitCredentials(const Settings& settings, const QString& projectRoot);

/// Store non-empty credentials for `projectRoot`; empty credentials remove
/// the project's saved entry.
void storeGitCredentials(Settings& settings, const QString& projectRoot, const GitCredentials& credentials);

/// Username embedded in an HTTP(S) remote URL, without the password.
QString gitCredentialUsernameFromUrl(const QString& url);

/// Response of the Git credential helper for an operation (`get`, `store`,
/// `erase`). Only `get` emits the username and password lines.
QByteArray gitCredentialHelperResponse(const QString& operation, const GitCredentials& credentials);

/// Entry point for `GIT_ASKPASS`-style invocation as a Git credential helper.
/// Reads and ignores the request body and writes credentials for `get`.
int runGitCredentialHelper(int argc, char* argv[]);

/// Whether a failed Git command looks like it was rejected because of
/// missing or wrong credentials, so the user should be asked again.
bool isGitAuthenticationError(const QByteArray& error);

} // namespace loom
