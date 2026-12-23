// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "vcs/GitBranchesPopup.h"

#include "notifications/NotificationService.h"
#include "vcs/GitBranchModel.h"
#include "vcs/GitCredentialDialog.h"
#include "vcs/GitPushDialog.h"
#include "workbench/IconRegistry.h"
#include "workbench/Theme.h"

#include <QEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QScreen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace loom {

namespace {

constexpr int kKindRole = Qt::UserRole;
constexpr int kActionRole = Qt::UserRole + 1;
constexpr int kRefNameRole = Qt::UserRole + 2;
constexpr int kSearchRole = Qt::UserRole + 3;

constexpr int kGroupLocal = 0;
constexpr int kGroupRemote = 1;
constexpr int kGroupTags = 2;

QString refKey(const GitBranchRef& ref)
{
    const QString prefix = ref.tag      ? QStringLiteral("tag:")
                           : ref.remote ? QStringLiteral("remote:")
                                        : QStringLiteral("local:");
    return prefix + ref.name;
}

QTreeWidgetItem* createItem(QTreeWidget* tree, QTreeWidgetItem* parent)
{
    return parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree);
}

void setItemEnabled(QTreeWidgetItem* item, bool enabled)
{
    Qt::ItemFlags flags = item->flags();
    if (enabled) {
        flags |= Qt::ItemIsEnabled;
    } else {
        flags &= ~Qt::ItemIsEnabled;
    }
    item->setFlags(flags);
}

QString trimmedGitError(const QByteArray& error)
{
    const QString text = QString::fromUtf8(error).trimmed();
    return text.isEmpty() ? QObject::tr("Git command failed.") : text;
}

} // namespace

GitBranchesPopup::GitBranchesPopup(GitService* service, QWidget* parent) : QFrame(parent), m_service(service)
{
    setObjectName(QStringLiteral("GitBranchesPopup"));
    setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    resize(420, 460);
    setMinimumSize(375, 300);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);

    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("GitBranchesHeader"));
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(10, 6, 8, 6);
    headerLayout->setSpacing(4);

    m_backButton = new QToolButton(header);
    m_backButton->setObjectName(QStringLiteral("GitBranchesBack"));
    m_backButton->setIcon(IconRegistry::instance().icon(QStringLiteral("back")));
    m_backButton->setIconSize(QSize(16, 16));
    m_backButton->setAutoRaise(true);
    m_backButton->setToolTip(tr("Back"));
    m_backButton->hide();
    headerLayout->addWidget(m_backButton);

    m_search = new QLineEdit(header);
    m_search->setObjectName(QStringLiteral("GitBranchSearch"));
    m_search->setPlaceholderText(tr("Search for branches or actions"));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(IconRegistry::instance().icon(QStringLiteral("search")), QLineEdit::LeadingPosition);
    headerLayout->addWidget(m_search, 1);

    m_fetchButton = new QToolButton(header);
    m_fetchButton->setObjectName(QStringLiteral("GitBranchesFetch"));
    m_fetchButton->setIcon(IconRegistry::instance().icon(QStringLiteral("refresh")));
    m_fetchButton->setIconSize(QSize(16, 16));
    m_fetchButton->setAutoRaise(true);
    m_fetchButton->setToolTip(tr("Fetch All Remotes"));
    headerLayout->addWidget(m_fetchButton);

    layout->addWidget(header);

    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("GitBranchesTree"));
    m_tree->setColumnCount(3);
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setIconSize(QSize(16, 16));
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(m_tree, 1);

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString&) {
        if (!m_rebuilding) {
            rebuild();
        }
    });
    connect(m_backButton, &QToolButton::clicked, this, [this] { resetToDefaultPage(); });
    connect(m_fetchButton, &QToolButton::clicked, this, &GitBranchesPopup::fetchAll);
    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) { activate(item); });
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item, int) { activate(item); });

    m_search->installEventFilter(this);
    m_tree->installEventFilter(this);

    rebuild();
}

