// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "acp/AgentChatView.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace loom {

namespace {

// Streaming agents emit many small chunks. Laying out the whole message for
// every chunk is quadratic in the response length, so text updates are
// coalesced to this interval.
constexpr int kStreamFlushIntervalMs = 50;

// QLabel only wraps at word boundaries. A single very long token (URL, path,
// hash, minified code line) therefore forces the conversation content wider
// than the viewport: right-aligned user bubbles move off-screen and agent text
// is clipped instead of wrapped. Zero-width spaces add break opportunities
// without changing what the text says.
constexpr int kMaxUnbreakableRun = 32;
const QChar kZeroWidthSpace(0x200B);

QString breakLongRuns(const QString& text)
{
    QString broken;
    broken.reserve(text.size() + text.size() / kMaxUnbreakableRun + 8);
    int run = 0;
    for (const QChar character : text) {
        if (run >= kMaxUnbreakableRun && !character.isSpace()) {
            broken += kZeroWidthSpace;
            run = 0;
        }
        broken += character;
        run = character.isSpace() || character == kZeroWidthSpace ? 0 : run + 1;
    }
    return broken;
}

QString escapedWithLineBreaks(const QString& text)
{
    const QString escaped = breakLongRuns(text).toHtmlEscaped();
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

QString contentTextFromUpdate(const QJsonObject& update)
{
    const QJsonValue contentValue = update.value(QStringLiteral("content"));
    const auto appendBlock = [](QString& text, const QJsonObject& block) {
        const QString type = block.value(QStringLiteral("type")).toString();
        if (type == QStringLiteral("diff")) {
            const QString path = block.value(QStringLiteral("path")).toString();
            const QString oldText = block.value(QStringLiteral("oldText")).toString();
            const QString newText = block.value(QStringLiteral("newText")).toString();
            if (!text.isEmpty()) {
                text += QLatin1Char('\n');
            }
            if (!path.isEmpty()) {
                text += path + QLatin1Char('\n');
            }
            if (!oldText.isEmpty()) {
                text += QStringLiteral("- ") + oldText + QLatin1Char('\n');
            }
            if (!newText.isEmpty()) {
                text += QStringLiteral("+ ") + newText;
            }
            return;
        }
        const QJsonValue nested = block.value(QStringLiteral("content"));
        if (nested.isObject()) {
            const QJsonObject object = nested.toObject();
            const QString nestedType = object.value(QStringLiteral("type")).toString();
            if (nestedType == QStringLiteral("text") || nestedType == QStringLiteral("text/plain") ||
                nestedType.isEmpty()) {
                const QString value = object.value(QStringLiteral("text")).toString();
                if (!value.isEmpty()) {
                    if (!text.isEmpty()) {
                        text += QLatin1Char('\n');
                    }
                    text += value;
                }
            }
            return;
        }
        const QString textValue = block.value(QStringLiteral("text")).toString();
        if (!textValue.isEmpty()) {
            if (!text.isEmpty()) {
                text += QLatin1Char('\n');
            }
            text += textValue;
        }
    };

    QString text;
    if (contentValue.isArray()) {
        for (const QJsonValue& value : contentValue.toArray()) {
            if (value.isObject()) {
                appendBlock(text, value.toObject());
            }
        }
    } else if (contentValue.isObject()) {
        appendBlock(text, contentValue.toObject());
    }
    return text;
}

QString pathSuffixFromRow(const QJsonObject& rawInput, const QStringList& locations)
{
    QString path =
        rawInput.value(QStringLiteral("path")).toString(rawInput.value(QStringLiteral("filePath")).toString());
    if (path.isEmpty() && !locations.isEmpty()) {
        path = locations.first();
    }
    if (path.isEmpty()) {
        return {};
    }
    const QString display = QFileInfo(path).isAbsolute() ? QFileInfo(path).fileName() : path;
    return display.isEmpty() ? QString() : QLatin1Char(' ') + display;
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
    m_anonymousCallSeq = 0;
    m_emptyState = nullptr;
    m_emptyHint = nullptr;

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
    m_emptyText = text;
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

    m_emptyHint = new QLabel(m_emptyText, m_emptyState);
    m_emptyHint->setObjectName(QStringLiteral("ChatEmptyHint"));
    m_emptyHint->setWordWrap(true);
    m_emptyHint->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_emptyHint);

    layout->addStretch(1);
    m_layout->addWidget(m_emptyState, 1);
}

void AgentChatView::hideEmptyState()
{
    if (!m_emptyState) {
        return;
    }
    // The empty state fills the layout when shown. Once the first row appears
    // replace it with a real trailing stretch, otherwise hidden empty space is
    // shared among rows and messages drift far apart vertically.
    m_layout->removeWidget(m_emptyState);
    delete m_emptyState;
    m_emptyState = nullptr;
    m_emptyHint = nullptr;
    m_layout->addStretch(1);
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
    bubbleLayout->addWidget(createTextLabel(breakLongRuns(text), QStringLiteral("ChatUserText"), bubble));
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

void AgentChatView::addThoughtMessage(const QString& text)
{
    if (m_agentRow) {
        finishAgentMessage();
    }
    if (m_thoughtRow) {
        finishThought();
    }
    if (text.trimmed().isEmpty()) {
        return;
    }
    appendThoughtChunk(text);
    finishThought();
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
    if (m_thoughtRow) {
        finishThought();
    }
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

void AgentChatView::createThoughtRow()
{
    hideEmptyState();
    m_thoughtRow = new QWidget(m_content);
    m_thoughtRow->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* layout = new QVBoxLayout(m_thoughtRow);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    auto* headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(2);

    auto* toggle = new QToolButton(m_thoughtRow);
    toggle->setObjectName(QStringLiteral("ChatThoughtHeader"));
    toggle->setText(tr("Thinking"));
    toggle->setCheckable(true);
    toggle->setChecked(false);
    toggle->setAutoRaise(true);
    toggle->setCursor(Qt::PointingHandCursor);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setArrowType(Qt::RightArrow);
    headerRow->addWidget(toggle);
    headerRow->addStretch(1);
    layout->addLayout(headerRow);

    m_thoughtText = createTextLabel({}, QStringLiteral("ChatThought"), m_thoughtRow);
    m_thoughtText->hide();
    layout->addWidget(m_thoughtText);

    QLabel* content = m_thoughtText;
    connect(toggle, &QToolButton::toggled, this, [toggle, content](bool checked) {
        toggle->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
        if (content) {
            content->setVisible(checked);
        }
    });

    m_layout->insertWidget(m_layout->count() - 1, m_thoughtRow);
}

void AgentChatView::appendThoughtChunk(const QString& text)
{
    if (m_agentRow) {
        finishAgentMessage();
    }
    if (!m_thoughtRow) {
        createThoughtRow();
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
        m_agentText->setText(breakLongRuns(m_agentBuffer));
        m_agentPending = false;
        flushed = true;
    }
    if (m_thoughtPending && m_thoughtText) {
        m_thoughtText->setText(breakLongRuns(m_thoughtBuffer));
        m_thoughtPending = false;
        flushed = true;
    }
    if (flushed) {
        scrollToBottomIfFollowing();
    }
}

void AgentChatView::addToolCall(const QString& id, const QString& title, const QString& detail)
{
    const QString key = id.isEmpty() ? QStringLiteral("__anon_%1").arg(++m_anonymousCallSeq) : id;
    auto it = m_toolCalls.find(key);
    if (it == m_toolCalls.end()) {
        closeActiveStreams();
        ToolCallRow& created = createToolCallRow(key);
        Q_UNUSED(created);
        it = m_toolCalls.find(key);
    }

    ToolCallRow& row = *it;
    row.structured = false;
    if (!title.isEmpty()) {
        row.title = title;
    }
    row.legacyDetail = detail;
    refreshToolCallRow(row);
    scrollToBottomIfFollowing();
}

AgentChatView::ToolCallRow& AgentChatView::createToolCallRow(const QString& key)
{
    hideEmptyState();
    ToolCallRow row;
    row.id = key;
    row.card = new QFrame(m_content);
    row.card->setObjectName(QStringLiteral("ChatToolCard"));
    row.card->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* cardLayout = new QVBoxLayout(row.card);
    cardLayout->setContentsMargins(8, 6, 8, 6);
    cardLayout->setSpacing(4);

    auto* headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(4);

    row.toggle = new QToolButton(row.card);
    row.toggle->setObjectName(QStringLiteral("ChatToolToggle"));
    row.toggle->setCheckable(true);
    row.toggle->setAutoRaise(true);
    row.toggle->setCursor(Qt::PointingHandCursor);
    row.toggle->setToolButtonStyle(Qt::ToolButtonIconOnly);
    row.toggle->setArrowType(Qt::RightArrow);
    row.toggle->setFixedSize(18, 18);
    row.toggle->hide();
    headerRow->addWidget(row.toggle);

    row.label = createTextLabel({}, QStringLiteral("ChatTool"), row.card);
    row.label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    headerRow->addWidget(row.label, 1);

    row.copy = new QToolButton(row.card);
    row.copy->setObjectName(QStringLiteral("ChatToolCopy"));
    row.copy->setText(tr("Copy"));
    row.copy->setAutoRaise(true);
    row.copy->setCursor(Qt::PointingHandCursor);
    row.copy->setToolButtonStyle(Qt::ToolButtonTextOnly);
    row.copy->hide();
    headerRow->addWidget(row.copy, 0, Qt::AlignTop);
    cardLayout->addLayout(headerRow);

    row.content = createTextLabel({}, QStringLiteral("ChatToolContent"), row.card);
    row.content->setTextFormat(Qt::RichText);
    row.content->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    row.content->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    row.content->hide();
    cardLayout->addWidget(row.content);

    m_layout->insertWidget(m_layout->count() - 1, row.card);

    connect(row.toggle, &QToolButton::toggled, this, [this, key](bool checked) {
        auto it = m_toolCalls.find(key);
        if (it == m_toolCalls.end()) {
            return;
        }
        it->expanded = checked;
        it->userToggled = true;
        if (it->toggle) {
            it->toggle->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
            it->toggle->setToolTip(checked ? tr("Hide details") : tr("Show details"));
        }
        if (it->content) {
            it->content->setVisible(checked && !it->bodyText.isEmpty());
        }
        scrollToBottomIfFollowing();
    });

    connect(row.copy, &QToolButton::clicked, this, [this, key] {
        auto it = m_toolCalls.find(key);
        if (it == m_toolCalls.end() || it->copyText.isEmpty()) {
            return;
        }
        QApplication::clipboard()->setText(it->copyText);
        if (it->copy) {
            it->copy->setText(tr("Copied"));
            QPointer<QToolButton> button(it->copy);
            QTimer::singleShot(1200, this, [button] {
                if (button) {
                    button->setText(tr("Copy"));
                }
            });
        }
    });

    auto inserted = m_toolCalls.insert(key, row);
    return *inserted;
}

QString AgentChatView::inferredToolKind(const ToolCallRow& row) const
{
    const QString kind = row.kind.trimmed().toLower();
    if (!kind.isEmpty() && kind != QStringLiteral("other")) {
        return kind;
    }

    QString name = row.name.trimmed().toLower();
    if (name.isEmpty()) {
        name = row.title.trimmed().toLower();
    }
    if (name == QStringLiteral("shell") || name == QStringLiteral("bash") || name == QStringLiteral("command") ||
        name == QStringLiteral("run") || name == QStringLiteral("terminal") || name == QStringLiteral("execute")) {
        return QStringLiteral("execute");
    }
    if (name == QStringLiteral("write") || name == QStringLiteral("edit") || name == QStringLiteral("patch") ||
        name == QStringLiteral("apply_patch") || name == QStringLiteral("notebook")) {
        return QStringLiteral("edit");
    }
    if (name == QStringLiteral("read") || name == QStringLiteral("view") || name == QStringLiteral("get_file")) {
        return QStringLiteral("read");
    }
    if (name == QStringLiteral("grep") || name == QStringLiteral("glob") || name == QStringLiteral("search") ||
        name == QStringLiteral("find")) {
        return QStringLiteral("search");
    }
    if (name == QStringLiteral("fetch") || name == QStringLiteral("webfetch")) {
        return QStringLiteral("fetch");
    }
    if (name == QStringLiteral("delete") || name == QStringLiteral("remove")) {
        return QStringLiteral("delete");
    }
    return kind.isEmpty() ? QStringLiteral("other") : kind;
}

QString AgentChatView::toolCallHeader(const ToolCallRow& row) const
{
    const QString kind = inferredToolKind(row);
    QString base;
    if (kind == QStringLiteral("execute")) {
        base = tr("Run Command");
    } else if (kind == QStringLiteral("edit")) {
        base = tr("Edit") + pathSuffixFromRow(row.rawInput, row.locations);
    } else if (kind == QStringLiteral("read")) {
        base = tr("Read") + pathSuffixFromRow(row.rawInput, row.locations);
    } else if (kind == QStringLiteral("search")) {
        base = tr("Search");
    } else if (kind == QStringLiteral("delete")) {
        base = tr("Delete") + pathSuffixFromRow(row.rawInput, row.locations);
    } else if (kind == QStringLiteral("move")) {
        base = tr("Move") + pathSuffixFromRow(row.rawInput, row.locations);
    } else if (kind == QStringLiteral("fetch")) {
        base = tr("Fetch");
    } else if (kind == QStringLiteral("think")) {
        base = tr("Thinking");
    } else {
        base = row.title.isEmpty() ? row.name : row.title;
        if (base.isEmpty()) {
            base = tr("Tool");
        }
    }

    if (!row.status.isEmpty() && row.status != QStringLiteral("completed")) {
        return QStringLiteral("%1 · %2").arg(base, row.status);
    }
    return base;
}

QString AgentChatView::toolCallBody(const ToolCallRow& row) const
{
    const QString kind = inferredToolKind(row);
    const auto rawString = [&row](const QString& key) { return row.rawInput.value(key).toString(); };

    if (kind == QStringLiteral("execute")) {
        const QStringList keys{QStringLiteral("command"), QStringLiteral("cmd"), QStringLiteral("code")};
        for (const QString& key : keys) {
            const QString value = rawString(key);
            if (!value.isEmpty()) {
                return value;
            }
        }
        return row.outputText;
    }

    if (kind == QStringLiteral("edit")) {
        QString path = rawString(QStringLiteral("path"));
        if (path.isEmpty()) {
            path = rawString(QStringLiteral("filePath"));
        }
        if (path.isEmpty() && !row.locations.isEmpty()) {
            path = row.locations.first();
        }

        QString oldText = rawString(QStringLiteral("oldString"));
        if (oldText.isEmpty()) {
            oldText = rawString(QStringLiteral("old_string"));
        }
        if (oldText.isEmpty()) {
            oldText = rawString(QStringLiteral("oldText"));
        }
        QString newText = rawString(QStringLiteral("newString"));
        if (newText.isEmpty()) {
            newText = rawString(QStringLiteral("new_string"));
        }
        if (newText.isEmpty()) {
            newText = rawString(QStringLiteral("newText"));
        }
        if (!oldText.isEmpty() || !newText.isEmpty()) {
            QString body;
            if (!path.isEmpty()) {
                body = path + QLatin1Char('\n');
            }
            if (!oldText.isEmpty()) {
                body += QStringLiteral("- ") + oldText;
            }
            if (!oldText.isEmpty() && !newText.isEmpty()) {
                body += QLatin1Char('\n');
            }
            if (!newText.isEmpty()) {
                body += QStringLiteral("+ ") + newText;
            }
            return body;
        }

        const QString content = rawString(QStringLiteral("content"));
        if (!content.isEmpty()) {
            return path.isEmpty() ? content : path + QLatin1Char('\n') + content;
        }
        if (!row.outputText.isEmpty()) {
            return row.outputText;
        }
        return {};
    }

    if (kind == QStringLiteral("read")) {
        QString path = rawString(QStringLiteral("path"));
        if (path.isEmpty()) {
            path = rawString(QStringLiteral("filePath"));
        }
        if (path.isEmpty() && !row.locations.isEmpty()) {
            path = row.locations.first();
        }
        if (!path.isEmpty()) {
            return path;
        }
        return row.outputText;
    }

    if (kind == QStringLiteral("search")) {
        const QString pattern = rawString(QStringLiteral("pattern"));
        const QString query = rawString(QStringLiteral("query"));
        if (!pattern.isEmpty()) {
            return pattern;
        }
        if (!query.isEmpty()) {
            return query;
        }
        return row.outputText;
    }

    const QStringList keys{
        QStringLiteral("code"), QStringLiteral("command"),  QStringLiteral("cmd"),     QStringLiteral("url"),
        QStringLiteral("path"), QStringLiteral("filePath"), QStringLiteral("pattern"), QStringLiteral("query"),
    };
    for (const QString& key : keys) {
        const QString value = rawString(key);
        if (!value.isEmpty()) {
            return value;
        }
    }
    if (!row.rawInput.isEmpty()) {
        QJsonObject input = row.rawInput;
        input.remove(QStringLiteral("cwd"));
        if (!input.isEmpty()) {
            return QString::fromUtf8(QJsonDocument(input).toJson(QJsonDocument::Compact));
        }
    }
    if (!row.outputText.isEmpty()) {
        return row.outputText;
    }
    return row.title != row.name ? row.title : QString();
}

void AgentChatView::refreshToolCallRow(ToolCallRow& row)
{
    if (!row.label) {
        return;
    }

    QString headerText;
    if (row.structured) {
        headerText = toolCallHeader(row);
    } else {
        headerText = row.title;
        if (!row.legacyDetail.isEmpty()) {
            headerText =
                headerText.isEmpty() ? row.legacyDetail : QStringLiteral("%1 · %2").arg(headerText, row.legacyDetail);
        }
    }
    row.label->setTextFormat(Qt::RichText);
    row.label->setText(renderTextWithFileLinks(headerText, m_projectRoot));

    if (!row.structured) {
        row.bodyText.clear();
        row.copyText.clear();
        if (row.toggle) {
            row.toggle->hide();
        }
        if (row.copy) {
            row.copy->hide();
        }
        if (row.content) {
            row.content->hide();
        }
        return;
    }

    const QString kind = inferredToolKind(row);
    const QString body = toolCallBody(row);
    row.bodyText = body;
    if (kind == QStringLiteral("execute")) {
        QString copyText = row.rawInput.value(QStringLiteral("command")).toString();
        if (copyText.isEmpty()) {
            copyText = row.rawInput.value(QStringLiteral("cmd")).toString();
        }
        if (copyText.isEmpty()) {
            copyText = row.rawInput.value(QStringLiteral("code")).toString();
        }
        row.copyText = copyText.isEmpty() ? body : copyText;
    } else {
        row.copyText = body;
    }

    const bool hasBody = !body.isEmpty();
    if (row.toggle) {
        row.toggle->setVisible(hasBody);
        {
            const QSignalBlocker blocker(row.toggle);
            row.toggle->setChecked(row.expanded);
        }
        row.toggle->setArrowType(row.expanded ? Qt::DownArrow : Qt::RightArrow);
        row.toggle->setToolTip(row.expanded ? tr("Hide details") : tr("Show details"));
    }
    if (row.copy) {
        row.copy->setVisible(hasBody && !row.copyText.isEmpty());
        row.copy->setToolTip(kind == QStringLiteral("execute") ? tr("Copy command") : tr("Copy content"));
        if (row.copy->text() != tr("Copied")) {
            row.copy->setText(tr("Copy"));
        }
    }
    if (row.content) {
        row.content->setTextFormat(Qt::RichText);
        row.content->setText(escapedWithLineBreaks(body));
        row.content->setVisible(hasBody && row.expanded);
    }
}

void AgentChatView::applyToolCallUpdate(const QJsonObject& update)
{
    const QString id = update.value(QStringLiteral("toolCallId")).toString();
    if (id.isEmpty()) {
        return;
    }

    auto it = m_toolCalls.find(id);
    const bool isNew = it == m_toolCalls.end();
    if (isNew) {
        closeActiveStreams();
        ToolCallRow& created = createToolCallRow(id);
        Q_UNUSED(created);
        it = m_toolCalls.find(id);
    }

    ToolCallRow& row = *it;
    row.structured = true;
    const auto mergeString = [&update](const QString& key, QString& target) {
        const QString value = update.value(key).toString();
        if (!value.isEmpty()) {
            target = value;
        }
    };
    mergeString(QStringLiteral("name"), row.name);
    mergeString(QStringLiteral("title"), row.title);
    mergeString(QStringLiteral("kind"), row.kind);
    mergeString(QStringLiteral("status"), row.status);

    const QJsonObject rawInput = update.value(QStringLiteral("rawInput")).toObject();
    if (!rawInput.isEmpty()) {
        row.rawInput = rawInput;
    }

    const QJsonValue locationsValue = update.value(QStringLiteral("locations"));
    if (locationsValue.isArray()) {
        QStringList locations;
        for (const QJsonValue& value : locationsValue.toArray()) {
            const QString path = value.toObject().value(QStringLiteral("path")).toString();
            if (!path.isEmpty()) {
                locations.append(path);
            }
        }
        if (!locations.isEmpty()) {
            row.locations = locations;
        }
    }

    const QString output = contentTextFromUpdate(update);
    if (!output.isEmpty()) {
        row.outputText = output;
    }

    const QString kind = inferredToolKind(row);
    if (isNew) {
        row.expanded = kind == QStringLiteral("execute");
    } else if (!row.userToggled && kind == QStringLiteral("execute")) {
        row.expanded = true;
    }
    refreshToolCallRow(row);
    scrollToBottomIfFollowing();
}

void AgentChatView::closeActiveStreams()
{
    if (!m_agentRow && !m_thoughtRow && m_agentBuffer.isEmpty() && m_thoughtBuffer.isEmpty() && !m_agentPending &&
        !m_thoughtPending) {
        return;
    }
    flushStreamingText();
    pruneEmptyStreamingRows();
}

void AgentChatView::addNotice(const QString& text)
{
    if (text.trimmed().isEmpty()) {
        return;
    }
    hideEmptyState();

    auto* label = createTextLabel(breakLongRuns(text), QStringLiteral("ChatNotice"), m_content);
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
