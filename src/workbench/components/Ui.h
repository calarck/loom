// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QString>
#include <QStringList>

class QListWidget;
class QLineEdit;
class QMenu;
class QPushButton;
class QToolButton;
class QTreeWidget;
class QWidget;

namespace loom::ui {

enum class ButtonVariant
{
    Primary,
    Secondary,
    Ghost,
};

QPushButton* button(const QString& text, ButtonVariant variant = ButtonVariant::Secondary, QWidget* parent = nullptr);
QToolButton* toolButton(const QString& text, QWidget* parent = nullptr);
QLineEdit* lineEdit(const QString& placeholder = {}, QWidget* parent = nullptr);
QTreeWidget* tree(const QStringList& headers, QWidget* parent = nullptr);
QListWidget* list(QWidget* parent = nullptr);
QMenu* menu(QWidget* parent = nullptr);

} // namespace loom::ui
