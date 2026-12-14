// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/components/LinkTextEdit.h"

#include "core/LinkParser.h"
#include "workbench/Theme.h"

#include <QApplication>
#include <QMouseEvent>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QTextCursor>

namespace loom {

/// Paints every recognised link in the link colour so targets are visible
/// before the mouse reaches them.
class LinkTextEdit::LinkHighlighter : public QSyntaxHighlighter
{
public:
    explicit LinkHighlighter(QTextDocument* document) : QSyntaxHighlighter(document) {}

    void setLinkColor(const QColor& color)
    {
        m_linkColor = color;
        rehighlight();
    }

protected:
    void highlightBlock(const QString& text) override
    {
        QTextCharFormat format;
        format.setForeground(m_linkColor);
        for (const LinkRange& link : findLinks(text)) {
            setFormat(link.start, link.length, format);
        }
    }

private:
    QColor m_linkColor;
};

LinkTextEdit::LinkTextEdit(QWidget* parent) : QPlainTextEdit(parent)
{
    setReadOnly(true);
    setMouseTracking(true);
    viewport()->setMouseTracking(true);

    m_highlighter = new LinkHighlighter(document());
    m_highlighter->setLinkColor(Theme::tokens(Theme::currentVariant()).link);
}

void LinkTextEdit::changeEvent(QEvent* event)
{
    QPlainTextEdit::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && m_highlighter) {
        m_highlighter->setLinkColor(Theme::tokens(Theme::currentVariant()).link);
    }
}

void LinkTextEdit::mouseMoveEvent(QMouseEvent* event)
{
    updateHover(event->pos());
    QPlainTextEdit::mouseMoveEvent(event);
}

void LinkTextEdit::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_pressPosition = event->pos();
        m_pressedTarget = linkTargetAt(event->pos());
    }
    QPlainTextEdit::mousePressEvent(event);
}

void LinkTextEdit::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !m_pressedTarget.isEmpty() &&
        m_pressedTarget == linkTargetAt(event->pos()) &&
        (event->pos() - m_pressPosition).manhattanLength() <= QApplication::startDragDistance()) {
        const QString target = m_pressedTarget;
        m_pressedTarget.clear();
        emit linkActivated(target);
        return;
    }
    m_pressedTarget.clear();
    QPlainTextEdit::mouseReleaseEvent(event);
}

void LinkTextEdit::leaveEvent(QEvent* event)
{
    clearHover();
    QPlainTextEdit::leaveEvent(event);
}

QString LinkTextEdit::linkTargetAt(const QPoint& position) const
{
    const QTextCursor cursor = cursorForPosition(position);
    const LinkRange range = linkAt(cursor.block().text(), cursor.positionInBlock());
    return range.target;
}

void LinkTextEdit::updateHover(const QPoint& position)
{
    const QTextCursor cursor = cursorForPosition(position);
    const QTextBlock block = cursor.block();
    const LinkRange range = linkAt(block.text(), cursor.positionInBlock());
    if (range.target == m_hoverTarget) {
        return;
    }

    m_hoverTarget = range.target;
    viewport()->setCursor(m_hoverTarget.isEmpty() ? Qt::IBeamCursor : Qt::PointingHandCursor);

    QList<QTextEdit::ExtraSelection> selections;
    if (!m_hoverTarget.isEmpty()) {
        QTextCursor selection(document());
        selection.setPosition(block.position() + range.start);
        selection.setPosition(block.position() + range.start + range.length, QTextCursor::KeepAnchor);

        QTextCharFormat format;
        format.setFontUnderline(true);
        format.setForeground(palette().color(QPalette::Link));

        QTextEdit::ExtraSelection extra;
        extra.cursor = selection;
        extra.format = format;
        selections.append(extra);
    }
    setExtraSelections(selections);
}

void LinkTextEdit::clearHover()
{
    m_hoverTarget.clear();
    viewport()->setCursor(Qt::IBeamCursor);
    setExtraSelections({});
}

} // namespace loom
