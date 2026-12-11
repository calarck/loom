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

TSPoint pointAt(const QByteArray& text, int offset)
{
    TSPoint point{0, 0};
    const int limit = qMin(offset, int(text.size()));
    for (int i = 0; i < limit; ++i) {
        if (text.at(i) == '\n') {
            ++point.row;
            point.column = 0;
        } else {
            ++point.column;
        }
    }
    return point;
}

TSInputEdit computeEdit(const QByteArray& oldText, const QByteArray& newText)
{
    TSInputEdit edit{};

    int prefix = 0;
    const int maxPrefix = qMin(oldText.size(), newText.size());
    while (prefix < maxPrefix && oldText.at(prefix) == newText.at(prefix)) {
        ++prefix;
    }
    while (prefix > 0 && prefix < oldText.size() && (oldText.at(prefix) & 0xC0) == 0x80) {
        --prefix;
    }

    int suffix = 0;
    const int maxSuffix = qMin(oldText.size() - prefix, newText.size() - prefix);
    while (suffix < maxSuffix && oldText.at(oldText.size() - 1 - suffix) == newText.at(newText.size() - 1 - suffix)) {
        ++suffix;
    }

    int oldEnd = oldText.size() - suffix;
    int newEnd = newText.size() - suffix;
    while (oldEnd > prefix && oldEnd < oldText.size() && (oldText.at(oldEnd) & 0xC0) == 0x80) {
        --oldEnd;
    }
    while (newEnd > prefix && newEnd < newText.size() && (newText.at(newEnd) & 0xC0) == 0x80) {
        --newEnd;
    }

    edit.start_byte = uint32_t(prefix);
    edit.old_end_byte = uint32_t(oldEnd);
    edit.new_end_byte = uint32_t(newEnd);
    edit.start_point = pointAt(oldText, prefix);
    edit.old_end_point = pointAt(oldText, oldEnd);
    edit.new_end_point = pointAt(newText, newEnd);
    return edit;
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

TreeSitterHighlighter::~TreeSitterHighlighter()
{
    if (m_lastTree) {
        ts_tree_delete(m_lastTree);
    }
}

void TreeSitterHighlighter::setLanguage(SyntaxLanguage* language)
{
    if (m_lastTree) {
        ts_tree_delete(m_lastTree);
        m_lastTree = nullptr;
    }
    m_lastText.clear();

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
    if (!language || !language->language || !language->query || text.size() > 5 * 1024 * 1024) {
        return {};
    }

    const QByteArray utf8 = text.toUtf8();
    const QSharedPointer<ParseResult> result = parseIncremental(language, utf8, nullptr, 0);
    return result->lines;
}

QSharedPointer<TreeSitterHighlighter::ParseResult> TreeSitterHighlighter::parseIncremental(SyntaxLanguage* language,
                                                                                           const QByteArray& utf8,
                                                                                           TSTree* oldTree,
                                                                                           quint64 generation)
{
    auto result = QSharedPointer<ParseResult>::create();
    result->generation = generation;
    result->text = utf8;

    if (!language || !language->language || !language->query) {
        if (oldTree) {
            ts_tree_delete(oldTree);
        }
        return result;
    }

    TSParser* parser = ts_parser_new();
    ts_parser_set_language(parser, language->language);
    TSTree* tree = ts_parser_parse_string(parser, oldTree, utf8.constData(), static_cast<uint32_t>(utf8.size()));
    ts_parser_delete(parser);

    if (oldTree) {
        ts_tree_delete(oldTree);
    }
    if (!tree) {
        return result;
    }

    result->tree = tree;
    result->lines = spansFromTree(language, tree, utf8);
    return result;
}

QVector<QVector<SyntaxSpan>> TreeSitterHighlighter::spansFromTree(SyntaxLanguage* language, TSTree* tree,
                                                                  const QByteArray& utf8)
{
    QVector<QVector<SyntaxSpan>> result;

    const QStringList lines = QString::fromUtf8(utf8).split(QLatin1Char('\n'));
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
    return result;
}

void TreeSitterHighlighter::scheduleParse()
{
    // Applying formats dirties the document and emits contentsChanged again;
    // re-parsing for our own highlighting output would loop forever.
    if (m_applyingHighlight) {
        return;
    }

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
    const QByteArray utf8 = text.toUtf8();
    const QByteArray previousText = m_lastText;
    TSTree* oldTree = m_lastTree ? ts_tree_copy(m_lastTree) : nullptr;
    const quint64 generation = m_generation;
    SyntaxLanguage* language = m_language;

    m_watcher->setFuture(QtConcurrent::run([language, utf8, previousText, oldTree, generation] {
        if (oldTree) {
            const TSInputEdit edit = computeEdit(previousText, utf8);
            ts_tree_edit(oldTree, &edit);
        }
        return parseIncremental(language, utf8, oldTree, generation);
    }));
}

void TreeSitterHighlighter::onParseFinished()
{
    const QSharedPointer<ParseResult> result = m_watcher->result();
    if (result && result->generation == m_generation) {
        if (m_lastTree) {
            ts_tree_delete(m_lastTree);
        }
        m_lastTree = result->tree;
        result->tree = nullptr;
        m_lastText = result->text;
        m_lines = result->lines;
        m_applyingHighlight = true;
        rehighlight();
        m_applyingHighlight = false;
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
