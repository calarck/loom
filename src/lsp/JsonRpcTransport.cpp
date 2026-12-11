// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "lsp/JsonRpcTransport.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>

namespace {

constexpr int kMaxMessageBytes = 64 * 1024 * 1024;

} // namespace

namespace loom {

JsonRpcTransport::JsonRpcTransport(QObject* parent) : QObject(parent), m_process(new QProcess(this))
{
    m_process->setProcessChannelMode(QProcess::SeparateChannels);

    connect(m_process, &QProcess::started, this, &JsonRpcTransport::started);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &JsonRpcTransport::readStandardOutput);
    connect(m_process, &QProcess::readyReadStandardError, this, &JsonRpcTransport::readStandardError);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            emit errorOccurred(tr("Failed to start language server: %1").arg(m_process->errorString()));
        }
    });
    connect(m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus) {
        emit finished();
        if (exitCode != 0) {
            emit errorOccurred(tr("Language server exited with code %1").arg(exitCode));
        }
    });
}

JsonRpcTransport::~JsonRpcTransport()
{
    if (m_process->state() != QProcess::NotRunning) {
        m_process->kill();
        m_process->waitForFinished(500);
    }
}

void JsonRpcTransport::setFraming(Framing framing) { m_framing = framing; }

void JsonRpcTransport::setExtraSearchPaths(const QStringList& directories) { m_extraSearchPaths = directories; }

bool JsonRpcTransport::start(const QString& program, const QStringList& arguments, const QString& workingDirectory,
                             QString* errorMessage)
{
    if (program.isEmpty()) {
        if (errorMessage) {
            *errorMessage = tr("Empty language server command");
        }
        return false;
    }

    if (m_process->state() != QProcess::NotRunning) {
        if (errorMessage) {
            *errorMessage = tr("Language server is already running");
        }
        return false;
    }

    if (!m_extraSearchPaths.isEmpty()) {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        QStringList pathEntries =
            environment.value(QStringLiteral("PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts);
        for (auto it = m_extraSearchPaths.crbegin(); it != m_extraSearchPaths.crend(); ++it) {
            pathEntries.prepend(*it);
        }
        environment.insert(QStringLiteral("PATH"), pathEntries.join(QDir::listSeparator()));
        m_process->setProcessEnvironment(environment);
    }

    if (!workingDirectory.isEmpty()) {
        m_process->setWorkingDirectory(workingDirectory);
    }

    m_process->start(program, arguments);
    return true;
}

void JsonRpcTransport::stop()
{
    if (m_process->state() == QProcess::NotRunning) {
        return;
    }

    m_process->closeWriteChannel();
    m_process->terminate();

    QProcess* process = m_process;
    QTimer::singleShot(500, process, [process] {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
        }
    });
}

bool JsonRpcTransport::isRunning() const { return m_process->state() == QProcess::Running; }

qint64 JsonRpcTransport::processId() const { return m_process->processId(); }

void JsonRpcTransport::send(const QJsonObject& message)
{
    if (m_process->state() != QProcess::Running) {
        emit errorOccurred(tr("Cannot send to a language server that is not running"));
        return;
    }

    const QByteArray payload = QJsonDocument(message).toJson(QJsonDocument::Compact);
    QByteArray frame;
    if (m_framing == Framing::NewlineDelimited) {
        frame = payload;
        frame.append('\n');
    } else {
        frame.reserve(payload.size() + 32);
        frame.append("Content-Length: ");
        frame.append(QByteArray::number(payload.size()));
        frame.append("\r\n\r\n");
        frame.append(payload);
    }

    m_process->write(frame);
}

void JsonRpcTransport::readStandardOutput()
{
    m_buffer.append(m_process->readAllStandardOutput());
    parseBuffer();
}

void JsonRpcTransport::readStandardError()
{
    const QString text = QString::fromUtf8(m_process->readAllStandardError()).trimmed();
    if (!text.isEmpty()) {
        emit errorOccurred(text);
    }
}

void JsonRpcTransport::parseBuffer()
{
    if (m_framing == Framing::NewlineDelimited) {
        while (true) {
            const int newline = m_buffer.indexOf('\n');
            if (newline < 0) {
                if (m_buffer.size() > kMaxMessageBytes) {
                    m_buffer.clear();
                    emit errorOccurred(tr("Language server sent an oversized message"));
                }
                return;
            }

            const QByteArray line = m_buffer.left(newline).trimmed();
            m_buffer.remove(0, newline + 1);
            if (line.isEmpty()) {
                continue;
            }

            QJsonParseError error;
            const QJsonDocument document = QJsonDocument::fromJson(line, &error);
            if (error.error != QJsonParseError::NoError) {
                emit errorOccurred(tr("Invalid JSON from language server: %1").arg(error.errorString()));
                continue;
            }
            if (document.isObject()) {
                emit messageReceived(document.object());
            }
        }
    }

    while (true) {
        const int headerEnd = m_buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            if (m_buffer.size() > kMaxMessageBytes) {
                m_buffer.clear();
                emit errorOccurred(tr("Language server sent an oversized header"));
            }
            return;
        }

        int contentLength = -1;
        const QByteArray header = m_buffer.left(headerEnd);
        for (const QByteArray& rawLine : header.split('\n')) {
            const QByteArray line = rawLine.trimmed();
            const int separator = line.indexOf(':');
            if (separator < 0) {
                continue;
            }
            const QByteArray name = line.left(separator).trimmed().toLower();
            if (name == "content-length") {
                bool ok = false;
                contentLength = line.mid(separator + 1).trimmed().toInt(&ok);
                if (!ok) {
                    contentLength = -1;
                }
            }
        }

        if (contentLength < 0) {
            m_buffer.remove(0, headerEnd + 4);
            continue;
        }
        if (contentLength > kMaxMessageBytes) {
            m_buffer.clear();
            emit errorOccurred(tr("Language server sent an oversized message"));
            return;
        }
        if (m_buffer.size() < headerEnd + 4 + contentLength) {
            return;
        }

        const QByteArray payload = m_buffer.mid(headerEnd + 4, contentLength);
        m_buffer.remove(0, headerEnd + 4 + contentLength);

        QJsonParseError error;
        const QJsonDocument document = QJsonDocument::fromJson(payload, &error);
        if (error.error != QJsonParseError::NoError) {
            emit errorOccurred(tr("Invalid JSON from language server: %1").arg(error.errorString()));
            continue;
        }
        if (document.isObject()) {
            emit messageReceived(document.object());
        }
    }
}

} // namespace loom
