// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/DiffHighlighter.h"

#include "workbench/Theme.h"

namespace loom {

DiffHighlighter::DiffHighlighter(QTextDocument* document) : QSyntaxHighlighter(document) { refreshColors(); }

void DiffHighlighter::refreshColors()
{
    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());

    m_added = QTextCharFormat{};
    m_added.setBackground(tokens.diffAdded);
    m_added.setForeground(tokens.diffGutterAdded);

    m_deleted = QTextCharFormat{};
    m_deleted.setBackground(tokens.diffDeleted);
    m_deleted.setForeground(tokens.diffGutterDeleted);

    m_modified = QTextCharFormat{};
    m_modified.setBackground(tokens.diffModified);
    m_modified.setForeground(tokens.diffGutterModified);

    m_conflict = QTextCharFormat{};
    m_conflict.setBackground(tokens.diffConflict);
    m_conflict.setForeground(tokens.vcsConflict);

    m_header = QTextCharFormat{};
    m_header.setForeground(tokens.textMuted);
}

void DiffHighlighter::highlightBlock(const QString& text)
{
    if (text.isEmpty()) {
        return;
    }

    if (text.startsWith(QStringLiteral("diff --git")) || text.startsWith(QStringLiteral("index ")) ||
        text.startsWith(QStringLiteral("--- ")) || text.startsWith(QStringLiteral("+++ "))) {
        setFormat(0, text.size(), m_header);
        return;
    }

    if (text.startsWith(QStringLiteral("@@"))) {
        setFormat(0, text.size(), m_modified);
        return;
    }

    if (text.startsWith(QStringLiteral("<<<<<<<")) || text.startsWith(QStringLiteral("=======")) ||
        text.startsWith(QStringLiteral(">>>>>>>")) || text.startsWith(QStringLiteral("|||||||"))) {
        setFormat(0, text.size(), m_conflict);
        return;
    }

    if (text.startsWith(QLatin1Char('+'))) {
        setFormat(0, text.size(), m_added);
        return;
    }

    if (text.startsWith(QLatin1Char('-'))) {
        setFormat(0, text.size(), m_deleted);
        return;
    }

    if (text.startsWith(QLatin1Char('!'))) {
        setFormat(0, text.size(), m_conflict);
    }
}

} // namespace loom
