// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/LayoutManagerDialog.h"

#include "workbench/components/Ui.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace loom {

LayoutManagerDialog::LayoutManagerDialog(const QStringList& layouts, const QString& active, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Tool Window Layouts"));
    resize(520, 360);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    m_list = ui::list(this);
    m_list->setObjectName(QStringLiteral("layoutList"));
    root->addWidget(m_list, 1);

    auto* buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(6);

    auto* saveButton = ui::button(tr("Save Current As..."), ui::ButtonVariant::Primary, this);
    saveButton->setObjectName(QStringLiteral("layoutSaveButton"));
    buttons->addWidget(saveButton);

    auto* restoreButton = ui::button(tr("Restore"), ui::ButtonVariant::Secondary, this);
    restoreButton->setObjectName(QStringLiteral("layoutRestoreButton"));
    buttons->addWidget(restoreButton);

    auto* renameButton = ui::button(tr("Rename..."), ui::ButtonVariant::Secondary, this);
    renameButton->setObjectName(QStringLiteral("layoutRenameButton"));
    buttons->addWidget(renameButton);

    auto* deleteButton = ui::button(tr("Delete"), ui::ButtonVariant::Ghost, this);
    deleteButton->setObjectName(QStringLiteral("layoutDeleteButton"));
    buttons->addWidget(deleteButton);

    buttons->addStretch(1);
    auto* closeButton = ui::button(tr("Close"), ui::ButtonVariant::Secondary, this);
    buttons->addWidget(closeButton);

    root->addLayout(buttons);

    connect(saveButton, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("Save Layout"), tr("Layout name:"), QLineEdit::Normal,
                                                   selectedLayout(), &ok);
        if (ok && !name.trimmed().isEmpty()) {
            emit saveRequested(name.trimmed());
        }
    });
    connect(restoreButton, &QPushButton::clicked, this, [this] {
        const QString name = selectedLayout();
        if (!name.isEmpty()) {
            emit restoreRequested(name);
        }
    });
    connect(renameButton, &QPushButton::clicked, this, [this] {
        const QString from = selectedLayout();
        if (from.isEmpty()) {
            return;
        }
        bool ok = false;
        const QString to =
            QInputDialog::getText(this, tr("Rename Layout"), tr("New name:"), QLineEdit::Normal, from, &ok);
        if (ok && !to.trimmed().isEmpty() && to.trimmed() != from) {
            emit renameRequested(from, to.trimmed());
        }
    });
    connect(deleteButton, &QPushButton::clicked, this, [this] {
        const QString name = selectedLayout();
        if (name.isEmpty()) {
            return;
        }
        if (QMessageBox::question(this, tr("Delete Layout"), tr("Delete the layout '%1'?").arg(name),
                                  QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
            emit deleteRequested(name);
        }
    });
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_list, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        if (item) {
            emit restoreRequested(item->text());
        }
    });

    setLayouts(layouts, active);
}

void LayoutManagerDialog::setLayouts(const QStringList& layouts, const QString& active)
{
    m_list->clear();
    m_list->addItems(layouts);
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->text() == active) {
            m_list->setCurrentRow(i);
            break;
        }
    }
    if (m_list->currentRow() < 0 && m_list->count() > 0) {
        m_list->setCurrentRow(0);
    }
}

QString LayoutManagerDialog::selectedLayout() const
{
    QListWidgetItem* item = m_list->currentItem();
    return item ? item->text() : QString();
}

} // namespace loom
