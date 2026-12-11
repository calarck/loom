// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/CompactItemDelegate.h"

#include <QApplication>
#include <QPainter>
#include <QStyleOptionViewItem>

namespace loom {

CompactItemDelegate::CompactItemDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

void CompactItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);

    const QIcon icon = opt.icon;
    const QString text = opt.text;

    // Let the style paint selection, hover and focus with no content of its own.
    opt.icon = QIcon();
    opt.text.clear();
    QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

    painter->save();
    painter->setFont(opt.font);

    const int hMargin = 2;
    int textLeft = opt.rect.left() + hMargin;

    if (!icon.isNull()) {
        const int iconSize = opt.decorationSize.width() > 0
                                 ? opt.decorationSize.width()
                                 : style->pixelMetric(QStyle::PM_SmallIconSize, &opt, opt.widget);
        const QRect iconRect(textLeft, opt.rect.top() + (opt.rect.height() - iconSize) / 2, iconSize, iconSize);
        const QIcon::Mode mode = (opt.state & QStyle::State_Selected) ? QIcon::Selected : QIcon::Normal;
        icon.paint(painter, iconRect, Qt::AlignCenter, mode);
        textLeft = iconRect.right() + 1 + kIconTextGap;
    }

    if (!text.isEmpty()) {
        const bool selected = opt.state & QStyle::State_Selected;
        const QPalette::ColorGroup group = (opt.state & QStyle::State_Enabled) ? QPalette::Active : QPalette::Disabled;
        painter->setPen(opt.palette.color(group, selected ? QPalette::HighlightedText : QPalette::Text));

        const QRect textRect(textLeft, opt.rect.top(), qMax(0, opt.rect.right() - textLeft - hMargin),
                             opt.rect.height());
        const QString elided = QFontMetrics(opt.font).elidedText(text, Qt::ElideRight, textRect.width());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, elided);
    }

    painter->restore();
}

} // namespace loom
