// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/CodeEditor.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QTextCursor>

#include <algorithm>
#include <vector>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

    loom::CodeEditor editor;
    editor.resize(1200, 800);
    editor.show();

    QString text;
    text.reserve(300000);
    for (int i = 0; i < 10000; ++i) {
        text.append(QStringLiteral("int value%1 = %1;\n").arg(i));
    }

    QElapsedTimer timer;
    timer.start();
    editor.setPlainText(text);
    QApplication::processEvents();
    const double openMs = double(timer.nsecsElapsed()) / 1'000'000.0;

    editor.moveCursor(QTextCursor::End);
    std::vector<double> samples;
    samples.reserve(200);
    for (int i = 0; i < 200; ++i) {
        timer.restart();
        editor.insertPlainText(QStringLiteral("x"));
        QApplication::processEvents();
        samples.push_back(double(timer.nsecsElapsed()) / 1'000'000.0);
    }

    std::sort(samples.begin(), samples.end());
    const double median = samples[samples.size() / 2];
    const double p95 = samples[size_t(double(samples.size()) * 0.95)];
    const double maximum = samples.back();

    QString largeText;
    largeText.reserve(20 * 1024 * 1024);
    while (largeText.size() < 20 * 1024 * 1024) {
        largeText.append(QStringLiteral("int value = 42; // large file benchmark\n"));
    }

    loom::CodeEditor largeEditor;
    largeEditor.setLargeFileMode(true);
    largeEditor.resize(1200, 800);
    timer.restart();
    largeEditor.setPlainText(largeText);
    QApplication::processEvents();
    const double largeOpenMs = double(timer.nsecsElapsed()) / 1'000'000.0;

    qInfo().noquote() << QStringLiteral("{\"open10kLinesMs\": %1, \"keyMedianMs\": %2, \"keyP95Ms\": %3, "
                                        "\"keyMaxMs\": %4, \"largeOpenMs\": %5, \"largeSizeMb\": %6}")
                             .arg(openMs, 0, 'f', 2)
                             .arg(median, 0, 'f', 2)
                             .arg(p95, 0, 'f', 2)
                             .arg(maximum, 0, 'f', 2)
                             .arg(largeOpenMs, 0, 'f', 2)
                             .arg(largeText.size() / (1024.0 * 1024.0), 0, 'f', 1);

    if (app.arguments().contains(QStringLiteral("--check"))) {
        const bool ok = openMs < 500.0 && p95 < 8.0;
        if (!ok) {
            qWarning() << "Editor performance gate failed";
        }
        return ok ? 0 : 1;
    }

    return 0;
}
