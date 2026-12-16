// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentChatView.h"

#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSizePolicy>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace loom {

namespace {

// Streaming agents emit many small chunks. Laying out the whole message for
// every chunk is quadratic in the response length, so text updates are
// coalesced to this interval.
constexpr int kStreamFlushIntervalMs = 50;

QString escapedWithLineBreaks(const QString& text)
{
    const QString escaped = text.toHtmlEscaped();
    QString html;
    html.reserve(escaped.size());
    for (int i = 0; i < escaped.size(); ++i) {
        const QChar character = escaped.at(i);
        if (character == QLatin1Char('\n')) {
            html += QStringLiteral("<br>");
            continue;
        }
        if (character == QLatin1Char('\t')) {
            html += QStringLiteral("&#160;&#160;&#160;&#160;");
            continue;
        }
        if (character == QLatin1Char(' ')) {
            const bool atLineStart = i == 0 || escaped.at(i - 1) == QLatin1Char('\n');
            const bool adjacentSpace = (i > 0 && escaped.at(i - 1) == QLatin1Char(' ')) ||
                                       (i + 1 < escaped.size() && escaped.at(i + 1) == QLatin1Char(' '));
            if (atLineStart || adjacentSpace) {
                // Keep indentation and alignment; plain HTML collapses spaces.
                html += QStringLiteral("&#160;");
                continue;
            }
        }
        html += character;
    }
    return html;
}

QString fileHref(const QString& path, int line, int column)
{
    QUrl url;
    url.setScheme(QStringLiteral("loom-file"));
    url.setPath(path);
    if (line > 0) {
        url.setFragment(column > 0 ? QStringLiteral("L%1C%2").arg(line).arg(column) : QStringLiteral("L%1").arg(line));
    }
    return url.toString(QUrl::FullyEncoded);
}

QString resolveReference(const QString& rawPath, const QString& projectRoot)
{
    QString path = rawPath;
    if (path.startsWith(QStringLiteral("file://"))) {
        path = QUrl(path).toLocalFile();
    }

    const QFileInfo info(path);
    if (info.isAbsolute()) {
        return info.isFile() ? info.canonicalFilePath() : QString();
    }
    if (projectRoot.isEmpty()) {
        return {};
    }
    const QFileInfo candidate(QDir(projectRoot).filePath(path));
    return candidate.isFile() ? candidate.canonicalFilePath() : QString();
}

const QRegularExpression& referencePattern()
{
    static const QRegularExpression pattern = [] {
        const QStringList extensions{
            QStringLiteral("tsx"),  QStringLiteral("ts"),   QStringLiteral("jsx"),    QStringLiteral("js"),
            QStringLiteral("mjs"),  QStringLiteral("cjs"),  QStringLiteral("vue"),    QStringLiteral("py"),
            QStringLiteral("pyi"),  QStringLiteral("cpp"),  QStringLiteral("cc"),     QStringLiteral("cxx"),
            QStringLiteral("hpp"),  QStringLiteral("hh"),   QStringLiteral("h"),      QStringLiteral("json"),
            QStringLiteral("md"),   QStringLiteral("css"),  QStringLiteral("scss"),   QStringLiteral("sass"),
            QStringLiteral("less"), QStringLiteral("html"), QStringLiteral("htm"),    QStringLiteral("toml"),
            QStringLiteral("yaml"), QStringLiteral("yml"),  QStringLiteral("sh"),     QStringLiteral("rs"),
            QStringLiteral("go"),   QStringLiteral("java"), QStringLiteral("kt"),     QStringLiteral("kts"),
            QStringLiteral("sql"),  QStringLiteral("xml"),  QStringLiteral("gradle"), QStringLiteral("ini"),
            QStringLiteral("conf"), QStringLiteral("txt"),
        };
        return QRegularExpression(
            QStringLiteral(
                R"((?<![\w./-])(?<path>(?:[A-Za-z]:)?(?:\.{1,2}/|/)?(?:[\w.@+~-]+/)*[\w.@+~-]+\.(?:%1))(?![A-Za-z0-9_])(?:(?::|\(|#L)(?<line>\d+)(?:(?::|,|C)(?<column>\d+))?\)?)?)")
                .arg(extensions.join(QLatin1Char('|'))));
    }();
    return pattern;
}

QString linkifyPlainText(const QString& text, const QString& projectRoot)
{
    const QRegularExpression& pattern = referencePattern();
    QString html;
    int last = 0;
    auto it = pattern.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        html += escapedWithLineBreaks(text.mid(last, match.capturedStart() - last));

        const QString resolved = resolveReference(match.captured(QStringLiteral("path")), projectRoot);
        if (resolved.isEmpty()) {
            html += escapedWithLineBreaks(match.captured(0));
        } else {
            html += QStringLiteral("<a href=\"%1\">%2</a>")
                        .arg(fileHref(resolved, match.captured(QStringLiteral("line")).toInt(),
                                      match.captured(QStringLiteral("column")).toInt())
                                 .toHtmlEscaped(),
                             match.captured(0).toHtmlEscaped());
        }
        last = match.capturedEnd();
    }
    html += escapedWithLineBreaks(text.mid(last));
    return html;
}

