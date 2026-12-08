// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QString>

class QApplication;

namespace loom {

struct ThemeTokens
{
    QColor frame;
    QColor island;
    QColor elevated;
    QColor text;
    QColor textMuted;
    QColor accent;
    QColor border;
    QColor selection;
    QColor editorBackground;
    QColor editorText;
    QColor editorCurrentLine;
    QColor editorGutter;
};

struct SyntaxColors
{
    QColor keyword;
    QColor string;
    QColor comment;
    QColor number;
    QColor type;
    QColor function;
    QColor variable;
    QColor constant;
    QColor operatorColor;
    QColor punctuation;
    QColor preprocessor;
    QColor property;
    QColor namespaceColor;
    QColor label;
    QColor builtin;
};

class Theme
{
public:
    enum class Variant
    {
        Light,
        Dark,
        HighContrast,
    };

    static ThemeTokens tokens(Variant variant);
    static SyntaxColors syntaxColors(Variant variant);
    static Variant currentVariant();
    static Variant fromName(const QString& name);
    static QString name(Variant variant);
    static QJsonObject snapshot(Variant variant);
    static void setTokenOverrides(const QHash<QString, QColor>& overrides);
    static QHash<QString, QColor> tokenOverrides();
    static void apply(QApplication& app, Variant variant);
    static QString styleSheet(Variant variant);

private:
    static Variant s_variant;
    static QHash<QString, QColor> s_tokenOverrides;
};

} // namespace loom
