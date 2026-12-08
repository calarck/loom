// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/components/Ui.h"

#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>
#include <QTreeWidget>

namespace loom::ui {

QPushButton* button(const QString& text, ButtonVariant variant, QWidget* parent)
{
    auto* result = new QPushButton(text, parent);
    result->setObjectName(QStringLiteral("LoomButton"));
    result->setProperty(
        "loomVariant", variant == ButtonVariant::Primary
                           ? QStringLiteral("primary")
                           : (variant == ButtonVariant::Ghost ? QStringLiteral("ghost") : QStringLiteral("secondary")));
    result->setCursor(Qt::PointingHandCursor);
    return result;
}

QToolButton* toolButton(const QString& text, QWidget* parent)
{
    auto* result = new QToolButton(parent);
    result->setObjectName(QStringLiteral("LoomToolButton"));
    result->setText(text);
    result->setToolTip(text);
    result->setAutoRaise(true);
    return result;
}

QLineEdit* lineEdit(const QString& placeholder, QWidget* parent)
{
    auto* result = new QLineEdit(parent);
    result->setObjectName(QStringLiteral("LoomLineEdit"));
    result->setPlaceholderText(placeholder);
    result->setClearButtonEnabled(true);
    return result;
}

QTreeWidget* tree(const QStringList& headers, QWidget* parent)
{
    auto* result = new QTreeWidget(parent);
    result->setObjectName(QStringLiteral("LoomTree"));
    result->setColumnCount(headers.size());
    result->setHeaderLabels(headers);
    result->setUniformRowHeights(true);
    result->setRootIsDecorated(true);
    return result;
}

QListWidget* list(QWidget* parent)
{
    auto* result = new QListWidget(parent);
    result->setObjectName(QStringLiteral("LoomList"));
    result->setUniformItemSizes(true);
    return result;
}

QMenu* menu(QWidget* parent)
{
    auto* result = new QMenu(parent);
    result->setObjectName(QStringLiteral("LoomMenu"));
    return result;
}

} // namespace loom::ui
