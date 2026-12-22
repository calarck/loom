// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/EditorTypes.h"

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>
#include <QTabWidget>

class QFileSystemWatcher;
class QTimer;
class QDragEnterEvent;
class QDropEvent;

namespace loom {

class CodeEditor;
class WelcomeWidget;

struct OpenDocument
{
    CodeEditor* editor = nullptr;
    QString path;
    QString title;
    QString lineEnding = QStringLiteral("LF");
    QByteArray diskHash;
    bool largeFile = false;
    QString encoding = QStringLiteral("UTF-8");
    bool bom = false;
    qint64 diskModified = 0;
    QTimer* changeTimer = nullptr;
    QString gitBaseText;
    bool gitBaseKnown = false;
};

class EditorArea : public QTabWidget
{
    Q_OBJECT

public:
    explicit EditorArea(QWidget* parent = nullptr);
    ~EditorArea() override;

    CodeEditor* currentEditor() const;
    QString currentPath() const;
    QString currentLineEnding() const;
    QStringList openPaths() const;
    bool activatePath(const QString& path);
    bool currentIsLargeFile() const;
    QString currentEncoding() const;
    void setCurrentEncoding(const QString& encoding, bool bom);
    void setLargeFileLimitsForTests(qint64 largeThreshold, qint64 maxFileSize);

    CodeEditor* newDocument();
    CodeEditor* openFile(const QString& path, QString* errorMessage = nullptr);

    /// Add or activate a non-editor tab, such as a diff viewer. Reusing the
    /// same page updates its title instead of opening a second tab.
    int openWidgetTab(QWidget* page, const QString& title);

    bool saveCurrent();
    bool saveCurrentAs();
    bool saveDocumentTo(CodeEditor* editor, const QString& path);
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

public slots:
    void closeTab(int index);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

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
    CodeEditor* createEditor(const QString& text, const QString& path, const QString& lineEnding, const QString& title,
                             bool largeFile = false);
    OpenDocument* documentFor(CodeEditor* editor);
    const OpenDocument* documentFor(CodeEditor* editor) const;
    void connectEditor(CodeEditor* editor);
    void updateTabTitle(CodeEditor* editor);
    bool maybeSave(CodeEditor* editor);
    bool saveDocument(CodeEditor* editor);
    void onFileChanged(const QString& path);
    void processPendingWatches();
    void handleExternalChange(const QString& path, const QByteArray& data);
    void reloadDocument(OpenDocument& document, const QByteArray& data);
    void updateGitGutter(OpenDocument& document);
    static QByteArray readFileBytes(const QString& path, QString* errorMessage);
    static QByteArray hashBytes(const QByteArray& data);

    QHash<CodeEditor*, OpenDocument> m_documents;
    WelcomeWidget* m_welcome = nullptr;
    QFileSystemWatcher* m_watcher = nullptr;
    QTimer* m_watchTimer = nullptr;
    QSet<QString> m_pendingWatchedPaths;
    int m_untitledCounter = 0;
    qint64 m_largeFileThreshold = 20LL * 1024 * 1024;
    qint64 m_maxFileSize = 200LL * 1024 * 1024;
};

} // namespace loom
