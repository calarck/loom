// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QColor>
#include <QHash>
#include <QJsonObject>
#include <QString>

class QApplication;

namespace loom {

/**
 * Workbench palette. Names follow the semantic groups of OpenIDEA's
 * `tokens.css` (bg-*, fg-*, border-*, accent-*, vcs-*, diff-*).
 * Feature-specific palettes (project colours, flame graphs, database,
 * coverage, plots, splash, traffic lights) are intentionally out of scope
 * for this phase.
 */
/** ANSI palette used by the embedded terminal and run consoles. */
struct TerminalColors
{
    QColor foreground;
    QColor background;
    QColor black;
    QColor red;
    QColor green;
    QColor yellow;
    QColor blue;
    QColor magenta;
    QColor cyan;
    QColor white;
    QColor brightBlack;
    QColor brightRed;
    QColor brightGreen;
    QColor brightYellow;
    QColor brightBlue;
    QColor brightMagenta;
    QColor brightCyan;
    QColor brightWhite;

    QColor ansi(int index) const;
};

struct ThemeTokens
{
    // Surfaces (bg-*)
    QColor frame;
    QColor island;
    QColor elevated;
    QColor popup;
    QColor floatingToolbar;
    QColor input;
    QColor editorBackground;
    QColor editorText;
    QColor editorCurrentLine;
    QColor editorGutter;

    // States and selections
    QColor hover;
    QColor active;
    QColor selection;
    QColor selectionStrong;
    QColor searchMatch;
    QColor searchMatchCurrent;
    QColor matchedBrace;
    QColor inlay;

    // Chrome
    QColor stripe;
    QColor stripeHover;
    QColor stripeSelected;
    QColor stripeSelectedActive;
    QColor toolbarHover;
    QColor toolbarPressed;
    QColor toolbarSelected;
    QColor tabHover;
    QColor tabSelected;
    QColor tabSelectedInactive;

    // Status bar
    QColor statusBar;
    QColor statusBarText;
    QColor statusBarHover;
    QColor statusBarBorder;
    QColor statusBarWarning;
    QColor statusBarError;

    // Lines
    QColor border;
    QColor borderPopup;
    QColor borderStrong;
    QColor borderWindow;
    QColor controlOff;

    // Text (fg-*)
    QColor text;
    QColor textStrong;
    QColor textSecondary;
    QColor textMuted;
    QColor textFaint;
    QColor textGutter;
    QColor textIcon;
    QColor textOnAccent;

    // Accent
    QColor accent;
    QColor accentHover;
    QColor accentSoft;
    QColor link;

    // Status
    QColor danger;
    QColor warning;
    QColor success;
    QColor info;

    // VCS and diff
    QColor vcsModified;
    QColor vcsAdded;
    QColor vcsDeleted;
    QColor vcsUntracked;
    QColor vcsConflict;
    QColor vcsRenamed;
    QColor vcsIgnored;
    QColor diffAdded;
    QColor diffDeleted;
    QColor diffModified;
    QColor diffConflict;
    QColor diffAddedStrong;
    QColor diffDeletedStrong;
    QColor diffGutterAdded;
    QColor diffGutterDeleted;
    QColor diffGutterModified;

    TerminalColors terminal;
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

    QColor annotation;
    QColor attribute;
    QColor boolean;
    QColor className;
    QColor decorator;
    QColor docComment;
    QColor docCommentTag;
    QColor docMarkup;
    QColor docstring;
    QColor escape;
    QColor functionCall;
    QColor global;
    QColor invalid;
    QColor keywordArg;
    QColor link;
    QColor markupCode;
    QColor markupHeading;
    QColor parameter;
    QColor predefined;
    QColor regexp;
    QColor self;
    QColor tag;
    QColor todo;
    QColor typeParameter;
};

/** Fixed workbench metrics, taken from OpenIDEA's Islands design contract. */
struct ThemeMetrics
{
    int islandGap = 6;
    int islandRadius = 10;
    int compactIslandGap = 4;
    int compactIslandRadius = 8;
    int stripeWidth = 40;
    int titleBarHeight = 40;
    int statusBarHeight = 32;
    int rowHeight = 24;
    int controlHeight = 28;
    int tabHeight = 28;
    int tabBarHeight = 38;
    int toolWindowHeaderHeight = 40;
    int fontSizeUi = 13;
    int fontSizeLabel = 12;
    int fontSizeTiny = 11;
    int fontSizeInputLarge = 15;
    int fontSizeCode = 13;
    int lineHeightCode = 22;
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
    static ThemeMetrics metrics();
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
