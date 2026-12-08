// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/WelcomeWidget.h"

#include "workbench/components/Ui.h"

#include <QDir>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace loom {

WelcomeWidget::WelcomeWidget(const QStringList& recentProjects, QWidget* parent) : QWidget(parent)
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

    m_recent = new QListWidget(this);
    for (const QString& project : recentProjects) {
        auto* item = new QListWidgetItem(QDir::toNativeSeparators(project), m_recent);
        item->setData(Qt::UserRole, project);
    }
    if (recentProjects.isEmpty()) {
        auto* item = new QListWidgetItem(tr("No recent projects"), m_recent);
        item->setFlags(Qt::NoItemFlags);
    }
    root->addWidget(m_recent, 1);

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
    connect(m_recent, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        if (item && !item->data(Qt::UserRole).toString().isEmpty()) {
            emit openProjectRequested(item->data(Qt::UserRole).toString());
        }
    });
}

} // namespace loom
