// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#pragma once

#include <QObject>
#include <QProcessEnvironment>
#include <QStringList>

namespace loom {

class IPty : public QObject
{
    Q_OBJECT

public:
    explicit IPty(QObject* parent = nullptr) : QObject(parent) {}
    ~IPty() override = default;

    virtual bool start(const QString& program, const QStringList& arguments, const QString& workingDirectory,
                       const QProcessEnvironment& environment, int rows, int cols, QString* errorMessage) = 0;
    virtual void write(const QByteArray& data) = 0;
    virtual void resize(int rows, int cols) = 0;
    virtual void stop() = 0;

    /// True while a job started from the shell (not the shell itself) owns
    /// the terminal, for example a running dev server.
    virtual bool hasForegroundProcess() const = 0;

signals:
    void dataReceived(const QByteArray& data);
    void exited(int exitCode);
};

IPty* createPty(QObject* parent = nullptr);

} // namespace loom
