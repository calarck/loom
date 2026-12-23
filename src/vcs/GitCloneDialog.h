// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QDialog>
#include <QString>

class QLabel;
class QLineEdit;
class QPushButton;

namespace loom {

/// Collects the repository URL and destination directory for `git clone`.
/// The clone is placed in `<directory>/<project name>`; an existing project
/// directory is reported instead of being overwritten.
class GitCloneDialog : public QDialog
{
    Q_OBJECT

public:
    explicit GitCloneDialog(const QString& defaultDirectory, QWidget* parent = nullptr);

    QString repositoryUrl() const;
    QString directory() const;
    QString targetPath() const;
    bool targetExists() const;

    void accept() override;

private:
    void browseDirectory();
    void updateState();
    void setStatus(const QString& message, bool error);

    QLineEdit* m_urlEdit = nullptr;
    QLineEdit* m_directoryEdit = nullptr;
    QLabel* m_targetLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPushButton* m_cloneButton = nullptr;
};

} // namespace loom
