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
    const ThemeMetrics metrics = Theme::metrics();
    const auto color = [](const QColor& value) { return value.name(QColor::HexArgb); };

    const QJsonObject ui{
        {QStringLiteral("frame"), color(tokens.frame)},
        {QStringLiteral("island"), color(tokens.island)},
        {QStringLiteral("elevated"), color(tokens.elevated)},
        {QStringLiteral("popup"), color(tokens.popup)},
        {QStringLiteral("floatingToolbar"), color(tokens.floatingToolbar)},
        {QStringLiteral("input"), color(tokens.input)},
        {QStringLiteral("editorBackground"), color(tokens.editorBackground)},
        {QStringLiteral("editorText"), color(tokens.editorText)},
        {QStringLiteral("editorCurrentLine"), color(tokens.editorCurrentLine)},
        {QStringLiteral("editorGutter"), color(tokens.editorGutter)},
        {QStringLiteral("hover"), color(tokens.hover)},
        {QStringLiteral("active"), color(tokens.active)},
        {QStringLiteral("selection"), color(tokens.selection)},
        {QStringLiteral("selectionStrong"), color(tokens.selectionStrong)},
        {QStringLiteral("searchMatch"), color(tokens.searchMatch)},
        {QStringLiteral("searchMatchCurrent"), color(tokens.searchMatchCurrent)},
        {QStringLiteral("matchedBrace"), color(tokens.matchedBrace)},
        {QStringLiteral("inlay"), color(tokens.inlay)},
        {QStringLiteral("stripe"), color(tokens.stripe)},
        {QStringLiteral("stripeHover"), color(tokens.stripeHover)},
        {QStringLiteral("stripeSelected"), color(tokens.stripeSelected)},
        {QStringLiteral("stripeSelectedActive"), color(tokens.stripeSelectedActive)},
        {QStringLiteral("toolbarHover"), color(tokens.toolbarHover)},
        {QStringLiteral("toolbarPressed"), color(tokens.toolbarPressed)},
        {QStringLiteral("toolbarSelected"), color(tokens.toolbarSelected)},
        {QStringLiteral("tabHover"), color(tokens.tabHover)},
        {QStringLiteral("tabSelected"), color(tokens.tabSelected)},
        {QStringLiteral("tabSelectedInactive"), color(tokens.tabSelectedInactive)},
        {QStringLiteral("border"), color(tokens.border)},
        {QStringLiteral("borderPopup"), color(tokens.borderPopup)},
        {QStringLiteral("borderStrong"), color(tokens.borderStrong)},
        {QStringLiteral("borderWindow"), color(tokens.borderWindow)},
        {QStringLiteral("controlOff"), color(tokens.controlOff)},
        {QStringLiteral("text"), color(tokens.text)},
        {QStringLiteral("textStrong"), color(tokens.textStrong)},
        {QStringLiteral("textSecondary"), color(tokens.textSecondary)},
        {QStringLiteral("textMuted"), color(tokens.textMuted)},
        {QStringLiteral("textFaint"), color(tokens.textFaint)},
        {QStringLiteral("textGutter"), color(tokens.textGutter)},
        {QStringLiteral("textIcon"), color(tokens.textIcon)},
        {QStringLiteral("textOnAccent"), color(tokens.textOnAccent)},
        {QStringLiteral("accent"), color(tokens.accent)},
        {QStringLiteral("accentHover"), color(tokens.accentHover)},
        {QStringLiteral("accentSoft"), color(tokens.accentSoft)},
        {QStringLiteral("link"), color(tokens.link)},
        {QStringLiteral("danger"), color(tokens.danger)},
        {QStringLiteral("warning"), color(tokens.warning)},
        {QStringLiteral("success"), color(tokens.success)},
        {QStringLiteral("info"), color(tokens.info)},
        {QStringLiteral("vcsModified"), color(tokens.vcsModified)},
        {QStringLiteral("vcsAdded"), color(tokens.vcsAdded)},
        {QStringLiteral("vcsDeleted"), color(tokens.vcsDeleted)},
        {QStringLiteral("vcsUntracked"), color(tokens.vcsUntracked)},
        {QStringLiteral("vcsConflict"), color(tokens.vcsConflict)},
        {QStringLiteral("diffAdded"), color(tokens.diffAdded)},
        {QStringLiteral("diffDeleted"), color(tokens.diffDeleted)},
        {QStringLiteral("diffConflict"), color(tokens.diffConflict)},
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
        {QStringLiteral("annotation"), color(syntax.annotation)},
        {QStringLiteral("attribute"), color(syntax.attribute)},
        {QStringLiteral("boolean"), color(syntax.boolean)},
        {QStringLiteral("className"), color(syntax.className)},
        {QStringLiteral("decorator"), color(syntax.decorator)},
        {QStringLiteral("docComment"), color(syntax.docComment)},
        {QStringLiteral("docCommentTag"), color(syntax.docCommentTag)},
        {QStringLiteral("docMarkup"), color(syntax.docMarkup)},
        {QStringLiteral("docstring"), color(syntax.docstring)},
        {QStringLiteral("escape"), color(syntax.escape)},
        {QStringLiteral("functionCall"), color(syntax.functionCall)},
        {QStringLiteral("global"), color(syntax.global)},
        {QStringLiteral("invalid"), color(syntax.invalid)},
        {QStringLiteral("keywordArg"), color(syntax.keywordArg)},
        {QStringLiteral("link"), color(syntax.link)},
        {QStringLiteral("markupCode"), color(syntax.markupCode)},
        {QStringLiteral("markupHeading"), color(syntax.markupHeading)},
        {QStringLiteral("parameter"), color(syntax.parameter)},
        {QStringLiteral("predefined"), color(syntax.predefined)},
        {QStringLiteral("regexp"), color(syntax.regexp)},
        {QStringLiteral("self"), color(syntax.self)},
        {QStringLiteral("tag"), color(syntax.tag)},
        {QStringLiteral("todo"), color(syntax.todo)},
        {QStringLiteral("typeParameter"), color(syntax.typeParameter)},
    };

    const QJsonObject metricsObject{
        {QStringLiteral("islandGap"), metrics.islandGap},
        {QStringLiteral("islandRadius"), metrics.islandRadius},
        {QStringLiteral("compactIslandGap"), metrics.compactIslandGap},
        {QStringLiteral("compactIslandRadius"), metrics.compactIslandRadius},
        {QStringLiteral("stripeWidth"), metrics.stripeWidth},
        {QStringLiteral("titleBarHeight"), metrics.titleBarHeight},
        {QStringLiteral("statusBarHeight"), metrics.statusBarHeight},
        {QStringLiteral("rowHeight"), metrics.rowHeight},
        {QStringLiteral("controlHeight"), metrics.controlHeight},
        {QStringLiteral("tabHeight"), metrics.tabHeight},
        {QStringLiteral("tabBarHeight"), metrics.tabBarHeight},
        {QStringLiteral("toolWindowHeaderHeight"), metrics.toolWindowHeaderHeight},
        {QStringLiteral("fontSizeUi"), metrics.fontSizeUi},
        {QStringLiteral("fontSizeLabel"), metrics.fontSizeLabel},
        {QStringLiteral("fontSizeTiny"), metrics.fontSizeTiny},
        {QStringLiteral("fontSizeInputLarge"), metrics.fontSizeInputLarge},
        {QStringLiteral("fontSizeCode"), metrics.fontSizeCode},
        {QStringLiteral("lineHeightCode"), metrics.lineHeightCode},
    };

    return QJsonObject{
        {QStringLiteral("name"), Theme::name(variant)},
        {QStringLiteral("ui"), ui},
        {QStringLiteral("syntax"), syntaxObject},
        {QStringLiteral("metrics"), metricsObject},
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
            .annotation = QColor(QStringLiteral("#9e880d")),
            .attribute = QColor(QStringLiteral("#1f2329")),
            .boolean = QColor(QStringLiteral("#0033b3")),
            .className = QColor(QStringLiteral("#267f99")),
            .decorator = QColor(QStringLiteral("#9e880d")),
            .docComment = QColor(QStringLiteral("#8c8c8c")),
            .docCommentTag = QColor(QStringLiteral("#9e880d")),
            .docMarkup = QColor(QStringLiteral("#067d17")),
            .docstring = QColor(QStringLiteral("#067d17")),
            .escape = QColor(QStringLiteral("#871094")),
            .functionCall = QColor(QStringLiteral("#00627a")),
            .global = QColor(QStringLiteral("#1f2329")),
            .invalid = QColor(QStringLiteral("#c54e58")),
            .keywordArg = QColor(QStringLiteral("#1f2329")),
            .link = QColor(QStringLiteral("#2f5eb9")),
            .markupCode = QColor(QStringLiteral("#067d17")),
            .markupHeading = QColor(QStringLiteral("#00627a")),
            .parameter = QColor(QStringLiteral("#1f2329")),
            .predefined = QColor(QStringLiteral("#267f99")),
            .regexp = QColor(QStringLiteral("#067d17")),
            .self = QColor(QStringLiteral("#871094")),
            .tag = QColor(QStringLiteral("#0033b3")),
            .todo = QColor(QStringLiteral("#2f5eb9")),
            .typeParameter = QColor(QStringLiteral("#267f99")),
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
            .annotation = QColor(QStringLiteral("#ffd700")),
            .attribute = QColor(QStringLiteral("#ffffff")),
            .boolean = QColor(QStringLiteral("#ffd700")),
            .className = QColor(QStringLiteral("#ffa657")),
            .decorator = QColor(QStringLiteral("#ffd700")),
            .docComment = QColor(QStringLiteral("#b0b0b0")),
            .docCommentTag = QColor(QStringLiteral("#ffd700")),
            .docMarkup = QColor(QStringLiteral("#7ee787")),
            .docstring = QColor(QStringLiteral("#7ee787")),
            .escape = QColor(QStringLiteral("#ffa657")),
            .functionCall = QColor(QStringLiteral("#d2a8ff")),
            .global = QColor(QStringLiteral("#ffffff")),
            .invalid = QColor(QStringLiteral("#ff7b72")),
            .keywordArg = QColor(QStringLiteral("#ffffff")),
            .link = QColor(QStringLiteral("#79c0ff")),
            .markupCode = QColor(QStringLiteral("#7ee787")),
            .markupHeading = QColor(QStringLiteral("#ffd700")),
            .parameter = QColor(QStringLiteral("#ffffff")),
            .predefined = QColor(QStringLiteral("#79c0ff")),
            .regexp = QColor(QStringLiteral("#7ee787")),
            .self = QColor(QStringLiteral("#d2a8ff")),
            .tag = QColor(QStringLiteral("#ffd700")),
            .todo = QColor(QStringLiteral("#79c0ff")),
            .typeParameter = QColor(QStringLiteral("#ffa657")),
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
        .annotation = QColor(QStringLiteral("#bbc529")),
        .attribute = QColor(QStringLiteral("#bababa")),
        .boolean = QColor(QStringLiteral("#cc7832")),
        .className = QColor(QStringLiteral("#56a8f5")),
        .decorator = QColor(QStringLiteral("#bbc529")),
        .docComment = QColor(QStringLiteral("#7a7e85")),
        .docCommentTag = QColor(QStringLiteral("#cf8e6d")),
        .docMarkup = QColor(QStringLiteral("#6aab73")),
        .docstring = QColor(QStringLiteral("#6aab73")),
        .escape = QColor(QStringLiteral("#d19a66")),
        .functionCall = QColor(QStringLiteral("#56a8f5")),
        .global = QColor(QStringLiteral("#c8ccd4")),
        .invalid = QColor(QStringLiteral("#f14c4c")),
        .keywordArg = QColor(QStringLiteral("#c8ccd4")),
        .link = QColor(QStringLiteral("#56a8f5")),
        .markupCode = QColor(QStringLiteral("#6aab73")),
        .markupHeading = QColor(QStringLiteral("#ffc66d")),
        .parameter = QColor(QStringLiteral("#a9b7c6")),
        .predefined = QColor(QStringLiteral("#2aacb8")),
        .regexp = QColor(QStringLiteral("#6aab73")),
        .self = QColor(QStringLiteral("#9876aa")),
        .tag = QColor(QStringLiteral("#cf8e6d")),
        .todo = QColor(QStringLiteral("#56a8f5")),
        .typeParameter = QColor(QStringLiteral("#56a8f5")),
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
            .popup = QColor(QStringLiteral("#ffffff")),
            .floatingToolbar = QColor(QStringLiteral("#f7f8f9")),
            .input = QColor(QStringLiteral("#ffffff")),
            .editorBackground = QColor(QStringLiteral("#ffffff")),
            .editorText = QColor(QStringLiteral("#1f2329")),
            .editorCurrentLine = QColor(QStringLiteral("#f2f4f8")),
            .editorGutter = QColor(QStringLiteral("#f7f8f9")),
            .hover = QColor(QStringLiteral("#f0f2f5")),
            .active = QColor(QStringLiteral("#e9edf5")),
            .selection = QColor(QStringLiteral("#d0dffe")),
            .selectionStrong = QColor(QStringLiteral("#b3ccff")),
            .searchMatch = QColor(QStringLiteral("#d9ead3")),
            .searchMatchCurrent = QColor(QStringLiteral("#b6d7a8")),
            .matchedBrace = QColor(QStringLiteral("#e8f0fe")),
            .inlay = QColor(QStringLiteral("#f0f2f5")),
            .stripe = QColor(QStringLiteral("#e9eaee")),
            .stripeHover = QColor(QStringLiteral("#dfe2e8")),
            .stripeSelected = QColor(QStringLiteral("#d0dffe")),
            .stripeSelectedActive = QColor(QStringLiteral("#3871e1")),
            .toolbarHover = QColor(QStringLiteral("#e3e6eb")),
            .toolbarPressed = QColor(QStringLiteral("#d7dbe2")),
            .toolbarSelected = QColor(QStringLiteral("#d0dffe")),
            .tabHover = QColor(QStringLiteral("#f0f2f5")),
            .tabSelected = QColor(QStringLiteral("#ffffff")),
            .tabSelectedInactive = QColor(QStringLiteral("#f7f8f9")),
            .border = QColor(QStringLiteral("#e9eaee")),
            .borderPopup = QColor(QStringLiteral("#d1d3d9")),
            .borderStrong = QColor(QStringLiteral("#d1d3d9")),
            .borderWindow = QColor(QStringLiteral("#d1d3d9")),
            .controlOff = QColor(QStringLiteral("#9fa2a8")),
            .text = QColor(QStringLiteral("#1f2329")),
            .textStrong = QColor(QStringLiteral("#000000")),
            .textSecondary = QColor(QStringLiteral("#5f6269")),
            .textMuted = QColor(QStringLiteral("#6c707e")),
            .textFaint = QColor(QStringLiteral("#9fa2a8")),
            .textGutter = QColor(QStringLiteral("#b0b4bb")),
            .textIcon = QColor(QStringLiteral("#5f6269")),
            .textOnAccent = QColor(QStringLiteral("#ffffff")),
            .accent = QColor(QStringLiteral("#3871e1")),
            .accentHover = QColor(QStringLiteral("#2f5eb9")),
            .accentSoft = QColor(QStringLiteral("#d0dffe")),
            .link = QColor(QStringLiteral("#2f5eb9")),
            .danger = QColor(QStringLiteral("#c54e58")),
            .warning = QColor(QStringLiteral("#a56906")),
            .success = QColor(QStringLiteral("#338555")),
            .info = QColor(QStringLiteral("#2f5eb9")),
            .vcsModified = QColor(QStringLiteral("#2f5eb9")),
            .vcsAdded = QColor(QStringLiteral("#338555")),
            .vcsDeleted = QColor(QStringLiteral("#8c8c8c")),
            .vcsUntracked = QColor(QStringLiteral("#c54e58")),
            .vcsConflict = QColor(QStringLiteral("#c54e58")),
            .diffAdded = QColor(QStringLiteral("#d7f0d9")),
            .diffDeleted = QColor(QStringLiteral("#f5d7d9")),
            .diffConflict = QColor(QStringLiteral("#f5e6c8")),
        };
    } else if (variant == Variant::HighContrast) {
        result = ThemeTokens{
            .frame = QColor(QStringLiteral("#000000")),
            .island = QColor(QStringLiteral("#0a0a0a")),
            .elevated = QColor(QStringLiteral("#141414")),
            .popup = QColor(QStringLiteral("#141414")),
            .floatingToolbar = QColor(QStringLiteral("#1f1f1f")),
            .input = QColor(QStringLiteral("#000000")),
            .editorBackground = QColor(QStringLiteral("#000000")),
            .editorText = QColor(QStringLiteral("#ffffff")),
            .editorCurrentLine = QColor(QStringLiteral("#1a1a1a")),
            .editorGutter = QColor(QStringLiteral("#000000")),
            .hover = QColor(QStringLiteral("#1f1f1f")),
            .active = QColor(QStringLiteral("#262626")),
            .selection = QColor(QStringLiteral("#0050a0")),
            .selectionStrong = QColor(QStringLiteral("#0060c0")),
            .searchMatch = QColor(QStringLiteral("#4a4a00")),
            .searchMatchCurrent = QColor(QStringLiteral("#6a6a00")),
            .matchedBrace = QColor(QStringLiteral("#004080")),
            .inlay = QColor(QStringLiteral("#1a1a1a")),
            .stripe = QColor(QStringLiteral("#000000")),
            .stripeHover = QColor(QStringLiteral("#1f1f1f")),
            .stripeSelected = QColor(QStringLiteral("#0050a0")),
            .stripeSelectedActive = QColor(QStringLiteral("#ffd700")),
            .toolbarHover = QColor(QStringLiteral("#1f1f1f")),
            .toolbarPressed = QColor(QStringLiteral("#262626")),
            .toolbarSelected = QColor(QStringLiteral("#0050a0")),
            .tabHover = QColor(QStringLiteral("#1f1f1f")),
            .tabSelected = QColor(QStringLiteral("#141414")),
            .tabSelectedInactive = QColor(QStringLiteral("#0a0a0a")),
            .border = QColor(QStringLiteral("#ffffff")),
            .borderPopup = QColor(QStringLiteral("#ffffff")),
            .borderStrong = QColor(QStringLiteral("#ffffff")),
            .borderWindow = QColor(QStringLiteral("#ffffff")),
            .controlOff = QColor(QStringLiteral("#808080")),
            .text = QColor(QStringLiteral("#ffffff")),
            .textStrong = QColor(QStringLiteral("#ffffff")),
            .textSecondary = QColor(QStringLiteral("#e0e0e0")),
            .textMuted = QColor(QStringLiteral("#c0c0c0")),
            .textFaint = QColor(QStringLiteral("#808080")),
            .textGutter = QColor(QStringLiteral("#a0a0a0")),
            .textIcon = QColor(QStringLiteral("#ffffff")),
            .textOnAccent = QColor(QStringLiteral("#000000")),
            .accent = QColor(QStringLiteral("#ffd700")),
            .accentHover = QColor(QStringLiteral("#ffe44d")),
            .accentSoft = QColor(QStringLiteral("#4a3f00")),
            .link = QColor(QStringLiteral("#79c0ff")),
            .danger = QColor(QStringLiteral("#ff7b72")),
            .warning = QColor(QStringLiteral("#ffd700")),
            .success = QColor(QStringLiteral("#7ee787")),
            .info = QColor(QStringLiteral("#79c0ff")),
            .vcsModified = QColor(QStringLiteral("#79c0ff")),
            .vcsAdded = QColor(QStringLiteral("#7ee787")),
            .vcsDeleted = QColor(QStringLiteral("#c0c0c0")),
            .vcsUntracked = QColor(QStringLiteral("#ffa657")),
            .vcsConflict = QColor(QStringLiteral("#ff7b72")),
            .diffAdded = QColor(QStringLiteral("#1a3a1a")),
            .diffDeleted = QColor(QStringLiteral("#3a1a1a")),
            .diffConflict = QColor(QStringLiteral("#3a2a1a")),
        };
    } else {
        result = ThemeTokens{
            .frame = QColor(QStringLiteral("#26282c")),
            .island = QColor(QStringLiteral("#191a1c")),
            .elevated = QColor(QStringLiteral("#212326")),
            .popup = QColor(QStringLiteral("#26282c")),
            .floatingToolbar = QColor(QStringLiteral("#33353b")),
            .input = QColor(QStringLiteral("#191a1c")),
            .editorBackground = QColor(QStringLiteral("#191a1c")),
            .editorText = QColor(QStringLiteral("#d1d3d9")),
            .editorCurrentLine = QColor(QStringLiteral("#1f2024")),
            .editorGutter = QColor(QStringLiteral("#1b1c1f")),
            .hover = QColor(QStringLiteral("#2e2f30")),
            .active = QColor(QStringLiteral("#2e2f30")),
            .selection = QColor(QStringLiteral("#2a4371")),
            .selectionStrong = QColor(QStringLiteral("#2e4d89")),
            .searchMatch = QColor(QStringLiteral("#32593d")),
            .searchMatchCurrent = QColor(QStringLiteral("#5a7a2a")),
            .matchedBrace = QColor(QStringLiteral("#3a4a5a")),
            .inlay = QColor(QStringLiteral("#2b2d30")),
            .stripe = QColor(QStringLiteral("#26282c")),
            .stripeHover = QColor(QStringLiteral("#2e2f30")),
            .stripeSelected = QColor(QStringLiteral("#2a4371")),
            .stripeSelectedActive = QColor(QStringLiteral("#3871e1")),
            .toolbarHover = QColor(QStringLiteral("#2e2f30")),
            .toolbarPressed = QColor(QStringLiteral("#33353b")),
            .toolbarSelected = QColor(QStringLiteral("#2a4371")),
            .tabHover = QColor(QStringLiteral("#2e2f30")),
            .tabSelected = QColor(QStringLiteral("#212326")),
            .tabSelectedInactive = QColor(QStringLiteral("#1f2024")),
            .border = QColor(QStringLiteral("#26282c")),
            .borderPopup = QColor(QStringLiteral("#33353b")),
            .borderStrong = QColor(QStringLiteral("#40434a")),
            .borderWindow = QColor(QStringLiteral("#40434a")),
            .controlOff = QColor(QStringLiteral("#5f6269")),
            .text = QColor(QStringLiteral("#d1d3d9")),
            .textStrong = QColor(QStringLiteral("#dfe1e5")),
            .textSecondary = QColor(QStringLiteral("#9fa2a8")),
            .textMuted = QColor(QStringLiteral("#8c8f95")),
            .textFaint = QColor(QStringLiteral("#5f6269")),
            .textGutter = QColor(QStringLiteral("#4b5059")),
            .textIcon = QColor(QStringLiteral("#ced0d6")),
            .textOnAccent = QColor(QStringLiteral("#ffffff")),
            .accent = QColor(QStringLiteral("#3871e1")),
            .accentHover = QColor(QStringLiteral("#4f84ea")),
            .accentSoft = QColor(QStringLiteral("#2a4371")),
            .link = QColor(QStringLiteral("#71a1fe")),
            .danger = QColor(QStringLiteral("#f57e84")),
            .warning = QColor(QStringLiteral("#d59637")),
            .success = QColor(QStringLiteral("#6db083")),
            .info = QColor(QStringLiteral("#548af7")),
            .vcsModified = QColor(QStringLiteral("#70aeff")),
            .vcsAdded = QColor(QStringLiteral("#73bd79")),
            .vcsDeleted = QColor(QStringLiteral("#6f737a")),
            .vcsUntracked = QColor(QStringLiteral("#e88f89")),
            .vcsConflict = QColor(QStringLiteral("#de6a66")),
            .diffAdded = QColor(QStringLiteral("#2f4a34")),
            .diffDeleted = QColor(QStringLiteral("#5a2b2b")),
            .diffConflict = QColor(QStringLiteral("#5a3a1f")),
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

ThemeMetrics Theme::metrics() { return ThemeMetrics{}; }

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
    font-size: 12px;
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
    border: 1px solid {borderPopup};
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
    color: {textOnAccent};
}
QFrame#leftStripe QToolButton, QFrame#rightStripe QToolButton {
    font-size: 11px;
    padding: 4px 2px;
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
QTabBar {
    background: transparent;
}
QTabBar::tab {
    background: transparent;
    color: {textMuted};
    padding: 0 8px;
    margin: 2px;
    border-radius: 6px;
}
QTabBar::tab:hover {
    background: {tabHover};
    color: {text};
}
QTabBar::tab:selected {
    background: {tabSelected};
    color: {text};
}
QTabBar::tab:!selected {
    background: transparent;
}
QLineEdit {
    background: {island};
    color: {text};
    border: 1px solid {borderStrong};
    border-radius: 4px;
    padding: 4px 8px;
}
QLineEdit:focus {
    border: 1px solid {accent};
}
QFrame#FindBar {
    background: {elevated};
    border: 1px solid {borderPopup};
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
    border: 1px solid {borderPopup};
    border-radius: 6px;
}
QFrame#CompletionPopup QListWidget {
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
    border: 1px solid {borderPopup};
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
    background: {controlOff};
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
    background: {controlOff};
    border-radius: 5px;
    min-width: 24px;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}
