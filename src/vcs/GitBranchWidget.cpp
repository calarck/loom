// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitBranchWidget.h"

#include "vcs/GitBranchesPopup.h"
#include "workbench/IconRegistry.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QTimer>

namespace loom {

namespace {

constexpr int kMaxBranchNameWidth = 180;

} // namespace

GitBranchWidget::GitBranchWidget(GitService* service, QWidget* parent) : QFrame(parent), m_service(service)
{
    setObjectName(QStringLiteral("GitBranchWidget"));
    setAttribute(Qt::WA_Hover, true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(3);

    m_icon = new QLabel(this);
    m_icon->setObjectName(QStringLiteral("GitBranchIcon"));
    m_icon->setPixmap(IconRegistry::instance().icon(QStringLiteral("branch")).pixmap(14, 14));
    m_icon->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(m_icon);

    m_name = new QLabel(this);
    m_name->setObjectName(QStringLiteral("GitBranchName"));
    m_name->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(m_name);

    m_incoming = new QLabel(this);
    m_incoming->setObjectName(QStringLiteral("GitBranchIncoming"));
    m_incoming->setPixmap(IconRegistry::instance().icon(QStringLiteral("down")).pixmap(12, 12));
    m_incoming->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_incoming->hide();
    layout->addWidget(m_incoming);

    m_outgoing = new QLabel(this);
    m_outgoing->setObjectName(QStringLiteral("GitBranchOutgoing"));
    m_outgoing->setPixmap(IconRegistry::instance().icon(QStringLiteral("up")).pixmap(12, 12));
    m_outgoing->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_outgoing->hide();
    layout->addWidget(m_outgoing);

    m_arrow = new QLabel(QStringLiteral("\u25be"), this);
    m_arrow->setObjectName(QStringLiteral("GitBranchArrow"));
    m_arrow->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(m_arrow);

    m_popup = new GitBranchesPopup(service, this);
    connect(m_popup, &GitBranchesPopup::openDiffRequested, this, &GitBranchWidget::openDiffRequested);
    connect(m_popup, &GitBranchesPopup::commitRequested, this, &GitBranchWidget::commitRequested);
    connect(m_popup, &GitBranchesPopup::statusMessage, this, &GitBranchWidget::statusMessage);

    updatePresentation();
}

void GitBranchWidget::setCurrentBranch(const QString& branch)
{
    m_currentBranch = branch;
    updatePresentation();
}

void GitBranchWidget::setBranchRefs(const QVector<GitBranchRef>& refs)
{
    m_refs = refs;
    m_popup->setBranchRefs(refs);
    updatePresentation();
}

void GitBranchWidget::clear()
{
    m_currentBranch.clear();
    m_refs.clear();
    m_popup->setBranchRefs({});
    m_popup->setCurrentBranch({});
    updatePresentation();
}

void GitBranchWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (isEnabled() && event->button() == Qt::LeftButton) {
        // Show after the mouse event is fully handled so the release cannot
        // close the popup on platforms with an eager popup grab.
        QTimer::singleShot(0, this, &GitBranchWidget::showPopup);
        return;
    }
    QFrame::mouseReleaseEvent(event);
}

void GitBranchWidget::keyPressEvent(QKeyEvent* event)
{
    if (isEnabled() &&
        (event->key() == Qt::Key_Space || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        showPopup();
        return;
    }
    QFrame::keyPressEvent(event);
}

void GitBranchWidget::updatePresentation()
{
    const GitBranchRef* ref = currentRef();
    const bool hasBranch = !m_currentBranch.isEmpty();
    setVisible(hasBranch);

    QString displayName = hasBranch ? m_currentBranch : tr("No Git repository");
    const QFontMetrics metrics(m_name->font());
    if (metrics.horizontalAdvance(displayName) > kMaxBranchNameWidth) {
        displayName = metrics.elidedText(displayName, Qt::ElideMiddle, kMaxBranchNameWidth);
    }
    m_name->setText(displayName);

    const int behind = ref ? ref->behind : 0;
    const int ahead = ref ? ref->ahead : 0;
    m_incoming->setVisible(behind > 0);
    m_outgoing->setVisible(ahead > 0);

    QStringList toolTipParts;
    if (hasBranch) {
        toolTipParts.append(m_currentBranch);
        if (ref && !ref->upstream.isEmpty()) {
            toolTipParts.append(tr("Tracking %1").arg(ref->upstream));
            if (ahead > 0 || behind > 0) {
                toolTipParts.append(tr("%1 ahead, %2 behind").arg(ahead).arg(behind));
            }
        }
    } else {
        toolTipParts.append(tr("Open a folder inside a Git repository."));
    }
    setToolTip(toolTipParts.join(QLatin1Char('\n')));

    m_icon->setVisible(hasBranch);
    m_arrow->setVisible(hasBranch);
}

void GitBranchWidget::showPopup()
{
    if (m_currentBranch.isEmpty()) {
        return;
    }
    if (m_popup->isVisible()) {
        m_popup->raise();
        return;
    }
    m_popup->setCurrentBranch(m_currentBranch);
    m_popup->setBranchRefs(m_refs);
    m_popup->popupAt(this);
}

const GitBranchRef* GitBranchWidget::currentRef() const
{
    for (const GitBranchRef& ref : m_refs) {
        if (ref.name == m_currentBranch) {
            return &ref;
        }
    }
    return nullptr;
}

} // namespace loom
