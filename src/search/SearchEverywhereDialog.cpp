// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "search/SearchEverywhereDialog.h"

#include "keymap/ActionRegistry.h"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QVBoxLayout>

namespace {

bool fuzzyMatches(const QString& text, const QString& query)
{
    if (query.isEmpty()) {
        return true;
    }
    if (text.contains(query, Qt::CaseInsensitive)) {
        return true;
    }

    int index = 0;
    for (const QChar character : text) {
        if (index < query.size() && character.toLower() == query.at(index).toLower()) {
            ++index;
        }
    }
    return index == query.size();
}

} // namespace

namespace loom {

SearchEverywhereDialog::SearchEverywhereDialog(ActionRegistry* registry, const QStringList& files, const QString& root,
                                               QWidget* parent)
    : QDialog(parent), m_registry(registry), m_files(files), m_root(root)
{
    setWindowTitle(tr("Search Everywhere"));
    resize(720, 480);

    auto* layout = new QVBoxLayout(this);

    m_query = new QLineEdit(this);
    m_query->setPlaceholderText(tr("Search actions and files..."));
    m_query->setClearButtonEnabled(true);
    layout->addWidget(m_query);

    m_results = new QListWidget(this);
    m_results->setUniformItemSizes(true);
    layout->addWidget(m_results, 1);

    connect(m_query, &QLineEdit::textChanged, this, &SearchEverywhereDialog::refresh);
    connect(m_query, &QLineEdit::returnPressed, this, &SearchEverywhereDialog::chooseCurrent);
    connect(m_results, &QListWidget::itemActivated, this, [this](QListWidgetItem*) { chooseCurrent(); });

    refresh();
    m_query->setFocus();
}

QAction* SearchEverywhereDialog::selectedAction() const { return m_selectedAction; }

QString SearchEverywhereDialog::selectedFile() const { return m_selectedFile; }

void SearchEverywhereDialog::refresh()
{
    m_results->clear();
    const QString query = m_query->text().trimmed();

    const auto addHeader = [this](const QString& text) {
        auto* item = new QListWidgetItem(text, m_results);
        item->setFlags(Qt::NoItemFlags);
        QFont font = item->font();
        font.setBold(true);
        item->setFont(font);
        item->setForeground(palette().color(QPalette::PlaceholderText));
    };

    int actionCount = 0;
    bool actionsHeader = false;
    for (const ActionEntry& entry : m_registry->entries()) {
        const QString text = QString(entry.action->text()).remove(QLatin1Char('&'));
        if (!fuzzyMatches(text, query)) {
            continue;
        }
        if (!actionsHeader) {
            addHeader(tr("Actions"));
            actionsHeader = true;
        }
        auto* item = new QListWidgetItem(text, m_results);
        item->setData(Qt::UserRole, QStringLiteral("action"));
        item->setData(Qt::UserRole + 1, entry.id);
        if (++actionCount >= 40) {
            break;
        }
    }

    int fileCount = 0;
    bool filesHeader = false;
    for (const QString& file : m_files) {
        const QString relative = QDir(m_root).relativeFilePath(file);
        if (!fuzzyMatches(relative, query)) {
            continue;
        }
        if (!filesHeader) {
            addHeader(tr("Files"));
            filesHeader = true;
        }
        auto* item = new QListWidgetItem(relative, m_results);
        item->setData(Qt::UserRole, QStringLiteral("file"));
        item->setData(Qt::UserRole + 1, file);
        if (++fileCount >= 40) {
            break;
        }
    }

    if (m_results->count() == 0) {
        auto* item = new QListWidgetItem(tr("No results"), m_results);
        item->setFlags(Qt::NoItemFlags);
    }

    for (int i = 0; i < m_results->count(); ++i) {
        if (m_results->item(i)->flags() != Qt::NoItemFlags) {
            m_results->setCurrentRow(i);
            break;
        }
    }
}

void SearchEverywhereDialog::chooseCurrent()
{
    QListWidgetItem* item = m_results->currentItem();
    if (!item) {
        return;
    }

    const QString type = item->data(Qt::UserRole).toString();
    if (type == QStringLiteral("action")) {
        m_selectedAction = m_registry->action(item->data(Qt::UserRole + 1).toString());
        m_selectedFile.clear();
        accept();
    } else if (type == QStringLiteral("file")) {
        m_selectedFile = item->data(Qt::UserRole + 1).toString();
        m_selectedAction = nullptr;
        accept();
    }
}

} // namespace loom
