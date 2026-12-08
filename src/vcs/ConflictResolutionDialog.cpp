// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/ConflictResolutionDialog.h"

#include "workbench/components/Ui.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace loom {

ConflictResolutionDialog::ConflictResolutionDialog(const QString& path, const ConflictDocument& document,
                                                   QWidget* parent)
    : QDialog(parent), m_document(document)
{
    setWindowTitle(tr("Resolve Conflicts - %1").arg(path));
    resize(900, 500);

    auto* layout = new QVBoxLayout(this);

    m_table = new QTableWidget(document.conflicts.size(), 3, this);
    m_table->setHorizontalHeaderLabels({tr("Ours"), tr("Theirs"), tr("Resolution")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->verticalHeader()->setVisible(false);

    for (int row = 0; row < document.conflicts.size(); ++row) {
        const ConflictBlock& conflict = document.conflicts.at(row);

        m_table->setItem(row, 0, new QTableWidgetItem(conflict.ours.join(QLatin1Char('\n'))));
        m_table->setItem(row, 1, new QTableWidgetItem(conflict.theirs.join(QLatin1Char('\n'))));

        auto* combo = ui::comboBox({}, m_table);
        combo->addItem(tr("Ours"), 0);
        combo->addItem(tr("Theirs"), 1);
        combo->addItem(tr("Both"), 2);
        m_table->setCellWidget(row, 2, combo);
    }

    layout->addWidget(m_table, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QVector<int> ConflictResolutionDialog::choices() const
{
    QVector<int> result;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, 2));
        result.append(combo ? combo->currentData().toInt() : 0);
    }
    return result;
}

} // namespace loom