void GitBranchesPopup::setBranchRefs(const QVector<GitBranchRef>& refs)
{
    m_refs = refs;
    rebuild();
}

void GitBranchesPopup::setCurrentBranch(const QString& branch)
{
    m_currentBranch = branch;
    rebuild();
}

void GitBranchesPopup::popupAt(QWidget* anchor)
{
    if (!anchor) {
        return;
    }
    m_anchor = anchor;
    resetToDefaultPage();

    const QPoint below = anchor->mapToGlobal(QPoint(0, anchor->height()));
    const QRect available = anchor->screen() ? anchor->screen()->availableGeometry() : QRect(below, size());
    int x = qBound(available.left(), below.x(), qMax(available.left(), available.right() - width()));
    int y = below.y();
    if (y + height() > available.bottom()) {
        y = anchor->mapToGlobal(QPoint(0, 0)).y() - height();
    }
    move(x, y);
    show();
    raise();
    m_search->setFocus();
    m_search->selectAll();
    // Selecting the current branch scrolls it into view on show, which can
    // hide the action rows at the top. Open the popup at the top instead.
    QTimer::singleShot(0, this, [this] {
        if (m_mode == Mode::Default && m_search->text().trimmed().isEmpty()) {
            m_tree->verticalScrollBar()->setValue(0);
        }
    });
}

void GitBranchesPopup::resetToDefaultPage()
{
    m_mode = Mode::Default;
    m_selectedRef = {};
    {
        const QSignalBlocker blocker(m_search);
        m_search->clear();
    }
    rebuild();
    updateHeader();
}

void GitBranchesPopup::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        if (m_mode != Mode::Default) {
            resetToDefaultPage();
        } else {
            hide();
        }
        return;
    }
    QFrame::keyPressEvent(event);
}

void GitBranchesPopup::hideEvent(QHideEvent* event)
{
    m_mode = Mode::Default;
    m_selectedRef = {};
    QFrame::hideEvent(event);
}

bool GitBranchesPopup::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Escape) {
            if (m_mode != Mode::Default) {
                resetToDefaultPage();
            } else {
                hide();
            }
            return true;
        }
        if (watched == m_search) {
            if (key->key() == Qt::Key_Down) {
                m_tree->setFocus();
                for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
                    QTreeWidgetItem* item = m_tree->topLevelItem(i);
                    if (!item->isHidden() && item->flags() & Qt::ItemIsSelectable) {
                        m_tree->setCurrentItem(item);
                        break;
                    }
                }
                return true;
            }
            if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
                activate(m_tree->currentItem());
                return true;
            }
        } else if (watched == m_tree && key->key() == Qt::Key_Backspace && m_mode != Mode::Default) {
            resetToDefaultPage();
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}

