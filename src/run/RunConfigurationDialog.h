// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QDialog>
#include <QString>

class QComboBox;
class QLineEdit;

namespace loom {

/// Per-project launcher settings for the languages Loom can run: Python
/// interpreter (including virtual environments), Node.js runtime, Java JDK,
/// and the Maven executable plus main class used by Spring Boot projects.
class RunConfigurationDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RunConfigurationDialog(const QString& projectRoot, QWidget* parent = nullptr);

    void accept() override;

private:
    QWidget* buildPythonPage();
    QWidget* buildNodePage();
    QWidget* buildJavaPage();
    QWidget* buildSpringBootPage();
    void choosePythonInterpreter();
    void chooseJdk();
    void chooseMaven();
    void detectMainClass();

    QString m_projectRoot;
    QLineEdit* m_python = nullptr;
    QComboBox* m_node = nullptr;
    QComboBox* m_packageManager = nullptr;
    QLineEdit* m_jdk = nullptr;
    QLineEdit* m_maven = nullptr;
    QLineEdit* m_mainClass = nullptr;
};

} // namespace loom
