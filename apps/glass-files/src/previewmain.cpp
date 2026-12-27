// Vision OS system document viewer (glass-preview).
//
// Not an app: no Launcher/Search/Dock entry (the desktop entry
// is NoDisplay=true), no package of its own -- it ships inside
// glass-files beside glass-file-portal, the same system-binary
// pattern. Files double-click, Space Quick Look's Open button,
// xdg-open and every other mimeapps default route here for
// PDF / Office / ODF / EPUB / text / image / archive-listing
// types (profile mimeapps.list). The window is a normal
// first-party glass window while a document is open; closing
// it leaves nothing behind in any app list.
#include <QClipboard>
#include <QCryptographicHash>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QLockFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTemporaryDir>
#include <memory>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include "docview.h"
#include "glassfont.h"
#include "glassscreenshot.h"
#include <glasspreferences.h>

class PreviewBackend : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool ok READ ok NOTIFY changed)
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
    Q_PROPERTY(QString note READ note NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString path READ path NOTIFY changed)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY changed)
    Q_PROPERTY(bool truncated READ truncated NOTIFY changed)
    Q_PROPERTY(bool fileGone READ fileGone NOTIFY changed)
    Q_PROPERTY(QVariantList sections READ sections NOTIFY changed)
public:
    explicit PreviewBackend(QObject* parent = nullptr)
        : QObject(parent) {}

    void open(const QString& path) {
        m_path = path;
        m_doc = DocView::load(path);
        // batch1147 F10: notice replace/delete while open and
        // a second open of the same file asking to raise us.
        if (!path.isEmpty()) {
            m_watcher.addPath(path);
            m_watcher.addPath(QFileInfo(path).absolutePath());
            const QString raise = raiseFilePath(path);
            QFile rf(raise);
            if (!rf.exists() && rf.open(QIODevice::WriteOnly))
                rf.write("0");
            m_watcher.addPath(raise);
            connect(&m_watcher, &QFileSystemWatcher::fileChanged,
                    this, [this](const QString& changedPath) {
                if (changedPath == raiseFilePath(m_path)) {
                    emit raiseRequested();
                    return;
                }
                m_reloadTimer.start(300);
            });
            connect(&m_watcher,
                    &QFileSystemWatcher::directoryChanged,
                    this, [this] { m_reloadTimer.start(300); });
            m_reloadTimer.setSingleShot(true);
            connect(&m_reloadTimer, &QTimer::timeout, this,
                    [this] { reload(); });
        }
        emit changed();
    }
    bool fileGone() const {
        return !m_path.isEmpty() && !QFileInfo::exists(m_path);
    }
    static QString stateKey(const QString& path) {
        return QString::fromLatin1(QCryptographicHash::hash(
            QFileInfo(path).absoluteFilePath().toUtf8(),
            QCryptographicHash::Sha256).toHex().left(32));
    }
    static QString raiseFilePath(const QString& path) {
        QString dir = QStandardPaths::writableLocation(
            QStandardPaths::RuntimeLocation);
        if (dir.isEmpty()) dir = QDir::tempPath();
        return dir + QStringLiteral("/glass-preview-")
            + stateKey(path) + QStringLiteral(".raise");
    }
    void reload() {
        if (m_path.isEmpty()) return;
        // Editors replace via rename: re-arm the watch.
        if (QFileInfo::exists(m_path)
                && !m_watcher.files().contains(m_path))
            m_watcher.addPath(m_path);
        m_doc = DocView::load(m_path);
        m_pageCache.clear();
        emit changed();
        emit fileChanged();
    }
    Q_INVOKABLE void copyText(const QString& text) {
        if (auto* cb = QGuiApplication::clipboard())
            cb->setText(text);
    }
    Q_INVOKABLE void saveViewState(int page, int dpi,
                                   double scrollY) {
        if (m_path.isEmpty()) return;
        QSettings s(QStringLiteral("GlassOS"),
                    QStringLiteral("glass-preview"));
        const QString k = stateKey(m_path);
        s.setValue(k + QStringLiteral("/page"), page);
        s.setValue(k + QStringLiteral("/dpi"), dpi);
        s.setValue(k + QStringLiteral("/scrollY"), scrollY);
    }
    Q_INVOKABLE QVariantMap viewState() const {
        QVariantMap out;
        if (m_path.isEmpty()) return out;
        QSettings s(QStringLiteral("GlassOS"),
                    QStringLiteral("glass-preview"));
        const QString k = stateKey(m_path);
        if (s.contains(k + QStringLiteral("/page"))) {
            out[QStringLiteral("page")] =
                s.value(k + QStringLiteral("/page"));
            out[QStringLiteral("dpi")] =
                s.value(k + QStringLiteral("/dpi"));
            out[QStringLiteral("scrollY")] =
                s.value(k + QStringLiteral("/scrollY"));
        }
        return out;
    }
    bool ok() const { return m_doc.ok; }
    QString kind() const { return m_doc.kind; }
    QString title() const { return m_doc.title; }
    QString fileName() const {
        return QFileInfo(m_path).fileName();
    }
    QString note() const { return m_doc.note; }
    QString error() const { return m_doc.error; }
    QString path() const { return m_path; }
    int pageCount() const { return m_doc.pageCount; }
    bool truncated() const { return m_doc.truncated; }
    QVariantList sections() const {
        QVariantList out;
        for (const auto& s : m_doc.sections)
            out.append(QVariantMap{
                {QStringLiteral("heading"), s.heading},
                {QStringLiteral("lines"), s.lines}});
        return out;
    }
    // Render one PDF page to a cached temp PNG; returns its
    // file URL, or "" with the exact error in `error` via
    // pageError(). Cache key includes mtime+size so a replaced
    // file never shows a stale page.
    Q_INVOKABLE QString renderPage(int page, int dpi) {
        const QFileInfo fi(m_path);
        const QString key = QStringLiteral("%1-%2-%3-%4")
            .arg(fi.size())
            .arg(fi.lastModified().toMSecsSinceEpoch())
            .arg(page).arg(dpi);
        const auto cached = m_pageCache.constFind(key);
        if (cached != m_pageCache.constEnd()) return cached.value();
        if (!m_tmp.isValid()) {
            m_pageError = tr("Could not create a temporary "
                             "folder for page rendering.");
            return {};
        }
        const QString out = m_tmp.filePath(
            QStringLiteral("page-%1-%2.png").arg(page).arg(dpi));
        QString err;
        if (!DocView::renderPdfPage(m_path, page, dpi, out, &err)) {
            m_pageError = err;
            return {};
        }
        const QString url = QUrl::fromLocalFile(out).toString();
        m_pageCache.insert(key, url);
        return url;
    }
    Q_INVOKABLE QString pageError() const { return m_pageError; }
    Q_INVOKABLE QString fileUrl() const {
        return QUrl::fromLocalFile(m_path).toString();
    }
