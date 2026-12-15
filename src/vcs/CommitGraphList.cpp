// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/CommitGraphList.h"

#include "workbench/Theme.h"

#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>

namespace loom {

namespace {

const QColor kLaneColors[] = {
    QColor(QStringLiteral("#5b9dd9")), QColor(QStringLiteral("#73a86b")), QColor(QStringLiteral("#d0a050")),
    QColor(QStringLiteral("#b07ade")), QColor(QStringLiteral("#e07070")), QColor(QStringLiteral("#4fb3b3")),
    QColor(QStringLiteral("#c47ab0")), QColor(QStringLiteral("#8c9bb3")),
};
constexpr int kLaneColorCount = int(sizeof(kLaneColors) / sizeof(kLaneColors[0]));

} // namespace

CommitGraphList::CommitGraphList(QWidget* parent) : QAbstractScrollArea(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setAutoFillBackground(false);
}

void CommitGraphList::setEntries(const QVector<GitLogEntry>& entries)
{
    m_entries = entries;
    m_rows = computeGraphRows(entries);
    if (m_current >= m_entries.size()) {
        m_current = m_entries.isEmpty() ? -1 : m_entries.size() - 1;
    }
    updateScrollRange();
    viewport()->update();
}

void CommitGraphList::setRefs(const QHash<QString, QVector<GitBranchRef>>& refs)
{
    m_refs = refs;
    viewport()->update();
}

QString CommitGraphList::currentHash() const
{
    if (m_current < 0 || m_current >= m_entries.size()) {
        return {};
    }
    return m_entries.at(m_current).hash;
}

int CommitGraphList::currentRow() const { return m_current; }

int CommitGraphList::entryCount() const { return m_entries.size(); }

int CommitGraphList::graphWidth() const
{
    int lanes = 1;
    for (const GraphRow& row : m_rows) {
        lanes = std::max(lanes, row.laneCount);
    }
    return m_graphPadding * 2 + lanes * m_laneWidth;
}

QColor CommitGraphList::laneColor(int lane) const
{
    return kLaneColors[((lane % kLaneColorCount) + kLaneColorCount) % kLaneColorCount];
}

void CommitGraphList::updateScrollRange()
{
    const int content = m_entries.size() * m_rowHeight;
    QScrollBar* bar = verticalScrollBar();
    bar->setRange(0, std::max(0, content - viewport()->height()));
    bar->setPageStep(viewport()->height());
    bar->setSingleStep(m_rowHeight);
}

void CommitGraphList::resizeEvent(QResizeEvent* event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScrollRange();
}

int CommitGraphList::rowAt(const QPoint& position) const
{
    const int row = (position.y() + verticalScrollBar()->value()) / m_rowHeight;
    return row >= 0 && row < m_entries.size() ? row : -1;
}

void CommitGraphList::selectRow(int row)
{
    if (row < 0 || row >= m_entries.size() || row == m_current) {
        return;
    }
    m_current = row;
    viewport()->update();
    emit commitSelected(m_entries.at(row).hash);
}

void CommitGraphList::mousePressEvent(QMouseEvent* event)
{
    const int row = rowAt(event->pos());
    if (row >= 0) {
        selectRow(row);
        setFocus();
    }
    QAbstractScrollArea::mousePressEvent(event);
}

void CommitGraphList::mouseDoubleClickEvent(QMouseEvent* event)
{
    const int row = rowAt(event->pos());
    if (row >= 0) {
        selectRow(row);
        emit commitActivated(m_entries.at(row).hash);
    }
    QAbstractScrollArea::mouseDoubleClickEvent(event);
}

void CommitGraphList::keyPressEvent(QKeyEvent* event)
{
    const int last = m_entries.size() - 1;
    int row = m_current;
    switch (event->key()) {
    case Qt::Key_Up:
        row = std::max(0, row - 1);
        break;
    case Qt::Key_Down:
        row = std::min(last, row + 1);
        break;
    case Qt::Key_PageUp:
        row = std::max(0, row - viewport()->height() / m_rowHeight);
        break;
    case Qt::Key_PageDown:
        row = std::min(last, row + viewport()->height() / m_rowHeight);
        break;
    case Qt::Key_Home:
        row = 0;
        break;
    case Qt::Key_End:
        row = last;
        break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (m_current >= 0 && m_current <= last) {
            emit commitActivated(m_entries.at(m_current).hash);
        }
        return;
    default:
        QAbstractScrollArea::keyPressEvent(event);
        return;
    }

    if (row >= 0 && row != m_current) {
        m_current = row;
        verticalScrollBar()->setValue(
            std::clamp(m_current * m_rowHeight - viewport()->height() / 2, 0, verticalScrollBar()->maximum()));
        viewport()->update();
        emit commitSelected(m_entries.at(row).hash);
    }
}

void CommitGraphList::wheelEvent(QWheelEvent* event)
{
    verticalScrollBar()->setValue(verticalScrollBar()->value() - event->angleDelta().y() / 3);
    event->accept();
}

void CommitGraphList::paintEvent(QPaintEvent*)
{
    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(viewport()->rect(), tokens.island);

    if (m_entries.isEmpty()) {
        painter.setPen(tokens.textMuted);
        painter.drawText(viewport()->rect(), Qt::AlignCenter, tr("No commits"));
        return;
    }

    const int offset = verticalScrollBar()->value();
    const int first = offset / m_rowHeight;
    const int last = std::min(int(m_entries.size()) - 1, (offset + viewport()->height()) / m_rowHeight);
    const int gwidth = graphWidth();
    const QFontMetrics metrics(font());

    for (int row = first; row <= last; ++row) {
        const int top = row * m_rowHeight - offset;
        const QRect rect(0, top, viewport()->width(), m_rowHeight);

        if (row == m_current) {
            painter.fillRect(rect, tokens.selection);
        }

        const GraphRow& graph = m_rows.at(row);
        const auto x = [this](int lane) { return m_graphPadding + lane * m_laneWidth + m_laneWidth / 2.0; };
        const auto y = [top, this](int half) { return top + m_rowHeight * half / 2.0; };

        painter.setBrush(Qt::NoBrush);
        for (const GraphEdge& edge : graph.edges) {
            const QPointF from(x(edge.fromLane), y(edge.fromRow));
            const QPointF to(x(edge.toLane), y(edge.toRow));
            painter.setPen(QPen(laneColor(edge.colorLane), 2, Qt::SolidLine, Qt::RoundCap));
            if (qFuzzyCompare(from.x(), to.x())) {
                painter.drawLine(from, to);
            } else {
                const qreal midY = (from.y() + to.y()) / 2;
                QPainterPath path(from);
                path.cubicTo(from.x(), midY, to.x(), midY, to.x(), to.y());
                painter.drawPath(path);
            }
        }

        // Commit dot, with a ring so it stays visible on a selected row.
        const QPointF center(x(graph.lane), y(1));
        painter.setPen(QPen(tokens.island, 1.5));
        painter.setBrush(laneColor(graph.lane));
        painter.drawEllipse(center, 4, 4);

        // Subject, decorations and metadata. Author and date are right-aligned,
        // IntelliJ log style, so the subject gets the remaining space. The
        // commit hash stays out of the row and is shown in the details pane.
        const GitLogEntry& entry = m_entries.at(row);
        int textX = gwidth + 6;

        const int metaGap = 12;
        const int authorLimit = std::clamp(viewport()->width() / 5, 40, 160);
        const QString author = metrics.elidedText(entry.author, Qt::ElideRight, authorLimit);
        const QString separator = author.isEmpty() || entry.date.isEmpty() ? QString() : QStringLiteral(" · ");
        const QString meta = author + separator + entry.date;
        const int metaWidth = meta.isEmpty() ? 0 : metrics.horizontalAdvance(meta) + metaGap;
        const int metaX = viewport()->width() - metaWidth;

        const int available = std::max(0, metaX - textX - 6);
        const QString subject = metrics.elidedText(entry.subject, Qt::ElideRight, available);
        painter.setPen(tokens.text);
        painter.drawText(QRect(textX, top, available, m_rowHeight), Qt::AlignVCenter | Qt::AlignLeft, subject);

        int chipX = textX + metrics.horizontalAdvance(subject) + 8;
        for (const GitBranchRef& ref : m_refs.value(entry.hash)) {
            const QColor color = ref.tag ? QColor(QStringLiteral("#d19a66"))
                                         : (ref.remote ? QColor(QStringLiteral("#8c9bb3"))
                                                       : (ref.current ? QColor(QStringLiteral("#73a86b"))
                                                                      : QColor(QStringLiteral("#5b9dd9"))));
            const int width = metrics.horizontalAdvance(ref.name) + 10;
            if (chipX + width > metaX - 4) {
                break;
            }
            const QRect chip(chipX, top + 5, width, m_rowHeight - 10);
            QColor background = color;
            background.setAlpha(38);
            painter.setPen(QPen(color, 1));
            painter.setBrush(background);
            painter.drawRoundedRect(chip.adjusted(0, 0, -1, -1), 4, 4);
            painter.setPen(color);
            painter.drawText(chip, Qt::AlignCenter, ref.name);
            chipX += width + 4;
        }

        if (!meta.isEmpty()) {
            painter.setPen(tokens.textMuted);
            painter.drawText(QRect(metaX, top, metaWidth - metaGap, m_rowHeight), Qt::AlignVCenter | Qt::AlignRight,
                             meta);
        }
    }
}

} // namespace loom
