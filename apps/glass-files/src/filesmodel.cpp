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
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    s.setValue(QStringLiteral("viewMode"), mode);
    emit viewModeChanged();
}
void FilesModel::navigate(const QString& path) {
    QDir next(path);
    if (!next.exists()) {
        emit error(tr("That folder does not exist: %1").arg(path));
        return;
    }
    if (m_tagFilter.isEmpty() && m_special.isEmpty()
        && next.absolutePath() != m_dir.absolutePath()) {
        m_back.append(m_dir.absolutePath());
        m_forward.clear();
    }
    m_dir = next;
    m_tagFilter.clear(); m_special.clear();
    reload();
}
void FilesModel::openIndex(int row) {
    if (row < 0 || row >= m_entries.size()) return;
    openPath(m_entries.at(row).absoluteFilePath());
}
void FilesModel::openPath(const QString& path) {
    const QFileInfo fi(path);
    if (!fi.exists()) { emit error(tr("That item no longer exists: %1").arg(path)); return; }
    if (fi.isDir()) navigate(fi.absoluteFilePath());
    else {
        QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
        QStringList rec = s.value(QStringLiteral("recentPaths")).toStringList();
        rec.removeAll(fi.absoluteFilePath());
        rec.prepend(fi.absoluteFilePath());
        while (rec.size() > 40) rec.removeLast();
        s.setValue(QStringLiteral("recentPaths"), rec);
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath())))
            emit error(tr("No default app could open %1.").arg(fi.fileName()));
    }
}
void FilesModel::goUp() {
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty()) {
        m_tagFilter.clear(); m_special.clear(); reload(); return;
    }
    QDir up = m_dir;
    if (up.cdUp()) navigate(up.absolutePath());
}
void FilesModel::goBack() {
    if (!m_tagFilter.isEmpty() || !m_special.isEmpty()) {
        m_tagFilter.clear(); m_special.clear(); reload(); return;
    }
    if (m_back.isEmpty()) return;
    m_forward.append(m_dir.absolutePath());
    m_dir = QDir(m_back.takeLast()); reload();
}
void FilesModel::goForward() {
    if (m_forward.isEmpty()) return;
    m_back.append(m_dir.absolutePath());
    m_dir = QDir(m_forward.takeLast());
    m_tagFilter.clear(); m_special.clear(); reload();
}
void FilesModel::showRecents() {
    m_special = QStringLiteral("recents"); m_tagFilter.clear(); reload();
}
void FilesModel::setSortKey(const QString& k) {
    if (m_sortKey == k) return; m_sortKey = k;
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-files"))
        .setValue(QStringLiteral("sortKey"), k);
    emit sortChanged(); reload();
}
void FilesModel::setSortAscending(bool a) {
    if (m_sortAscending == a) return; m_sortAscending = a;
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-files"))
        .setValue(QStringLiteral("sortAscending"), a);
    emit sortChanged(); reload();
}
void FilesModel::setShowHidden(bool v) {
    if (m_showHidden == v) return; m_showHidden = v;
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-files"))
        .setValue(QStringLiteral("showHidden"), v);
    emit showHiddenChanged(); reload();
}
void FilesModel::setSearchRecursive(bool v) {
    if (m_searchRecursive == v) return; m_searchRecursive = v;
    emit filterChanged(); reload();
}
void FilesModel::sortEntries() {
    const QString key = m_sortKey; const bool asc = m_sortAscending;
    std::stable_sort(m_entries.begin(), m_entries.end(),
        [&](const QFileInfo& a, const QFileInfo& b) {
            if (key == QStringLiteral("name") && a.isDir() != b.isDir())
                return a.isDir();
            int cmp = 0;
            if (key == QStringLiteral("size"))
                cmp = (a.size() < b.size()) ? -1 : (a.size() > b.size() ? 1 : 0);
            else if (key == QStringLiteral("modified"))
                cmp = (a.lastModified() < b.lastModified()) ? -1
                    : (a.lastModified() > b.lastModified() ? 1 : 0);
            else if (key == QStringLiteral("kind"))
                cmp = kindOf(a).compare(kindOf(b), Qt::CaseInsensitive);
            if (cmp == 0)
                cmp = a.fileName().compare(b.fileName(), Qt::CaseInsensitive);
            return asc ? cmp < 0 : cmp > 0;
        });
}
void FilesModel::goHome() { navigate(QDir::homePath()); }
QString FilesModel::standardPath(const QString& kind) const {
    using SP = QStandardPaths;
    if (kind == QStringLiteral("home")) return QDir::homePath();
    if (kind == QStringLiteral("computer")) return QStringLiteral("/");
    if (kind == QStringLiteral("applications"))
        return QStringLiteral("/usr/share/applications");
    if (kind == QStringLiteral("documents"))
        return SP::writableLocation(SP::DocumentsLocation);
    if (kind == QStringLiteral("downloads"))
        return SP::writableLocation(SP::DownloadLocation);
    if (kind == QStringLiteral("desktop"))
        return SP::writableLocation(SP::DesktopLocation);
    if (kind == QStringLiteral("pictures"))
        return SP::writableLocation(SP::PicturesLocation);
    if (kind == QStringLiteral("music"))
        return SP::writableLocation(SP::MusicLocation);
    if (kind == QStringLiteral("movies"))
        return SP::writableLocation(SP::MoviesLocation);
    if (kind == QStringLiteral("trash"))
        // Freedesktop trash files dir; QStandardPaths has no TrashLocation.
        return SP::writableLocation(SP::GenericDataLocation) +
               QStringLiteral("/Trash/files");
    return {};
}
void FilesModel::navigateStandard(const QString& kind) {
    const QString p = standardPath(kind);
    if (p.isEmpty() || !QDir(p).exists()) {
        emit error(tr("That location does not exist yet: %1")
                       .arg(p.isEmpty() ? kind : p));
        return;
    }
    navigate(p);
}
bool FilesModel::createFolder(const QString& name) {
    const QString actual = uniqueName(name.trimmed().isEmpty()
        ? tr("untitled folder") : name.trimmed());
    if (!m_dir.mkdir(actual)) {
        emit error(tr("Could not create that folder in %1.").arg(path()));
        return false;
    }
    pushUndo(tr("New Folder"), {QString()}, {m_dir.filePath(actual)});
    reload(); return true;
}
bool FilesModel::renameIndex(int row, const QString& newName) {
    if (row < 0 || row >= m_entries.size() || newName.trimmed().isEmpty())
        return false;
    if (newName.contains(QLatin1Char('/')) || newName.trimmed() == QStringLiteral(".")
        || newName.trimmed() == QStringLiteral("..")) {
        emit error(tr("A name cannot contain \u201c/\u201d."));
        return false;
    }
    const QString oldPath = m_entries.at(row).absoluteFilePath();
    const QString newPath = QFileInfo(oldPath).absoluteDir().filePath(newName);
    if (!QFile::rename(oldPath, newPath)) {
        emit error(tr("Could not rename that item to %1.").arg(newName));
        return false;
    }
    // Tags ride in the xattr, so they survive; only the index moves.
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    QStringList indexed = s.value(QStringLiteral("taggedPaths")).toStringList();
    if (indexed.removeAll(oldPath) > 0) {
        indexed.append(newPath);
        s.setValue(QStringLiteral("taggedPaths"), indexed);
    }
    pushUndo(tr("Rename"), {oldPath}, {newPath});
    reload(); return true;
}
bool FilesModel::trashIndex(int row) {
    if (row < 0 || row >= m_entries.size()) return false;
    const QString p = m_entries.at(row).absoluteFilePath();
    if (!QFile::moveToTrash(p)) {
        emit error(tr("Could not move that item to Trash: %1").arg(p));
        return false;
    }
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-files"));
    QStringList indexed = s.value(QStringLiteral("taggedPaths")).toStringList();
    if (indexed.removeAll(p) > 0) {
        s.setValue(QStringLiteral("taggedPaths"), indexed);
        rebuildTagIndex();
    }
    reload(); return true;
}
QString FilesModel::infoFor(int row) const {
    if (row < 0 || row >= m_entries.size()) return {};
    const QFileInfo& fi = m_entries.at(row);
    const QStringList tags = readTags(fi.absoluteFilePath());
    QString text = tr("Name: %1\nKind: %2\nSize: %3\nModified: %4\nWhere: %5")
        .arg(fi.fileName(),
             fi.isDir() ? tr("Folder")
                        : (fi.suffix().isEmpty() ? tr("File") : fi.suffix()),
             humanSize(fi),
             fi.lastModified().toString("d MMM yyyy, h:mm AP"),
             fi.absolutePath());
    if (fi.birthTime().isValid())
        text += tr("\nCreated: %1")
                    .arg(fi.birthTime().toString("d MMM yyyy, h:mm AP"));
    text += tr("\nTags: %1")
                .arg(tags.isEmpty() ? tr("none") : tags.join(QStringLiteral(", ")));
    return text;
}
QString FilesModel::fileUrl(const QString& path) const {
    return QUrl::fromLocalFile(path).toString();
}
QVariantList FilesModel::entriesFor(const QString& path) const {
    QVariantList rows;
    const QDir dir(path);
    if (!dir.exists()) return rows;
    const QFileInfoList all = dir.entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden,
        QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& fi : all) {
        if (!m_showHidden && fi.fileName().startsWith(QLatin1Char('.'))) continue;
        if (!m_filter.isEmpty() &&
            !fi.fileName().contains(m_filter, Qt::CaseInsensitive)) continue;
        QVariantMap m;
        m[QStringLiteral("name")] = fi.fileName();
        m[QStringLiteral("path")] = fi.absoluteFilePath();
        m[QStringLiteral("isDir")] = fi.isDir();
        m[QStringLiteral("size")] = humanSize(fi);
        m[QStringLiteral("modified")] =
            fi.lastModified().toString("d MMM yyyy, h:mm AP");
        m[QStringLiteral("suffix")] = fi.suffix();
        m[QStringLiteral("isImage")] = !fi.isDir() && isImageSuffix(fi.suffix());
        m[QStringLiteral("tags")] = readTags(fi.absoluteFilePath());
        m[QStringLiteral("kind")] = kindOf(fi);
        rows.append(m);
    }
    return rows;
}


