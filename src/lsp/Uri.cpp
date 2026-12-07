// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/Uri.h"

#include <QUrl>

namespace loom {

QString pathToUri(const QString& path) { return QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded); }

QString uriToPath(const QString& uri) { return QUrl(uri).toLocalFile(); }

} // namespace loom