void GitBranchesPopup::rebuild()
{
    if (!m_tree) {
        return;
    }

    m_rebuilding = true;
    m_tree->clear();

    switch (m_mode) {
    case Mode::Default:
        addTopActions();
        addSeparator();
        addGroup(tr("Local"), QStringLiteral("branch"), kGroupLocal);
        addGroup(tr("Remote"), QStringLiteral("git"), kGroupRemote);
        addGroup(tr("Tags"), QStringLiteral("commit"), kGroupTags);
        break;
    case Mode::Merge:
    case Mode::Rebase:
        addGroup(tr("Local"), QStringLiteral("branch"), kGroupLocal);
        addGroup(tr("Remote"), QStringLiteral("git"), kGroupRemote);
        break;
    case Mode::Actions: {
        QTreeWidgetItem* header = addRow(nullptr, m_selectedRef.name, Kind::Header, Action::None,
                                         m_selectedRef.tag      ? QStringLiteral("commit")
                                         : m_selectedRef.remote ? QStringLiteral("git")
                                                                : QStringLiteral("branch"));
        QFont font = header->font(0);
        font.setBold(true);
        header->setFont(0, font);
        header->setFlags(Qt::ItemIsEnabled);

        const bool isCurrent = m_selectedRef.name == m_currentBranch;
        const bool isRemote = m_selectedRef.remote;
        const bool isTag = m_selectedRef.tag;

        setItemEnabled(addRow(nullptr, isRemote ? tr("Checkout as New Local Branch") : tr("Checkout"), Kind::Action,
                              Action::Checkout, QStringLiteral("branch")),
                       !isCurrent);
        addRow(nullptr, tr("New Branch from '%1'...").arg(m_selectedRef.name), Kind::Action, Action::NewBranchFrom,
               QStringLiteral("new"));
        addRow(nullptr, tr("Checkout as New Branch..."), Kind::Action, Action::CheckoutAsNewBranch,
               QStringLiteral("new"));
        addSeparator();
        setItemEnabled(addRow(nullptr, tr("Compare with Current"), Kind::Action, Action::CompareWithCurrent,
                              QStringLiteral("find")),
                       !isCurrent);
        addRow(nullptr, tr("Show Diff with Working Tree"), Kind::Action, Action::ShowDiffWithWorkingTree,
               QStringLiteral("file"));
        addSeparator();
        setItemEnabled(addRow(nullptr, tr("Merge '%1' into Current").arg(m_selectedRef.name), Kind::Action,
                              Action::MergeIntoCurrent, QStringLiteral("branch")),
                       !isCurrent);
        setItemEnabled(addRow(nullptr, tr("Rebase Current onto '%1'").arg(m_selectedRef.name), Kind::Action,
                              Action::RebaseCurrentOnto, QStringLiteral("commit")),
                       !isCurrent);
        addSeparator();
        if (!isTag) {
            addRow(nullptr, tr("Update"), Kind::Action, Action::UpdateSelected, QStringLiteral("refresh"));
        }
        if (!isRemote && !isTag) {
            addRow(nullptr, tr("Pull into '%1'").arg(m_selectedRef.name), Kind::Action, Action::PullIntoSelected,
                   QStringLiteral("down"));
        }
        if (!isRemote && !isTag) {
            addRow(nullptr, tr("Push '%1'...").arg(m_selectedRef.name), Kind::Action, Action::PushSelected,
                   QStringLiteral("up"));
            addRow(nullptr, tr("Rename..."), Kind::Action, Action::RenameBranch, QStringLiteral("replace"));
        }
        addRow(nullptr, tr("Delete"), Kind::Action, Action::DeleteBranch, QStringLiteral("close"));
        break;
    }
    }

    const QString filter = m_search->text().trimmed();
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        applyFilter(m_tree->topLevelItem(i), filter);
    }

    if (!filter.isEmpty()) {
        m_tree->expandAll();
    } else {
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* item = m_tree->topLevelItem(i);
            if (static_cast<Kind>(item->data(0, kKindRole).toInt()) == Kind::Group) {
                item->setExpanded(true);
            }
        }
    }

    QTreeWidgetItem* preferred = nullptr;
    if (m_mode == Mode::Default) {
        for (int i = 0; i < m_tree->topLevelItemCount() && !preferred; ++i) {
            QTreeWidgetItem* group = m_tree->topLevelItem(i);
            for (int j = 0; j < group->childCount(); ++j) {
                QTreeWidgetItem* child = group->child(j);
                if (child->data(0, kRefNameRole).toString() == QStringLiteral("local:") + m_currentBranch &&
                    !child->isHidden()) {
                    preferred = child;
                    break;
                }
            }
            if (static_cast<Kind>(group->data(0, kKindRole).toInt()) == Kind::Branch &&
                group->data(0, kRefNameRole).toString() == QStringLiteral("local:") + m_currentBranch) {
                preferred = group;
            }
        }
    }
    if (!preferred) {
        for (int i = 0; i < m_tree->topLevelItemCount() && !preferred; ++i) {
            QTreeWidgetItem* item = m_tree->topLevelItem(i);
            if (!item->isHidden() && (item->flags() & Qt::ItemIsSelectable)) {
                preferred = item;
            }
            for (int j = 0; j < item->childCount() && !preferred; ++j) {
                QTreeWidgetItem* child = item->child(j);
                if (!child->isHidden() && (child->flags() & Qt::ItemIsSelectable)) {
                    preferred = child;
                }
            }
        }
    }
    if (preferred) {
        // Selecting the current branch scrolls the view by itself, which can
        // push the action rows out of view. Restore the previous position
        // unless a search narrows the tree.
        const int scrollPosition = m_tree->verticalScrollBar()->value();
        m_tree->setCurrentItem(preferred);
        if (filter.isEmpty()) {
            m_tree->verticalScrollBar()->setValue(scrollPosition);
        } else {
            m_tree->scrollToItem(preferred);
        }
    }

    m_rebuilding = false;
}

