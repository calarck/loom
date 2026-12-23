// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/RecentProjectsMenu.h"

#include "workbench/IconRegistry.h"
#include "workbench/components/Ui.h"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QTimer>
#include <QToolButton>
#include <QWidgetAction>

#include <functional>
#include <utility>

namespace loom {

namespace {

QString projectDisplayName(const QString& path, const QString& fallback)
{
    const QString name = QFileInfo(path).fileName();
    return name.isEmpty() ? fallback : name;
}

class RecentProjectMenuRow : public QWidget
{
public:
    RecentProjectMenuRow(const QString& text, const QString& toolTip, const QString& removeToolTip,
                         const QString& removeAccessibleName, QWidget* parent)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("recentProjectMenuRow"));
        setAttribute(Qt::WA_StyledBackground, true);
        setFixedWidth(360);
        setFixedHeight(28);

        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(8, 0, 4, 0);
        layout->setSpacing(4);

        auto* label = new QLabel(text, this);
        label->setObjectName(QStringLiteral("recentProjectPath"));
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        label->setToolTip(toolTip);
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

    void setOpenHandler(std::function<void()> handler) { m_open = std::move(handler); }

protected:
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_open) {
            m_open();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

private:
    QToolButton* m_remove = nullptr;
    std::function<void()> m_open;
};

} // namespace

RecentProjectsMenu::RecentProjectsMenu(QWidget* parent) : QMenu(parent)
{
    setObjectName(QStringLiteral("recentProjectsMenu"));
    setTitle(tr("Recent Projects"));

    auto* searchAction = new QWidgetAction(this);
    m_search = ui::lineEdit(tr("Search recent projects..."), this);
    m_search->setObjectName(QStringLiteral("recentProjectsSearch"));
    m_search->setAccessibleName(tr("Search recent projects"));
    m_search->addAction(IconRegistry::instance().icon(QStringLiteral("search")), QLineEdit::LeadingPosition);
    m_search->setFixedWidth(360);
    searchAction->setDefaultWidget(m_search);
    addAction(searchAction);
    addSeparator();

    connect(m_search, &QLineEdit::textChanged, this, [this] { rebuildList(); });
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        if (m_visibleProjects.isEmpty()) {
            return;
        }
        const QString path = m_visibleProjects.first();
        close();
        emit openProjectRequested(path);
    });
    connect(this, &QMenu::aboutToShow, this, [this] {
        if (m_search) {
            if (!m_search->text().isEmpty()) {
                m_search->clear();
            }
            QTimer::singleShot(0, m_search, [this] {
                if (m_search) {
                    m_search->setFocus();
                }
            });
        }
    });
}

void RecentProjectsMenu::setProjects(const QStringList& projects)
{
    m_projects = projects;
    rebuildList();
}

void RecentProjectsMenu::rebuildList()
{
    for (QAction* action : m_projectActions) {
        removeAction(action);
        delete action;
    }
    m_projectActions.clear();
    m_visibleProjects.clear();

    const QString needle = m_search ? m_search->text().trimmed() : QString();
    for (const QString& path : m_projects) {
        const QString fullPath = QDir::toNativeSeparators(path);
        const QString display = projectDisplayName(path, fullPath);
        if (!needle.isEmpty() && !display.contains(needle, Qt::CaseInsensitive) &&
            !fullPath.contains(needle, Qt::CaseInsensitive)) {
            continue;
        }

        auto* action = new QWidgetAction(this);
        action->setText(display);
        auto* row = new RecentProjectMenuRow(display, fullPath, tr("Remove from Recent Projects"),
                                             tr("Remove %1 from Recent Projects").arg(fullPath), this);
        row->setProperty("recentProjectPath", fullPath);
        row->setOpenHandler([this, action] {
            close();
            action->trigger();
        });
        connect(row->removeButton(), &QToolButton::clicked, this, [this, path] {
            // The menu is rebuilt when the project is removed; defer until
            // the button's click handler has unwound.
            QTimer::singleShot(0, this, [this, path] { emit removeProjectRequested(path); });
        });
        action->setDefaultWidget(row);
        connect(action, &QAction::triggered, this, [this, path] { emit openProjectRequested(path); });
        addAction(action);
        m_projectActions.append(action);
        m_visibleProjects.append(path);
    }

    if (m_projectActions.isEmpty()) {
        QAction* placeholder =
            addAction(m_projects.isEmpty() ? tr("No recent projects") : tr("No matching recent projects"));
        placeholder->setEnabled(false);
        m_projectActions.append(placeholder);
    }
}

} // namespace loom
