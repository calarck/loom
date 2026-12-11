// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QStyledItemDelegate>

namespace loom {

/** Item delegate that keeps the decoration icon within 2 px of its text. */
class CompactItemDelegate : public QStyledItemDelegate
{
public:
    explicit CompactItemDelegate(QObject* parent = nullptr);

    static constexpr int kIconTextGap = 2;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
};

} // namespace loom
