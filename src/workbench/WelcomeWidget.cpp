// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/WelcomeWidget.h"

#include "workbench/IconRegistry.h"
#include "workbench/components/Ui.h"

#include <QDir>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>
#include <utility>

namespace loom {

namespace {

class RecentProjectRow : public QWidget
{
public:
    RecentProjectRow(const QString& text, const QString& removeToolTip, const QString& removeAccessibleName,
                     QWidget* parent)
        : QWidget(parent)
    {
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(6, 2, 2, 2);
        layout->setSpacing(4);

        auto* label = new QLabel(text, this);
        label->setObjectName(QStringLiteral("recentProjectPath"));
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        label->setToolTip(text);
        layout->addWidget(label, 1);

        m_remove = new QToolButton(this);
        m_remove->setObjectName(QStringLiteral("recentProjectRemoveButton"));
        m_remove->setIcon(IconRegistry::instance().icon(QStringLiteral("close")));
        m_remove->setIconSize(QSize(14, 14));
        m_remove->setAutoRaise(true);
        m_remove->setFixedSize(22, 22);
        m_remove->setToolTip(removeToolTip);
        m_remove->setAccessibleName(removeAccessibleName);
        layout->addWidget(m_remove);
    }

    QToolButton* removeButton() const { return m_remove; }

    void setSelectHandler(std::function<void()> handler) { m_select = std::move(handler); }
    void setActivateHandler(std::function<void()> handler) { m_activate = std::move(handler); }

protected:
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_select) {
            m_select();
        }
        QWidget::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_activate) {
            m_activate();
        }
        QWidget::mouseDoubleClickEvent(event);
    }

private:
    QToolButton* m_remove = nullptr;
    std::function<void()> m_select;
    std::function<void()> m_activate;
};

} // namespace

WelcomeWidget::WelcomeWidget(const QStringList& recentProjects, QWidget* parent)
    : QWidget(parent), m_recentProjects(recentProjects)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(48, 40, 48, 40);
    root->setSpacing(8);

    auto* title = new QLabel(QStringLiteral("Loom"), this);
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() * 3);
    titleFont.setBold(true);
    title->setFont(titleFont);
    root->addWidget(title);

    auto* subtitle = new QLabel(tr("A native Qt/C++ IDE with an IDEA-style workbench."), this);
    subtitle->setObjectName(QStringLiteral("PanelHint"));
    root->addWidget(subtitle);

    root->addSpacing(20);

    auto* recentTitle = new QLabel(tr("Recent Projects"), this);
    QFont sectionFont = recentTitle->font();
    sectionFont.setBold(true);
    recentTitle->setFont(sectionFont);
    root->addWidget(recentTitle);

    m_search = ui::lineEdit(tr("Search recent projects..."), this);
    m_search->addAction(IconRegistry::instance().icon(QStringLiteral("search")), QLineEdit::LeadingPosition);
    root->addWidget(m_search);

    m_recent = new QListWidget(this);
    root->addWidget(m_recent, 1);
    rebuildRecentList({});

    auto* buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->setSpacing(6);

    auto* openFolder = ui::button(tr("Open Folder..."), ui::ButtonVariant::Primary, this);
    auto* newFile = ui::button(tr("New File"), ui::ButtonVariant::Secondary, this);
    buttons->addWidget(openFolder);
    buttons->addWidget(newFile);
    buttons->addStretch(1);
    root->addLayout(buttons);

    connect(openFolder, &QPushButton::clicked, this, &WelcomeWidget::openFolderRequested);
    connect(newFile, &QPushButton::clicked, this, &WelcomeWidget::newFileRequested);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString& text) { rebuildRecentList(text); });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        for (int i = 0; i < m_recent->count(); ++i) {
            QListWidgetItem* item = m_recent->item(i);
            if (item && !item->data(Qt::UserRole).toString().isEmpty()) {
                emit openProjectRequested(item->data(Qt::UserRole).toString());
                return;
            }
        }
    });
    connect(m_recent, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        if (item && !item->data(Qt::UserRole).toString().isEmpty()) {
            emit openProjectRequested(item->data(Qt::UserRole).toString());
        }
    });
}

void WelcomeWidget::rebuildRecentList(const QString& filter)
{
    m_recent->clear();
    const QString needle = filter.trimmed();
    for (const QString& project : m_recentProjects) {
        const QString display = QDir::toNativeSeparators(project);
        if (!needle.isEmpty() && !display.contains(needle, Qt::CaseInsensitive) &&
            !project.contains(needle, Qt::CaseInsensitive)) {
            continue;
        }
        auto* item = new QListWidgetItem(m_recent);
        item->setData(Qt::UserRole, project);
        auto* row = new RecentProjectRow(display, tr("Remove from Recent Projects"),
                                         tr("Remove %1 from Recent Projects").arg(display), m_recent);
        item->setSizeHint(row->sizeHint());
        m_recent->setItemWidget(item, row);
        row->setSelectHandler([this, item] {
            m_recent->setCurrentItem(item);
            m_recent->setFocus();
        });
        row->setActivateHandler([this, project] { emit openProjectRequested(project); });
        connect(row->removeButton(), &QToolButton::clicked, this, [this, project] { removeRecentProject(project); });
    }
    if (m_recent->count() == 0) {
        auto* item = new QListWidgetItem(
            m_recentProjects.isEmpty() ? tr("No recent projects") : tr("No matching recent projects"), m_recent);
        item->setFlags(Qt::NoItemFlags);
    }
}

void WelcomeWidget::removeRecentProject(const QString& project)
{
    if (!m_recentProjects.removeOne(project)) {
        return;
    }
    for (int i = 0; i < m_recent->count(); ++i) {
        QListWidgetItem* item = m_recent->item(i);
        if (item && item->data(Qt::UserRole).toString() == project) {
            if (QWidget* row = m_recent->itemWidget(item)) {
                row->hide();
            }
            item->setFlags(Qt::NoItemFlags);
            break;
        }
    }
    emit removeRecentProjectRequested(project);
    // Rebuilding deletes the clicked button, so defer it until the click
    // handler has finished unwinding.
    QTimer::singleShot(0, this, [this] { rebuildRecentList(m_search ? m_search->text() : QString()); });
}

} // namespace loom
