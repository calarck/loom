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

private:
    QHBoxLayout* m_layout = nullptr;
};

} // namespace loom
