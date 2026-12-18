#include "filesmodel.h"
#include <QClipboard>
#include <QDesktopServices>
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QMimeData>
#include <QLocale>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <QCryptographicHash>
#include <QDateTime>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QtEndian>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <sys/xattr.h>

static const char* kTagXattr = "user.glass.tags";
static bool isImageSuffix(const QString& suffix) {
    static const QSet<QString> exts = {QStringLiteral("png"), QStringLiteral("jpg"),
        QStringLiteral("jpeg"), QStringLiteral("gif"), QStringLiteral("webp"),
        QStringLiteral("bmp"), QStringLiteral("svg"), QStringLiteral("avif")};
    return exts.contains(suffix.toLower());
}
static QString kindOf(const QFileInfo& fi) {
    if (fi.isDir()) return QStringLiteral("Folder");
    const QString e = fi.suffix().toLower();
    if (isImageSuffix(e)) return QStringLiteral("Image");
    if (e == "pdf") return QStringLiteral("PDF Document");
    if (QStringList{"mp3","wav","flac","ogg","m4a","aac"}.contains(e)) return QStringLiteral("Audio");
    if (QStringList{"mp4","mkv","mov","webm","avi"}.contains(e)) return QStringLiteral("Video");
    if (QStringList{"zip","tar","gz","xz","7z","rar","bz2","zst"}.contains(e)) return QStringLiteral("Archive");
    if (QStringList{"txt","md","rtf","log"}.contains(e)) return QStringLiteral("Text");
    if (QStringList{"cpp","h","qml","py","js","ts","rs","go","java","c","sh","html","css","json"}.contains(e)) return QStringLiteral("Code");
    if (QStringList{"doc","docx","odt","pages"}.contains(e)) return QStringLiteral("Document");
    if (QStringList{"xls","xlsx","ods","csv"}.contains(e)) return QStringLiteral("Spreadsheet");
    if (QStringList{"ppt","pptx","odp"}.contains(e)) return QStringLiteral("Presentation");
    if (QStringList{"apk","exe","msi","dmg","appimage","deb","rpm","flatpak"}.contains(e)) return QStringLiteral("Application");
    return e.isEmpty() ? QStringLiteral("File") : e.toUpper() + QStringLiteral(" File");
}
static QString humanSize(const QFileInfo& fi) {
    if (fi.isDir()) return QStringLiteral("—");
    if (fi.size() == 1) return QStringLiteral("1 byte");
    return QLocale().formattedDataSize(fi.size());
}

FilesModel::FilesModel(QObject* parent)
    : QAbstractListModel(parent), m_dir(QDir::homePath()) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    const QString mode = s.value(QStringLiteral("viewMode"),
                                 QStringLiteral("list")).toString();
    if (mode == QStringLiteral("columns") || mode == QStringLiteral("gallery")
        || mode == QStringLiteral("icons"))
        m_viewMode = mode;
    m_sortKey = s.value(QStringLiteral("sortKey"), QStringLiteral("name")).toString();
    m_sortAscending = s.value(QStringLiteral("sortAscending"), true).toBool();
    m_showHidden = s.value(QStringLiteral("showHidden"), false).toBool();
    rebuildTagIndex();
    reload();
}
int FilesModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_entries.size());
}
QHash<int, QByteArray> FilesModel::roleNames() const {
    return {{NameRole, "name"}, {PathRole, "path"}, {IsDirRole, "isDir"},
            {SizeRole, "size"}, {ModifiedRole, "modified"},
            {SuffixRole, "suffix"}, {IsImageRole, "isImage"},
            {TagsRole, "tags"}, {KindRole, "kind"}, {SizeBytesRole, "sizeBytes"}};
}
QVariant FilesModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_entries.size()) return {};
    const QFileInfo& fi = m_entries.at(index.row());
    switch (role) {
    case NameRole: return fi.fileName();
    case PathRole: return fi.absoluteFilePath();
    case IsDirRole: return fi.isDir();
    case SizeRole: return humanSize(fi);
    case ModifiedRole: return fi.lastModified().toString("d MMM yyyy, h:mm AP");
    case SuffixRole: return fi.suffix();
    case IsImageRole: return !fi.isDir() && isImageSuffix(fi.suffix());
    case TagsRole: return readTags(fi.absoluteFilePath());
    case KindRole: return kindOf(fi);
    case SizeBytesRole: return fi.isDir() ? qint64(-1) : fi.size();
    default: return {};
    }
}
void FilesModel::reload() {
    beginResetModel();
    m_entries.clear();
    if (m_special == QStringLiteral("recents")) {
        QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
        for (const QString& pth : s.value(QStringLiteral("recentPaths")).toStringList()) {
            QFileInfo fi(pth);
            if (!fi.exists()) continue;
            if (!m_filter.isEmpty() && !fi.fileName().contains(m_filter, Qt::CaseInsensitive)) continue;
            m_entries.append(fi);
        }
    } else if (!m_tagFilter.isEmpty()) {
        // Tag mode: the verified index, filtered by the live xattr.
        QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
        const QStringList indexed =
            s.value(QStringLiteral("taggedPaths")).toStringList();
        for (const QString& p : indexed) {
            QFileInfo fi(p);
            if (!fi.exists()) continue;
            if (!readTags(p).contains(m_tagFilter)) continue;
            if (!m_filter.isEmpty() &&
                !fi.fileName().contains(m_filter, Qt::CaseInsensitive)) continue;
            m_entries.append(fi);
        }
        std::sort(m_entries.begin(), m_entries.end(),
                  [](const QFileInfo& a, const QFileInfo& b) {
            if (a.isDir() != b.isDir()) return a.isDir();
            return a.fileName().toLower() < b.fileName().toLower();
        });
    } else {
        if (m_searchRecursive && !m_filter.isEmpty()) {
            QDirIterator it(m_dir.absolutePath(),
                            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
                            QDirIterator::Subdirectories);
            while (it.hasNext() && m_entries.size() < 2000) {
                it.next(); const QFileInfo fi = it.fileInfo();
                if (!m_showHidden && fi.fileName().startsWith(QLatin1Char('.'))) continue;
                if (fi.fileName().contains(m_filter, Qt::CaseInsensitive))
                    m_entries.append(fi);
            }
        } else {
            const QFileInfoList all = m_dir.entryInfoList(
                QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
                QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
            for (const QFileInfo& fi : all) {
                if (!m_showHidden && fi.fileName().startsWith(QLatin1Char('.'))) continue;
                if (!m_filter.isEmpty() &&
                    !fi.fileName().contains(m_filter, Qt::CaseInsensitive)) continue;
                m_entries.append(fi);
            }
        }
    }
    if (m_special != QStringLiteral("recents")) sortEntries();
    endResetModel();
    emit pathChanged();
}
void FilesModel::setFilter(const QString& f) {
    if (m_filter == f) return; m_filter = f; emit filterChanged(); reload();
}
void FilesModel::setViewMode(const QString& mode) {
    if (mode != QStringLiteral("list") && mode != QStringLiteral("columns") &&
        mode != QStringLiteral("gallery") && mode != QStringLiteral("icons")) return;
    if (m_viewMode == mode) return;
    m_viewMode = mode;