QWidget#ToolWindowHeader {
    background: transparent;
}
QLabel#ToolWindowTitle {
    color: {text};
    font-weight: 600;
}
QWidget#ToolWindowHeader QToolButton {
    padding: 2px;
    border-radius: 4px;
}
QWidget#ToolWindowHeader QToolButton:hover {
    background: {hover};
}
QFrame#RestrictedBanner {
    background: {elevated};
    border: 1px solid {accent};
    border-radius: 6px;
}
QLabel#RestrictedText {
    color: {text};
}
QPushButton#LoomButton {
    border-radius: 4px;
    padding: 4px 12px;
    min-height: 20px;
}
QPushButton#LoomButton[loomVariant="primary"] {
    background: {accent};
    color: {textOnAccent};
    border: 1px solid {accent};
}
QPushButton#LoomButton[loomVariant="primary"]:hover {
    background: {accentHover};
    border-color: {accentHover};
}
QPushButton#LoomButton[loomVariant="secondary"] {
    background: {island};
    color: {text};
    border: 1px solid {borderStrong};
}
QPushButton#LoomButton[loomVariant="secondary"]:hover {
    background: {hover};
}
QPushButton#LoomButton[loomVariant="ghost"] {
    background: transparent;
    color: {textSecondary};
    border: 1px solid transparent;
}
QPushButton#LoomButton[loomVariant="ghost"]:hover {
    background: {hover};
    color: {text};
}
QPushButton#LoomButton:disabled {
    color: {textFaint};
    background: transparent;
    border-color: {border};
}
QLineEdit#LoomLineEdit {
    background: {island};
    color: {text};
    border: 1px solid {borderStrong};
    border-radius: 4px;
    padding: 4px 8px;
}
QLineEdit#LoomLineEdit:focus {
    border: 1px solid {accent};
}
QTreeWidget#LoomTree {
    background: {island};
    color: {text};
    border: none;
    outline: 0;
}
QListWidget#LoomList {
    background: {island};
    color: {text};
    border: none;
    outline: 0;
}
QMenu#LoomMenu {
    background: {popup};
    color: {text};
    border: 1px solid {borderPopup};
    padding: 4px;
}
QCheckBox#LoomCheckBox {
    spacing: 6px;
    color: {text};
}
QCheckBox#LoomCheckBox::indicator {
    width: 14px;
    height: 14px;
    border: 1px solid {borderStrong};
    border-radius: 3px;
    background: {island};
}
QCheckBox#LoomCheckBox::indicator:hover {
    border-color: {accent};
}
QCheckBox#LoomCheckBox::indicator:checked {
    background: {accent};
    border-color: {accent};
}
QRadioButton#LoomRadioButton {
    spacing: 6px;
    color: {text};
}
QRadioButton#LoomRadioButton::indicator {
    width: 14px;
    height: 14px;
    border: 1px solid {borderStrong};
    border-radius: 7px;
    background: {island};
}
QRadioButton#LoomRadioButton::indicator:checked {
    background: {accent};
    border-color: {accent};
}
QComboBox#LoomComboBox {
    background: {island};
    color: {text};
    border: 1px solid {borderStrong};
    border-radius: 4px;
    padding: 4px 8px;
}
QComboBox#LoomComboBox:hover {
    border-color: {accent};
}
QComboBox#LoomComboBox QAbstractItemView {
    background: {popup};
    color: {text};
    border: 1px solid {borderPopup};
    selection-background-color: {selection};
}
QSpinBox#LoomSpinBox {
    background: {island};
    color: {text};
    border: 1px solid {borderStrong};
    border-radius: 4px;
    padding: 4px 8px;
}
QProgressBar#LoomProgressBar {
    background: {elevated};
    border: 1px solid {borderStrong};
    border-radius: 4px;
    text-align: center;
    color: {text};
}
QProgressBar#LoomProgressBar::chunk {
    background: {accent};
    border-radius: 3px;
}
QLabel#LoomLabel {
    color: {text};
}
QLabel#LoomLabel[loomRole="title"] {
    font-size: 15px;
    font-weight: 600;
}
QLabel#LoomLabel[loomRole="section"] {
    font-weight: 600;
}
QLabel#LoomLabel[loomRole="hint"] {
    color: {textMuted};
    font-size: 12px;
}
QDialog {
    background: {island};
    color: {text};
}
QDialog#LoomDialog {
    background: {island};
}
QPushButton#LoomButton:focus {
    border: 1px solid {accent};
}
QCheckBox#LoomCheckBox:disabled, QRadioButton#LoomRadioButton:disabled {
    color: {textFaint};
}
QCheckBox#LoomCheckBox::indicator:disabled, QRadioButton#LoomRadioButton::indicator:disabled {
    border-color: {border};
    background: {elevated};
}
QComboBox#LoomComboBox:focus, QSpinBox#LoomSpinBox:focus {
    border-color: {accent};
}
QComboBox#LoomComboBox:disabled, QSpinBox#LoomSpinBox:disabled, QLineEdit#LoomLineEdit:disabled {
    color: {textFaint};
    border-color: {border};
    background: {elevated};
}
QTreeWidget#LoomTree::item:hover, QListWidget#LoomList::item:hover {
    background: {hover};
}
QTreeWidget#LoomTree::item:selected, QListWidget#LoomList::item:selected {
    background: {selection};
    color: {text};
}
QMenu#LoomMenu::item:disabled {
    color: {textFaint};
}
QLabel#LoomBadge {
    background: {accentSoft};
    color: {text};
    border-radius: 7px;
    padding: 1px 6px;
    font-size: 11px;
}
QLabel#LoomChip {
    background: {elevated};
    color: {textMuted};
    border-radius: 6px;
    padding: 1px 6px;
    font-size: 11px;
}
QFrame#LoomBanner {
    background: {accentSoft};
    border: 1px solid {accent};
    border-radius: 6px;
}
QLabel#LoomBannerText {
    color: {text};
}
QWidget#LoomBreadcrumb {
    background: transparent;
}
QLabel#LoomBreadcrumbSegment {
    color: {textMuted};
    font-size: 12px;
}
QLabel#LoomBreadcrumbSeparator {
    color: {textFaint};
}
QTableWidget#LoomTable {
    background: {island};
    color: {text};
    border: none;
    gridline-color: {border};
}
QTableWidget#LoomTable::item:selected {
    background: {selection};
    color: {text};
}
QToolButton#windowMinimize, QToolButton#windowMaximize, QToolButton#windowClose {
    padding: 0;
    border-radius: 4px;
}
QToolButton#windowMinimize:hover, QToolButton#windowMaximize:hover {
    background: {hover};
}
QToolButton#windowClose:hover {
    background: {danger};
}
QLabel#projectTitle {
    color: {textMuted};
    font-size: 12px;
    padding: 0 8px;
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
    border: 1px solid {borderPopup};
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
    substitute("{borderPopup}", t.borderPopup);
    substitute("{borderStrong}", t.borderStrong);
    substitute("{controlOff}", t.controlOff);
    substitute("{hover}", t.hover);
    substitute("{accentHover}", t.accentHover);
    substitute("{textSecondary}", t.textSecondary);
    substitute("{textFaint}", t.textFaint);
    substitute("{popup}", t.popup);
    substitute("{danger}", t.danger);
    substitute("{accentSoft}", t.accentSoft);
    substitute("{tabHover}", t.tabHover);
    substitute("{tabSelected}", t.tabSelected);
    substitute("{textOnAccent}", t.textOnAccent);
    substitute("{selection}", t.selection);
    substitute("{editor}", t.editorBackground);
    substitute("{editorText}", t.editorText);

    return qss;
}

} // namespace loom
