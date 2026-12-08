// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/components/Ui.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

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

QCheckBox* checkBox(const QString& text, bool checked, QWidget* parent)
{
    auto* result = new QCheckBox(text, parent);
    result->setObjectName(QStringLiteral("LoomCheckBox"));
    result->setChecked(checked);
    return result;
}

QRadioButton* radioButton(const QString& text, bool checked, QWidget* parent)
{
    auto* result = new QRadioButton(text, parent);
    result->setObjectName(QStringLiteral("LoomRadioButton"));
    result->setChecked(checked);
    return result;
}

QComboBox* comboBox(const QStringList& items, QWidget* parent)
{
    auto* result = new QComboBox(parent);
    result->setObjectName(QStringLiteral("LoomComboBox"));
    result->addItems(items);
    return result;
}

QSpinBox* spinBox(int minimum, int maximum, int value, QWidget* parent)
{
    auto* result = new QSpinBox(parent);
    result->setObjectName(QStringLiteral("LoomSpinBox"));
    result->setRange(minimum, maximum);
    result->setValue(value);
    return result;
}

QProgressBar* progressBar(QWidget* parent)
{
    auto* result = new QProgressBar(parent);
    result->setObjectName(QStringLiteral("LoomProgressBar"));
    result->setRange(0, 100);
    result->setValue(0);
    result->setTextVisible(false);
    return result;
}

QLabel* label(const QString& text, LabelRole role, QWidget* parent)
{
    auto* result = new QLabel(text, parent);
    result->setObjectName(QStringLiteral("LoomLabel"));
    const QString roleName = role == LabelRole::Title
                                 ? QStringLiteral("title")
                                 : (role == LabelRole::Section
                                        ? QStringLiteral("section")
                                        : (role == LabelRole::Hint ? QStringLiteral("hint") : QStringLiteral("body")));
    result->setProperty("loomRole", roleName);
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

QTableWidget* table(const QStringList& headers, QWidget* parent)
{
    auto* result = new QTableWidget(0, headers.size(), parent);
    result->setObjectName(QStringLiteral("LoomTable"));
    result->setHorizontalHeaderLabels(headers);
    result->verticalHeader()->setVisible(false);
    result->setSelectionBehavior(QAbstractItemView::SelectRows);
    result->setEditTriggers(QAbstractItemView::NoEditTriggers);
    result->horizontalHeader()->setStretchLastSection(true);
    return result;
}

QLabel* badge(const QString& text, QWidget* parent)
{
    auto* result = new QLabel(text, parent);
    result->setObjectName(QStringLiteral("LoomBadge"));
    return result;
}

QLabel* chip(const QString& text, QWidget* parent)
{
    auto* result = new QLabel(text, parent);
    result->setObjectName(QStringLiteral("LoomChip"));
    return result;
}

QFrame* banner(const QString& text, QWidget* parent)
{
    auto* result = new QFrame(parent);
    result->setObjectName(QStringLiteral("LoomBanner"));

    auto* layout = new QHBoxLayout(result);
    layout->setContentsMargins(8, 4, 8, 4);

    auto* label = new QLabel(text, result);
    label->setObjectName(QStringLiteral("LoomBannerText"));
    label->setWordWrap(true);
    layout->addWidget(label, 1);

    return result;
}

QWidget* breadcrumb(const QStringList& segments, QWidget* parent)
{
    auto* result = new QWidget(parent);
    result->setObjectName(QStringLiteral("LoomBreadcrumb"));

    auto* layout = new QHBoxLayout(result);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    for (int i = 0; i < segments.size(); ++i) {
        if (i > 0) {
            auto* separator = new QLabel(QStringLiteral("\u203a"), result);
            separator->setObjectName(QStringLiteral("LoomBreadcrumbSeparator"));
            layout->addWidget(separator);
        }
        auto* segment = new QLabel(segments.at(i), result);
        segment->setObjectName(QStringLiteral("LoomBreadcrumbSegment"));
        layout->addWidget(segment);
    }
    layout->addStretch(1);

    return result;
}

QDialog* dialog(const QString& title, QWidget* parent)
{
    auto* result = new QDialog(parent);
    result->setObjectName(QStringLiteral("LoomDialog"));
    result->setWindowTitle(title);

    auto* layout = new QVBoxLayout(result);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);
    return result;
}

QDialogButtonBox* dialogButtons(QDialog* dialog, QDialogButtonBox::StandardButtons buttons)
{
    auto* result = new QDialogButtonBox(buttons, dialog);
    QObject::connect(result, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(result, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    return result;
}

void toolTip(QWidget* target, const QString& text)
{
    if (target) {
        target->setToolTip(text);
    }
}

} // namespace loom::ui
