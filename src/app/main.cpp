// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "workbench/MainWindow.h"
#include "workbench/Theme.h"

#include "editor/SyntaxLanguage.h"
#include "editor/TreeSitterHighlighter.h"
#include "mcp/McpServer.h"
#include "mcp/McpStdioBridge.h"
#include "settings/Settings.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QHash>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>
#include <QTranslator>

#include <cstring>

int main(int argc, char* argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--mcp-stdio") == 0) {
            QCoreApplication app(argc, argv);
            QCoreApplication::setApplicationName(QStringLiteral("Loom"));
            QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

            QString project = QDir::currentPath();
            const QStringList arguments = app.arguments();
            for (int j = 0; j + 1 < arguments.size(); ++j) {
                if (arguments.at(j) == QStringLiteral("--project")) {
                    project = arguments.at(j + 1);
                }
            }

            loom::McpStdioBridge bridge;
            QString bridgeError;
            if (bridge.connectToRunningInstance(&bridgeError)) {
                QObject::connect(&bridge, &loom::McpStdioBridge::finished, &app, &QCoreApplication::quit);
                bridge.start();
                return app.exec();
            }

            loom::McpServer server;
            server.setWorkspaceRoot(project);
            server.serveStdio();
            return app.exec();
        }
    }

    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Loom"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));
    QCoreApplication::setOrganizationName(QStringLiteral("Loom IDE contributors"));

    if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
        QApplication::setStyle(fusion);
    }

    loom::SettingsService::instance().load();

    loom::Theme::apply(app, loom::SettingsService::instance().settings().theme == QStringLiteral("light")
                                ? loom::Theme::Variant::Light
                                : loom::Theme::Variant::Dark);

    QTranslator translator;
    if (loom::SettingsService::instance().settings().language == QStringLiteral("zh_CN") &&
        translator.load(QStringLiteral(":/i18n/loom_zh_CN.qm"))) {
        app.installTranslator(&translator);
    }

    if (app.arguments().contains(QStringLiteral("--translation-smoke"))) {
        QTranslator probe;
        if (!probe.load(QStringLiteral(":/i18n/loom_zh_CN.qm"))) {
            return 1;
        }
        QCoreApplication::installTranslator(&probe);
        return QCoreApplication::translate("loom::MainWindow", "File") == QStringLiteral("文件") ? 0 : 1;
    }

    if (app.arguments().contains(QStringLiteral("--syntax-smoke"))) {
        bool ok = true;
        const QHash<QString, QString> samples{
            {QStringLiteral("cpp"),
             QStringLiteral("#include <vector>\nclass Foo {\npublic:\n    int value = 42;\n};\n")},
            {QStringLiteral("python"),
             QStringLiteral("def greet(name: str) -> str:\n    # comment\n    return f\"hello {name}\"\n")},
            {QStringLiteral("javascript"),
             QStringLiteral("export function add(a, b) {\n  // comment\n  return a + b;\n}\n")},
        };
        for (auto it = samples.cbegin(); it != samples.cend(); ++it) {
            loom::SyntaxLanguage* language = loom::SyntaxRegistry::instance().languageById(it.key());
            const auto spans = language ? loom::TreeSitterHighlighter::computeSpans(language, it.value())
                                        : QVector<QVector<loom::SyntaxSpan>>{};
            int count = 0;
            for (const auto& line : spans) {
                count += line.size();
            }
            if (!language || count == 0) {
                qWarning() << "Syntax smoke failed for" << it.key() << "spans:" << count;
                ok = false;
            }
        }
        return ok ? 0 : 1;
    }

    loom::MainWindow window;
    window.show();

    const QStringList arguments = app.arguments();
    for (int i = 1; i < arguments.size(); ++i) {
        if (!arguments.at(i).startsWith(QLatin1Char('-'))) {
            window.openPath(arguments.at(i));
            break;
        }
    }

    if (app.arguments().contains(QStringLiteral("--smoke-test"))) {
        QTimer::singleShot(250, &app, &QCoreApplication::quit);
    }

    return app.exec();
}
