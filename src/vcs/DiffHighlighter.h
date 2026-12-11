// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QSyntaxHighlighter>
#include <QTextCharFormat>

namespace loom {

/** Colors unified-diff output with the workbench diff/VCS tokens. */
class DiffHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    explicit DiffHighlighter(QTextDocument* document);

    void refreshColors();

protected:
    void highlightBlock(const QString& text) override;

private:
    QTextCharFormat m_added;
    QTextCharFormat m_deleted;
    QTextCharFormat m_modified;
    QTextCharFormat m_conflict;
    QTextCharFormat m_header;
};

} // namespace loom
