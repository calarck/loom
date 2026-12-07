// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/FindReplaceBar.h"

#include "editor/CodeEditor.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

namespace loom {

FindReplaceBar::FindReplaceBar(CodeEditor* editor) : QFrame(editor), m_editor(editor)
{
    setObjectName(QStringLiteral("FindBar"));
    setFrameShape(QFrame::NoFrame);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 6, 8, 6);
    root->setSpacing(4);

    auto* findRow = new QHBoxLayout;
    findRow->setContentsMargins(0, 0, 0, 0);
    findRow->setSpacing(4);

    m_findEdit = new QLineEdit(this);
    m_findEdit->setObjectName(QStringLiteral("FindField"));
    m_findEdit->setPlaceholderText(tr("Find"));
    m_findEdit->setClearButtonEnabled(true);
    findRow->addWidget(m_findEdit, 1);

    m_caseButton = new QToolButton(this);
    m_caseButton->setText(tr("Aa"));
    m_caseButton->setToolTip(tr("Match case"));
    m_caseButton->setCheckable(true);
    findRow->addWidget(m_caseButton);

    m_wordButton = new QToolButton(this);
    m_wordButton->setText(tr("W"));
    m_wordButton->setToolTip(tr("Whole word"));
    m_wordButton->setCheckable(true);
    findRow->addWidget(m_wordButton);

    auto* previousButton = new QToolButton(this);
    previousButton->setText(QStringLiteral("\u2191"));
    previousButton->setToolTip(tr("Previous match"));
    findRow->addWidget(previousButton);

    auto* nextButton = new QToolButton(this);
    nextButton->setText(QStringLiteral("\u2193"));
    nextButton->setToolTip(tr("Next match"));
    findRow->addWidget(nextButton);

    auto* closeButton = new QToolButton(this);
    closeButton->setText(QStringLiteral("\u00d7"));
    closeButton->setToolTip(tr("Close"));
    findRow->addWidget(closeButton);

    m_resultLabel = new QLabel(this);
    m_resultLabel->setObjectName(QStringLiteral("FindResult"));
    findRow->addWidget(m_resultLabel);

    root->addLayout(findRow);

    m_replaceRow = new QWidget(this);
    auto* replaceLayout = new QHBoxLayout(m_replaceRow);
    replaceLayout->setContentsMargins(0, 0, 0, 0);
    replaceLayout->setSpacing(4);

    m_replaceEdit = new QLineEdit(m_replaceRow);
    m_replaceEdit->setObjectName(QStringLiteral("ReplaceField"));
    m_replaceEdit->setPlaceholderText(tr("Replace"));
    replaceLayout->addWidget(m_replaceEdit, 1);

    auto* replaceButton = new QToolButton(m_replaceRow);
    replaceButton->setText(tr("Replace"));
    replaceLayout->addWidget(replaceButton);

    auto* replaceAllButton = new QToolButton(m_replaceRow);
    replaceAllButton->setText(tr("Replace All"));
    replaceLayout->addWidget(replaceAllButton);

    root->addWidget(m_replaceRow);

    m_findEdit->installEventFilter(this);
    m_replaceEdit->installEventFilter(this);

    connect(previousButton, &QToolButton::clicked, this, [this] { findNext(true); });
    connect(nextButton, &QToolButton::clicked, this, [this] { findNext(false); });
    connect(closeButton, &QToolButton::clicked, this, &FindReplaceBar::hideBar);
    connect(replaceButton, &QToolButton::clicked, this, &FindReplaceBar::replaceCurrent);
    connect(replaceAllButton, &QToolButton::clicked, this, &FindReplaceBar::replaceAll);

    m_replaceRow->hide();
    hide();
}

void FindReplaceBar::showFind()
{
    m_replaceRow->hide();
    show();
    raise();
    m_findEdit->setFocus();
    m_findEdit->selectAll();
}

void FindReplaceBar::showReplace()
{
    m_replaceRow->show();
    show();
    raise();
    m_findEdit->setFocus();
    m_findEdit->selectAll();
}

void FindReplaceBar::hideBar()
{
    hide();
    if (m_editor) {
        m_editor->setFocus();
    }
}

bool FindReplaceBar::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            hideBar();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
            if (watched == m_findEdit) {
                findNext(keyEvent->modifiers() & Qt::ShiftModifier);
            } else if (watched == m_replaceEdit) {
                replaceCurrent();
            }
            return true;
        }
    }

    return QFrame::eventFilter(watched, event);
}

void FindReplaceBar::findNext(bool backward)
{
    const QString text = m_findEdit->text();
    if (text.isEmpty()) {
        return;
    }

    if (findInEditor(text, backward, true)) {
        m_resultLabel->clear();
    } else {
        m_resultLabel->setText(tr("Not found"));
    }
}

void FindReplaceBar::replaceCurrent()
{
    const QString find = m_findEdit->text();
    QTextCursor cursor = m_editor->textCursor();

    if (cursor.hasSelection() && !find.isEmpty()) {
        const QString selected = cursor.selectedText();
        const bool matches =
            m_caseButton->isChecked() ? selected == find : selected.compare(find, Qt::CaseInsensitive) == 0;
        if (matches) {
            cursor.insertText(m_replaceEdit->text());
        }
    }

    findNext(false);
}

void FindReplaceBar::replaceAll()
{
    const QString find = m_findEdit->text();
    if (find.isEmpty()) {
        return;
    }

    QTextDocument* document = m_editor->document();
    QTextCursor cursor(document);
    cursor.beginEditBlock();

    int count = 0;
    QTextCursor found = document->find(find, cursor, findFlags(false));
    while (!found.isNull()) {
        found.insertText(m_replaceEdit->text());
        cursor = found;
        found = document->find(find, cursor, findFlags(false));
        ++count;
    }

    cursor.endEditBlock();
    m_resultLabel->setText(tr("Replaced %1").arg(count));
}

QTextDocument::FindFlags FindReplaceBar::findFlags(bool backward) const
{
    QTextDocument::FindFlags flags;
    if (m_caseButton->isChecked()) {
        flags |= QTextDocument::FindCaseSensitively;
    }
    if (m_wordButton->isChecked()) {
        flags |= QTextDocument::FindWholeWords;
    }
    if (backward) {
        flags |= QTextDocument::FindBackward;
    }
    return flags;
}

bool FindReplaceBar::findInEditor(const QString& text, bool backward, bool wrap)
{
    const QTextDocument::FindFlags flags = findFlags(backward);
    const QTextCursor original = m_editor->textCursor();

    if (m_editor->find(text, flags)) {
        return true;
    }

    if (!wrap) {
        return false;
    }

    QTextCursor edge = original;
    edge.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
    m_editor->setTextCursor(edge);
    if (m_editor->find(text, flags)) {
        return true;
    }

    m_editor->setTextCursor(original);
    return false;
}

} // namespace loom