QString FilesModel::uniqueName(const QString& base) const {
    return QFileInfo(uniquePathIn(m_dir.absolutePath(), base)).fileName();
}
QString FilesModel::uniquePathIn(const QString& dirPath, const QString& name) const {
    QDir dir(dirPath);
    if (!QFileInfo::exists(dir.filePath(name))) return dir.filePath(name);
    const QFileInfo fi(name);
    const QString stem = fi.completeBaseName().isEmpty() ? name : fi.completeBaseName();
    const QString ext = fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix();
    for (int i = 2; i < 10000; ++i) {
        const QString cand = dir.filePath(
            QStringLiteral("%1 %2%3").arg(stem).arg(i).arg(ext));
        if (!QFileInfo::exists(cand)) return cand;
    }
    return dir.filePath(name);
}
bool FilesModel::copyRecursively(const QString& src, const QString& dst) const {
    const QFileInfo fi(src);
    if (!fi.isDir()) return QFile::copy(src, dst);
    if (!QDir().mkpath(dst)) return false;
    const QFileInfoList kids = QDir(src).entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo& k : kids)
        if (!copyRecursively(k.absoluteFilePath(),
                             QDir(dst).filePath(k.fileName()))) return false;
    return true;
}
bool FilesModel::duplicateIndex(int row) {
    if (row < 0 || row >= m_entries.size()) return false;
    const QFileInfo fi = m_entries.at(row);
    const QString copyName = fi.isDir()
        ? fi.fileName() + tr(" copy")
        : (fi.completeBaseName() + tr(" copy")
           + (fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix()));
    const QString dst = uniquePathIn(fi.absolutePath(), copyName);
    if (!copyRecursively(fi.absoluteFilePath(), dst)) {
        emit error(tr("Could not duplicate %1.").arg(fi.fileName()));
        return false;
    }
    reload(); return true;
}
bool FilesModel::trashPaths(const QStringList& paths) {
    bool ok = true;
    QStringList from, to;
    for (const QString& pth : paths) {
        QString trashed;
        if (!QFile::moveToTrash(pth, &trashed)) {
            emit error(tr("Could not move to Trash: %1").arg(pth)); ok = false;
        } else if (!trashed.isEmpty()) { from.append(pth); to.append(trashed); }
    }
    if (!from.isEmpty()) pushUndo(tr("Move to Trash"), from, to);
    reload(); return ok;
}
bool FilesModel::clipboardHasFiles() const {
    const QMimeData* md = QGuiApplication::clipboard()->mimeData();
    return md && md->hasUrls();
}
void FilesModel::copyPaths(const QStringList& paths, bool cut) {
    QList<QUrl> urls;
    for (const QString& pth : paths)
        if (!pth.isEmpty()) urls.append(QUrl::fromLocalFile(pth));
    if (urls.isEmpty()) return;
    auto* md = new QMimeData;
    md->setUrls(urls);
    // GNOME/KDE cut convention so other file managers honour the move:
    // "cut\n" then every URL, newline-separated.
    QByteArray gnome(cut ? "cut" : "copy");
    for (const QUrl& u : urls) gnome += "\n" + u.toString().toUtf8();
    md->setData(QStringLiteral("x-special/gnome-copied-files"), gnome);
    QGuiApplication::clipboard()->setMimeData(md);
    m_clipboardCut = cut;
    emit clipboardChanged();
}
bool FilesModel::pasteHere() {
    const QMimeData* md = QGuiApplication::clipboard()->mimeData();
    if (!md || !md->hasUrls()) {
        emit error(tr("Nothing to paste — copy a file first.")); return false;
    }
    bool cut = m_clipboardCut;
    if (md->hasFormat(QStringLiteral("x-special/gnome-copied-files")))
        cut = md->data(QStringLiteral("x-special/gnome-copied-files"))
                  .startsWith("cut");
    bool ok = true;
    const QString here = m_dir.absolutePath();
    for (const QUrl& u : md->urls()) {
        const QString src = QFileInfo(u.toLocalFile()).absoluteFilePath();
        if (src.isEmpty() || !QFileInfo::exists(src)) continue;
        if (cut && QFileInfo(src).absolutePath() == here) continue; // already here
        if (QFileInfo(src).isDir()
            && (here == src || here.startsWith(src + QLatin1Char('/')))) {
            emit error(tr("Cannot paste %1 into itself.")
                           .arg(QFileInfo(src).fileName()));
            ok = false; continue;
        }
        const QString dst = uniquePathIn(here, QFileInfo(src).fileName());
        bool done = cut ? QFile::rename(src, dst) : copyRecursively(src, dst);
        if (!done && cut && copyRecursively(src, dst)) {
            // Cross-device move: rename cannot span filesystems.
            done = QFileInfo(src).isDir() && !QFileInfo(src).isSymLink()
                ? QDir(src).removeRecursively() : QFile::remove(src);
            if (!done) emit error(tr("Copied %1, but the original could not be removed.")
                                       .arg(QFileInfo(src).fileName()));
        }
        if (!done) { emit error(tr("Could not paste %1 here.")
