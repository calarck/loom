// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QFrame>
#include <QTextDocument>

class QLabel;
class QLineEdit;
class QToolButton;
class QWidget;

namespace loom {

class CodeEditor;

class FindReplaceBar : public QFrame
{
    Q_OBJECT

public:
    explicit FindReplaceBar(CodeEditor* editor);

    void showFind();
    void showReplace();
    void hideBar();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void findNext(bool backward);
    void replaceCurrent();
    void replaceAll();
    QTextDocument::FindFlags findFlags(bool backward) const;
    bool findInEditor(const QString& text, bool backward, bool wrap);

    CodeEditor* m_editor = nullptr;
    QLineEdit* m_findEdit = nullptr;
    QLineEdit* m_replaceEdit = nullptr;
    QWidget* m_replaceRow = nullptr;
    QToolButton* m_caseButton = nullptr;
    QToolButton* m_wordButton = nullptr;
    QLabel* m_resultLabel = nullptr;
};

} // namespace loom
