// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "core/EditorTypes.h"
#include "workbench/Theme.h"

#include <QHash>
#include <QMainWindow>
#include <QString>

class QAction;
class QCloseEvent;
class QFileSystemModel;
class QLabel;
class QTabWidget;
class QTreeView;
class QTreeWidget;

namespace loom {

class CodeEditor;
class EditorArea;
class LspManager;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
    void openPath(const QString& path);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void createActions();
    void createMenus();
    void createCentralArea();
    void createStatusBar();

    CodeEditor* currentEditor() const;
    void newFile();
    void openFile();
    void openFolder();
    bool saveFile();
    bool saveFileAs();
    bool maybeSave();
    void findText();
    void toggleTheme();
    void showAbout();
    void triggerCompletion();
    void triggerDefinition();
    void onDiagnosticsReady(const QString& path, const QVector<Diagnostic>& diagnostics);
    void onCompletionReady(const QString& path, const QVector<CompletionItem>& items);
    void onDefinitionReady(const QString& path, int line, int character);
    void rebuildProblems();
    void openLocation(const QString& path, int line, int character);

    void updateWindowTitle();
    void updateStatusBar();
    QString languageForPath(const QString& path) const;

    EditorArea* m_editorArea = nullptr;
    LspManager* m_lspManager = nullptr;
    QTabWidget* m_toolWindowTabs = nullptr;
    QTreeView* m_projectTree = nullptr;
    QFileSystemModel* m_projectModel = nullptr;
    QTreeWidget* m_problemsTree = nullptr;
    QHash<QString, QVector<Diagnostic>> m_diagnostics;

    QLabel* m_positionLabel = nullptr;
    QLabel* m_encodingLabel = nullptr;
    QLabel* m_lineEndingLabel = nullptr;
    QLabel* m_languageLabel = nullptr;
    QLabel* m_lspLabel = nullptr;
    QLabel* m_agentLabel = nullptr;

    QAction* m_newAction = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_openFolderAction = nullptr;
    QAction* m_saveAction = nullptr;
    QAction* m_undoAction = nullptr;
    QAction* m_redoAction = nullptr;
    QAction* m_findAction = nullptr;
    QAction* m_toggleThemeAction = nullptr;
    QAction* m_completionAction = nullptr;
    QAction* m_definitionAction = nullptr;

    QString m_projectRoot;
    Theme::Variant m_themeVariant = Theme::Variant::Dark;
};

} // namespace loom
