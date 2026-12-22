// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/EditorTypes.h"
#include "editor/EditorArea.h"

#include <QSplitter>
#include <QVector>

namespace loom {

class EditorAreaContainer : public QSplitter
{
    Q_OBJECT

public:
    explicit EditorAreaContainer(QWidget* parent = nullptr);

    EditorArea* activeArea() const;
    int areaCount() const;
    void split(Qt::Orientation orientation);
    void closeActiveSplit();

    CodeEditor* currentEditor() const;
    QString currentPath() const;
    QString currentLineEnding() const;
    bool currentIsLargeFile() const;
    QString currentEncoding() const;
    void setCurrentEncoding(const QString& encoding, bool bom);
    QString currentTabText() const;

    CodeEditor* newDocument();
    CodeEditor* openFile(const QString& path, QString* errorMessage = nullptr);
    int openWidgetTab(QWidget* page, const QString& title);
    bool saveCurrent();
    bool saveCurrentAs();
    bool maybeSaveAll();
    bool closeAll();

    void refreshSyntaxThemes();
    void applyDiagnostics(const QString& path, const QVector<Diagnostic>& diagnostics);
    bool applyWorkspaceEdit(const WorkspaceEdit& edit);
    void applyEditorSettings(const QString& fontFamily, int fontSize, int tabSize);
    void refreshLanguageModes();
    void showWelcome(const QStringList& recentProjects);
    void applyGitGutterBase(const QString& path, bool inRepository, bool existsInHead, const QByteArray& data);
    void refreshGitGutters();
    QStringList openPaths() const;
    bool activatePath(const QString& path);

signals:
    void currentDocumentChanged();
    void documentModified(CodeEditor* editor, bool modified);
    void documentOpened(const QString& path, const QString& text);
    void documentChanged(const QString& path, const QString& text);
    void documentSaved(const QString& path, const QString& text);
    void documentClosed(const QString& path);
    void gitGutterRequested(const QString& path);
    void breakpointToggled(const QString& path, int line, bool enabled);
    void runFileRequested(const QString& path);
    void debugFileRequested(const QString& path);
    void definitionRequested(const QString& path);
    void referencesRequested(const QString& path);
    void addSelectionToContextRequested(const QString& path, const QString& text, int startLine, int endLine);
    void welcomeOpenProjectRequested(const QString& path);
    void welcomeRemoveRecentProjectRequested(const QString& path);
    void welcomeOpenFolderRequested();
    void welcomeNewFileRequested();
    void statusMessage(const QString& message);

private:
    EditorArea* createArea();
    void setActiveArea(EditorArea* area);
    void connectArea(EditorArea* area);

    QVector<EditorArea*> m_areas;
    EditorArea* m_activeArea = nullptr;
};

} // namespace loom