signals:
    void changed();
    void fileChanged();
    void raiseRequested();
private:
    QString m_path;
    QString m_pageError;
    DocView::Document m_doc;
    QTemporaryDir m_tmp;
    QHash<QString, QString> m_pageCache;
    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;
};

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    glassApplyVisionFont();
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-preview"));
    // Desktop-file name matches the NoDisplay handler entry so
    // KWin/app-menu identity is the viewer, never a launcher app.
    app.setDesktopFileName(QStringLiteral("org.glassos.Preview"));
    PreviewBackend backend;
    const QStringList args = app.arguments();
    const QString first = args.size() > 1 ? args.at(1) : QString();
    // batch1147 F10: extra files each get their own window
    // instead of being silently ignored.
    for (int i = 2; i < args.size(); ++i)
        QProcess::startDetached(app.applicationFilePath(),
                                {args.at(i)});
    // Same file opened twice raises the existing window
    // (per-file lock; the loser touches the raise file the
    // winner watches, then exits).
    std::unique_ptr<QLockFile> lock;
    if (!first.isEmpty()) {
        QString dir = QStandardPaths::writableLocation(
            QStandardPaths::RuntimeLocation);
        if (dir.isEmpty()) dir = QDir::tempPath();
        lock = std::make_unique<QLockFile>(
            dir + QStringLiteral("/glass-preview-")
            + PreviewBackend::stateKey(first)
            + QStringLiteral(".lock"));
        lock->setStaleLockTime(0);
        if (!lock->tryLock(0)) {
            QFile rf(PreviewBackend::raiseFilePath(first));
            if (rf.open(QIODevice::WriteOnly | QIODevice::Append))
                rf.write("1");
            return 0;
        }
    }
    backend.open(first);
    QQmlApplicationEngine engine;
    // "Preview" alone collides with a QtQuick attached
    // property in QML scope; the context name is DocPreview.
    engine.rootContext()->setContextProperty(
        QStringLiteral("DocPreview"), &backend);
    engine.addImportPath(QStringLiteral("qrc:/"));
    engine.load(QUrl(QStringLiteral("qrc:/GlassFiles/qml/Preview.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    return app.exec();
}

#include "previewmain.moc"