void GitBranchesPopup::addTopActions()
{
    addRow(nullptr, tr("Commit..."), Kind::Action, Action::Commit, QStringLiteral("commit"));
    addRow(nullptr, tr("New Branch..."), Kind::Action, Action::NewBranch, QStringLiteral("new"));
    addRow(nullptr, tr("Update Project"), Kind::Action, Action::UpdateProject, QStringLiteral("down"));
    addRow(nullptr, tr("Push..."), Kind::Action, Action::Push, QStringLiteral("up"));
    addRow(nullptr, tr("Fetch"), Kind::Action, Action::Fetch, QStringLiteral("refresh"));
    addRow(nullptr, tr("Merge..."), Kind::Action, Action::Merge, QStringLiteral("branch"));
    addRow(nullptr, tr("Rebase..."), Kind::Action, Action::Rebase, QStringLiteral("commit"));
    addRow(nullptr, tr("Checkout Tag or Revision..."), Kind::Action, Action::CheckoutRevision,
           QStringLiteral("branch"));
}

void GitBranchesPopup::addGroup(const QString& title, const QString& icon, int group)
{
    QTreeWidgetItem* node = addRow(nullptr, title, Kind::Group, Action::None, icon);
    node->setExpanded(true);
    node->setForeground(0, Theme::tokens(Theme::currentVariant()).textMuted);

    for (const GitBranchRef& ref : m_refs) {
        const int refGroup = ref.tag ? kGroupTags : ref.remote ? kGroupRemote : kGroupLocal;
        if (refGroup == group) {
            addBranch(node, ref);
        }
    }

    if (node->childCount() == 0) {
        delete node;
    }
}

void GitBranchesPopup::addBranch(QTreeWidgetItem* parent, const GitBranchRef& ref)
{
    QString icon = QStringLiteral("branch");
    if (ref.tag) {
        icon = QStringLiteral("commit");
    } else if (ref.remote) {
        icon = QStringLiteral("git");
    }

    const QString secondary = ref.upstream.isEmpty() ? QString() : ref.upstream;
    const QString sync = branchSyncText(ref.ahead, ref.behind);
    QTreeWidgetItem* item = addRow(parent, ref.name, Kind::Branch, Action::None, icon, secondary, sync, refKey(ref));

    const ThemeTokens tokens = Theme::tokens(Theme::currentVariant());
    item->setForeground(1, tokens.textMuted);
    item->setForeground(2, tokens.textMuted);

    if (ref.current) {
        QFont font = item->font(0);
        font.setBold(true);
        item->setFont(0, font);
        item->setFont(1, font);
    }
}

void GitBranchesPopup::addSeparator()
{
    QTreeWidgetItem* item = createItem(m_tree, nullptr);
    item->setData(0, kKindRole, static_cast<int>(Kind::Separator));
    item->setFlags(Qt::NoItemFlags);
    item->setFirstColumnSpanned(true);
    item->setSizeHint(0, QSize(0, 12));

    auto* line = new QFrame(m_tree);
    line->setObjectName(QStringLiteral("GitBranchesSeparator"));
    line->setFrameShape(QFrame::HLine);
    m_tree->setItemWidget(item, 0, line);
}

