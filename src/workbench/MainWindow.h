// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include "workbench/Theme.h"

#include <QMainWindow>
#include <QString>

class QAction;
class QCloseEvent;
class QFileSystemModel;
class QLabel;
class QTabWidget;
class QTreeView;

namespace loom {

class CodeEditor;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void createActions();
    void createMenus();
    void createCentralArea();
    void createStatusBar();

    void newFile();
    void openFile();
    void openFolder();
    bool saveFile();
    bool saveFileAs();
    bool saveTo(const QString& path);
    bool loadFile(const QString& path);
    bool maybeSave();
    void findText();
    void toggleTheme();
    void showAbout();

    void updateWindowTitle();
    void updateStatusBar();
    QString languageForPath(const QString& path) const;

    CodeEditor* m_editor = nullptr;
    QTabWidget* m_editorTabs = nullptr;
    QTabWidget* m_toolWindowTabs = nullptr;
    QTreeView* m_projectTree = nullptr;
    QFileSystemModel* m_projectModel = nullptr;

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

    QString m_currentPath;
    QString m_projectRoot;
    QString m_lineEnding = QStringLiteral("LF");
    Theme::Variant m_themeVariant = Theme::Variant::Dark;
};

} // namespace loom
