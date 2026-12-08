// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/BreadcrumbBar.h"

#include <QHBoxLayout>
#include <QLabel>

namespace loom {

BreadcrumbBar::BreadcrumbBar(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("editorBreadcrumb"));
    setFixedHeight(24);

    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(8, 0, 8, 0);
    m_layout->setSpacing(2);
}

void BreadcrumbBar::setSegments(const QStringList& segments)
{
    while (QLayoutItem* item = m_layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            delete widget;
        }
        delete item;
    }

    for (int i = 0; i < segments.size(); ++i) {
        if (i > 0) {
            auto* separator = new QLabel(QStringLiteral("\u203a"), this);
            separator->setObjectName(QStringLiteral("LoomBreadcrumbSeparator"));
            m_layout->addWidget(separator);
        }

        auto* segment = new QLabel(segments.at(i), this);
        segment->setObjectName(QStringLiteral("LoomBreadcrumbSegment"));
        m_layout->addWidget(segment);
    }

    m_layout->addStretch(1);
}

} // namespace loom