QString markdownTargetPath(QString target, int* line, int* column)
{
    if (target.startsWith(QLatin1Char('<')) && target.endsWith(QLatin1Char('>'))) {
        target = target.mid(1, target.size() - 2);
    }

    const QRegularExpression hash(QStringLiteral(R"(#L(\d+)(?:C(\d+))?$)"));
    QRegularExpressionMatch match = hash.match(target);
    if (match.hasMatch()) {
        *line = match.captured(1).toInt();
        *column = match.captured(2).toInt();
        target.truncate(match.capturedStart());
        return target;
    }

    const QRegularExpression colon(QStringLiteral(R"(:(\d+)(?::(\d+))?$)"));
    match = colon.match(target);
    if (match.hasMatch()) {
        *line = match.captured(1).toInt();
        *column = match.captured(2).toInt();
        target.truncate(match.capturedStart());
    }
    return target;
}

QString renderTextWithFileLinks(const QString& text, const QString& projectRoot)
{
    static const QRegularExpression markdownLink(QStringLiteral(R"(\[([^\]]+)\]\(([^)\s]+)\))"));

    QString html;
    int last = 0;
    auto it = markdownLink.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        html += linkifyPlainText(text.mid(last, match.capturedStart() - last), projectRoot);

        int line = 0;
        int column = 0;
        const QString path = markdownTargetPath(match.captured(2), &line, &column);
        const QString resolved = resolveReference(path, projectRoot);
        if (resolved.isEmpty()) {
            html += linkifyPlainText(match.captured(0), projectRoot);
        } else {
            html += QStringLiteral("<a href=\"%1\">%2</a>")
                        .arg(fileHref(resolved, line, column).toHtmlEscaped(), match.captured(1).toHtmlEscaped());
        }
        last = match.capturedEnd();
    }
    html += linkifyPlainText(text.mid(last), projectRoot);
    return html;
}

} // namespace

AgentChatView::AgentChatView(QWidget* parent) : QScrollArea(parent)
{
    setObjectName(QStringLiteral("AgentChatView"));
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setAutoFillBackground(false);

    m_content = new QWidget(this);
    m_content->setObjectName(QStringLiteral("AgentChatContent"));

    m_layout = new QVBoxLayout(m_content);
    m_layout->setContentsMargins(12, 10, 12, 10);
    m_layout->setSpacing(10);

    createEmptyState();

    setWidget(m_content);

    m_flushTimer = new QTimer(this);
    m_flushTimer->setSingleShot(true);
    m_flushTimer->setInterval(kStreamFlushIntervalMs);
    connect(m_flushTimer, &QTimer::timeout, this, &AgentChatView::flushStreamingText);

    connect(verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this](int value) { m_followOutput = value >= verticalScrollBar()->maximum() - 48; });
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int maximum) {
        if (m_followOutput) {
            verticalScrollBar()->setValue(maximum);
        }
    });
}

void AgentChatView::clear()
{
    if (m_flushTimer) {
        m_flushTimer->stop();
    }
    m_agentRow = nullptr;
    m_agentText = nullptr;
    m_agentBuffer.clear();
    m_agentPending = false;
    m_thoughtRow = nullptr;
    m_thoughtText = nullptr;
    m_thoughtBuffer.clear();
    m_thoughtPending = false;
    m_toolCalls.clear();

    while (QLayoutItem* item = m_layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            delete widget;
        }
        delete item;
    }

    createEmptyState();
    m_followOutput = true;
}

void AgentChatView::setEmptyText(const QString& text)
{
    if (m_emptyHint) {
        m_emptyHint->setText(text);
    }
}

