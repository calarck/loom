// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 The Loom IDE contributors

#include "editor/EditorArea.h"

#include "core/LineChanges.h"
#include "editor/CodeEditor.h"
#include "editor/EditorTabBar.h"
#include "workbench/WelcomeWidget.h"

#include <QAbstractButton>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QStringConverter>
#include <QTextCodec>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QtConcurrent/QtConcurrentRun>

#if defined(__linux__)
#include <malloc.h>
#endif

namespace {

struct DecodedFile
{
    QString text;
    QString encoding;
    bool bom = false;
};

DecodedFile decodeFile(const QByteArray& data)
{
    if (data.startsWith(QByteArrayLiteral("\x00\x00\xFE\xFF"))) {
        QStringDecoder decoder(QStringDecoder::Utf32BE);
        return {decoder.decode(data.mid(4)), QStringLiteral("UTF-32BE"), true};
    }
    if (data.startsWith(QByteArrayLiteral("\xFF\xFE\x00\x00"))) {
        QStringDecoder decoder(QStringDecoder::Utf32LE);
        return {decoder.decode(data.mid(4)), QStringLiteral("UTF-32LE"), true};
    }
    if (data.startsWith(QByteArrayLiteral("\xEF\xBB\xBF"))) {
        return {QString::fromUtf8(data.mid(3)), QStringLiteral("UTF-8"), true};
    }
    if (data.startsWith(QByteArrayLiteral("\xFE\xFF"))) {
        QStringDecoder decoder(QStringDecoder::Utf16BE);
        return {decoder.decode(data.mid(2)), QStringLiteral("UTF-16BE"), true};
    }
    if (data.startsWith(QByteArrayLiteral("\xFF\xFE"))) {
        QStringDecoder decoder(QStringDecoder::Utf16LE);
        return {decoder.decode(data.mid(2)), QStringLiteral("UTF-16LE"), true};
    }

    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString text = utf8.decode(data);
    if (!utf8.hasError()) {
        return {text, QStringLiteral("UTF-8"), false};
    }

    if (QTextCodec* gb18030 = QTextCodec::codecForName("GB18030")) {
        return {gb18030->toUnicode(data), QStringLiteral("GB18030"), false};
    }

    return {QString::fromLatin1(data), QStringLiteral("ISO-8859-1"), false};
}

QByteArray encodeFile(const QString& text, const QString& encoding, bool bom)
{
    QByteArray result;

    if (encoding == QStringLiteral("UTF-16LE")) {
        QStringEncoder encoder(QStringEncoder::Utf16LE);
        result = encoder.encode(text);
        if (bom) {
            result.prepend(QByteArrayLiteral("\xFF\xFE"));
        }
    } else if (encoding == QStringLiteral("UTF-16BE")) {
        QStringEncoder encoder(QStringEncoder::Utf16BE);
        result = encoder.encode(text);
        if (bom) {
            result.prepend(QByteArrayLiteral("\xFE\xFF"));
        }
    } else if (encoding == QStringLiteral("UTF-32LE")) {
        QStringEncoder encoder(QStringEncoder::Utf32LE);
        result = encoder.encode(text);
        if (bom) {
            result.prepend(QByteArrayLiteral("\xFF\xFE\x00\x00"));
        }
    } else if (encoding == QStringLiteral("UTF-32BE")) {
        QStringEncoder encoder(QStringEncoder::Utf32BE);
        result = encoder.encode(text);
        if (bom) {
            result.prepend(QByteArrayLiteral("\x00\x00\xFE\xFF"));
        }
    } else if (encoding == QStringLiteral("GB18030")) {
        QTextCodec* codec = QTextCodec::codecForName("GB18030");
        result = codec ? codec->fromUnicode(text) : text.toUtf8();
    } else {
        result = text.toUtf8();
        if (bom) {
            result.prepend(QByteArrayLiteral("\xEF\xBB\xBF"));
        }
    }

    return result;
}

bool looksBinary(const QByteArray& data)
{
    // UTF-16/32 text is full of NUL bytes but is not binary.
    if (data.startsWith(QByteArrayLiteral("\x00\x00\xFE\xFF")) ||
        data.startsWith(QByteArrayLiteral("\xFF\xFE\x00\x00")) || data.startsWith(QByteArrayLiteral("\xFE\xFF")) ||
        data.startsWith(QByteArrayLiteral("\xFF\xFE"))) {
        return false;
    }

    const int sample = qMin(data.size(), 8192);
    if (sample <= 0) {
        return false;
    }

    int suspicious = 0;
    for (int i = 0; i < sample; ++i) {
        const char byte = data.at(i);
        if (byte == '\0') {
            return true;
        }
        const uchar value = uchar(byte);
        if (value < 0x09 || (value > 0x0d && value < 0x20)) {
            ++suspicious;
        }
    }
    return suspicious * 10 > sample;
}

class ImageViewer : public QWidget
{
public:
    ImageViewer(QImage image, const QString& path, QWidget* parent = nullptr)
        : QWidget(parent), m_image(std::move(image)), m_path(path)
    {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(8, 8, 8, 8);
        layout->setSpacing(4);

        m_scrollArea = new QScrollArea(this);
        m_scrollArea->setFrameShape(QFrame::NoFrame);
        m_scrollArea->setAlignment(Qt::AlignCenter);
        m_scrollArea->setWidgetResizable(false);
        m_pixmap = new QLabel(m_scrollArea);
        m_pixmap->setAlignment(Qt::AlignCenter);
        m_scrollArea->setWidget(m_pixmap);
        layout->addWidget(m_scrollArea, 1);

        m_info = new QLabel(this);
        m_info->setObjectName(QStringLiteral("PanelHint"));
        m_info->setAlignment(Qt::AlignCenter);
        m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(m_info);

        for (QWidget* widget :
             {static_cast<QWidget*>(m_scrollArea), m_scrollArea->viewport(), static_cast<QWidget*>(m_pixmap)}) {
            widget->installEventFilter(this);
        }

        updatePixmap();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        updatePixmap();
    }

