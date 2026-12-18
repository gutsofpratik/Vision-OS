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
         QStringLiteral("*-annotated*.png")},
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