void AgentChatView::createEmptyState()
{
    m_emptyState = new QWidget(m_content);
    m_emptyState->setObjectName(QStringLiteral("ChatEmpty"));
    auto* layout = new QVBoxLayout(m_emptyState);
    layout->setContentsMargins(12, 20, 12, 20);
    layout->setSpacing(6);
    layout->addStretch(1);

    auto* title = new QLabel(tr("New conversation"), m_emptyState);
    title->setObjectName(QStringLiteral("ChatEmptyTitle"));
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);

    auto* action = new QPushButton(tr("New Session"), m_emptyState);
    action->setObjectName(QStringLiteral("ChatEmptyAction"));
    action->setCursor(Qt::PointingHandCursor);
    layout->addWidget(action, 0, Qt::AlignHCenter);
    connect(action, &QPushButton::clicked, this, &AgentChatView::newSessionRequested);

    m_emptyHint = new QLabel(m_emptyState);
    m_emptyHint->setObjectName(QStringLiteral("ChatEmptyHint"));
    m_emptyHint->setWordWrap(true);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_emptyHint);

    layout->addStretch(1);
    m_layout->addWidget(m_emptyState, 1);
}

void AgentChatView::hideEmptyState()
{
    if (m_emptyState) {
        m_emptyState->hide();
    }
}

void AgentChatView::setProjectRoot(const QString& root) { m_projectRoot = root; }

QLabel* AgentChatView::createTextLabel(const QString& text, const QString& objectName, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(objectName);
    // Rows must hug their text; otherwise the layout hands the free vertical
    // space of the view to the only visible message until another row appears.
    label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse);
    label->setOpenExternalLinks(false);
    connect(label, &QLabel::linkActivated, this, &AgentChatView::openFileLink);
    return label;
}

void AgentChatView::openFileLink(const QString& href)
{
    const QUrl url(href);
    if (url.scheme() != QStringLiteral("loom-file")) {
        return;
    }
    static const QRegularExpression location(QStringLiteral(R"(^L(\d+)(?:C(\d+))?$)"));
    const QRegularExpressionMatch match = location.match(url.fragment());
    emit fileLinkActivated(url.path(), match.hasMatch() ? match.captured(1).toInt() : 0,
                           match.hasMatch() ? match.captured(2).toInt() : 0);
}

void AgentChatView::addUserMessage(const QString& text)
{
    hideEmptyState();

    auto* row = new QWidget(m_content);
    row->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(0);
    rowLayout->addStretch(1);

    auto* bubble = new QFrame(row);
    bubble->setObjectName(QStringLiteral("ChatUserBubble"));
    bubble->setMaximumWidth(560);
    auto* bubbleLayout = new QVBoxLayout(bubble);
    bubbleLayout->setContentsMargins(10, 8, 10, 8);
    bubbleLayout->setSpacing(0);
    bubbleLayout->addWidget(createTextLabel(text, QStringLiteral("ChatUserText"), bubble));
    rowLayout->addWidget(bubble);

    m_layout->insertWidget(m_layout->count() - 1, row);
    scrollToBottom();
}

void AgentChatView::addAgentMessage(const QString& text)
{
    QLabel* label = nullptr;
    QWidget* row = createAgentRow(&label);
    label->setTextFormat(Qt::RichText);
    label->setText(renderTextWithFileLinks(text, m_projectRoot));
    Q_UNUSED(row);
    scrollToBottomIfFollowing();
}

QWidget* AgentChatView::createAgentRow(QLabel** textLabelOut)
{
    hideEmptyState();

    auto* row = new QWidget(m_content);
    row->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* layout = new QVBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    auto* role = new QLabel(tr("Agent"), row);
    role->setObjectName(QStringLiteral("ChatRole"));
    layout->addWidget(role);

    QLabel* text = createTextLabel({}, QStringLiteral("ChatAgentText"), row);
    layout->addWidget(text);

    m_layout->insertWidget(m_layout->count() - 1, row);
    if (textLabelOut) {
        *textLabelOut = text;
    }
    return row;
}

void AgentChatView::appendAgentChunk(const QString& text)
{
    if (!m_agentRow) {
        m_agentRow = createAgentRow(&m_agentText);
    }
    m_agentBuffer += text;
    if (m_agentText) {
        m_agentPending = true;
        if (!m_flushTimer->isActive()) {
            m_flushTimer->start();
        }
    }
}

void AgentChatView::finishAgentMessage()
{
    flushStreamingText();
    pruneEmptyStreamingRows();
}

