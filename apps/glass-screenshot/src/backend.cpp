#include "backend.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <QClipboard>
#include <QGuiApplication>
#include <QImage>

namespace {
bool copyImageToClipboard(const QString& path);
QString formatBytes(qint64 bytes) {
    const char* units[] = {"B", "KB", "MB", "GB"};
    double v = double(bytes);
    int u = 0;
    while (v >= 1000.0 && u < 3) { v /= 1000.0; ++u; }
    return QString::number(v, 'f', u == 0 ? 0 : 1) + QLatin1Char(' ')
        + QString::fromLatin1(units[u]);
}
} // namespace

ShotBackend::ShotBackend(QObject* parent) : QObject(parent) {
    m_available = !QStandardPaths::findExecutable(
        QStringLiteral("spectacle")).isEmpty();
    m_status = m_available
        ? QStringLiteral("Pick a capture mode, then Capture. Saves land in ~/Pictures with a timestamp, never overwriting.")
        : QStringLiteral("Capture is unavailable on this system. You can still open an existing image or a recent capture and annotate it.");
    m_isError = !m_available;
    connect(&m_proc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus es) {
        m_busy = false;
        QString err = QString::fromUtf8(m_proc.readAllStandardError()).trimmed();
        if (m_cancelled) {
            m_cancelled = false;
            if (!m_pendingFile.isEmpty()) QFile::remove(m_pendingFile);
            setStatus(QStringLiteral("Capture cancelled. Nothing was saved."), false);
        } else if (es == QProcess::NormalExit && code == 0
                   && QFileInfo::exists(m_pendingFile)) {
            m_lastFile = m_pendingFile;
            describeLast();
            refreshRecents();
            bool copied = m_copyAfter && copyImageToClipboard(m_lastFile);
            setStatus(copied
                ? QStringLiteral("Saved to %1 and copied to the clipboard.")
                      .arg(m_lastFile)
                : m_copyAfter
                ? QStringLiteral("Saved to %1, but copying to the clipboard failed.")
                      .arg(m_lastFile)
                : QStringLiteral("Saved to %1 — annotate it, or capture again.")
                      .arg(m_lastFile), m_copyAfter && !copied);
        } else {
            if (!m_pendingFile.isEmpty()) QFile::remove(m_pendingFile);
            setStatus(QStringLiteral("Capture failed (exit %1)%2. Nothing was saved.")
                          .arg(code)
                          .arg(err.isEmpty() ? QString()
                               : QStringLiteral(": ") + err.left(300)), true);
        }
        m_pendingFile.clear();
        emit changed();
    });
    connect(&m_proc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_busy) {
            m_busy = false;
            setStatus(QStringLiteral("Could not start spectacle: ")
                      + m_proc.errorString(), true);
            emit changed();
        }
    });
    refreshRecents();
}
void ShotBackend::setStatus(const QString& text, bool error) {
    m_status = text; m_isError = error;
}
QString ShotBackend::lastName() const {
    return QFileInfo(m_lastFile).fileName();
}
void ShotBackend::describeLast() {
    QFileInfo info(m_lastFile);
    QImageReader reader(m_lastFile);
    QSize size = reader.size();
    m_lastInfo = size.isValid()
        ? QStringLiteral("%1 × %2 · %3").arg(size.width()).arg(size.height())
              .arg(formatBytes(info.size()))
        : formatBytes(info.size());
}
QString ShotBackend::expand(const QString& p) const {
    QString t = p.trimmed();
    if (t.startsWith(QStringLiteral("file://")))
        t = QUrl(t).toLocalFile();
    return t.startsWith(QStringLiteral("~/")) ? QDir::homePath() + t.mid(1) : t;
}
void ShotBackend::refreshRecents() {
    m_recents.clear();
    QDir dir(QDir::homePath() + QStringLiteral("/Pictures"));
    const QFileInfoList files = dir.entryInfoList(
        {QStringLiteral("Glass Screenshot*.png"),
         QStringLiteral("*-annotated*.png"),
         QStringLiteral("*-cropped*.png")},
        QDir::Files, QDir::Time);
    for (const QFileInfo& info : files) {
        if (m_recents.size() >= 18) break;
        m_recents << QVariantMap{
            {QStringLiteral("path"), info.absoluteFilePath()},
            {QStringLiteral("name"), info.fileName()},
            {QStringLiteral("modifiedText"),
             info.lastModified().toString(QStringLiteral("d MMM, HH:mm"))},
            {QStringLiteral("sizeText"), formatBytes(info.size())}};
    }
    emit changed();
}
namespace {
bool copyImageToClipboard(const QString& path) {
    QImage img(path);
    if (img.isNull() || !QGuiApplication::clipboard()) return false;
    QGuiApplication::clipboard()->setImage(img);
    return true;
}
} // namespace
bool ShotBackend::copyToClipboard(const QString& path) {
    bool ok = copyImageToClipboard(path);
    setStatus(ok ? QStringLiteral("Copied %1 to the clipboard.")
                       .arg(QFileInfo(path).fileName())
                 : QStringLiteral("Could not copy %1 — it is not a readable image.")
                       .arg(QFileInfo(path).fileName()), !ok);
    emit changed();
    return ok;
}
bool ShotBackend::revealInFolder(const QString& path) {
    return QDesktopServices::openUrl(
        QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}
bool ShotBackend::moveToTrash(const QString& path) {
    QString trashed;
    if (!QFile::moveToTrash(path, &trashed)) {
        setStatus(QStringLiteral("Could not move %1 to the trash — nothing was deleted.")
                      .arg(QFileInfo(path).fileName()), true);
        emit changed(); return false;
    }
    if (m_lastFile == path) { m_lastFile.clear(); m_lastInfo.clear(); }
    setStatus(QStringLiteral("Moved %1 to the trash.")
                  .arg(QFileInfo(path).fileName()), false);
    refreshRecents();
    return true;
}
void ShotBackend::capture(const QString& mode, int delaySeconds, bool copyAfter) {
    m_copyAfter = copyAfter;
    if (m_busy) {
        setStatus(QStringLiteral("A capture is already in progress — cancel it first."), true);
        emit changed(); return;
    }
    QString exe = QStandardPaths::findExecutable(QStringLiteral("spectacle"));
    m_available = !exe.isEmpty();
    if (exe.isEmpty()) {
        setStatus(QStringLiteral("Capture is unavailable on this system, so nothing was captured. Open an existing image to annotate."), true);
        emit changed(); return;
    }
    QString dir = QDir::homePath() + QStringLiteral("/Pictures");
    if (!QDir().mkpath(dir)) {
        setStatus(QStringLiteral("Could not create ") + dir, true);
        emit changed(); return;
    }
    QString stamp = QDateTime::currentDateTime()
                        .toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"));
    QString file = dir + QStringLiteral("/Glass Screenshot ") + stamp
                 + QStringLiteral(".png");
    for (int n = 2; QFileInfo::exists(file); ++n)
        file = dir + QStringLiteral("/Glass Screenshot ") + stamp
             + QStringLiteral(" ") + QString::number(n)
             + QStringLiteral(".png");
    QStringList args;
    QString label;
    if (mode == QStringLiteral("window")) {
        args << QStringLiteral("-a"); label = QStringLiteral("window");
    } else if (mode == QStringLiteral("region")) {
        args << QStringLiteral("-r"); label = QStringLiteral("region");
    } else if (mode == QStringLiteral("full")) {
        args << QStringLiteral("-f"); label = QStringLiteral("full screen");
    } else {
        setStatus(QStringLiteral("Unknown capture mode: ") + mode, true);
        emit changed(); return;
    }
    int delay = qBound(0, delaySeconds, 60);
    // spectacle's -d delay is in milliseconds, not seconds.
    if (delay > 0) args << QStringLiteral("-d") << QString::number(delay * 1000);
    args << QStringLiteral("-b") << QStringLiteral("-o") << file;
    m_pendingFile = file;
    m_busy = true; m_cancelled = false;
    setStatus(delay > 0
        ? QStringLiteral("Capturing %1 in %2 s — arrange your windows now, or cancel.")
              .arg(label).arg(delay)
        : QStringLiteral("Capturing %1…").arg(label), false);
    emit changed();
    m_proc.setStandardInputFile(QProcess::nullDevice());
    m_proc.start(exe, args);
}
void ShotBackend::cancelCapture() {
    if (!m_busy) return;
    m_cancelled = true;
    m_proc.kill();
}
bool ShotBackend::openExisting(const QString& path) {
    QString full = expand(path);
    QFileInfo info(full);
    if (!info.isFile()) {
        setStatus(QStringLiteral("No such file: ") + full, true);
        emit changed(); return false;
    }
    QImageReader reader(full);
    if (!reader.canRead()) {
        setStatus(QStringLiteral("That file is not a readable image: ") + full, true);
        emit changed(); return false;
    }
    m_lastFile = full;
    describeLast();
    setStatus(QStringLiteral("Annotating %1 — the original will not be modified.")
                  .arg(info.fileName()), false);
    emit changed(); return true;
}
QString ShotBackend::annotatedPath() const {
    if (m_lastFile.isEmpty()) return QString();
    QFileInfo info(m_lastFile);
    QString dest = info.absolutePath() + QLatin1Char('/')
                 + info.completeBaseName() + QStringLiteral("-annotated.png");
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral("-annotated-") + QString::number(n)
             + QStringLiteral(".png");
    return dest;
}
void ShotBackend::noteSaved(const QString& path, bool ok) {
    if (ok) {
        m_lastFile = path;
        describeLast();
        refreshRecents();
        setStatus(QStringLiteral("Annotated copy saved to %1").arg(path), false);
    } else {
        setStatus(QStringLiteral("Could not save annotated copy to %1").arg(path), true);
    }
    emit changed();
}
QString ShotBackend::croppedPath() const {
    if (m_lastFile.isEmpty()) return QString();
    QFileInfo info(m_lastFile);
    QString dest = info.absolutePath() + QLatin1Char('/')
                 + info.completeBaseName() + QStringLiteral("-cropped.png");
    for (int n = 2; QFileInfo::exists(dest); n++)
        dest = info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
             + QStringLiteral("-cropped-") + QString::number(n)
             + QStringLiteral(".png");
    return dest;
}
bool ShotBackend::cropToFile(const QString& srcPath, const QString& destPath,
                             double nx, double ny, double nw, double nh,
                             bool deleteSource) {
    QImage src(srcPath);
    if (src.isNull() || destPath.isEmpty()) return false;
    // Clamp the normalised rect into the image; a degenerate rect
    // (under one source pixel) is a failure, never a 0-size file.
    const double x0 = qBound(0.0, nx, 1.0), y0 = qBound(0.0, ny, 1.0);
    const double x1 = qBound(x0, nx + nw, 1.0), y1 = qBound(y0, ny + nh, 1.0);
    const QRect rect(qRound(x0 * src.width()), qRound(y0 * src.height()),
                     qRound((x1 - x0) * src.width()),
                     qRound((y1 - y0) * src.height()));
    if (rect.width() < 1 || rect.height() < 1) return false;
    if (!src.copy(rect).save(destPath, "PNG")) return false;
    if (deleteSource && srcPath != destPath) QFile::remove(srcPath);
    return true;
}
void ShotBackend::noteCropped(const QString& path, bool ok) {
    if (ok) {
        m_lastFile = path;
        describeLast();
        refreshRecents();
        setStatus(QStringLiteral("Cropped copy saved to %1 — the original is untouched.")
                      .arg(path), false);
    } else {
        setStatus(QStringLiteral("Could not save cropped copy to %1 — nothing was changed.")
                      .arg(path), true);
    }
    emit changed();
}
void ShotBackend::openPictures() {
    QString dir = QDir::homePath() + QStringLiteral("/Pictures");
    QDir().mkpath(dir);
    if (!QDesktopServices::openUrl(QUrl::fromLocalFile(dir))) {
        setStatus(QStringLiteral("Could not open %1 — no file manager answered.").arg(dir), true);
        emit changed();
    }
}
