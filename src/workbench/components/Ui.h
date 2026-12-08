// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QDialogButtonBox>
#include <QString>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QDialog;
class QLabel;
class QListWidget;
class QLineEdit;
class QMenu;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QSpinBox;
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

enum class LabelRole
{
    Body,
    Title,
    Section,
    Hint,
};

QPushButton* button(const QString& text, ButtonVariant variant = ButtonVariant::Secondary, QWidget* parent = nullptr);
QToolButton* toolButton(const QString& text, QWidget* parent = nullptr);
QLineEdit* lineEdit(const QString& placeholder = {}, QWidget* parent = nullptr);
QCheckBox* checkBox(const QString& text, bool checked = false, QWidget* parent = nullptr);
QRadioButton* radioButton(const QString& text, bool checked = false, QWidget* parent = nullptr);
QComboBox* comboBox(const QStringList& items = {}, QWidget* parent = nullptr);
QSpinBox* spinBox(int minimum, int maximum, int value, QWidget* parent = nullptr);
QProgressBar* progressBar(QWidget* parent = nullptr);
QLabel* label(const QString& text, LabelRole role = LabelRole::Body, QWidget* parent = nullptr);
QTreeWidget* tree(const QStringList& headers, QWidget* parent = nullptr);
QListWidget* list(QWidget* parent = nullptr);
QMenu* menu(QWidget* parent = nullptr);
QDialog* dialog(const QString& title, QWidget* parent = nullptr);
QDialogButtonBox* dialogButtons(QDialog* dialog, QDialogButtonBox::StandardButtons buttons = QDialogButtonBox::Ok |
                                                                                             QDialogButtonBox::Cancel);
void toolTip(QWidget* target, const QString& text);

} // namespace loom::ui