void AgentChatView::appendThoughtChunk(const QString& text)
{
    if (!m_thoughtRow) {
        hideEmptyState();
        m_thoughtRow = new QWidget(m_content);
        m_thoughtRow->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
        auto* layout = new QVBoxLayout(m_thoughtRow);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        m_thoughtText = createTextLabel({}, QStringLiteral("ChatThought"), m_thoughtRow);
        layout->addWidget(m_thoughtText);
        m_layout->insertWidget(m_layout->count() - 1, m_thoughtRow);
    }

    m_thoughtBuffer += text;
    if (m_thoughtText) {
        m_thoughtPending = true;
        if (!m_flushTimer->isActive()) {
            m_flushTimer->start();
        }
    }
}

void AgentChatView::finishThought()
{
    flushStreamingText();
    pruneEmptyStreamingRows();
}

void AgentChatView::flushStreamingText()
{
    bool flushed = false;
    if (m_agentPending && m_agentText) {
        m_agentText->setText(m_agentBuffer);
        m_agentPending = false;
        flushed = true;
    }
    if (m_thoughtPending && m_thoughtText) {
        m_thoughtText->setText(m_thoughtBuffer);
        m_thoughtPending = false;
        flushed = true;
    }
    if (flushed) {
        scrollToBottomIfFollowing();
    }
}

void AgentChatView::addToolCall(const QString& id, const QString& title, const QString& detail)
{
    hideEmptyState();

    const auto compose = [](const QString& name, const QString& state) {
        if (name.isEmpty()) {
            return state;
        }
        if (state.isEmpty()) {
            return name;
        }
        return QStringLiteral("%1 · %2").arg(name, state);
    };

    // tool_call_update events usually only carry the id and the new status.
    // Reuse the row created by the matching tool_call instead of appending a
    // second line with an empty title.
    if (!id.isEmpty()) {
        auto it = m_toolCalls.find(id);
        if (it != m_toolCalls.end()) {
            if (!title.isEmpty()) {
                it->title = title;
            }
            if (it->label) {
                it->label->setText(renderTextWithFileLinks(compose(it->title, detail), m_projectRoot));
            }
            scrollToBottomIfFollowing();
            return;
        }
    }

    ToolCallRow row;
    row.title = title;
    row.label = createTextLabel({}, QStringLiteral("ChatTool"), m_content);
    row.label->setTextFormat(Qt::RichText);
    row.label->setText(renderTextWithFileLinks(compose(title, detail), m_projectRoot));
    m_layout->insertWidget(m_layout->count() - 1, row.label);
    if (!id.isEmpty()) {
        m_toolCalls.insert(id, row);
    }
    scrollToBottomIfFollowing();
}

void AgentChatView::addNotice(const QString& text)
{
    if (text.trimmed().isEmpty()) {
        return;
    }
    hideEmptyState();

    auto* label = createTextLabel(text, QStringLiteral("ChatNotice"), m_content);
    m_layout->insertWidget(m_layout->count() - 1, label);
    scrollToBottomIfFollowing();
}

void AgentChatView::removeRow(QWidget* row)
{
    if (!row) {
        return;
    }
    m_layout->removeWidget(row);
    row->deleteLater();
}

void AgentChatView::pruneEmptyStreamingRows()
{
    if (m_agentRow) {
        if (m_agentBuffer.trimmed().isEmpty()) {
            removeRow(m_agentRow);
        } else if (m_agentText) {
            // Linkify once at the end instead of on every streamed chunk.
            m_agentText->setTextFormat(Qt::RichText);
            m_agentText->setText(renderTextWithFileLinks(m_agentBuffer, m_projectRoot));
        }
    }
    m_agentRow = nullptr;
    m_agentText = nullptr;
    m_agentBuffer.clear();
    m_agentPending = false;

    if (m_thoughtRow) {
        if (m_thoughtBuffer.trimmed().isEmpty()) {
            removeRow(m_thoughtRow);
        }
    }
    m_thoughtRow = nullptr;
    m_thoughtText = nullptr;
    m_thoughtBuffer.clear();
    m_thoughtPending = false;

    if (m_flushTimer) {
        m_flushTimer->stop();
    }
}

void AgentChatView::scrollToBottom()
{
    m_followOutput = true;
    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
}

void AgentChatView::scrollToBottomIfFollowing()
{
    if (!m_followOutput) {
        return;
    }
    scrollToBottom();
}

} // namespace loom
