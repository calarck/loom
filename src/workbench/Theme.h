// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QColor>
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

class Theme
{
public:
    enum class Variant
    {
        Light,
        Dark,
    };

    static ThemeTokens tokens(Variant variant);
    static void apply(QApplication& app, Variant variant);
    static QString styleSheet(Variant variant);
};

} // namespace loom
