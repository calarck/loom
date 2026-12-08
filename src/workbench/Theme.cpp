// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/Theme.h"

#include <QApplication>
#include <QPalette>

namespace loom {

Theme::Variant Theme::s_variant = Theme::Variant::Dark;
QHash<QString, QColor> Theme::s_tokenOverrides;

Theme::Variant Theme::currentVariant() { return s_variant; }

Theme::Variant Theme::fromName(const QString& name)
{
    if (name == QStringLiteral("light")) {
        return Variant::Light;
    }
    if (name == QStringLiteral("high-contrast")) {
        return Variant::HighContrast;
    }
    return Variant::Dark;
}

QString Theme::name(Variant variant)
{
    switch (variant) {
    case Variant::Light:
        return QStringLiteral("light");
    case Variant::HighContrast:
        return QStringLiteral("high-contrast");
    case Variant::Dark:
        break;
    }
    return QStringLiteral("dark");
}

QJsonObject Theme::snapshot(Variant variant)
{
    const ThemeTokens tokens = Theme::tokens(variant);
    const SyntaxColors syntax = Theme::syntaxColors(variant);
    const auto color = [](const QColor& value) { return value.name(QColor::HexArgb); };

    const QJsonObject ui{
        {QStringLiteral("frame"), color(tokens.frame)},
        {QStringLiteral("island"), color(tokens.island)},
        {QStringLiteral("elevated"), color(tokens.elevated)},
        {QStringLiteral("text"), color(tokens.text)},
        {QStringLiteral("textMuted"), color(tokens.textMuted)},
        {QStringLiteral("accent"), color(tokens.accent)},
        {QStringLiteral("border"), color(tokens.border)},
        {QStringLiteral("selection"), color(tokens.selection)},
        {QStringLiteral("editorBackground"), color(tokens.editorBackground)},
        {QStringLiteral("editorText"), color(tokens.editorText)},
        {QStringLiteral("editorCurrentLine"), color(tokens.editorCurrentLine)},
        {QStringLiteral("editorGutter"), color(tokens.editorGutter)},
    };

    const QJsonObject syntaxObject{
        {QStringLiteral("keyword"), color(syntax.keyword)},
        {QStringLiteral("string"), color(syntax.string)},
        {QStringLiteral("comment"), color(syntax.comment)},
        {QStringLiteral("number"), color(syntax.number)},
        {QStringLiteral("type"), color(syntax.type)},
        {QStringLiteral("function"), color(syntax.function)},
        {QStringLiteral("variable"), color(syntax.variable)},
        {QStringLiteral("constant"), color(syntax.constant)},
        {QStringLiteral("operator"), color(syntax.operatorColor)},
        {QStringLiteral("punctuation"), color(syntax.punctuation)},
        {QStringLiteral("preprocessor"), color(syntax.preprocessor)},
        {QStringLiteral("property"), color(syntax.property)},
        {QStringLiteral("namespace"), color(syntax.namespaceColor)},
        {QStringLiteral("label"), color(syntax.label)},
        {QStringLiteral("builtin"), color(syntax.builtin)},
    };

    return QJsonObject{
        {QStringLiteral("name"), Theme::name(variant)},
        {QStringLiteral("ui"), ui},
        {QStringLiteral("syntax"), syntaxObject},
    };
}

SyntaxColors Theme::syntaxColors(Variant variant)
{
    if (variant == Variant::Light) {
        return SyntaxColors{
            .keyword = QColor(QStringLiteral("#0033b3")),
            .string = QColor(QStringLiteral("#067d17")),
            .comment = QColor(QStringLiteral("#8c8c8c")),
            .number = QColor(QStringLiteral("#1750eb")),
            .type = QColor(QStringLiteral("#267f99")),
            .function = QColor(QStringLiteral("#00627a")),
            .variable = QColor(QStringLiteral("#1f2329")),
            .constant = QColor(QStringLiteral("#871094")),
            .operatorColor = QColor(QStringLiteral("#1f2329")),
            .punctuation = QColor(QStringLiteral("#1f2329")),
            .preprocessor = QColor(QStringLiteral("#871094")),
            .property = QColor(QStringLiteral("#871094")),
            .namespaceColor = QColor(QStringLiteral("#267f99")),
            .label = QColor(QStringLiteral("#00627a")),
            .builtin = QColor(QStringLiteral("#0033b3")),
        };
    }

    if (variant == Variant::HighContrast) {
        return SyntaxColors{
            .keyword = QColor(QStringLiteral("#ffd700")),
            .string = QColor(QStringLiteral("#7ee787")),
            .comment = QColor(QStringLiteral("#b0b0b0")),
            .number = QColor(QStringLiteral("#79c0ff")),
            .type = QColor(QStringLiteral("#ffa657")),
            .function = QColor(QStringLiteral("#d2a8ff")),
            .variable = QColor(QStringLiteral("#ffffff")),
            .constant = QColor(QStringLiteral("#ff7b72")),
            .operatorColor = QColor(QStringLiteral("#ffffff")),
            .punctuation = QColor(QStringLiteral("#ffffff")),
            .preprocessor = QColor(QStringLiteral("#ffa657")),
            .property = QColor(QStringLiteral("#d2a8ff")),
            .namespaceColor = QColor(QStringLiteral("#79c0ff")),
            .label = QColor(QStringLiteral("#ffa657")),
            .builtin = QColor(QStringLiteral("#79c0ff")),
        };
    }

    return SyntaxColors{
        .keyword = QColor(QStringLiteral("#cf8e6d")),
        .string = QColor(QStringLiteral("#6aab73")),
        .comment = QColor(QStringLiteral("#7a7e85")),
        .number = QColor(QStringLiteral("#2aacb8")),
        .type = QColor(QStringLiteral("#56a8f5")),
        .function = QColor(QStringLiteral("#ffc66d")),
        .variable = QColor(QStringLiteral("#c8ccd4")),
        .constant = QColor(QStringLiteral("#9876aa")),
        .operatorColor = QColor(QStringLiteral("#a9b7c6")),
        .punctuation = QColor(QStringLiteral("#a9b7c6")),
        .preprocessor = QColor(QStringLiteral("#cc7832")),
        .property = QColor(QStringLiteral("#9876aa")),
        .namespaceColor = QColor(QStringLiteral("#a9b7c6")),
        .label = QColor(QStringLiteral("#b5b6e3")),
        .builtin = QColor(QStringLiteral("#2aacb8")),
    };
}

ThemeTokens Theme::tokens(Variant variant)
{
    ThemeTokens result;

    if (variant == Variant::Light) {
        result = ThemeTokens{
            .frame = QColor(QStringLiteral("#e9eaee")),
            .island = QColor(QStringLiteral("#ffffff")),
            .elevated = QColor(QStringLiteral("#f7f8f9")),
            .text = QColor(QStringLiteral("#1f2329")),
            .textMuted = QColor(QStringLiteral("#6c707e")),
            .accent = QColor(QStringLiteral("#3871e1")),
            .border = QColor(QStringLiteral("#d1d3d9")),
            .selection = QColor(QStringLiteral("#d0dffe")),
            .editorBackground = QColor(QStringLiteral("#ffffff")),
            .editorText = QColor(QStringLiteral("#1f2329")),
            .editorCurrentLine = QColor(QStringLiteral("#f2f4f8")),
            .editorGutter = QColor(QStringLiteral("#f7f8f9")),
        };
    } else if (variant == Variant::Dark) {
        result = ThemeTokens{
            .frame = QColor(QStringLiteral("#26282c")),
            .island = QColor(QStringLiteral("#191a1c")),
            .elevated = QColor(QStringLiteral("#212326")),
            .text = QColor(QStringLiteral("#d1d3d9")),
            .textMuted = QColor(QStringLiteral("#8c8f95")),
            .accent = QColor(QStringLiteral("#3871e1")),
            .border = QColor(QStringLiteral("#40434a")),
            .selection = QColor(QStringLiteral("#2a4371")),
            .editorBackground = QColor(QStringLiteral("#191a1c")),
            .editorText = QColor(QStringLiteral("#d1d3d9")),
            .editorCurrentLine = QColor(QStringLiteral("#1f2024")),
            .editorGutter = QColor(QStringLiteral("#1b1c1f")),
        };
    } else {
        result = ThemeTokens{
            .frame = QColor(QStringLiteral("#000000")),
            .island = QColor(QStringLiteral("#0a0a0a")),
            .elevated = QColor(QStringLiteral("#141414")),
            .text = QColor(QStringLiteral("#ffffff")),
            .textMuted = QColor(QStringLiteral("#c0c0c0")),
            .accent = QColor(QStringLiteral("#ffd700")),
            .border = QColor(QStringLiteral("#ffffff")),
            .selection = QColor(QStringLiteral("#0050a0")),
            .editorBackground = QColor(QStringLiteral("#000000")),
            .editorText = QColor(QStringLiteral("#ffffff")),
            .editorCurrentLine = QColor(QStringLiteral("#1a1a1a")),
            .editorGutter = QColor(QStringLiteral("#000000")),
        };
    }

    const auto apply = [](QColor& color, const QString& key) {
        if (s_tokenOverrides.contains(key)) {
            color = s_tokenOverrides.value(key);
        }
    };

    apply(result.frame, QStringLiteral("frame"));
    apply(result.island, QStringLiteral("island"));
    apply(result.elevated, QStringLiteral("elevated"));
    apply(result.text, QStringLiteral("text"));
    apply(result.textMuted, QStringLiteral("textMuted"));
    apply(result.accent, QStringLiteral("accent"));
    apply(result.border, QStringLiteral("border"));
    apply(result.selection, QStringLiteral("selection"));
    apply(result.editorBackground, QStringLiteral("editorBackground"));
    apply(result.editorText, QStringLiteral("editorText"));
    apply(result.editorCurrentLine, QStringLiteral("editorCurrentLine"));
    apply(result.editorGutter, QStringLiteral("editorGutter"));

    return result;
}

void Theme::setTokenOverrides(const QHash<QString, QColor>& overrides) { s_tokenOverrides = overrides; }

QHash<QString, QColor> Theme::tokenOverrides() { return s_tokenOverrides; }

void Theme::apply(QApplication& app, Variant variant)
{
    s_variant = variant;
    const ThemeTokens t = tokens(variant);

    QPalette palette;
    palette.setColor(QPalette::Window, t.frame);
    palette.setColor(QPalette::WindowText, t.text);
    palette.setColor(QPalette::Base, t.island);
    palette.setColor(QPalette::AlternateBase, t.editorCurrentLine);
    palette.setColor(QPalette::Mid, t.editorGutter);
    palette.setColor(QPalette::Text, t.text);
    palette.setColor(QPalette::PlaceholderText, t.textMuted);
    palette.setColor(QPalette::Button, t.island);
    palette.setColor(QPalette::ButtonText, t.text);
    palette.setColor(QPalette::Highlight, t.selection);
    palette.setColor(QPalette::HighlightedText, t.text);
    palette.setColor(QPalette::ToolTipBase, t.elevated);
    palette.setColor(QPalette::ToolTipText, t.text);
    palette.setColor(QPalette::Disabled, QPalette::Text, t.textMuted);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, t.textMuted);