QTreeWidgetItem* GitBranchesPopup::addRow(QTreeWidgetItem* parent, const QString& text, Kind kind, Action action,
                                          const QString& icon, const QString& secondary, const QString& sync,
                                          const QString& refName)
{
    QTreeWidgetItem* item = createItem(m_tree, parent);
    item->setText(0, text);
    if (!secondary.isEmpty()) {
        item->setText(1, secondary);
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    }
    if (!sync.isEmpty()) {
        item->setText(2, sync);
        item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
    }
    if (!icon.isEmpty()) {
        item->setIcon(0, IconRegistry::instance().icon(icon));
    }

    item->setData(0, kKindRole, static_cast<int>(kind));
    item->setData(0, kActionRole, static_cast<int>(action));
    item->setData(0, kRefNameRole, refName);
    item->setData(0, kSearchRole, text);

    if (kind == Kind::Group) {
        item->setFirstColumnSpanned(true);
        item->setExpanded(true);
    }
    return item;
}

void GitBranchesPopup::applyFilter(QTreeWidgetItem* item, const QString& filter)
{
    if (!item) {
        return;
    }
    const Kind kind = static_cast<Kind>(item->data(0, kKindRole).toInt());
    if (kind == Kind::Separator) {
        item->setHidden(!filter.isEmpty());
        return;
    }
    if (kind == Kind::Header) {
        item->setHidden(false);
        return;
    }

    for (int i = 0; i < item->childCount(); ++i) {
        applyFilter(item->child(i), filter);
    }

    if (filter.isEmpty()) {
        item->setHidden(false);
        return;
    }

    if (kind == Kind::Group) {
        bool anyVisible = false;
        for (int i = 0; i < item->childCount(); ++i) {
            anyVisible = anyVisible || !item->child(i)->isHidden();
        }
        const bool groupMatches = branchMatchesFilter(item->text(0), filter);
        if (groupMatches) {
            for (int i = 0; i < item->childCount(); ++i) {
                item->child(i)->setHidden(false);
            }
        }
        item->setHidden(!anyVisible && !groupMatches);
        return;
    }

    item->setHidden(!branchMatchesFilter(item->data(0, kSearchRole).toString(), filter));
}

void GitBranchesPopup::updateHeader()
{
    const bool defaultPage = m_mode == Mode::Default;
    const bool actionsPage = m_mode == Mode::Actions;
    m_backButton->setVisible(!defaultPage);
    m_fetchButton->setVisible(!actionsPage);

    if (actionsPage) {
        m_search->setPlaceholderText(tr("Search for actions"));
    } else if (defaultPage) {
        m_search->setPlaceholderText(tr("Search for branches or actions"));
    } else {
        m_search->setPlaceholderText(tr("Search for branches"));
    }
}

void GitBranchesPopup::activate(QTreeWidgetItem* item)
{
    if (!item || item->isHidden() || !(item->flags() & Qt::ItemIsEnabled)) {
        return;
    }

    const Kind kind = static_cast<Kind>(item->data(0, kKindRole).toInt());
    const Action action = static_cast<Action>(item->data(0, kActionRole).toInt());
    switch (kind) {
    case Kind::Group:
        item->setExpanded(!item->isExpanded());
        break;
    case Kind::Branch: {
        const GitBranchRef* ref = findRef(item->data(0, kRefNameRole).toString());
        if (!ref) {
            return;
        }
        if (m_mode == Mode::Merge) {
            runMutation({QStringLiteral("merge"), QStringLiteral("--no-edit"), ref->name});
        } else if (m_mode == Mode::Rebase) {
            runMutation({QStringLiteral("rebase"), ref->name});
        } else {
            openActionPage(*ref);
        }
        break;
    }
    case Kind::Action:
        if (m_mode == Mode::Actions) {
            runBranchAction(action, m_selectedRef);
        } else {
            runAction(action);
        }
        break;
    case Kind::Header:
    case Kind::Separator:
        break;
    }
}

