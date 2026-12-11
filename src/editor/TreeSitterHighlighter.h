// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "editor/SyntaxLanguage.h"

#include <QFutureWatcher>
#include <QSharedPointer>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QTimer>
#include <QVector>

namespace loom {

class TreeSitterHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    explicit TreeSitterHighlighter(QTextDocument* document);
    ~TreeSitterHighlighter() override;

    void setLanguage(SyntaxLanguage* language);
    void refreshTheme();

    static QVector<QVector<SyntaxSpan>> computeSpans(SyntaxLanguage* language, const QString& text);

protected:
    void highlightBlock(const QString& text) override;

private:
    struct ParseResult
    {
        quint64 generation = 0;
        QVector<QVector<SyntaxSpan>> lines;
        TSTree* tree = nullptr;
        QByteArray text;
        ~ParseResult()
        {
            if (tree) {
                ts_tree_delete(tree);
            }
        }
    };

    void scheduleParse();
    void startParse();
    void onParseFinished();
    void rebuildFormats();
    static QSharedPointer<ParseResult> parseIncremental(SyntaxLanguage* language, const QByteArray& utf8,
                                                        TSTree* oldTree, quint64 generation);
    static QVector<QVector<SyntaxSpan>> spansFromTree(SyntaxLanguage* language, TSTree* tree, const QByteArray& utf8);

    SyntaxLanguage* m_language = nullptr;
    QVector<QVector<SyntaxSpan>> m_lines;
    QVector<QTextCharFormat> m_formats;
    QTimer* m_timer = nullptr;
    QFutureWatcher<QSharedPointer<ParseResult>>* m_watcher = nullptr;
    TSTree* m_lastTree = nullptr;
    QByteArray m_lastText;
    quint64 m_generation = 0;
    bool m_pending = false;
    bool m_applyingHighlight = false;
};

} // namespace loom
