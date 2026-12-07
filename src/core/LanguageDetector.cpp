// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "core/LanguageDetector.h"

#include <QFileInfo>

namespace loom {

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

    return QStringLiteral("Plain Text");
}

} // namespace loom
