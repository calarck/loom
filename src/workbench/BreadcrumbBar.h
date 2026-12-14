// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QWidget>

class QHBoxLayout;

namespace loom {

class BreadcrumbBar : public QWidget
{
    Q_OBJECT

public:
    explicit BreadcrumbBar(QWidget* parent = nullptr);

    void setSegments(const QStringList& segments);
    /// Widget pinned to the right edge of the bar, such as the Git branch
    /// control. The bar takes ownership.
    void setTrailingWidget(QWidget* widget);
    QWidget* trailingWidget() const;

private:
    QHBoxLayout* m_layout = nullptr;
    QWidget* m_trailing = nullptr;
};

} // namespace loom