    void showEvent(QShowEvent* event) override
    {
        QWidget::showEvent(event);
        updatePixmap();
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Wheel) {
            auto* wheel = static_cast<QWheelEvent*>(event);
            if (wheel->modifiers() & Qt::ControlModifier) {
                const int delta = wheel->angleDelta().y();
                if (delta != 0) {
                    m_zoom = qBound(0.1, m_zoom * (delta > 0 ? 1.1 : 1.0 / 1.1), 20.0);
                    updatePixmap();
                }
                return true;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    void updatePixmap()
    {
        if (!m_pixmap || !m_scrollArea || m_image.isNull()) {
            return;
        }

        const QSize available = m_scrollArea->viewport()->size();
        if (available.width() <= 0 || available.height() <= 0) {
            return;
        }

        const qreal fit =
            qMin(qreal(available.width()) / m_image.width(), qreal(available.height()) / m_image.height());
        const qreal scale = qMax(0.01, qMin(fit, 1.0) * m_zoom);
        const QSize target(qMax(1, qRound(m_image.width() * scale)), qMax(1, qRound(m_image.height() * scale)));

        m_pixmap->setPixmap(
            QPixmap::fromImage(m_image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
        m_pixmap->resize(target);
        m_info->setText(QStringLiteral("%1 · %2%").arg(m_path).arg(qRound(scale * 100)));
    }

    QImage m_image;
    QString m_path;
    QScrollArea* m_scrollArea = nullptr;
    QLabel* m_pixmap = nullptr;
    QLabel* m_info = nullptr;
    qreal m_zoom = 1.0;
};

class BinaryNotice : public QWidget
{
public:
    explicit BinaryNotice(const QString& path, QWidget* parent = nullptr) : QWidget(parent)
    {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(24, 24, 24, 24);
        layout->setSpacing(10);
        layout->addStretch(1);

        auto* title = new QLabel(tr("This file cannot be previewed in the editor."), this);
        title->setAlignment(Qt::AlignCenter);
        title->setWordWrap(true);
        layout->addWidget(title);

        auto* pathLabel = new QLabel(QDir::toNativeSeparators(path), this);
        pathLabel->setObjectName(QStringLiteral("PanelHint"));
        pathLabel->setAlignment(Qt::AlignCenter);
        pathLabel->setWordWrap(true);
        pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(pathLabel);

        auto* openButton = new QPushButton(tr("Open with Default Application"), this);
        openButton->setCursor(Qt::PointingHandCursor);
        connect(openButton, &QPushButton::clicked, this,
                [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
        layout->addWidget(openButton, 0, Qt::AlignHCenter);

        layout->addStretch(1);
    }
};

} // namespace

namespace loom {

EditorArea::EditorArea(QWidget* parent)
    : QTabWidget(parent), m_watcher(new QFileSystemWatcher(this)), m_watchTimer(new QTimer(this))
{
    setObjectName(QStringLiteral("editorTabs"));
    setTabBar(new EditorTabBar());
    setDocumentMode(true);
    setMovable(true);
    setTabsClosable(true);
    setAcceptDrops(true);

    m_watchTimer->setSingleShot(true);
    m_watchTimer->setInterval(200);

    connect(this, &QTabWidget::tabCloseRequested, this, &EditorArea::closeTab);
    connect(this, &QTabWidget::currentChanged, this, [this](int) { emit currentDocumentChanged(); });
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &EditorArea::onFileChanged);
    connect(m_watchTimer, &QTimer::timeout, this, &EditorArea::processPendingWatches);
}

EditorArea::~EditorArea() = default;

CodeEditor* EditorArea::currentEditor() const { return qobject_cast<CodeEditor*>(currentWidget()); }

QString EditorArea::currentPath() const
{
    const OpenDocument* doc = documentFor(currentEditor());
    return doc ? doc->path : QString();
}

QString EditorArea::currentLineEnding() const
{
    const OpenDocument* doc = documentFor(currentEditor());
    return doc ? doc->lineEnding : QStringLiteral("LF");
}

QStringList EditorArea::openPaths() const
{
    QStringList paths;
    for (auto it = m_documents.cbegin(); it != m_documents.cend(); ++it) {
        if (!it->path.isEmpty()) {
            paths.append(it->path);
        }
    }
    paths.sort();
    return paths;
}

bool EditorArea::activatePath(const QString& path)
{
    for (auto it = m_documents.begin(); it != m_documents.end(); ++it) {
        if (it->path == path) {
            setCurrentWidget(it->editor);
            return true;
        }
    }
    return false;
}

bool EditorArea::currentIsLargeFile() const
{
    const OpenDocument* doc = documentFor(currentEditor());
    return doc && doc->largeFile;
}

QString EditorArea::currentEncoding() const
{
    const OpenDocument* doc = documentFor(currentEditor());
    if (!doc) {
        return QStringLiteral("UTF-8");
    }
    if (doc->bom && doc->encoding == QStringLiteral("UTF-8")) {
        return QStringLiteral("UTF-8 BOM");
    }
    return doc->encoding;
}

void EditorArea::setCurrentEncoding(const QString& encoding, bool bom)
{
    CodeEditor* editor = currentEditor();
    OpenDocument* doc = documentFor(editor);
    if (!doc) {
        return;
    }

    doc->encoding = encoding;
    doc->bom = bom;
    editor->document()->setModified(true);
    emit statusMessage(tr("Encoding set to %1").arg(currentEncoding()));
}

void EditorArea::setLargeFileLimitsForTests(qint64 largeThreshold, qint64 maxFileSize)
{
    m_largeFileThreshold = largeThreshold;
    m_maxFileSize = maxFileSize;
}

CodeEditor* EditorArea::newDocument()
{
    if (CodeEditor* editor = currentEditor()) {
        const OpenDocument* doc = documentFor(editor);
        if (doc && doc->path.isEmpty() && !editor->document()->isModified()) {
            return editor;
        }
    }

    ++m_untitledCounter;
    return createEditor(QString(), QString(), QStringLiteral("LF"), tr("Untitled %1").arg(m_untitledCounter));
}

int EditorArea::openWidgetTab(QWidget* page, const QString& title)
{
    if (!page) {
        return -1;
    }

    int index = indexOf(page);
    if (index < 0) {
        index = addTab(page, title);
    } else {
        setTabText(index, title);
    }
    setCurrentIndex(index);
    emit currentDocumentChanged();
    return index;
}

CodeEditor* EditorArea::openFile(const QString& path, QString* errorMessage)
{
    const QString absolutePath = QFileInfo(path).absoluteFilePath();

    for (auto it = m_documents.cbegin(); it != m_documents.cend(); ++it) {
        if (!it->path.isEmpty() && QFileInfo(it->path).absoluteFilePath() == absolutePath) {
            setCurrentWidget(it.key());
            return it.key();
        }
    }

    QString error;
    const QFileInfo fileInfo(absolutePath);

    if (fileInfo.size() > m_maxFileSize) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("File is too large to open: %1").arg(absolutePath);
        }
        return nullptr;
    }

    for (int i = 0; i < count(); ++i) {
        if (widget(i)->property("loomFilePath").toString() == absolutePath) {
            setCurrentIndex(i);
            return nullptr;
        }
    }

    QImageReader imageReader(absolutePath);
    imageReader.setAutoTransform(true);
    if (imageReader.canRead()) {
        const QImage image = imageReader.read();
        if (!image.isNull()) {
            auto* viewer = new ImageViewer(image, absolutePath, this);
            viewer->setProperty("loomFilePath", absolutePath);
            const int index = addTab(viewer, fileInfo.fileName());
            setTabToolTip(index, QDir::toNativeSeparators(absolutePath));
            setCurrentIndex(index);
            return nullptr;
        }
    }

    const bool largeFile = fileInfo.size() > m_largeFileThreshold;

    if (largeFile) {
        const QList<CodeEditor*> editors = m_documents.keys();
        for (CodeEditor* openEditor : editors) {
            const OpenDocument* doc = documentFor(openEditor);
            if (doc && doc->largeFile) {
                closeTab(indexOf(openEditor));
            }
        }
    }

    if (largeFile) {
        CodeEditor* editor =
            createEditor(QString(), absolutePath, QStringLiteral("LF"), QFileInfo(absolutePath).fileName(), true);
        QString virtualError;
        if (!editor->loadVirtualFile(absolutePath, &virtualError)) {
            closeTab(indexOf(editor));
            if (errorMessage) {
                *errorMessage = virtualError.isEmpty() ? tr("Cannot open large file.") : virtualError;
            }
            return nullptr;
        }
        if (OpenDocument* doc = documentFor(editor)) {
            doc->lineEnding = editor->virtualLineEnding();
            doc->encoding = QStringLiteral("UTF-8");
            doc->bom = false;
            doc->diskModified = fileInfo.lastModified().toMSecsSinceEpoch();
        }
        return editor;
    }

    QByteArray data = readFileBytes(absolutePath, &error);
    if (!error.isEmpty()) {
        if (errorMessage) {
            *errorMessage = error;
        }
        return nullptr;
    }

    if (looksBinary(data)) {
        auto* notice = new BinaryNotice(absolutePath, this);
        notice->setProperty("loomFilePath", absolutePath);
        const int index = addTab(notice, fileInfo.fileName());
        setTabToolTip(index, QDir::toNativeSeparators(absolutePath));
        setCurrentIndex(index);
        return nullptr;
    }

    const QString lineEnding = data.contains("\r\n") ? QStringLiteral("CRLF") : QStringLiteral("LF");
    const QByteArray diskHash = hashBytes(data);
    DecodedFile decoded = decodeFile(data);
    data.clear();
    data.squeeze();

    CodeEditor* editor =
        createEditor(decoded.text, absolutePath, lineEnding, QFileInfo(absolutePath).fileName(), largeFile);
    decoded.text.clear();

    if (OpenDocument* doc = documentFor(editor)) {
        doc->diskHash = diskHash;
        doc->encoding = decoded.encoding;
        doc->bom = decoded.bom;
        doc->diskModified = fileInfo.lastModified().toMSecsSinceEpoch();
        if (!m_watcher->files().contains(absolutePath)) {
            m_watcher->addPath(absolutePath);
        }
    }

    return editor;
}

bool EditorArea::saveCurrent()
{
    CodeEditor* editor = currentEditor();
    return editor ? saveDocument(editor) : false;
}

bool EditorArea::saveCurrentAs()
{
    CodeEditor* editor = currentEditor();
    if (!editor) {
        return false;
    }

    const OpenDocument* doc = documentFor(editor);
    const QString startPath = doc && !doc->path.isEmpty() ? doc->path : QDir::currentPath();
    const QString path = QFileDialog::getSaveFileName(this, tr("Save File As"), startPath);
    if (path.isEmpty()) {
        return false;
    }

    return saveDocumentTo(editor, path);
}

bool EditorArea::saveDocumentTo(CodeEditor* editor, const QString& path)
{
    OpenDocument* doc = documentFor(editor);
    if (!doc) {
        return false;
    }
    if (doc->largeFile) {
        QMessageBox::information(this, tr("Loom"), tr("Large files are opened read-only."));
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QMessageBox::warning(this, tr("Loom"), tr("Cannot save file:\n%1").arg(path));
        return false;
    }

    QString text = editor->toPlainText();
    if (doc->lineEnding == QStringLiteral("CRLF")) {
        text.replace(QLatin1Char('\n'), QStringLiteral("\r\n"));
    }

    const QByteArray data = encodeFile(text, doc->encoding, doc->bom);
    if (file.write(data) != data.size()) {
        QMessageBox::warning(this, tr("Loom"), tr("Failed while writing:\n%1").arg(path));
        return false;
    }
    file.close();

    const QString previousPath = doc->path;
    doc->path = QFileInfo(path).absoluteFilePath();
    doc->title = QFileInfo(path).fileName();
    doc->diskHash = hashBytes(data);
    doc->diskModified = QFileInfo(doc->path).lastModified().toMSecsSinceEpoch();
    if (doc->changeTimer) {
        doc->changeTimer->stop();
    }

    if (!previousPath.isEmpty() && previousPath != doc->path) {
        m_watcher->removePath(previousPath);
    }
    if (!m_watcher->files().contains(doc->path)) {
        m_watcher->addPath(doc->path);
    }

    editor->document()->setModified(false);
    updateTabTitle(editor);

    const int index = indexOf(editor);
    if (index >= 0) {
        setTabToolTip(index, QDir::toNativeSeparators(doc->path));
    }
    editor->setLanguageForPath(doc->path);

    if (!previousPath.isEmpty() && previousPath != doc->path) {
        emit documentClosed(previousPath);
        emit documentOpened(doc->path, editor->toPlainText());
    } else {
        emit documentSaved(doc->path, editor->toPlainText());
    }
    if (previousPath != doc->path) {
        doc->gitBaseKnown = false;
        doc->gitBaseText.clear();
        updateGitGutter(*doc);
        emit gitGutterRequested(doc->path);
    } else {
        updateGitGutter(*doc);
    }

    emit statusMessage(tr("Saved %1").arg(doc->title));
    return true;
}

bool EditorArea::maybeSaveAll()
{
    const auto editors = m_documents.keys();
    for (CodeEditor* editor : editors) {
        if (!maybeSave(editor)) {
            return false;
        }
    }
    return true;
}

void EditorArea::refreshSyntaxThemes()
{
    for (CodeEditor* editor : m_documents.keys()) {
        editor->refreshSyntaxTheme();
    }
}

void EditorArea::applyDiagnostics(const QString& path, const QVector<Diagnostic>& diagnostics)
{
    for (auto it = m_documents.begin(); it != m_documents.end(); ++it) {
        if (it->path == path) {
            it->editor->setDiagnostics(diagnostics);
            return;
        }
    }
}

bool EditorArea::applyWorkspaceEdit(const WorkspaceEdit& edit)
{
    bool ok = true;
    for (auto it = edit.changes.cbegin(); it != edit.changes.cend(); ++it) {
        CodeEditor* editor = openFile(it.key());
        if (!editor) {
            ok = false;
            continue;
        }
        editor->applyTextEdits(it.value());
    }
    return ok;
}

void EditorArea::applyEditorSettings(const QString& fontFamily, int fontSize, int tabSize)
{
    for (CodeEditor* editor : m_documents.keys()) {
        editor->setEditorFont(fontFamily, fontSize);
        editor->setTabSize(tabSize);
    }
}

void EditorArea::refreshLanguageModes()
{
    for (auto it = m_documents.begin(); it != m_documents.end(); ++it) {
        it->editor->setLanguageForPath(it->path);
    }
}

void EditorArea::applyGitGutterBase(const QString& path, bool inRepository, bool existsInHead, const QByteArray& data)
{
    for (auto it = m_documents.begin(); it != m_documents.end(); ++it) {
        if (it->path != path) {
            continue;
        }
        OpenDocument& doc = it.value();
        if (doc.largeFile || !doc.editor) {
            return;
        }
        doc.gitBaseKnown = inRepository;
        doc.gitBaseText = inRepository && existsInHead ? decodeFile(data).text : QString();
        updateGitGutter(doc);
        return;
    }
}

void EditorArea::refreshGitGutters()
{
    for (auto it = m_documents.cbegin(); it != m_documents.cend(); ++it) {
        if (!it->path.isEmpty() && !it->largeFile) {
            emit gitGutterRequested(it->path);
        }
    }
}

void EditorArea::updateGitGutter(OpenDocument& document)
{
    if (!document.editor) {
        return;
    }
    if (!document.gitBaseKnown || document.largeFile || document.path.isEmpty()) {
        document.editor->setGitLineChanges({});
        return;
    }
    document.editor->setGitLineChanges(computeLineChanges(document.gitBaseText, document.editor->toPlainText()));
}

void EditorArea::showWelcome(const QStringList& recentProjects)
{
    if (m_welcome) {
        setCurrentWidget(m_welcome);
        return;
    }

    m_welcome = new WelcomeWidget(recentProjects, this);
    connect(m_welcome, &WelcomeWidget::openProjectRequested, this, &EditorArea::welcomeOpenProjectRequested);
    connect(m_welcome, &WelcomeWidget::removeRecentProjectRequested, this,
            &EditorArea::welcomeRemoveRecentProjectRequested);
    connect(m_welcome, &WelcomeWidget::openFolderRequested, this, &EditorArea::welcomeOpenFolderRequested);
    connect(m_welcome, &WelcomeWidget::newFileRequested, this, &EditorArea::welcomeNewFileRequested);

    const int index = addTab(m_welcome, tr("Welcome"));
    setCurrentIndex(index);
}

void EditorArea::closeTab(int index)
{
    QWidget* page = widget(index);
    if (page && page == m_welcome) {
        removeTab(index);
        m_welcome->deleteLater();
        m_welcome = nullptr;
        if (count() == 0) {
            m_untitledCounter = 0;
        }
        emit currentDocumentChanged();
        return;
    }

    auto* editor = qobject_cast<CodeEditor*>(page);
    if (!editor) {
        if (page) {
            removeTab(index);
            page->deleteLater();
            emit currentDocumentChanged();
        }
        return;
    }

    if (!maybeSave(editor)) {
        return;
    }

    const OpenDocument* doc = documentFor(editor);
    const bool largeFile = doc && doc->largeFile;
    if (doc && !doc->path.isEmpty()) {
        m_watcher->removePath(doc->path);
        emit documentClosed(doc->path);
    }

    if (largeFile) {
        // Release the huge text document before the widget is deleted. A
        // virtualised large-file viewer is the long-term fix.
        editor->clear();
        QTimer::singleShot(0, [] {
#if defined(__GLIBC__)
            malloc_trim(0);
#endif
        });
    }

    removeTab(index);
    m_documents.remove(editor);
    editor->deleteLater();

    if (count() == 0) {
        m_untitledCounter = 0;
    }

    emit currentDocumentChanged();
}

bool EditorArea::closeAll()
{
    while (count() > 0) {
        const int before = count();
        closeTab(0);
        if (count() == before) {
            return false;
        }
    }
    return true;
}

CodeEditor* EditorArea::createEditor(const QString& text, const QString& path, const QString& lineEnding,
                                     const QString& title, bool largeFile)
{
    if (m_welcome) {
        const int welcomeIndex = indexOf(m_welcome);
        if (welcomeIndex >= 0) {
            removeTab(welcomeIndex);
        }
        m_welcome->deleteLater();
        m_welcome = nullptr;
    }

    auto* editor = new CodeEditor(this);
    if (largeFile) {
        editor->setLargeFileMode(true);
    }
    editor->setPlainText(text);
    editor->document()->setModified(false);

    OpenDocument doc;
    doc.editor = editor;
    doc.path = path;
    doc.title = title;
    doc.lineEnding = lineEnding;
    doc.largeFile = largeFile;
    doc.changeTimer = new QTimer(editor);
    doc.changeTimer->setSingleShot(true);
    doc.changeTimer->setInterval(150);
    connect(doc.changeTimer, &QTimer::timeout, this, [this, editor] {
        OpenDocument* current = documentFor(editor);
        if (current && !current->path.isEmpty() && !current->largeFile) {
            emit documentChanged(current->path, editor->toPlainText());
        }
        if (current && !current->largeFile) {
            updateGitGutter(*current);
        }
    });
    m_documents.insert(editor, doc);

    const int index = addTab(editor, title);
    setCurrentIndex(index);

    connectEditor(editor);
    updateTabTitle(editor);
    setTabToolTip(index, path.isEmpty() ? title : QDir::toNativeSeparators(path));

    if (!largeFile) {
        editor->setLanguageForPath(path);
    }

    if (!path.isEmpty() && !largeFile && !m_watcher->files().contains(path)) {
        m_watcher->addPath(path);
    }

    if (!path.isEmpty() && !largeFile) {
        emit documentOpened(path, text);
        emit gitGutterRequested(path);
    }

    return editor;
}

OpenDocument* EditorArea::documentFor(CodeEditor* editor)
{
    auto it = m_documents.find(editor);
    return it == m_documents.end() ? nullptr : &it.value();
}

const OpenDocument* EditorArea::documentFor(CodeEditor* editor) const
{
    auto it = m_documents.constFind(editor);
    return it == m_documents.cend() ? nullptr : &it.value();
}

void EditorArea::connectEditor(CodeEditor* editor)
{
    connect(editor, &QPlainTextEdit::cursorPositionChanged, this, &EditorArea::currentDocumentChanged);
    connect(editor->document(), &QTextDocument::modificationChanged, this, [this, editor](bool modified) {
        updateTabTitle(editor);
        emit documentModified(editor, modified);
        if (editor == currentEditor()) {
            emit currentDocumentChanged();
        }
    });
    connect(editor->document(), &QTextDocument::contentsChanged, this, [this, editor] {
        const OpenDocument* doc = documentFor(editor);
        if (doc && !doc->path.isEmpty() && doc->changeTimer) {
            doc->changeTimer->start();
        }
    });
    connect(editor, &CodeEditor::breakpointToggled, this, [this, editor](int line, bool enabled) {
        const OpenDocument* doc = documentFor(editor);
        if (doc && !doc->path.isEmpty()) {
            emit breakpointToggled(doc->path, line, enabled);
        }
    });
    connect(editor, &CodeEditor::runRequested, this, [this, editor] {
        const OpenDocument* doc = documentFor(editor);
        if (doc && !doc->path.isEmpty()) {
            emit runFileRequested(doc->path);
        }
    });
    connect(editor, &CodeEditor::debugRequested, this, [this, editor] {
        const OpenDocument* doc = documentFor(editor);
        if (doc && !doc->path.isEmpty()) {
            emit debugFileRequested(doc->path);
        }
    });
    connect(editor, &CodeEditor::definitionRequested, this, [this, editor] {
        const OpenDocument* doc = documentFor(editor);
        if (doc && !doc->path.isEmpty()) {
            emit definitionRequested(doc->path);
        }
    });
    connect(editor, &CodeEditor::referencesRequested, this, [this, editor] {
        const OpenDocument* doc = documentFor(editor);
        if (doc && !doc->path.isEmpty()) {
            emit referencesRequested(doc->path);
        }
    });
    connect(editor, &CodeEditor::addSelectionToContextRequested, this,
            [this, editor](const QString& text, int startLine, int endLine) {
                const OpenDocument* doc = documentFor(editor);
                if (doc && !doc->path.isEmpty() && !text.isEmpty()) {
                    emit addSelectionToContextRequested(doc->path, text, startLine, endLine);
                }
            });
    connect(editor, &CodeEditor::filesDropped, this, [this](const QStringList& paths) {
        for (const QString& path : paths) {
            openFile(path);
        }
    });
}

void EditorArea::updateTabTitle(CodeEditor* editor)
{
    const OpenDocument* doc = documentFor(editor);
    const int index = indexOf(editor);
    if (!doc || index < 0) {
        return;
    }

    QString title = doc->title.isEmpty() ? tr("Untitled") : doc->title;
    if (doc->largeFile) {
        title += tr(" [large]");
    }
    if (editor->document()->isModified()) {
        title += QLatin1Char('*');
    }
    setTabText(index, title);
}

bool EditorArea::maybeSave(CodeEditor* editor)
{
    if (!editor->document()->isModified()) {
        return true;
    }

    const int index = indexOf(editor);
    const QString name = index >= 0 ? tabText(index) : tr("Document");
    const QMessageBox::StandardButton answer =
        QMessageBox::warning(this, tr("Loom"), tr("'%1' has unsaved changes.\nSave before closing?").arg(name),
                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

    if (answer == QMessageBox::Save) {
        return saveDocument(editor);
    }
    return answer == QMessageBox::Discard;
}

bool EditorArea::saveDocument(CodeEditor* editor)
{
    const OpenDocument* doc = documentFor(editor);
    if (!doc) {
        return false;
    }

    if (!doc->path.isEmpty()) {
        return saveDocumentTo(editor, doc->path);
    }

    const QString path = QFileDialog::getSaveFileName(this, tr("Save File As"), QDir::currentPath());
    if (path.isEmpty()) {
        return false;
    }
    return saveDocumentTo(editor, path);
}

void EditorArea::onFileChanged(const QString& path)
{
    m_pendingWatchedPaths.insert(path);
    m_watchTimer->start();
}

void EditorArea::processPendingWatches()
{
    const QSet<QString> paths = m_pendingWatchedPaths;
    m_pendingWatchedPaths.clear();

    for (const QString& path : paths) {
        if (QFileInfo::exists(path) && !m_watcher->files().contains(path)) {
            m_watcher->addPath(path);
        }

        const QFileInfo info(path);
        if (info.exists()) {
            const qint64 modified = info.lastModified().toMSecsSinceEpoch();
            bool unchanged = false;
            for (auto it = m_documents.cbegin(); it != m_documents.cend(); ++it) {
                if (it->path == path && it->diskModified == modified) {
                    unchanged = true;
                    break;
                }
            }
            if (unchanged) {
                continue;
            }
        }

        auto* watcher = new QFutureWatcher<QByteArray>(this);
        watcher->setProperty("loomPath", path);
        connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
            const QString changedPath = watcher->property("loomPath").toString();
            const QByteArray data = watcher->result();
            watcher->deleteLater();
            handleExternalChange(changedPath, data);
        });
        watcher->setFuture(QtConcurrent::run([path] {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly)) {
                return QByteArray();
            }
            return file.readAll();
        }));
    }
}

void EditorArea::handleExternalChange(const QString& path, const QByteArray& data)
{
    OpenDocument* doc = nullptr;
    for (auto it = m_documents.begin(); it != m_documents.end(); ++it) {
        if (it->path == path) {
            doc = &it.value();
            break;
        }
    }

    if (!doc) {
        m_watcher->removePath(path);
        return;
    }

    if (!QFileInfo::exists(path)) {
        m_watcher->removePath(path);

        const QMessageBox::StandardButton answer = QMessageBox::question(
            this, tr("File Deleted"), tr("'%1' was deleted on disk.\nClose the tab?").arg(doc->title),
            QMessageBox::Yes | QMessageBox::No);

        if (answer == QMessageBox::Yes) {
            const int index = indexOf(doc->editor);
            if (index >= 0) {
                closeTab(index);
            }
        } else {
            emit statusMessage(tr("Deleted on disk: %1").arg(doc->title));
        }
        return;
    }

    const QByteArray diskHash = hashBytes(data);
    if (diskHash == doc->diskHash) {
        if (!m_watcher->files().contains(path)) {
            m_watcher->addPath(path);
        }
        return;
    }

    if (!doc->editor->document()->isModified()) {
        reloadDocument(*doc, data);
        return;
    }

    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(tr("File Changed on Disk"));
    box.setText(tr("'%1' changed on disk while you have unsaved changes.").arg(doc->title));
    box.setInformativeText(tr("Reload the disk version and lose your changes, or keep your version?"));
    QAbstractButton* reload = box.addButton(tr("Reload from Disk"), QMessageBox::DestructiveRole);
    QAbstractButton* keep = box.addButton(tr("Keep My Version"), QMessageBox::RejectRole);
    box.exec();

    if (box.clickedButton() == reload) {
        reloadDocument(*doc, data);
    } else if (box.clickedButton() == keep) {
        doc->diskHash = diskHash;
        doc->diskModified = QFileInfo(path).lastModified().toMSecsSinceEpoch();
        if (!m_watcher->files().contains(path)) {
            m_watcher->addPath(path);
        }
        emit statusMessage(tr("Kept local version of %1").arg(doc->title));
    }
}

void EditorArea::reloadDocument(OpenDocument& doc, const QByteArray& data)
{
    CodeEditor* editor = doc.editor;
    const int position = editor->textCursor().position();
    const int scrollValue = editor->verticalScrollBar()->value();

    const DecodedFile decoded = decodeFile(data);
    doc.lineEnding = data.contains("\r\n") ? QStringLiteral("CRLF") : QStringLiteral("LF");
    doc.diskHash = hashBytes(data);
    doc.encoding = decoded.encoding;
    doc.bom = decoded.bom;
    doc.diskModified = QFileInfo(doc.path).lastModified().toMSecsSinceEpoch();

    editor->setPlainText(decoded.text);
    editor->document()->setModified(false);

    QTextCursor cursor(editor->document());
    cursor.setPosition(qMin(position, qMax(0, editor->document()->characterCount() - 1)));
    editor->setTextCursor(cursor);
    editor->verticalScrollBar()->setValue(scrollValue);
    if (!doc.largeFile) {
        editor->setLanguageForPath(doc.path);
    }
    updateTabTitle(editor);
    updateGitGutter(doc);

    if (!doc.path.isEmpty() && !m_watcher->files().contains(doc.path)) {
        m_watcher->addPath(doc.path);
    }

    emit statusMessage(tr("Reloaded %1 from disk").arg(doc.title));
}

QByteArray EditorArea::readFileBytes(const QString& path, QString* errorMessage)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("Cannot open file: %1").arg(path);
        }
        return {};
    }
    return file.readAll();
}

QByteArray EditorArea::hashBytes(const QByteArray& data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256);
}

void EditorArea::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    QTabWidget::dragEnterEvent(event);
}

void EditorArea::dropEvent(QDropEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        for (const QUrl& url : event->mimeData()->urls()) {
            if (url.isLocalFile()) {
                openFile(url.toLocalFile());
            }
        }
        event->acceptProposedAction();
        return;
    }
    QTabWidget::dropEvent(event);
}

} // namespace loom