    app.setPalette(palette);
    app.setStyleSheet(styleSheet(variant));
}

QString Theme::styleSheet(Variant variant)
{
    const ThemeTokens t = tokens(variant);

    QString qss = QStringLiteral(R"QSS(
QWidget {
    color: {text};
    font-size: 13px;
}
QMainWindow, QWidget#Frame {
    background: {frame};
}
QFrame#Island {
    background: {island};
    border-radius: 10px;
}
QFrame#Stripe {
    background: {frame};
    border-radius: 10px;
}
QLabel#PanelHeader {
    color: {text};
    font-weight: 600;
    padding: 8px 10px 4px 10px;
}
QLabel#PanelHint {
    color: {textMuted};
    padding: 4px 10px;
}
QLabel#StatusItem {
    color: {textMuted};
    padding: 0 8px;
}
QMenuBar {
    background: {frame};
    color: {text};
}
QMenuBar::item {
    background: transparent;
    padding: 4px 8px;
}
QMenuBar::item:selected {
    background: {selection};
    border-radius: 4px;
}
QMenu {
    background: {elevated};
    color: {text};
    border: 1px solid {border};
    padding: 4px;
}
QMenu::item {
    padding: 5px 24px 5px 12px;
    border-radius: 4px;
}
QMenu::item:selected {
    background: {selection};
}
QMenu::separator {
    height: 1px;
    background: {border};
    margin: 4px 8px;
}
QToolBar {
    background: transparent;
    border: none;
    spacing: 2px;
}
QToolButton {
    background: transparent;
    color: {textMuted};
    border: none;
    border-radius: 6px;
    padding: 5px 8px;
}
QToolButton:hover {
    background: {selection};
    color: {text};
}
QToolButton:checked {
    background: {accent};
    color: white;
}
QPlainTextEdit {
    background: {editor};
    color: {editorText};
    border: none;
    selection-background-color: {selection};
}
QTreeView {
    background: {island};
    color: {text};
    border: none;
    outline: 0;
}
QTreeView::item {
    height: 24px;
}
QTreeView::item:hover {
    background: {selection};
}
QTreeView::item:selected {
    background: {selection};
    color: {text};
}
QHeaderView::section {
    background: {island};
    color: {textMuted};
    border: none;
    padding: 4px;
}
QTabWidget::pane {
    border: none;
    background: {island};
    border-radius: 10px;
    top: -1px;
}
QTabBar::tab {
    background: transparent;
    color: {textMuted};
    padding: 5px 12px;
    margin: 2px;
    border-radius: 6px;
}
QTabBar::tab:hover {
    background: {selection};
    color: {text};
}
QTabBar::tab:selected {
    background: {elevated};
    color: {text};
}
QLineEdit {
    background: {island};
    color: {text};
    border: 1px solid {border};
    border-radius: 4px;
    padding: 4px 8px;
}
QLineEdit:focus {
    border: 1px solid {accent};
}
QFrame#FindBar {
    background: {elevated};
    border: 1px solid {border};
    border-radius: 6px;
}
QFrame#FindBar QLineEdit {
    background: {island};
    padding: 3px 6px;
}
QFrame#FindBar QToolButton {
    padding: 3px 6px;
}
QFrame#FindBar QToolButton:checked {
    background: {accent};
    color: white;
}
QLabel#FindResult {
    color: {textMuted};
    padding-left: 4px;
}
QFrame#CompletionPopup {
    background: {elevated};
    border: 1px solid {border};
    border-radius: 6px;
}QFrame#CompletionPopup QListWidget {
    background: transparent;
    border: none;
}
QFrame#CompletionPopup QListWidget::item {
    padding: 3px 6px;
}
QFrame#CompletionPopup QListWidget::item:selected {
    background: {selection};
    color: {text};
}
QFrame#HoverPopup {
    background: {elevated};
    border: 1px solid {border};
    border-radius: 6px;
}
QFrame#HoverPopup QTextBrowser {
    background: transparent;
    border: none;
    color: {text};
}
QSplitter::handle {
    background: transparent;
}
QScrollBar:vertical {
    background: transparent;
    width: 10px;
    margin: 0;
}
QScrollBar::handle:vertical {
    background: {border};
    border-radius: 5px;
    min-height: 24px;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
QScrollBar:horizontal {
    background: transparent;
    height: 10px;
    margin: 0;
}
QScrollBar::handle:horizontal {
    background: {border};
    border-radius: 5px;
    min-width: 24px;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}
QFrame#RestrictedBanner {
    background: {elevated};
    border: 1px solid {accent};
    border-radius: 6px;
}
QLabel#RestrictedText {
    color: {text};
}
QStatusBar {
    background: {frame};
    color: {textMuted};
}
QStatusBar::item {
    border: none;
}
QToolTip {
    background: {elevated};
    color: {text};
    border: 1px solid {border};
    padding: 4px;
}
)QSS");

    const auto substitute = [&qss](const char* key, const QColor& color) {
        qss.replace(QLatin1String(key), color.name());
    };

    substitute("{frame}", t.frame);
    substitute("{island}", t.island);
    substitute("{elevated}", t.elevated);
    substitute("{textMuted}", t.textMuted);
    substitute("{text}", t.text);
    substitute("{accent}", t.accent);
    substitute("{border}", t.border);
    substitute("{selection}", t.selection);
    substitute("{editor}", t.editorBackground);
    substitute("{editorText}", t.editorText);

    return qss;
}

} // namespace loom