void GitBranchesPopup::runAction(Action action)
{
    switch (action) {
    case Action::Commit:
        closePopup();
        emit commitRequested();
        break;
    case Action::NewBranch:
        promptNewBranch({});
        break;
    case Action::UpdateProject:
        pullCurrent();
        break;
    case Action::Fetch:
        fetchAll();
        break;
    case Action::Push:
        pushCurrent();
        break;
    case Action::Merge:
        openPickPage(Mode::Merge);
        break;
    case Action::Rebase:
        openPickPage(Mode::Rebase);
        break;
    case Action::CheckoutRevision:
        promptCheckoutRevision();
        break;
    default:
        break;
    }
}

void GitBranchesPopup::runBranchAction(Action action, const GitBranchRef& ref)
{
    const bool isCurrent = ref.name == m_currentBranch;
    switch (action) {
    case Action::Checkout:
        if (ref.remote) {
            QString local = ref.name.section(QLatin1Char('/'), 1);
            if (local.isEmpty()) {
                local = ref.name;
            }
            runMutation({QStringLiteral("checkout"), QStringLiteral("-b"), local, QStringLiteral("--track"), ref.name});
        } else {
            runMutation({QStringLiteral("checkout"), ref.name});
        }
        break;
    case Action::CheckoutAsNewBranch:
    case Action::NewBranchFrom:
        promptNewBranch(ref.name);
        break;
    case Action::CompareWithCurrent:
        runDiff({QStringLiteral("diff"), QStringLiteral("%1...%2").arg(m_currentBranch, ref.name)},
                tr("Compare '%1' with '%2'").arg(ref.name, m_currentBranch));
        break;
    case Action::ShowDiffWithWorkingTree:
        runDiff({QStringLiteral("diff"), ref.name, QStringLiteral("--")},
                tr("Diff '%1' with Working Tree").arg(ref.name));
        break;
    case Action::MergeIntoCurrent:
        runMutation({QStringLiteral("merge"), QStringLiteral("--no-edit"), ref.name});
        break;
    case Action::RebaseCurrentOnto:
        runMutation({QStringLiteral("rebase"), ref.name});
        break;
    case Action::UpdateSelected:
        if (isCurrent) {
            pullCurrent();
        } else {
            fetchAll();
        }
        break;
    case Action::PushSelected: {
        closePopup();
        GitPushDialog dialog(m_service, ref.name, QStringLiteral("origin/") + ref.name, dialogParent());
        if (dialog.exec() == QDialog::Accepted) {
            runCredentialedMutation({QStringLiteral("push"), QStringLiteral("origin"), ref.name},
                                    QStringLiteral("origin"));
        }
        break;
    }
    case Action::PullIntoSelected:
        if (isCurrent) {
            pullCurrent();
        } else {
            closePopup();
            const QString name = ref.name;
            const QString remote = ref.remote ? ref.name.section(QLatin1Char('/'), 0, 0) : QString();
            emit statusMessage(tr("Git: Checkout..."));
            m_service->runCommand({QStringLiteral("checkout"), name}, [this, name, remote](int code, const QByteArray&,
                                                                                           const QByteArray& error) {
                if (code != 0) {
                    const QString message = trimmedGitError(error);
                    emit statusMessage(tr("Git: Checkout failed: %1").arg(message));
                    showError(message);
                    return;
                }
                runCredentialedCommand({QStringLiteral("pull"), QStringLiteral("--no-edit")}, tr("Update"), remote);
            });
        }
        break;
    case Action::RenameBranch:
        promptRename(ref);
        break;
    case Action::DeleteBranch:
        promptDelete(ref);
        break;
    default:
        break;
    }
}

void GitBranchesPopup::runMutation(const QStringList& arguments)
{
    closePopup();
    runCommandWithFeedback(arguments, describeCommand(arguments));
}

void GitBranchesPopup::runCredentialedMutation(const QStringList& arguments, const QString& remote)
{
    closePopup();
    runCredentialedCommand(arguments, describeCommand(arguments), remote);
}

void GitBranchesPopup::runCommandWithFeedback(const QStringList& arguments, const QString& label)
{
    emit statusMessage(tr("Git: %1...").arg(label));
    m_service->runCommand(arguments, [this, label](int code, const QByteArray&, const QByteArray& error) {
        handleCommandFinished(label, code, error);
    });
}

