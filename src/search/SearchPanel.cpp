// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "search/SearchPanel.h"

#include "workbench/components/Ui.h"

#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace loom {

SearchPanel::SearchPanel(QWidget* parent) : QWidget(parent), m_service(new SearchService(this))
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(4);

    auto* queryRow = new QHBoxLayout;
    queryRow->setContentsMargins(0, 0, 0, 0);
    queryRow->setSpacing(4);

    m_query = ui::lineEdit(tr("Search in project"), this);
    queryRow->addWidget(m_query, 1);

    m_caseButton = new QToolButton(this);
    m_caseButton->setText(QStringLiteral("Aa"));
    m_caseButton->setToolTip(tr("Match case"));
    m_caseButton->setCheckable(true);
    queryRow->addWidget(m_caseButton);

    m_wordButton = new QToolButton(this);
    m_wordButton->setText(QStringLiteral("W"));
    m_wordButton->setToolTip(tr("Whole word"));
    m_wordButton->setCheckable(true);
    queryRow->addWidget(m_wordButton);

    m_regexButton = new QToolButton(this);
    m_regexButton->setText(QStringLiteral(".*"));
    m_regexButton->setToolTip(tr("Regular expression"));
    m_regexButton->setCheckable(true);
    queryRow->addWidget(m_regexButton);

    auto* searchButton = new QToolButton(this);
    searchButton->setText(tr("Search"));
    queryRow->addWidget(searchButton);

    auto* stopButton = new QToolButton(this);
    stopButton->setText(tr("Stop"));
    queryRow->addWidget(stopButton);

    root->addLayout(queryRow);

    auto* replaceRow = new QHBoxLayout;
    replaceRow->setContentsMargins(0, 0, 0, 0);
    replaceRow->setSpacing(4);

    m_replace = ui::lineEdit(tr("Replace with"), this);
    replaceRow->addWidget(m_replace, 1);

    auto* replaceAllButton = new QToolButton(this);
    replaceAllButton->setText(tr("Replace All"));
    replaceRow->addWidget(replaceAllButton);

    m_resultLabel = new QLabel(this);
    m_resultLabel->setObjectName(QStringLiteral("PanelHint"));
    replaceRow->addWidget(m_resultLabel);

    root->addLayout(replaceRow);

    m_progress = ui::progressBar(this);
    m_progress->setRange(0, 0);
    m_progress->hide();
    root->addWidget(m_progress);

    m_results = ui::tree({tr("Location"), tr("Text")}, this);
    root->addWidget(m_results, 1);

    connect(m_query, &QLineEdit::returnPressed, this, &SearchPanel::startSearch);
    connect(searchButton, &QToolButton::clicked, this, &SearchPanel::startSearch);
    connect(stopButton, &QToolButton::clicked, m_service, &SearchService::cancel);
    connect(replaceAllButton, &QToolButton::clicked, this, &SearchPanel::replaceAll);
    connect(m_service, &SearchService::searchFinished, this, &SearchPanel::updateResults);
    connect(m_results, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item, int) {
        if (!item || item->childCount() > 0) {
            return;
        }
        emit openRequested(item->data(0, Qt::UserRole).toString(), item->data(0, Qt::UserRole + 1).toInt(),
                           item->data(0, Qt::UserRole + 2).toInt());
    });
}

void SearchPanel::setProjectRoot(const QString& root)
{
    m_root = root;
    m_service->setRoot(root);
}

QStringList SearchPanel::projectFiles() const { return m_service->cachedFiles(); }

void SearchPanel::focusQuery()
{
    m_query->setFocus();
    m_query->selectAll();
}

void SearchPanel::startSearch()
{
    SearchOptions options;
    options.query = m_query->text();
    options.caseSensitive = m_caseButton->isChecked();
    options.wholeWord = m_wordButton->isChecked();
    options.useRegex = m_regexButton->isChecked();
    if (options.query.isEmpty()) {
        return;
    }

    m_results->clear();
    m_matches.clear();
    m_resultLabel->setText(tr("Searching..."));
    m_progress->show();
    m_service->search(options);
}

void SearchPanel::updateResults(const QVector<SearchMatch>& matches, bool truncated, const QString& error)
{
    m_progress->hide();
    m_matches = matches;
    m_results->clear();

    if (!error.isEmpty()) {
        m_resultLabel->setText(tr("Error: %1").arg(error));
        return;
    }

    QHash<QString, QTreeWidgetItem*> fileItems;
    for (const SearchMatch& match : matches) {
        QTreeWidgetItem* fileItem = fileItems.value(match.path);
        if (!fileItem) {
            fileItem = new QTreeWidgetItem(m_results);
            fileItem->setText(0, QDir(m_root).relativeFilePath(match.path));
            fileItems.insert(match.path, fileItem);
        }

        auto* item = new QTreeWidgetItem(fileItem);
        item->setText(0, QStringLiteral("%1:%2").arg(match.line + 1).arg(match.column + 1));
        item->setText(1, match.text.trimmed());
        item->setData(0, Qt::UserRole, match.path);
        item->setData(0, Qt::UserRole + 1, match.line);
        item->setData(0, Qt::UserRole + 2, match.column);
    }

    m_results->expandAll();
    m_resultLabel->setText(truncated ? tr("%1 matches (truncated)").arg(matches.size())
                                     : tr("%1 matches").arg(matches.size()));
}

void SearchPanel::replaceAll()
{
    if (m_matches.isEmpty()) {
        return;
    }

    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, tr("Replace All"), tr("Replace %1 match(es) with '%2'?").arg(m_matches.size()).arg(m_replace->text()),
        QMessageBox::Yes | QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    WorkspaceEdit edit;
    for (const SearchMatch& match : m_matches) {
        edit.changes[match.path].append(
            TextEdit{match.line, match.column, match.line, match.column + match.length, m_replace->text()});
    }

    emit applyEditsRequested(edit);
    m_resultLabel->setText(tr("Applied replacement to %1 file(s)").arg(edit.changes.size()));
}

} // namespace loom
