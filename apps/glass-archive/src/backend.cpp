#include "backend.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <QSet>

namespace {
QString formatBytes(qint64 bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB", "PB"};
    double v = double(bytes);
    int u = 0;
    while (v >= 1000.0 && u < 5) { v /= 1000.0; ++u; }
    return QString::number(v, 'f', u == 0 ? 0 : 1) + QLatin1Char(' ')
        + QString::fromLatin1(units[u]);
}
QString kindOf(const QString& name, bool folder, bool link) {
    if (folder) return QStringLiteral("Folder");
    if (link) return QStringLiteral("Link");
    QString ext = QFileInfo(name).suffix().toLower();
    if (ext.isEmpty()) return QStringLiteral("File");
    return ext.toUpper() + QStringLiteral(" file");
}
// A path is unsafe when it is absolute (POSIX, backslash or drive
// letter) or any component is "..". Backslashes count as separators
// so "..\evil" cannot slip past a POSIX-only check.
bool pathUnsafe(const QString& raw) {
    QString e = raw.trimmed();
    if (e.isEmpty()) return true;
    if (e.startsWith(QLatin1Char('/')) || e.startsWith(QLatin1Char('\\')))
        return true;
    if (e.size() >= 2 && e.at(1) == QLatin1Char(':')
        && e.at(0).isLetter())
        return true;
    const QStringList parts = e.split(QRegularExpression(QStringLiteral("[/\\\\]")));
    return parts.contains(QStringLiteral(".."));
}
} // namespace

ArchiveBackend::ArchiveBackend(QObject* parent) : QObject(parent),
    m_status(QStringLiteral("Drop an archive to see its contents, or drop files to create one.")) {
    connect(&m_proc, &QProcess::readyReadStandardOutput, this, [this] {
        QString chunk = QString::fromUtf8(m_proc.readAllStandardOutput());
        m_outBuffer += chunk;
        m_progressLines += chunk.count(QLatin1Char('\n'));
        // 7z reports real percents with -bsp1; other tools report lines.
        static const QRegularExpression pct(QStringLiteral("(\\d{1,3})%"));
        auto it = pct.globalMatch(chunk);
        while (it.hasNext()) m_progressPercent = qMin(100, it.next().captured(1).toInt());
        emit changed();
    });
    connect(&m_proc, &QProcess::readyReadStandardError, this, [this] {
        m_errBuffer += QString::fromUtf8(m_proc.readAllStandardError());
    });
    connect(&m_proc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus es) {
        m_busy = false;
        m_outBuffer += QString::fromUtf8(m_proc.readAllStandardOutput());
        m_errBuffer += QString::fromUtf8(m_proc.readAllStandardError());
        QString err = m_errBuffer.trimmed();
        Job job = m_jobKind;
        m_jobKind = Job::None;
        if (m_cancelled) {
            m_cancelled = false;
            if (job == Job::Create && !m_partialPath.isEmpty()) {
                QFile::remove(m_partialPath);
                setStatus(QStringLiteral("%1 cancelled — the partial archive was removed.")
                              .arg(m_job), false);
            } else if (job == Job::Extract) {
                setStatus(QStringLiteral("%1 cancelled — files already written remain in the destination folder.")
                              .arg(m_job), true);
            } else {
                setStatus(QStringLiteral("%1 cancelled.").arg(m_job), false);
            }
        } else if (es != QProcess::NormalExit || code != 0) {
            QString detail = err.isEmpty() ? QString()
                : QStringLiteral(": ") + err.left(400);
            if (job == Job::Create && !m_partialPath.isEmpty()
                && QFile::remove(m_partialPath))
                detail += QStringLiteral(" The partial archive was removed.");
            if (job == Job::Extract)
                detail += QStringLiteral(" Files already written remain in the destination folder.");
            if (job == Job::List) { m_rows.clear(); m_entries.clear(); m_unsafeCount = 0; }
            setStatus(QStringLiteral("%1 failed (exit %2)%3")
                          .arg(m_job).arg(code).arg(detail), true);
        } else if (job == Job::List) {
            qint64 total = 0;
            m_unsafeCount = parseListing(formatOf(m_pendingArchive), m_outBuffer,
                                         m_rows, m_entries, total);
            m_totalText = formatBytes(total);
            QFileInfo info(m_pendingArchive);
            m_archiveName = info.fileName();
            m_archiveInfo = QStringLiteral("%1 · %2 on disk")
                .arg(formatOf(m_pendingArchive).toUpper(), formatBytes(info.size()));
            if (m_unsafeCount > 0)
                setStatus(QStringLiteral("%1 entries, %2 uncompressed. %3 entr%4 unsafe — extract will refuse this archive.")
                              .arg(m_rows.size()).arg(m_totalText)
                              .arg(m_unsafeCount)
                              .arg(m_unsafeCount == 1 ? QStringLiteral("y is")
                                                      : QStringLiteral("ies are")), true);
            else
                setStatus(QStringLiteral("%1 entries, %2 uncompressed. Extract checks every path again before writing.")
                              .arg(m_rows.size()).arg(m_totalText), false);
        } else {
            setStatus(m_success, false);
            if (job == Job::Create) {
                // Show the new archive's contents right away.
                QString created = m_partialPath;
                m_partialPath.clear();
                emit changed();
                list(created);
                return;
            }
        }
        m_partialPath.clear();
        emit changed();
    });
    connect(&m_proc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_busy = false; m_jobKind = Job::None;
            setStatus(QStringLiteral("Could not start archive tool: ")
                      + m_proc.errorString(), true);
            emit changed();
        }
    });
}
void ArchiveBackend::setStatus(const QString& text, bool error) {
    m_status = text; m_isError = error;
}
QString ArchiveBackend::expand(const QString& p) const {
    QString t = p.trimmed();
    if (t.startsWith(QStringLiteral("file://")))
        t = QUrl(t).toLocalFile();
    return t.startsWith(QStringLiteral("~/")) ? QDir::homePath() + t.mid(1) : t;
}
QString ArchiveBackend::formatOf(const QString& path) const {
    QString lower = path.toLower();
    if (lower.endsWith(QStringLiteral(".zip"))) return QStringLiteral("zip");
    if (lower.endsWith(QStringLiteral(".tar")) || lower.contains(QStringLiteral(".tar."))
        || lower.endsWith(QStringLiteral(".tgz"))) return QStringLiteral("tar");
    return QStringLiteral("7z");
}
bool ArchiveBackend::isArchivePath(const QString& path) const {
    QString lower = expand(path).toLower();
    static const QStringList exts = {
        QStringLiteral(".zip"), QStringLiteral(".tar"),
        QStringLiteral(".tar.gz"), QStringLiteral(".tgz"),
        QStringLiteral(".tar.xz"), QStringLiteral(".tar.bz2"),
        QStringLiteral(".7z"), QStringLiteral(".rar")};
    for (const QString& e : exts) if (lower.endsWith(e)) return true;
    return false;
}
bool ArchiveBackend::toolFor(const QString& path, QString& exe,
                             QStringList& listArgs, QStringList& extractArgs,
                             const QString& dest) const {