void GitBranchesPopup::runCredentialedCommand(const QStringList& arguments, const QString& label, const QString& remote)
{
    emit statusMessage(tr("Git: %1...").arg(label));
    runGitCommandWithCredentials(m_service, dialogParent(), remote, arguments,
                                 [this, label](int code, const QByteArray&, const QByteArray& error) {
                                     handleCommandFinished(label, code, error);
                                 });
}

void GitBranchesPopup::handleCommandFinished(const QString& label, int code, const QByteArray& error)
{
    refreshRepository();
    if (code != 0) {
        const QString message = trimmedGitError(error);
        emit statusMessage(tr("Git: %1 failed: %2").arg(label, message));
        showError(message);
    } else {
        emit statusMessage(tr("Git: %1 finished.").arg(label));
    }
}

QString GitBranchesPopup::describeCommand(const QStringList& arguments) const
{
    const QString command = arguments.value(0);
    if (command == QStringLiteral("pull")) {
        return tr("Update");
    }
    if (command == QStringLiteral("push")) {
        return arguments.contains(QStringLiteral("--delete")) ? tr("Delete remote branch") : tr("Push");
    }
    if (command == QStringLiteral("fetch")) {
        return tr("Fetch");
    }
    if (command == QStringLiteral("merge")) {
        return tr("Merge");
    }
    if (command == QStringLiteral("rebase")) {
        return tr("Rebase");
    }
    if (command == QStringLiteral("checkout")) {
        return tr("Checkout");
    }
    if (command == QStringLiteral("branch")) {
        if (arguments.contains(QStringLiteral("-m"))) {
            return tr("Rename branch");
        }
        if (arguments.contains(QStringLiteral("-d")) || arguments.contains(QStringLiteral("-D"))) {
            return tr("Delete branch");
        }
        return tr("Branch");
    }
    if (command == QStringLiteral("tag")) {
        return tr("Delete tag");
    }
    return command;
}

void GitBranchesPopup::runDiff(const QStringList& arguments, const QString& title)
{
    closePopup();
    m_service->runCommand(arguments, [this, title](int code, const QByteArray& output, const QByteArray& error) {
        if (code != 0) {
            showError(trimmedGitError(error));
            return;
        }
        const QString diff = QString::fromUtf8(output);
        emit openDiffRequested(title, diff.isEmpty() ? tr("No differences.") : diff);
    });
}

void GitBranchesPopup::refreshRepository()
{
    m_service->refreshStatus();
    m_service->requestBranches();
    m_service->requestBranchTree();
    m_service->requestLog(200);
}

void GitBranchesPopup::showError(const QString& message)
{
    NotificationService::instance().notify(QStringLiteral("error"), tr("Git"), message);
}

void GitBranchesPopup::promptNewBranch(const QString& startPoint)
{
    closePopup();
    bool ok = false;
    const QString name =
        QInputDialog::getText(dialogParent(), tr("New Branch"), tr("Branch name:"), QLineEdit::Normal, {}, &ok)
            .trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }
    QStringList arguments{QStringLiteral("checkout"), QStringLiteral("-b"), name};
    if (!startPoint.isEmpty()) {
        arguments.append(startPoint);
    }
    runCommandWithFeedback(arguments, describeCommand(arguments));
}

void GitBranchesPopup::promptCheckoutRevision()
{
    closePopup();
    bool ok = false;
    const QString revision = QInputDialog::getText(dialogParent(), tr("Checkout Tag or Revision"),
                                                   tr("Tag or revision:"), QLineEdit::Normal, {}, &ok)
                                 .trimmed();
    if (!ok || revision.isEmpty()) {
        return;
    }
    runCommandWithFeedback({QStringLiteral("checkout"), revision}, tr("Checkout"));
}

