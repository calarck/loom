// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/LanguageDetector.h"

#include <QFileInfo>
#include <QHash>

namespace loom {

namespace {

struct ExtraLanguage
{
    QString languageId;
    QString displayName;
    QString syntaxId;
};

QHash<QString, ExtraLanguage>& extraLanguages()
{
    static QHash<QString, ExtraLanguage> languages;
    return languages;
}

} // namespace

void registerExtraLanguage(const QString& extension, const QString& languageId, const QString& displayName,
                           const QString& syntaxId)
{
    QString normalized = extension.trimmed().toLower();
    while (normalized.startsWith(QLatin1Char('.'))) {
        normalized.remove(0, 1);
    }
    if (normalized.isEmpty()) {
        return;
    }
    extraLanguages().insert(normalized, ExtraLanguage{languageId, displayName, syntaxId});
}

void clearExtraLanguages() { extraLanguages().clear(); }

QString syntaxLanguageIdForPath(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();

    if (suffix == QStringLiteral("c") || suffix == QStringLiteral("h") || suffix == QStringLiteral("cc") ||
        suffix == QStringLiteral("cpp") || suffix == QStringLiteral("cxx") || suffix == QStringLiteral("hpp") ||
        suffix == QStringLiteral("hh") || suffix == QStringLiteral("hxx")) {
        return QStringLiteral("cpp");
    }
    if (suffix == QStringLiteral("py") || suffix == QStringLiteral("pyi") || suffix == QStringLiteral("pyw")) {
        return QStringLiteral("python");
    }
    if (suffix == QStringLiteral("js") || suffix == QStringLiteral("mjs") || suffix == QStringLiteral("cjs") ||
        suffix == QStringLiteral("jsx")) {
        return QStringLiteral("javascript");
    }
    if (suffix == QStringLiteral("java")) {
        return QStringLiteral("java");
    }

    const auto extra = extraLanguages().constFind(suffix);
    if (extra != extraLanguages().cend() && !extra->syntaxId.isEmpty()) {
        return extra->syntaxId;
    }

    return {};
}

QString lspLanguageIdForPath(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();

    if (suffix == QStringLiteral("py") || suffix == QStringLiteral("pyi") || suffix == QStringLiteral("pyw")) {
        return QStringLiteral("python");
    }
    if (suffix == QStringLiteral("js") || suffix == QStringLiteral("mjs") || suffix == QStringLiteral("cjs") ||
        suffix == QStringLiteral("jsx")) {
        return QStringLiteral("javascript");
    }
    if (suffix == QStringLiteral("ts") || suffix == QStringLiteral("tsx")) {
        return QStringLiteral("typescript");
    }
    if (suffix == QStringLiteral("java")) {
        return QStringLiteral("java");
    }

    return {};
}

QString languageNameForPath(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();

    if (suffix == QStringLiteral("cpp") || suffix == QStringLiteral("cc") || suffix == QStringLiteral("cxx") ||
        suffix == QStringLiteral("h") || suffix == QStringLiteral("hpp")) {
        return QStringLiteral("C++");
    }
    if (suffix == QStringLiteral("c")) {
        return QStringLiteral("C");
    }
    if (suffix == QStringLiteral("py") || suffix == QStringLiteral("pyi") || suffix == QStringLiteral("pyw")) {
        return QStringLiteral("Python");
    }
    if (suffix == QStringLiteral("js") || suffix == QStringLiteral("mjs") || suffix == QStringLiteral("cjs")) {
        return QStringLiteral("JavaScript");
    }
    if (suffix == QStringLiteral("jsx")) {
        return QStringLiteral("JavaScript React");
    }
    if (suffix == QStringLiteral("ts") || suffix == QStringLiteral("tsx")) {
        return QStringLiteral("TypeScript");
    }
    if (suffix == QStringLiteral("json") || suffix == QStringLiteral("jsonc")) {
        return QStringLiteral("JSON");
    }
    if (suffix == QStringLiteral("md") || suffix == QStringLiteral("mdx")) {
        return QStringLiteral("Markdown");
    }
    if (suffix == QStringLiteral("toml")) {
        return QStringLiteral("TOML");
    }
    if (suffix == QStringLiteral("yaml") || suffix == QStringLiteral("yml")) {
        return QStringLiteral("YAML");
    }
    if (suffix == QStringLiteral("html") || suffix == QStringLiteral("htm")) {
        return QStringLiteral("HTML");
    }
    if (suffix == QStringLiteral("css")) {
        return QStringLiteral("CSS");
    }
    if (suffix == QStringLiteral("java")) {
        return QStringLiteral("Java");
    }

    const auto extra = extraLanguages().constFind(suffix);
    if (extra != extraLanguages().cend()) {
        return extra->displayName;
    }

    return QStringLiteral("Plain Text");
}

} // namespace loom
