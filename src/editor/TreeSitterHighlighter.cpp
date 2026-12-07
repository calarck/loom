// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/TreeSitterHighlighter.h"

#include "workbench/Theme.h"

#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

namespace {

int utf16ColumnForByte(const QString& line, uint32_t byteColumn)
{
    if (byteColumn == 0 || line.isEmpty()) {
        return 0;
    }

    int utf16 = 0;
    int bytes = 0;
    while (utf16 < line.size() && bytes < int(byteColumn)) {
        int units = 1;
        if (line.at(utf16).isHighSurrogate() && utf16 + 1 < line.size()) {
            units = 2;
        }
        bytes += line.mid(utf16, units).toUtf8().size();
        utf16 += units;
    }
    return utf16;
}

} // namespace

namespace loom {

TreeSitterHighlighter::TreeSitterHighlighter(QTextDocument* document)
    : QSyntaxHighlighter(document), m_timer(new QTimer(this)),
      m_watcher(new QFutureWatcher<QSharedPointer<ParseResult>>(this))
{
    m_timer->setSingleShot(true);
    m_timer->setInterval(80);

    connect(m_timer, &QTimer::timeout, this, &TreeSitterHighlighter::startParse);
    connect(m_watcher, &QFutureWatcherBase::finished, this, &TreeSitterHighlighter::onParseFinished);
    connect(document, &QTextDocument::contentsChanged, this, &TreeSitterHighlighter::scheduleParse);

    rebuildFormats();
}

TreeSitterHighlighter::~TreeSitterHighlighter() = default;

void TreeSitterHighlighter::setLanguage(SyntaxLanguage* language)
{
    m_language = language;
    m_lines.clear();
    ++m_generation;
    m_pending = false;

    if (m_language) {
        m_timer->start(0);
    } else {
        rehighlight();
    }
}

void TreeSitterHighlighter::refreshTheme()
{
    rebuildFormats();
    rehighlight();
}

void TreeSitterHighlighter::highlightBlock(const QString& text)
{
    const int line = currentBlock().blockNumber();
    if (line < 0 || line >= m_lines.size()) {
        return;
    }

    for (const SyntaxSpan& span : m_lines.at(line)) {
        if (span.start >= text.length()) {
            continue;
        }
        const int length = qMin(span.length, text.length() - span.start);
        if (length > 0) {
            setFormat(span.start, length, m_formats.at(int(span.kind)));
        }
    }
}

QVector<QVector<SyntaxSpan>> TreeSitterHighlighter::computeSpans(SyntaxLanguage* language, const QString& text)
{
    QVector<QVector<SyntaxSpan>> result;

    if (!language || !language->language || !language->query || text.size() > 5 * 1024 * 1024) {
        return result;
    }

    const QByteArray utf8 = text.toUtf8();
    TSParser* parser = ts_parser_new();
    ts_parser_set_language(parser, language->language);
    TSTree* tree = ts_parser_parse_string(parser, nullptr, utf8.constData(), static_cast<uint32_t>(utf8.size()));
    ts_parser_delete(parser);

    if (!tree) {
        return result;
    }

    const QStringList lines = text.split(QLatin1Char('\n'));
    result.resize(lines.size());

    TSQueryCursor* cursor = ts_query_cursor_new();
    ts_query_cursor_exec(cursor, language->query, ts_tree_root_node(tree));

    TSQueryMatch match;
    while (ts_query_cursor_next_match(cursor, &match)) {
        for (uint32_t i = 0; i < match.capture_count; ++i) {
            const TSQueryCapture& capture = match.captures[i];
            const int kind = language->captureKinds.value(int(capture.index), -1);
            if (kind < 0) {
                continue;
            }

            const TSNode node = capture.node;
            const TSPoint start = ts_node_start_point(node);
            const TSPoint end = ts_node_end_point(node);

            if (int(start.row) >= lines.size()) {
                continue;
            }

            const int lastRow = qMin(int(end.row), lines.size() - 1);
            for (int row = int(start.row); row <= lastRow; ++row) {
                const QString& line = lines.at(row);
                const int startColumn = row == int(start.row) ? utf16ColumnForByte(line, start.column) : 0;
                const int endColumn = row == int(end.row) ? utf16ColumnForByte(line, end.column) : line.size();
                if (endColumn > startColumn) {
                    result[row].append(SyntaxSpan{startColumn, endColumn - startColumn, TokenKind(kind)});
                }
            }
        }
    }

    ts_query_cursor_delete(cursor);
    ts_tree_delete(tree);
    return result;
}

void TreeSitterHighlighter::scheduleParse()
{
    ++m_generation;
    if (m_language) {
        m_timer->start();
    }
}

void TreeSitterHighlighter::startParse()
{
    if (!m_language) {
        return;
    }
    if (m_watcher->isRunning()) {
        m_pending = true;
        return;
    }

    const QString text = document()->toPlainText();
    const quint64 generation = m_generation;
    SyntaxLanguage* language = m_language;

    m_watcher->setFuture(QtConcurrent::run([language, text, generation] {
        auto result = QSharedPointer<ParseResult>::create();
        result->generation = generation;
        result->lines = computeSpans(language, text);
        return result;
    }));
}

void TreeSitterHighlighter::onParseFinished()
{
    const QSharedPointer<ParseResult> result = m_watcher->result();
    if (result && result->generation == m_generation) {
        m_lines = result->lines;
        rehighlight();
    }

    if (m_pending) {
        m_pending = false;
        startParse();
    }
}

void TreeSitterHighlighter::rebuildFormats()
{
    const SyntaxColors colors = Theme::syntaxColors(Theme::currentVariant());

    const auto make = [](const QColor& color, bool italic = false) {
        QTextCharFormat format;
        format.setForeground(color);
        if (italic) {
            format.setFontItalic(true);
        }
        return format;
    };

    m_formats.resize(int(TokenKind::Count));
    m_formats[int(TokenKind::Keyword)] = make(colors.keyword);
    m_formats[int(TokenKind::String)] = make(colors.string);
    m_formats[int(TokenKind::Comment)] = make(colors.comment, true);
    m_formats[int(TokenKind::Number)] = make(colors.number);
    m_formats[int(TokenKind::Type)] = make(colors.type);
    m_formats[int(TokenKind::Function)] = make(colors.function);
    m_formats[int(TokenKind::Variable)] = make(colors.variable);
    m_formats[int(TokenKind::Constant)] = make(colors.constant);
    m_formats[int(TokenKind::Operator)] = make(colors.operatorColor);
    m_formats[int(TokenKind::Punctuation)] = make(colors.punctuation);
    m_formats[int(TokenKind::Preprocessor)] = make(colors.preprocessor);
    m_formats[int(TokenKind::Property)] = make(colors.property);
    m_formats[int(TokenKind::Namespace)] = make(colors.namespaceColor);
    m_formats[int(TokenKind::Label)] = make(colors.label);
    m_formats[int(TokenKind::Builtin)] = make(colors.builtin);
}

} // namespace loom