void GitBranchesPopup::promptRename(const GitBranchRef& ref)
{
    closePopup();
    bool ok = false;
    const QString name =
        QInputDialog::getText(dialogParent(), tr("Rename Branch"), tr("New name:"), QLineEdit::Normal, ref.name, &ok)
            .trimmed();
    if (!ok || name.isEmpty() || name == ref.name) {
        return;
    }
    runCommandWithFeedback({QStringLiteral("branch"), QStringLiteral("-m"), ref.name, name}, tr("Rename branch"));
}

void GitBranchesPopup::promptDelete(const GitBranchRef& ref)
{
    closePopup();
    if (QMessageBox::question(dialogParent(), tr("Delete Branch"), tr("Delete '%1'?").arg(ref.name),
                              QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    QStringList arguments;
    QString remote;
    if (ref.tag) {
        arguments = {QStringLiteral("tag"), QStringLiteral("-d"), ref.name};
    } else if (ref.remote) {
        remote = ref.name.section(QLatin1Char('/'), 0, 0);
        const QString branch = ref.name.section(QLatin1Char('/'), 1);
        arguments = {QStringLiteral("push"), remote, QStringLiteral("--delete"), branch};
    } else {
        arguments = {QStringLiteral("branch"), QStringLiteral("-d"), ref.name};
    }

    if (!remote.isEmpty()) {
        runCredentialedMutation(arguments, remote);
    } else {
        runCommandWithFeedback(arguments, describeCommand(arguments));
    }
}

void GitBranchesPopup::pullCurrent()
{
    const QString upstream = currentUpstream();
    if (upstream.isEmpty()) {
        const QString message = tr("The current branch has no tracked branch.");
        emit statusMessage(tr("Git: Update failed: %1").arg(message));
        showError(message);
        return;
    }
    QString remote = upstream.section(QLatin1Char('/'), 0, 0);
    if (remote.isEmpty()) {
        remote = QStringLiteral("origin");
    }
    runCredentialedMutation({QStringLiteral("pull"), QStringLiteral("--no-edit")}, remote);
}

void GitBranchesPopup::pushCurrent()
{
    if (m_currentBranch.isEmpty()) {
        return;
    }
    closePopup();
    GitPushDialog dialog(m_service, m_currentBranch, {}, dialogParent());
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (dialog.createsUpstream()) {
        runCredentialedMutation(
            {QStringLiteral("push"), QStringLiteral("-u"), QStringLiteral("origin"), m_currentBranch},
            QStringLiteral("origin"));
    } else {
        QString remote = currentUpstream().section(QLatin1Char('/'), 0, 0);
        if (remote.isEmpty()) {
            remote = QStringLiteral("origin");
        }
        runCredentialedMutation({QStringLiteral("push")}, remote);
    }
}

void GitBranchesPopup::fetchAll()
{
    runCredentialedMutation({QStringLiteral("fetch"), QStringLiteral("--all"), QStringLiteral("--prune")}, {});
}

QString GitBranchesPopup::currentUpstream() const
{
    for (const GitBranchRef& ref : m_refs) {
        if (!ref.remote && !ref.tag && ref.name == m_currentBranch) {
            return ref.upstream;
        }
    }
    return QString();
}

const GitBranchRef* GitBranchesPopup::findRef(const QString& key) const
{
    for (const GitBranchRef& ref : m_refs) {
        if (refKey(ref) == key) {
            return &ref;
        }
    }
    return nullptr;
}

QWidget* GitBranchesPopup::dialogParent() const { return m_anchor ? m_anchor->window() : nullptr; }

void GitBranchesPopup::closePopup() { hide(); }

void GitBranchesPopup::openPickPage(Mode mode)
{
    m_mode = mode;
    {
        const QSignalBlocker blocker(m_search);
        m_search->clear();
    }
    rebuild();
    updateHeader();
}

void GitBranchesPopup::openActionPage(const GitBranchRef& ref)
{
    m_selectedRef = ref;
    m_mode = Mode::Actions;
    {
        const QSignalBlocker blocker(m_search);
        m_search->clear();
    }
    rebuild();
    updateHeader();
}

} // namespace loom
