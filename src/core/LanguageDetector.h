// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>

namespace loom {

// Tree-sitter language id ("cpp", "python", "javascript"), or empty when
// no bundled grammar handles the file.
QString syntaxLanguageIdForPath(const QString& path);

// LSP languageId ("python", "javascript", "typescript"), or empty.
QString lspLanguageIdForPath(const QString& path);

// Human-readable language name for the status bar.
QString languageNameForPath(const QString& path);

// Declarative language-pack contributions.
void registerExtraLanguage(const QString& extension, const QString& languageId, const QString& displayName,
                           const QString& syntaxId = {});
void clearExtraLanguages();

} // namespace loom
