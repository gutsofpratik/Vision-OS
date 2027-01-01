#include "appsmodel.h"
#include <utility>
#ifdef GLASS_HAVE_GLOBAL_ACCEL
#include <KGlobalAccel>
#include <QAction>
#include <QGuiApplication>
#endif
#include "glasswallpaper.h"
#include "trustedtool.h"
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <algorithm>
#include <functional>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstring>
#include <cerrno>
#include <cstdio>
#include <thread>
#include <signal.h>
#include <limits.h>
#include <cstdlib>
#include <sys/syscall.h>
#ifndef SYS_pidfd_open
#define SYS_pidfd_open 434
#endif
#ifndef SYS_pidfd_send_signal
#define SYS_pidfd_send_signal 424
#endif
#include <QDateTime>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
AppsModel::AppsModel(QObject* p):QAbstractListModel(p){
#ifdef GLASS_HAVE_GLOBAL_ACCEL
    // Register once per shell, never per output. KGlobalAccel retains
    // the user's bindings and does not take keys from other clients.
    if (QGuiApplication::platformName().startsWith(QStringLiteral("wayland")))
        QTimer::singleShot(0, this, [this] {
            struct Binding { const char* id; const char* label; const char* chord; };
            const Binding bindings[] = {
                {"files", "Open Files", "Meta+E"},
                {"settings", "Open Settings", "Meta+I"},
                {"monitor", "Activity Monitor", "Ctrl+Shift+Esc"},
                {"search", "Search", "Meta+S"},
                {"launcher", "Launcher", "Meta+R"},
                {"lock", "Lock screen", "Meta+L"},
                {"capture", "Screen capture", "Meta+Shift+S"},
                {"control", "Control Centre", "Meta+A"},
                {"notifications", "Notifications", "Meta+N"},
            };
            for (const auto& binding : bindings) {
                const auto id = QString::fromLatin1(binding.id);
                auto* action = new QAction(tr(binding.label), this);
                action->setObjectName(QStringLiteral("vision-") + id);
                action->setAutoRepeat(false);
                connect(action, &QAction::triggered, this,
                        [this, id] { emit desktopShortcut(id); });
                if (!KGlobalAccel::setGlobalShortcut(action,
                        QKeySequence(QString::fromLatin1(binding.chord))))
                    qWarning() << "Shortcut unavailable" << id;
            }
        });
#endif
    connect(&m_indexWatcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        m_fileIndexBuiltMs = 0;
        m_fileSearchQuery.clear();
    });
    // No synchronous scan here (Dec 20 23:20 lane A): the
    // .desktop parse + icon-index walk used to run inside
    // engine.load() on the GUI thread -- seconds on a cold
    // VMware disk, heartbeat frozen, supervisor kill/restart
    // loop. The scan now runs on a worker thread (startScan)
    // and lands via countChanged; Dock/Search populate then.
    // Desktop/menubar/plate paint first, heartbeat ticks.
    // Watch Trash so the Dock empty/full state tracks trashing done in
    // Files (or anywhere else) without waiting for the Dock's poll.
    // The dirs may not exist before the first trashing; refreshTrash()
    // re-arms the watch whenever they appear.
    connect(&m_trashWatcher,&QFileSystemWatcher::directoryChanged,
            this,[this](const QString&){ refreshTrash(); });
    m_settings = new QSettings(this);
    m_recentSyncTimer = new QTimer(this);
    m_recentSyncTimer->setSingleShot(true);
    m_recentSyncTimer->setInterval(1500);
    connect(m_recentSyncTimer, &QTimer::timeout, this,
            [this]{ m_settings->sync(); });
    refreshTrash();
    // Startup stagger (Dec 26 2026 compat): even on a
    // worker thread the .desktop+icon walk saturates
    // disk/CPU on a VM during first paint and input
    // bring-up. Dock/Search populate ~1.5 s later;
    // wallpaper/menubar/Dock plate are already live.
    QTimer::singleShot(1500, this, [this] {
        // A manual refresh during startup already started this scan.
        if (m_initialScanScheduled) startScan(true);
    });
}
QHash<int,QByteArray> AppsModel::roleNames() const {
    return {{NameRole,"name"},{ExecRole,"exec"},{IconRole,"icon"},{CommentRole,"comment"},
            {TerminalRole,"terminal"},{KeywordsRole,"keywords"},{CategoriesRole,"categories"}};
}
QVariant AppsModel::data(const QModelIndex& i,int role) const {
    if(!i.isValid()||i.row()>=m_apps.size()) return {};
    const auto& a=m_apps[i.row()];
    switch(role){case NameRole:return a.name;case ExecRole:return a.exec;case IconRole:return a.icon;
    case CommentRole:return a.comment;case TerminalRole:return a.terminal;
    case KeywordsRole:return a.keywords;case CategoriesRole:return a.categories;default:return {};}
}
static QString listValue(const QVariant& v){
    // .desktop list keys (Keywords/Categories) arrive as QStringList or
    // semicolon-joined string depending on QSettings parsing.
    QString joined=v.canConvert<QStringList>() ? v.toStringList().join(QLatin1Char(' '))
                                                     : v.toString();
    return joined.replace(QLatin1Char(';'),QLatin1Char(' '));
}
// Worker-thread only (startScan): walks every icon theme
// root. Never call on the GUI thread -- that walk inside
// engine.load() was a startup crash-loop contributor.
static QHash<QString,QString> buildIconIndex(){
    QHash<QString,QString> index;
    const QString home=QDir::homePath();
    const QString xdgHome=qEnvironmentVariable("XDG_DATA_HOME",
        home+QStringLiteral("/.local/share"));
    const QStringList xdgDirs=qEnvironmentVariable("XDG_DATA_DIRS",
        QStringLiteral("/usr/local/share:/usr/share"))
        .split(QLatin1Char(':'), Qt::SkipEmptyParts);
    const QStringList themes={QStringLiteral("MacTahoe-dark"),
        QStringLiteral("MacTahoe"),QStringLiteral("MacTahoe-light"),
        QStringLiteral("hicolor"),QStringLiteral("breeze-dark"),
        QStringLiteral("breeze")};
    QStringList roots;
    for(const QString& theme:themes){
        roots << xdgHome+QStringLiteral("/icons/")+theme;
        for(const QString& d:xdgDirs)
            roots << d+QStringLiteral("/icons/")+theme;
    }
    roots << QStringLiteral("/var/lib/flatpak/exports/share/icons/hicolor")
          << home+QStringLiteral("/.local/share/flatpak/exports/share/icons/hicolor");
    roots.removeDuplicates();
    const QStringList contexts={QStringLiteral("apps"),
        QStringLiteral("places"),QStringLiteral("devices"),
        QStringLiteral("mimes"),QStringLiteral("actions"),
        QStringLiteral("categories"),QStringLiteral("status"),
        QStringLiteral("preferences"),QStringLiteral("emblems")};
    QStringList sizes;
    for(const QString& c:contexts){
        sizes << c+QStringLiteral("/scalable")
              << QStringLiteral("scalable/")+c;
    }
    for(const QString& px:{QStringLiteral("512x512"),QStringLiteral("256x256"),
            QStringLiteral("128x128"),QStringLiteral("96x96"),
            QStringLiteral("64x64"),QStringLiteral("48x48"),
            QStringLiteral("32x32")})
        for(const QString& c:contexts) sizes << px+QLatin1Char('/')+c;
    for(const QString& c:contexts) sizes << c+QStringLiteral("/32");
    // Same priority as the old per-icon walk (sizes outer, roots
    // inner, .svg before .png): first writer wins, so every name
    // resolves to the identical file -- bench Dec 20, fake
    // 16k-file theme tree, 250 names: 15.6 s stat-walk vs 1.8 s
    // index+lookups under load (8.8x), 0 winner mismatches.
    for(const QString& size:sizes){
        for(const QString& root:roots){
            const QDir dir(root+QLatin1Char('/')+size);
            const QStringList files=dir.entryList(QDir::Files);
            if(files.isEmpty()) continue;
            for(const QString& ext:{QStringLiteral(".svg"),
                                    QStringLiteral(".png")}){
                for(const QString& f:files){
                    if(!f.endsWith(ext)) continue;
                    const QString key=f.left(f.size()-ext.size());
                    if(!index.contains(key))
                        index.insert(key,dir.filePath(f));
                }
            }
        }
    }
    return index;
}
// A resolved icon path is handed to a QML Image source, and
// one caller feeds it sender-controlled data (notification
// app_icon: any session-bus client, browsers republishing web
// notifications). Only a real icon file may reach the decoder:
// regular file (never a FIFO/device/directory the loader would
// block or choke on), image extension, bounded size (mirrors
// the MPRIS local-cover rule, batch441). Anything else resolves
// empty and the caller shows its fallback tile.
static bool isUsableIconFile(const QString& path){
    const QFileInfo info(path);
    if(!info.isFile() || info.size()<=0
            || info.size()>16*1024*1024)
        return false;
    const QString suffix=info.suffix().toLower();
    return suffix==QStringLiteral("svg")
        || suffix==QStringLiteral("png")
        || suffix==QStringLiteral("xpm")
        || suffix==QStringLiteral("jpg")
        || suffix==QStringLiteral("jpeg")
        || suffix==QStringLiteral("webp");
}
// Resolve one icon name against a built index (+ pixmaps
// fallback). Pure lookup: safe on any thread.
static QString resolveWithIndex(
        const QHash<QString,QString>& index,
        const QString& icon){
    if(icon.isEmpty()) return {};
    if(icon.startsWith(QLatin1Char('/')))
        return isUsableIconFile(icon) ? icon : QString();
    // A name is a name (freedesktop icon naming): a separator
    // would let the pixmaps fallback candidate walk out of
    // /usr/share/pixmaps to any file on disk.
    if(icon.contains(QLatin1Char('/'))) return {};
    QString base=icon;
    for(const QString& ext:{QStringLiteral(".svg"),QStringLiteral(".png"),QStringLiteral(".xpm")})
        if(base.endsWith(ext)) base.chop(ext.size());
    QString found=index.value(base);
    if(found.isEmpty()){
        for(const QString& ext:{QStringLiteral(".svg"),QStringLiteral(".png"),QStringLiteral(".xpm")}){
            const QString candidate=QStringLiteral("/usr/share/pixmaps/")+base+ext;
            if(isUsableIconFile(candidate)){ found=candidate; break; }
        }
    }
    return isUsableIconFile(found) ? found : QString();
}
QString AppsModel::resolveIcon(const QString& icon){
    if(icon.isEmpty()) return {};
    if(m_iconCache.contains(icon)) return m_iconCache.value(icon);
    if(m_iconIndexBuilt){
        const QString found=resolveWithIndex(m_iconIndex,icon);
        // Never cache a miss: a theme package landing (or an
        // alias appearing) after this lookup must resolve on
        // the next call, not stick on the letter tile for the
        // whole session (Dock Apps "A", Dec 23).
        if(!found.isEmpty()) m_iconCache.insert(icon,found);
        return found;
    }
    // Index still building on the worker thread: answer with
    // the cheap absolute-path/pixmaps checks only and do NOT
    // cache -- a cached "" would stick after the index lands.
    // Callers degrade to their fallback art for a few seconds
    // instead of freezing the GUI thread on the theme walk.
    // countChanged on scan completion re-evaluates bindings.
    return resolveWithIndex({},icon);
}
static QStringList applicationDirs(){
    QStringList dirs=QStandardPaths::standardLocations(
        QStandardPaths::ApplicationsLocation);
    dirs << QStringLiteral("/usr/share/applications")
         << QStringLiteral(
                "/var/lib/flatpak/exports/share/applications");
    return dirs;
}
// Order-independent fingerprint of every .desktop file the scan
// would see (pre-dedupe, same enumeration in both callers):
// stat-only, no parse, no icon resolution.
static QString appsFingerprint(){
    quint64 h = 1469598103934665603ull; // FNV-1a offset basis
    auto mix = [&h](quint64 v){
        for (int i = 0; i < 8; ++i) {
            h ^= (v >> (i * 8)) & 0xff;
            h *= 1099511628211ull;
        }
    };
    qint64 count = 0;
    for(const QString& d: applicationDirs()){
        const QDir dir(d);
        for(const QString& f: dir.entryList(
                {QStringLiteral("*.desktop")}, QDir::Files,
                QDir::NoSort)){
            const QFileInfo fi(dir.filePath(f));
            mix(qHash(f));
            mix(quint64(fi.size()));
            mix(quint64(fi.lastModified().toMSecsSinceEpoch()));
            ++count;
        }
    }
    return QString::number(count) + QLatin1Char('/')
        + QString::number(h, 16);
}
bool AppsModel::reloadIfChanged(){
    // Fingerprint is a stat walk of the applications dirs
    // only (no parse, no icon tree): cheap enough to answer
    // synchronously; the rescan it may trigger is async.
    if (m_scanInFlight && m_appsFingerprint.isEmpty())
        return false; // initial scan already on its way
    if (!m_appsFingerprint.isEmpty()
        && appsFingerprint() == m_appsFingerprint)
        return false;
    startScan(true);
    return true;
}
void AppsModel::reload(){
    startScan(true);
}
AppsModel::~AppsModel(){
    std::lock_guard<std::mutex> lock(m_scanGate->mutex);
    m_scanGate->alive = false;
}
// Async scan (Dec 20 23:20 lane A): .desktop parse + icon
// index on a worker thread, applied on the GUI thread via
// queued invoke. One scan at a time; a reload requested
// mid-scan queues exactly one follow-up. The worker touches
// only its own ScanResult plus the ScanGate (batch35): the
// gate mutex makes invokeMethod-on-dead-this impossible.
void AppsModel::startScan(bool force){
    if (m_scanInFlight) {
        m_scanPending = true;
        m_scanPendingForce = m_scanPendingForce || force;
        return;
    }
    const bool wasLoading = loading();
    m_initialScanScheduled = false;
    m_scanInFlight = true;
    if (!wasLoading) emit loadingChanged();
    const QString knownFingerprint = m_appsFingerprint;
    const auto gate = m_scanGate;
    std::thread([this, gate, force, knownFingerprint] {
        auto result = scanApps(force, knownFingerprint);
        // Gate mutex held across invokeMethod: either this
        // runs while the model is provably alive (queued call
        // to a later-destroyed context is dropped by Qt), or
        // the destructor already flipped alive and we skip.
        std::lock_guard<std::mutex> lock(gate->mutex);
        if (!gate->alive) return;
        QMetaObject::invokeMethod(this,
            [this, result] { applyScan(result); },
            Qt::QueuedConnection);
    }).detach();
}
void AppsModel::applyScan(
        const std::shared_ptr<ScanResult>& result){
    m_scanInFlight = false;
    if (!result->unchanged) {
        beginResetModel();
        m_apps = result->apps;
        m_iconIndex = result->iconIndex;
        m_iconCache = result->iconCache;
        m_iconIndexBuilt = true;
        m_pinnedIndices = result->pinnedIndices;
        m_appsFingerprint = result->fingerprint;
        m_byExec.clear();
        for (int i = 0; i < m_apps.size(); ++i) {
            if (!m_byExec.contains(m_apps[i].exec))
                m_byExec.insert(m_apps[i].exec, i);
            // Batch63: first-party Exec went absolute
            // (/usr/bin/glass-*); stored Dock recents/kept/
            // removed/order strings still carry the bare form.
            // Alias it so those lookups keep resolving instead
            // of silently dropping the user's Dock state.
            const QString& exec = m_apps[i].exec;
            if (exec.startsWith(QStringLiteral("/usr/bin/glass-"))) {
                const QString bare = exec.mid(9);
                if (!m_byExec.contains(bare))
                    m_byExec.insert(bare, i);
            }
        }
        m_dockDirty = true; m_dockPicksKey.clear();
        m_dockRunning.clear(); m_dockCache.clear();
        m_entriesCache.clear(); m_entriesSort.clear();
        m_entriesStampSize = -1; m_entriesStampMs = -1;
        m_fileIndex.clear(); m_fileIndexRoots.clear();
        m_fileIndexBuiltMs = 0;
        m_fileSearchQuery.clear(); m_fileSearchMatches.clear();
        m_fileSearchRoots.clear(); m_fileSearchIndexMs = -1;
        endResetModel();
        emit countChanged();
    }
    emit loadingChanged();
    if (m_scanPending) {
        const bool force = m_scanPendingForce;
        m_scanPending = false;
        m_scanPendingForce = false;
        startScan(force);
    }
}
// Worker-thread scan: icon index first (every entry resolves
// against it), then the .desktop parse. Static: no member
// access, result handed back by shared_ptr.
std::shared_ptr<AppsModel::ScanResult> AppsModel::scanApps(
        bool force, const QString& knownFingerprint){
    auto result = std::make_shared<ScanResult>();
    result->fingerprint = appsFingerprint();
    if (!force && !knownFingerprint.isEmpty()
            && result->fingerprint == knownFingerprint) {
        result->unchanged = true;
        return result;
    }
    result->iconIndex = buildIconIndex();
    QSet<QString> seen;
    const QStringList dirs=applicationDirs();
    for(const QString& d: dirs){
        for(const QString& f: QDir(d).entryList({QStringLiteral("*.desktop")},QDir::Files)){
            if(seen.contains(f)) continue; seen.insert(f);
            QSettings s(QDir(d).filePath(f),QSettings::IniFormat);
            s.beginGroup(QStringLiteral("Desktop Entry"));
            if(s.value(QStringLiteral("Type")).toString()!=QLatin1String("Application")) continue;
            if(s.value(QStringLiteral("NoDisplay")).toBool()||s.value(QStringLiteral("Hidden")).toBool()) continue;
            // Duplicate stock apps (Pratik Dec 23: Konsole sat
            // beside our Terminal): KDE/Arch equivalents of a
            // shipped Vision app never list in Launcher/Search/
            // Dock. The binaries stay installed (Konsole is the
            // Terminal=true fallback); only the entry is hidden.
            {
                static const QSet<QString> stockDuplicates = {
                    QStringLiteral("org.kde.konsole.desktop"),
                    QStringLiteral("org.kde.dolphin.desktop"),
                    QStringLiteral("org.kde.discover.desktop"),
                    QStringLiteral("org.kde.plasma-systemmonitor.desktop"),
                    QStringLiteral("org.kde.ksysguard.desktop"),
                    QStringLiteral("org.kde.kcalc.desktop"),
                    QStringLiteral("org.kde.gwenview.desktop"),
                    QStringLiteral("org.kde.okular.desktop"),
                    QStringLiteral("org.glassos.Preview.desktop"),
                    QStringLiteral("org.kde.spectacle.desktop"),
                    QStringLiteral("org.kde.kate.desktop"),
                    QStringLiteral("org.kde.ark.desktop"),
                    QStringLiteral("systemsettings.desktop"),
                    QStringLiteral("org.kde.systemsettings.desktop"),
                    QStringLiteral("org.kde.kdeconnect.app.desktop"),
                    QStringLiteral("org.kde.kdeconnect-settings.desktop")};
                if (stockDuplicates.contains(f)) continue;
            }
            // Desktop-environment scoping: an entry that says
            // OnlyShowIn=KDE (or NotShowIn=Glass) is not ours to
            // list -- ignoring it filled Launcher/Search with
            // other desktops' settings modules and helpers.
            // XDG_CURRENT_DESKTOP is Glass:KDE in our session.
            {
                const QStringList desktops =
                    qEnvironmentVariable("XDG_CURRENT_DESKTOP",
                                         QStringLiteral("Glass:KDE"))
                        .split(QLatin1Char(':'), Qt::SkipEmptyParts);
                const QStringList only = listValue(
                    s.value(QStringLiteral("OnlyShowIn")))
                    .split(QLatin1Char(' '), Qt::SkipEmptyParts);
                const QStringList notIn = listValue(
                    s.value(QStringLiteral("NotShowIn")))
                    .split(QLatin1Char(' '), Qt::SkipEmptyParts);
                bool scopedOut = false;
                if (!only.isEmpty()) {
                    scopedOut = true;
                    for (const QString& d : desktops)
                        if (only.contains(d)) scopedOut = false;
                }
                for (const QString& d : desktops)
                    if (notIn.contains(d)) scopedOut = true;
                if (scopedOut) continue;
            }
            // TryExec: the spec's "only list if this binary
            // exists" gate. Without it, entries for uninstalled
            // apps listed fine and silently failed on click.
            {
                const QString tryExec =
                    s.value(QStringLiteral("TryExec")).toString();
                if (!tryExec.isEmpty()
                    && QStandardPaths::findExecutable(tryExec).isEmpty()
                    && !QFileInfo(tryExec).isExecutable())
                    continue;
            }
            AppEntry a; a.name=s.value(QStringLiteral("Name")).toString();
            a.exec=s.value(QStringLiteral("Exec")).toString();
            const QString iconName=s.value(QStringLiteral("Icon")).toString();
            if(!result->iconCache.contains(iconName))
                result->iconCache.insert(iconName,
                    resolveWithIndex(result->iconIndex,iconName));
            a.icon=result->iconCache.value(iconName);
            a.comment=s.value(QStringLiteral("Comment")).toString();
            a.keywords=(listValue(s.value(QStringLiteral("Keywords")))+QLatin1Char(' ')
                        +s.value(QStringLiteral("GenericName")).toString()).trimmed();
            a.categories=listValue(s.value(QStringLiteral("Categories")));
            a.terminal=s.value(QStringLiteral("Terminal")).toBool();
            a.bin=a.exec.split(QLatin1Char(' ')).first()
                        .section(QLatin1Char('/'), -1);
            a.desktopPath=QDir(d).filePath(f);
            a.addedMs=QFileInfo(a.desktopPath).lastModified()
                          .toMSecsSinceEpoch();
            if(!a.name.isEmpty()&&!a.exec.isEmpty()) result->apps.push_back(a);
        }
    }
    std::sort(result->apps.begin(),result->apps.end(),[](const AppEntry&x,const AppEntry&y){return x.name.localeAwareCompare(y.name)<0;});
    // Pinned Dock order, resolved once per scan instead of
    // scanning every app for every pinned bin on each rebuild.
    
    static const QStringList pinned = {
        QStringLiteral("glass-files"),QStringLiteral("glass-settings"),
        QStringLiteral("glass-terminal"),QStringLiteral("glass-text"),
        QStringLiteral("glass-calculator"),QStringLiteral("glass-photos"),
        QStringLiteral("glass-store"),QStringLiteral("glass-monitor")};
    for (const QString& bin : pinned)
        for (int i = 0; i < result->apps.size(); ++i)
            if (result->apps[i].bin == bin) {
                result->pinnedIndices.push_back(i);
                break;
            }
    result->fingerprint = appsFingerprint();
    return result;
}
QVariantList AppsModel::entries() const {
    // Settings > Apps > Sort by (shared customize/*, picked up
    // live): Name is the scan order; Size = program file size,
    // largest first; Recently added = .desktop mtime, newest
    // first. The pref read is stamp-gated: entries() runs on
    // every Launcher/Search open and a fresh QSettings parse of
    // the shared store per call was pure waste between changes.
    const QFileInfo prefInfo(GlassWallpaper::sharedConfigPath());
    const qint64 stampSize = prefInfo.exists() ? prefInfo.size() : -2;
    const qint64 stampMs = prefInfo.exists()
        ? prefInfo.lastModified().toMSecsSinceEpoch() : -2;
    if (!m_entriesCache.isEmpty()
        && stampSize == m_entriesStampSize
        && stampMs == m_entriesStampMs)
        return m_entriesCache;
    const QString sortBy = GlassWallpaper::sharedGet(
        QStringLiteral("customize/apps-sort-by"),
        QStringLiteral("Name")).toString();
    m_entriesStampSize = stampSize;
    m_entriesStampMs = stampMs;
    if (!m_entriesCache.isEmpty() && m_entriesSort == sortBy)
        return m_entriesCache;
    QVector<int> order;
    for (int i = 0; i < m_apps.size(); ++i) order.append(i);
    if (sortBy == QLatin1String("Recently added")) {
        std::sort(order.begin(), order.end(), [this](int x, int y) {
            return m_apps[x].addedMs != m_apps[y].addedMs
                ? m_apps[x].addedMs > m_apps[y].addedMs
                : m_apps[x].name.localeAwareCompare(m_apps[y].name) < 0;
        });
    } else if (sortBy == QLatin1String("Size")) {
        auto progSize = [this](int i) {
            const QString prog = QProcess::splitCommand(
                m_apps[i].exec).value(0);
            const QString path = prog.startsWith(QLatin1Char('/'))
                ? prog : QStandardPaths::findExecutable(prog);
            return path.isEmpty() ? qint64(0) : QFileInfo(path).size();
        };
        QHash<int, qint64> sizes;
        for (int i : order) sizes.insert(i, progSize(i));
        std::sort(order.begin(), order.end(), [&](int x, int y) {
            return sizes[x] != sizes[y] ? sizes[x] > sizes[y]
                : m_apps[x].name.localeAwareCompare(m_apps[y].name) < 0;
        });
    }
    QVariantList out; out.reserve(order.size());
    for(int i : order){
        const auto& a=m_apps[i];
        // Precompute the lowercase search fields once per scan.
        // Search/Launcher used to rebuild and lowercase this
        // haystack for every app on every keystroke.
        const QString nameLower=a.name.toLower();
        const QString keywordsLower=a.keywords.toLower();
        const QString searchText=(a.name+QLatin1Char(' ')+a.keywords
            +QLatin1Char(' ')+a.comment+QLatin1Char(' ')
            +a.categories).toLower();
        QStringList categoryList=a.categories.split(
            QLatin1Char(' '),Qt::SkipEmptyParts);
        out.push_back(QVariantMap{{QStringLiteral("index"),i},{QStringLiteral("name"),a.name},
            {QStringLiteral("exec"),a.exec},{QStringLiteral("icon"),a.icon},
            {QStringLiteral("comment"),a.comment},{QStringLiteral("keywords"),a.keywords},
            {QStringLiteral("categories"),a.categories},{QStringLiteral("terminal"),a.terminal},
            {QStringLiteral("nameLower"),nameLower},
            {QStringLiteral("keywordsLower"),keywordsLower},
            {QStringLiteral("searchText"),searchText},
            {QStringLiteral("categoryList"),categoryList}});
    }
    m_entriesCache = out; m_entriesSort = sortBy;
    return out;
}
QVariantList AppsModel::searchFiles(const QString& query,int limit) const {
    QVariantList out;
    const QString q=query.trimmed().toLower();
    if(q.isEmpty()||limit<=0) return out;
    // Roots are cached: standard locations never move in a
    // session, and the only inputs that can change the set --
    // the encrypted-volumes pref (shared config) and the mount
    // table -- are keyed by file stamp. Per keystroke this is
    // two stats instead of seven writableLocation calls, a
    // pref read and (pref on) a full /proc/mounts parse.
    const QString mountsPath = GlassTrusted::fixtureFile(
        "GLASS_SHELL_MOUNTS", QStringLiteral("/proc/mounts"));
    const QFileInfo cfgInfo(GlassWallpaper::sharedConfigPath());
    const QFileInfo mntInfo(mountsPath);
    // Stamp fields compared directly: the joined QString key
    // (four number conversions) was rebuilt per keystroke.
    const qint64 cfgSize = cfgInfo.exists() ? cfgInfo.size() : -2;
    const qint64 cfgMs = cfgInfo.exists()
        ? cfgInfo.lastModified().toMSecsSinceEpoch() : -2;
    const qint64 mntSize = mntInfo.exists() ? mntInfo.size() : -2;
    const qint64 mntMs = mntInfo.exists()
        ? mntInfo.lastModified().toMSecsSinceEpoch() : -2;
    QStringList roots;
    if (cfgSize == m_searchCfgSize && cfgMs == m_searchCfgMs
            && mntSize == m_searchMntSize && mntMs == m_searchMntMs
            && mountsPath == m_searchMountsPath
            && !m_searchRoots.isEmpty()) {
        roots = m_searchRoots;
    } else {
    for(QStandardPaths::StandardLocation loc:{QStandardPaths::DocumentsLocation,
            QStandardPaths::DesktopLocation,QStandardPaths::DownloadLocation,
            QStandardPaths::PicturesLocation,QStandardPaths::MusicLocation,
            QStandardPaths::MoviesLocation,QStandardPaths::HomeLocation}){
        const QString p=QStandardPaths::writableLocation(loc);
        if(!p.isEmpty()&&!roots.contains(p)) roots << p;
    }
    // Settings > Search > Search encrypted volumes: also walk
    // mounted removable/encrypted volumes (/run/media, /media,
    // /mnt from /proc/mounts; GLASS_SHELL_MOUNTS is the harness
    // fixture hook, inert when unset). Off = home folders only,
    // exactly as before. Pseudo-filesystems never count.
    {
        const QVariant pref = GlassWallpaper::sharedGet(
            QStringLiteral("customize/search-search-encrypted-volumes"),
            QVariant());
        const bool on = pref.isValid()
            && (pref.toBool()
                || pref.toString() == QLatin1String("true")
                || pref.toString() == QLatin1String("1"));
        if (on) {
            QFile mounts(mountsPath);
            if (mounts.open(QIODevice::ReadOnly | QIODevice::Text)) {
                static const QStringList pseudo = {
                    QStringLiteral("proc"), QStringLiteral("sysfs"),
                    QStringLiteral("tmpfs"), QStringLiteral("devtmpfs"),
                    QStringLiteral("cgroup2"), QStringLiteral("overlay"),
                    QStringLiteral("squashfs"), QStringLiteral("autofs")};
                for (const QString& line : QString::fromUtf8(
                         mounts.readAll())
                         .split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                    const QStringList f = line.split(QLatin1Char(' '));
                    if (f.size() < 3 || pseudo.contains(f.at(2)))
                        continue;
                    // /proc/mounts octal-escapes spaces as \040.
                    const QString mp = QString(f.at(1))
                        .replace(QStringLiteral("\\040"),
                                 QStringLiteral(" "));
                    const bool volume =
                        mp.startsWith(QStringLiteral("/run/media/"))
                        || mp.startsWith(QStringLiteral("/media/"))
                        || mp.startsWith(QStringLiteral("/mnt/"));
                    if (volume && !roots.contains(mp)
                        && QDir(mp).exists())
                        roots << mp;
                }
            }
        }
    }
    m_searchRoots = roots;
    m_searchRootsJoined = roots.join(QLatin1Char('\n'));
    m_searchCfgSize = cfgSize; m_searchCfgMs = cfgMs;
    m_searchMntSize = mntSize; m_searchMntMs = mntMs;
    m_searchMountsPath = mountsPath;
    }
    // Bounded filename index, cached for 15 s per root set.
    // The walk keeps the old contract exactly (depth <= 4,
    // <= 8,000 entries scanned, hidden skipped, same traversal
    // order and unique paths), but typing now filters the
    // in-memory index instead of re-walking the home tree and
    // re-lowercasing every filename on every keystroke. A file
    // created mid-session appears within the TTL; filename
    // match only, no content indexing is claimed anywhere.
    const QString& rootsKey=m_searchRootsJoined;
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    if(m_fileIndexRoots!=rootsKey
            || now-m_fileIndexBuiltMs>=15000){
        QVector<FileIndexEntry> index;
        index.reserve(1024);
        // Roots overlap by construction (Home plus Documents/
        // Desktop/Downloads/... under it), so the same file was
        // indexed once per containing root and Search showed
        // every home file two or more times. First root wins.
        QSet<QString> indexedPaths, watched;
        // Documents etc. are searched before Home. Do not enumerate
        // their contents again and spend the scan budget on duplicates.
        QSet<QString> visitedDirs;
        int scanned=0;
        const std::function<void(const QString&,int)> walk=
            [&](const QString& dir,int depth){
            if(depth>4||scanned>=8000 || visitedDirs.contains(dir)) return;
            visitedDirs.insert(dir);
            if (watched.size() < 256 && QDir(dir).exists()) watched.insert(dir);
            const QFileInfoList items=QDir(dir).entryInfoList(
                QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot
                    |QDir::Readable,
                QDir::DirsFirst|QDir::Name);
            for(const QFileInfo& item:items){
                if(scanned>=8000) return;
                ++scanned;
                if(item.fileName().startsWith(QLatin1Char('.')))
                    continue;
                if(indexedPaths.contains(item.absoluteFilePath()))
                    continue;
                indexedPaths.insert(item.absoluteFilePath());
                index.push_back({item.fileName(),
                                 item.fileName().toLower(),
                                 item.absoluteFilePath(),
                                 item.absolutePath(),
                                 item.isDir()});
                if(item.isDir() && !item.isSymLink())
                    walk(item.absoluteFilePath(),depth+1);
            }
        };
        for(const QString& root:roots) walk(root,0);
        // Watch a bounded set. Keep the TTL for unwatchable mounts and
        // directories beyond the watch budget. Narrowing needs a new base.
        const auto dirs = m_indexWatcher.directories();
        const QSet<QString> previous(dirs.begin(), dirs.end());
        const auto removed = (previous - watched).values();
        const auto added = (watched - previous).values();
        if (!removed.isEmpty()) m_indexWatcher.removePaths(removed);
        if (!added.isEmpty()) m_indexWatcher.addPaths(added);
        m_fileSearchQuery.clear();
        m_fileIndex=std::move(index);
        m_fileIndexRoots=rootsKey;
        m_fileIndexBuiltMs=now;
    }
    // Incremental narrowing: an extended query can only match
    // a subset of the previous query's matches (same index
    // generation + root set), so filter that pool instead of
    // rescanning all 8,000 entries per keystroke. The full
    // match set is kept, not just the shown limit, so raising
    // the limit or narrowing further stays exact.
    QVector<int> matches;
    const bool sameIndex = m_fileSearchRoots == rootsKey
        && m_fileSearchIndexMs == m_fileIndexBuiltMs;
    const bool narrow = sameIndex && !m_fileSearchQuery.isEmpty()
        && q.size() > m_fileSearchQuery.size()
        && q.startsWith(m_fileSearchQuery);
    if (sameIndex && q == m_fileSearchQuery) {
        matches = m_fileSearchMatches;
    } else if (narrow) {
        matches.reserve(m_fileSearchMatches.size());
        for (int i : m_fileSearchMatches)
            if (m_fileIndex[i].nameLower.contains(q))
                matches.push_back(i);
    } else {
        for (int i = 0; i < m_fileIndex.size(); ++i)
            if (m_fileIndex[i].nameLower.contains(q))
                matches.push_back(i);
    }
    m_fileSearchQuery = q;
    m_fileSearchMatches = matches;
    m_fileSearchRoots = rootsKey;
    m_fileSearchIndexMs = m_fileIndexBuiltMs;
    for (int i : std::as_const(matches)) {
        const FileIndexEntry& item = m_fileIndex[i];
        out.push_back(QVariantMap{{QStringLiteral("name"),item.name},
            {QStringLiteral("path"),item.path},
            {QStringLiteral("detail"),item.detail},
            {QStringLiteral("isDir"),item.isDir}});
        if(out.size()>=limit) break;
    }
    return out;
}
// Handler opens (security batch65): QDesktopServices::openUrl
// handed the file/URL to the user's chosen handler with the
// shell's full inherited env, so LD_PRELOAD/BASH_ENV and a
// shadow-first PATH rode into that handler (often first-party
// glass-files/glass-browser). Trusted xdg-open resolves the
// same mimeapps handler choice and spawns it with the scrubbed
// env (batch58 removable-media route); only when no trusted
// xdg-open can start does the plain openUrl route remain, so
// a broken xdg-utils install still opens something.
static bool openUrlTrustedHandler(const QUrl& url) {
    if (GlassTrusted::startDetachedTrusted(
            QStringLiteral("xdg-open"),
            {url.toString(QUrl::FullyEncoded)}))
        return true;
    return QDesktopServices::openUrl(url);
}
bool AppsModel::openPath(const QString& path) const {
    if(path.isEmpty()||!QFileInfo::exists(path)) return false;
    return openUrlTrustedHandler(QUrl::fromLocalFile(path));
}
bool AppsModel::openWebSearch(const QString& term) const {
    const QString q = term.trimmed();
    if (q.isEmpty()) return false;
    return openUrlTrustedHandler(QUrl(
        QStringLiteral("https://duckduckgo.com/?q=")
        + QString::fromUtf8(QUrl::toPercentEncoding(q))));
}
bool AppsModel::launchProgram(const QString& program,const QStringList& args) const {
    if(program.isEmpty()) return false;
    // Trusted names (batch59 glass-files; batch60 every
    // first-party glass-* app in .desktop Exec lines and QML
    // launchExec hardcodes; batch61 konsole, the hardcoded
    // Terminal=true wrapper below) resolve in trusted dirs
    // only, with the scrubbed env; absent = honest refusal,
    // so callers
    // fall back to the registered handler instead of running a
    // PATH shadow as that app. Other programs are genuine
    // user-app launches, unchanged.
    if(GlassTrusted::isTrustedTool(program))
        return GlassTrusted::startDetachedTrusted(program,args);
    return QProcess::startDetached(program,args);
}
bool AppsModel::launchExec(const QString& exec,bool terminal) {
    QString cmd=exec;
    // Strip freedesktop field codes (%f %F %u %U %i %c %k ...).
    static const QRegularExpression fieldCodes(
        QStringLiteral("%[fFuUdDnNickvm]"));
    cmd.remove(fieldCodes);
    QStringList parts=QProcess::splitCommand(cmd.trimmed());
    if(parts.isEmpty()) return false;
    if(terminal){ parts.prepend(QStringLiteral("-e")); parts.prepend(QStringLiteral("konsole")); }
    const bool ok = launchProgram(parts.takeFirst(),parts);
    if (ok) {
        recordRecent(exec);
        // The process may not have exec'd when recordRecent
        // rebuilt the Dock, and the dot timer is 15 s: a
        // just-opened app showed no dot and its right-click
        // menu had no Quit/Hide (Pratik Dec 23). Re-check
        // shortly after launch instead of polling faster.
        QTimer::singleShot(450, this, [this] { refreshRunning(); });
        QTimer::singleShot(1600, this, [this] { refreshRunning(); });
    }
    return ok;
}
QVariantList AppsModel::recentApps() const {
    QVariantList out;
    const QStringList recent = m_dockRecentExecs.isEmpty()
        ? QSettings().value(
              QStringLiteral("dock/recentExecs")).toStringList()
        : m_dockRecentExecs;
    QSet<int> seenIdx;
    for (const QString& exec : recent) {
        const int i = appIndexForExec(exec);
        if (i < 0 || seenIdx.contains(i)) continue;
        seenIdx.insert(i);
        const AppEntry& a = m_apps[i];
        out.append(QVariantMap{{QStringLiteral("name"), a.name},
                               {QStringLiteral("exec"), a.exec}});
        if (out.size() >= 8) break;
    }
    return out;
}
bool AppsModel::moveToTrash(const QString& path) const {
    if (path.isEmpty() || !QFileInfo::exists(path)) return false;
    return QFile::moveToTrash(path);
}
bool AppsModel::moveToDownloads(const QString& path) const {
    const QFileInfo src(path);
    if (path.isEmpty() || !src.exists() || src.isDir()) return false;
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::DownloadLocation);
    if (dir.isEmpty() || !QDir().mkpath(dir)) return false;
    QString dest = dir + QLatin1Char('/') + src.fileName();
    if (QFileInfo(dest).absoluteFilePath() == src.absoluteFilePath())
        return true; // already in Downloads
    for (int n = 1; QFileInfo::exists(dest); ++n)
        dest = dir + QLatin1Char('/') + src.completeBaseName()
            + QStringLiteral(" (%1)").arg(n)
            + (src.suffix().isEmpty() ? QString()
               : QLatin1Char('.') + src.suffix());
    if (QFile::rename(path, dest)) return true;
    // Cross-device: copy then remove the original only on
    // a complete copy.
    return QFile::copy(path, dest) && QFile::remove(path);
}
bool AppsModel::makeFolder(const QString& path) const {
    // Security batch67: desktop New Folder used to spawn a
    // bare PATH-resolved "mkdir" via launchExec, so a
    // ~/.local/bin shadow ran with LD_PRELOAD/BASH_ENV on a
    // shell-chosen coreutil (not a user-app launch). Native
    // creation spawns nothing: no shadow, no env to inherit,
    // and failure (exists / missing parent / no permission)
    // is an honest false instead of a detached silent miss.
    if (path.isEmpty() || QFileInfo::exists(path)) return false;
    return QDir().mkdir(path);
}
static QSet<QString> runningComms(const QSet<QString>& wanted);

int AppsModel::appIndexForExec(const QString& exec) const {
    const QString e = exec.trimmed();
    if (e.isEmpty()) return -1;
    auto it = m_byExec.constFind(e);
    if (it != m_byExec.constEnd()) return it.value();
    // Strip field codes + arguments: "glass-settings
    // --pane=X", "/usr/bin/glass-files %f" (already exact),
    // "glass-files /home/user" (Trash/Downloads launches).
    QString cmd = e;
    static const QRegularExpression fieldCodes(
        QStringLiteral("%[fFuUdDnNickvm]"));
    cmd.remove(fieldCodes);
    const QStringList parts = QProcess::splitCommand(cmd.trimmed());
    if (parts.isEmpty()) return -1;
    const QString prog = parts.first();
    it = m_byExec.constFind(prog);
    if (it != m_byExec.constEnd()) return it.value();
    if (prog.startsWith(QStringLiteral("/usr/bin/"))) {
        it = m_byExec.constFind(prog.mid(9));
        if (it != m_byExec.constEnd()) return it.value();
    }
    // Bare name for an app whose .desktop Exec carries args
    // ("/usr/bin/glass-files %f"): match by bin, unique only.
    const QString bin = QFileInfo(prog).fileName();
    int found = -1;
    for (int i = 0; i < m_apps.size(); ++i) {
        if (m_apps[i].bin != bin) continue;
        if (found >= 0) return -1; // ambiguous: refuse
        found = i;
    }
    return found;
}
QString AppsModel::canonicalExec(const QString& exec) const {
    const int i = appIndexForExec(exec);
    return i >= 0 ? m_apps[i].exec : exec;
}
bool AppsModel::isRunningApp(const QString& exec) {
    const int i = appIndexForExec(exec);
    if (i < 0) return false;
    // Same comm identity as the running dot, scanned fresh
    // at click time (runningComms is defined below).
    return !runningComms({m_apps[i].bin}).isEmpty();
}
QList<long> AppsModel::appPids(const QString& exec) const {
    QList<long> out;
    const int idx = appIndexForExec(exec);
    if (idx < 0) return out;
    QString cmd = m_apps[idx].exec;
    static const QRegularExpression fieldCodes(
        QStringLiteral("%[fFuUdDnNickvm]"));
    cmd.remove(fieldCodes);
    const QStringList parts = QProcess::splitCommand(cmd.trimmed());
    if (parts.isEmpty()) return out;
    const QString program = parts.first();
    const QString base = QFileInfo(program).fileName().toLower();
    // Generic interpreters/wrappers share their exe with
    // unrelated apps: hiding/raising by exe would hit them
    // all. Refuse honestly (quitApp has the identifying-arg
    // machinery; window verbs do not guess).
    static const QSet<QString> generic = {
        QStringLiteral("sh"), QStringLiteral("bash"),
        QStringLiteral("env"), QStringLiteral("flatpak"),
        QStringLiteral("wine"), QStringLiteral("mono"),
        QStringLiteral("java"), QStringLiteral("electron"),
        QStringLiteral("node"), QStringLiteral("xdg-open")};
    if (generic.contains(base) || base.startsWith(QStringLiteral("python"))
            || base.startsWith(QStringLiteral("perl"))
            || base.startsWith(QStringLiteral("ruby")))
        return out;
    QString expected;
    if (program.startsWith(QLatin1Char('/')))
        expected = QFileInfo(program).canonicalFilePath();
    else {
        const QString found = QStandardPaths::findExecutable(program);
        if (!found.isEmpty())
            expected = QFileInfo(found).canonicalFilePath();
    }
    if (expected.isEmpty()) return out;
    const uid_t uid = ::getuid();
    DIR* proc = ::opendir("/proc");
    if (!proc) return out;
    while (const dirent* e = ::readdir(proc)) {
        const char* name = e->d_name;
        if (name[0] < '0' || name[0] > '9') continue;
        char* end = nullptr;
        const long pid = std::strtol(name, &end, 10);
        if (!end || *end || pid <= 1 || pid == ::getpid()) continue;
        char path[64];
        std::snprintf(path, sizeof(path), "/proc/%ld", pid);
        struct stat st{};
        if (::stat(path, &st) != 0 || st.st_uid != uid) continue;
        std::snprintf(path, sizeof(path), "/proc/%ld/exe", pid);
        char target[PATH_MAX];
        const ssize_t n = ::readlink(path, target, sizeof(target) - 1);
        if (n <= 0 || n >= ssize_t(sizeof(target) - 1)) continue;
        target[n] = '\0';
        QString exe = QString::fromUtf8(target);
        if (exe.endsWith(QStringLiteral(" (deleted)"))) exe.chop(10);
        if (QFileInfo(exe).canonicalFilePath() == expected
                || exe == expected)
            out.append(pid);
    }
    ::closedir(proc);
    return out;
}
bool AppsModel::kwinWindowVerb(const QString& exec, bool hide) {
    const QList<long> pids = appPids(exec);
    if (pids.isEmpty()) return false;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    // Generated one-shot KWin script. Only validated integer
    // PIDs are embedded -- no exec/name text ever reaches
    // the compositor script, so there is nothing to inject.
    QStringList pidList;
    for (long pid : pids) pidList << QString::number(pid);
    const QString script = QStringLiteral(
        "(function(){var pids=[%1];"
        "var ws=workspace.windows||(workspace.windowList?workspace.windowList():[]);"
        "var last=null;"
        "for(var i=0;i<ws.length;++i){var w=ws[i];"
        "if(!w||w.specialWindow||w.desktopWindow)continue;"
        "if(pids.indexOf(w.pid)<0)continue;"
        "%2 last=w;}"
        "%3})();")
        .arg(pidList.join(QLatin1Char(',')),
             hide ? QStringLiteral("if(w.minimizable!==false)w.minimized=true;")
                  : QStringLiteral("w.minimized=false;"),
             hide ? QString()
                  : QStringLiteral("if(last)workspace.activeWindow=last;"));
    // Private temp file under the runtime dir (0700 by
    // session convention); deleted once KWin has run it.
    const QString runtime = QStandardPaths::writableLocation(
        QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) return false;
    static int counter = 0;
    const QString path = runtime + QStringLiteral("/glass-dock-verb-%1-%2.js")
        .arg(::getpid()).arg(++counter);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(script.toUtf8());
    f.close();
    const QString scriptName = QStringLiteral("glass-dock-verb-")
        + QString::number(::getpid()) + QLatin1Char('-')
        + QString::number(counter);
    QDBusMessage load = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
        QStringLiteral("org.kde.kwin.Scripting"),
        QStringLiteral("loadScript"));
    load << path << scriptName;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(load), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [watcher, scriptName, path] {
        watcher->deleteLater();
        const QVariantList args = watcher->isError()
            ? QVariantList() : watcher->reply().arguments();
        const int scriptId = args.isEmpty() ? -1 : args.at(0).toInt();
        if (scriptId < 0) { QFile::remove(path); return; }
        QDBusMessage run = QDBusMessage::createMethodCall(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Scripting/Script")
                + QString::number(scriptId),
            QStringLiteral("org.kde.kwin.Script"),
            QStringLiteral("run"));
        auto* runWatcher = new QDBusPendingCallWatcher(
            QDBusConnection::sessionBus().asyncCall(run));
        connect(runWatcher, &QDBusPendingCallWatcher::finished,
                runWatcher, [runWatcher, scriptName, path] {
            runWatcher->deleteLater();
            QFile::remove(path);
            QDBusMessage unload = QDBusMessage::createMethodCall(
                QStringLiteral("org.kde.KWin"),
                QStringLiteral("/Scripting"),
                QStringLiteral("org.kde.kwin.Scripting"),
                QStringLiteral("unloadScript"));
            unload << scriptName;
            QDBusConnection::sessionBus().asyncCall(unload);
        });
    });
    return true;
}
bool AppsModel::hideApp(const QString& exec) {
    return kwinWindowVerb(exec, true);
}
bool AppsModel::raiseApp(const QString& exec) {
    return kwinWindowVerb(exec, false);
}
QVariantList AppsModel::pidsForApp(const QString& exec) {
    QVariantList out;
    for (long pid : appPids(exec)) out.append(int(pid));
    return out;
}
void AppsModel::recordRecent(const QString& execIn) {
    const QString exec = canonicalExec(execIn);
    if (exec.trimmed().isEmpty()) return;
    QStringList recent = m_dockRecentExecs.isEmpty()
        ? m_settings->value(
              QStringLiteral("dock/recentExecs")).toStringList()
        : m_dockRecentExecs;
    recent.removeAll(exec);
    recent.prepend(exec);
    recent = recent.mid(0, 8);
    m_dockRecentExecs = recent;
    m_settings->setValue(QStringLiteral("dock/recentExecs"),
                         recent);
    // No sync() here: it blocked the GUI thread on the click
    // path (delay round 3). In-memory list above is already
    // authoritative for dock()/recentApps(); persistence
    // coalesces 1.5 s after the last launch.
    m_recentSyncTimer->start();
    m_dockDirty = true; emit countChanged();
}
// --- Trash / Downloads stacks -------------------------------------------
// Freedesktop trash home: $XDG_DATA_HOME/Trash (usually
// ~/.local/share/Trash), items in files/, metadata in info/.
// QStandardPaths has no TrashLocation; GenericDataLocation is
// $XDG_DATA_HOME. Files uses the same derivation, so both agree.
QString AppsModel::trashPath() const {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + QStringLiteral("/Trash");
}
QString AppsModel::trashFilesDir() const { return trashPath()+QStringLiteral("/files"); }
QString AppsModel::trashInfoDir() const { return trashPath()+QStringLiteral("/info"); }
void AppsModel::refreshTrash(){
    const QString files=trashFilesDir();
    // (Re-)arm the watcher: QFileSystemWatcher drops paths that are
    // deleted, and Trash/files only appears at the first trashing.
    for(const QString& dir:{trashPath(),files,trashInfoDir()})
        if(QFileInfo(dir).isDir() && !m_trashWatcher.directories().contains(dir))
            m_trashWatcher.addPath(dir);
    int count=0;
    if(QFileInfo(files).isDir()) {
        // Count without materialising the name list.
        QDirIterator it(files, QDir::AllEntries|QDir::Hidden
                                   |QDir::NoDotAndDotDot);
        while(it.hasNext()) { it.next(); ++count; }
    }
    if(count!=m_trashCount){ m_trashCount=count; emit trashChanged(); }
}
bool AppsModel::openTrash() const {
    // Create the dirs so Files opens an empty Trash instead of an
    // error on a profile that has never trashed anything.
    QDir().mkpath(trashFilesDir());
    QDir().mkpath(trashInfoDir());
    if(launchProgram(QStringLiteral("glass-files"),{QStringLiteral("trash://")}))
        return true;
    // No first-party Files installed: hand trash:/// to whatever file
    // manager the system registered, rather than doing nothing
    // (trusted xdg-open route, batch65, as openPath above).
    return openUrlTrustedHandler(
        QUrl(QStringLiteral("trash:///")));
}
bool AppsModel::openDownloads() const {
    const QString dir=QStandardPaths::writableLocation(
        QStandardPaths::DownloadLocation);
    if(!dir.isEmpty() && launchProgram(QStringLiteral("glass-files"),{dir}))
        return true;
    return !dir.isEmpty() && openPath(dir);
}
bool AppsModel::emptyTrash(){
    const QString files=trashFilesDir(), info=trashInfoDir();
    // Safety: refuse unless both targets are exactly the derived
    // Trash subdirectories (never a bare home/root-ish path).
    if(!files.endsWith(QStringLiteral("/Trash/files"))
       || !info.endsWith(QStringLiteral("/Trash/info"))
       || trashPath().size()<8)
        return false;
    bool ok=true;
    const auto clearDir=[&](const QString& dir,bool infoOnly){
        if(!QFileInfo(dir).isDir()) return;
        const QFileInfoList entries=QDir(dir).entryInfoList(
            QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot);
        for(const QFileInfo& e:entries){
            if(infoOnly && !e.fileName().endsWith(QStringLiteral(".trashinfo")))
                continue;
            // Symlinks (incl. to directories) are unlinked, never
            // followed into removeRecursively().
            const bool gone=(e.isDir() && !e.isSymLink())
                ? QDir(e.absoluteFilePath()).removeRecursively()
                : QFile::remove(e.absoluteFilePath());
            if(!gone) ok=false;
        }
    };
    clearDir(files,false);
    clearDir(info,true);
    // Cached per-directory sizes are stale once emptied (spec file).
    QFile::remove(trashPath()+QStringLiteral("/directorysizes"));
    refreshTrash();
    return ok && m_trashCount==0;
}
bool AppsModel::launch(int row) {
    if(row<0||row>=m_apps.size()) return false;
    return launchExec(m_apps[row].exec,m_apps[row].terminal);
}
// Only the bins the Dock actually shows matter: stop scanning
// /proc as soon as every wanted comm has been seen.
static QSet<QString> runningComms(const QSet<QString>& wanted){
    QSet<QString> out;
    if (wanted.isEmpty()) return out;
    // /proc/<pid>/comm is truncated by the kernel to 15 chars
    // (TASK_COMM_LEN-1), so a wanted bin longer than that could
    // never match verbatim: every 3 s Dock tick scanned all of
    // /proc and still showed no running dot for long-named apps.
    // Match on the truncated form, report the full bin name.
    // POSIX readdir/open/read: the QDir entryList + QFile +
    // QString per pid allocated for every process on the box
    // on every tick, wanted or not.
    QHash<QByteArray,QString> byComm;
    for (const QString& bin : wanted)
        byComm.insert(bin.left(15).toUtf8(), bin);
    DIR* proc = ::opendir("/proc");
    if (!proc) return out;
    char path[64];
    char buf[32];
    while (const dirent* e = ::readdir(proc)) {
        const char* name = e->d_name;
        if (name[0] < '0' || name[0] > '9') continue;
        bool numeric = true;
        for (const char* c = name + 1; *c; ++c)
            if (*c < '0' || *c > '9') { numeric = false; break; }
        if (!numeric) continue;
        const int len = std::snprintf(path, sizeof(path),
                                      "/proc/%s/comm", name);
        if (len < 0 || len >= int(sizeof(path))) continue;
        const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) continue;
        const ssize_t n = ::read(fd, buf, sizeof(buf) - 1);
        ::close(fd);
        if (n <= 0) continue;
        ssize_t end = n;
        while (end > 0 && (buf[end - 1] == '\n'
                           || buf[end - 1] == ' '
                           || buf[end - 1] == '\t'
                           || buf[end - 1] == '\r'))
            --end;
        const auto it = byComm.constFind(
            QByteArray(buf, int(end)));
        if (it != byComm.constEnd()) {
            out.insert(it.value());
            if (out.size() == wanted.size()) break;
        }
    }
    ::closedir(proc);
    return out;
}
namespace {
DockFileStamp dockFileStamp(const QString& path){
    const QFileInfo fi(path);
    if(!fi.exists()) return {};
    return {fi.size(), fi.lastModified().toMSecsSinceEpoch(),
            fi.birthTime().toMSecsSinceEpoch()};
}
} // namespace
bool AppsModel::setDockOrder(const QStringList& execs){
    QStringList clean;
    for (const QString& e : execs)
        if (!e.isEmpty() && e!=QStringLiteral("glass-launcher")
                && !clean.contains(e)) clean << e;
    if (clean.isEmpty()) return false;
    QSettings s;
    s.setValue(QStringLiteral("dock/orderExecs"), clean);
    s.sync();
    if(s.status()!=QSettings::NoError) return false;
    // Same stale-sync class setDockPinned already guards:
    // recordRecent's deferred m_settings sync must not
    // resurrect the pre-drag order (launch -> drag inside
    // the 1.5 s coalesce window). Mirror + cancel it.
    if(m_settings)
        m_settings->setValue(
            QStringLiteral("dock/orderExecs"), clean);
    if(m_recentSyncTimer) m_recentSyncTimer->stop();
    const QVariantList before=m_dockCache;
    m_dockOrderExecs=clean;
    m_dockDirty=true;
    if (dock()!=before) emit countChanged();
    return true;
}
bool AppsModel::quitApp(const QString& exec){
    const auto it=m_byExec.constFind(exec);
    if(it==m_byExec.constEnd()) return false;
    // Security batch33: the batch32 basename match SIGTERMed
    // EVERY same-uid process sharing the bin name -- an app
    // with Exec=python3/env/flatpak/sh ... would quit every
    // python3/env/flatpak/sh process the user owns, and an
    // unrelated same-named binary elsewhere matched too.
    // Resolve the real program and match the FULL canonical
    // exe path; generic interpreters/wrappers (whose exe is
    // shared by unrelated apps) refuse honestly instead.
    QString cmd=m_apps[it.value()].exec;
    static const QRegularExpression fieldCodes(
        QStringLiteral("%[fFuUdDnNickvm]"));
    cmd.remove(fieldCodes);
    const QStringList parts=QProcess::splitCommand(cmd.trimmed());
    if(parts.isEmpty()) return false;
    QString program=parts.first();
    int programIndex=0; // args after the real program (env unwrap)
    auto baseName=[](const QString& path){
        return QFileInfo(path).fileName().toLower(); };
    if(baseName(program)==QStringLiteral("env")){
        // env [-i] [-u NAME] [VAR=value] PROGRAM ...: the
        // program after the assignments is the real exe.
        QString real;
        for(int i=1;i<parts.size();++i){
            const QString& t=parts[i];
            if(t==QStringLiteral("-S")
                    ||t.startsWith(QStringLiteral("--split-string")))
                return false;
            if(t==QStringLiteral("--")){
                if(i+1<parts.size()){ real=parts[i+1];
                                       programIndex=i+1; }
                break;
            }
            if(t==QStringLiteral("-u")
                    ||t==QStringLiteral("--unset")
                    ||t==QStringLiteral("-C")
                    ||t==QStringLiteral("--chdir")){ ++i; continue; }
            if(t.startsWith(QLatin1Char('-'))) continue;
            static const QRegularExpression assign(
                QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*="));
            if(assign.match(t).hasMatch()) continue;
            real=t; programIndex=i; break;
        }
        if(real.isEmpty()) return false;
        program=real;
    }
    auto generic=[](const QString& base){
        static const QSet<QString> wrappers={
            QStringLiteral("sh"),QStringLiteral("bash"),
            QStringLiteral("dash"),QStringLiteral("ash"),
            QStringLiteral("zsh"),QStringLiteral("fish"),
            QStringLiteral("ksh"),QStringLiteral("mksh"),
            QStringLiteral("csh"),QStringLiteral("tcsh"),
            QStringLiteral("env"),QStringLiteral("flatpak"),
            QStringLiteral("snap"),QStringLiteral("wine"),
            QStringLiteral("wine64"),QStringLiteral("mono"),
            QStringLiteral("dotnet"),QStringLiteral("java"),
            QStringLiteral("javaw"),QStringLiteral("electron"),
            QStringLiteral("busybox"),QStringLiteral("xdg-open"),
            QStringLiteral("gio"),QStringLiteral("gtk-launch"),
            QStringLiteral("kioexec"),QStringLiteral("systemd-run"),
            QStringLiteral("nohup"),QStringLiteral("setsid"),
            QStringLiteral("timeout"),QStringLiteral("stdbuf"),
            QStringLiteral("nice"),QStringLiteral("ionice"),
            QStringLiteral("sudo"),QStringLiteral("doas"),
            QStringLiteral("pkexec"),QStringLiteral("runuser"),
            QStringLiteral("su"),QStringLiteral("dbus-run-session"),
            QStringLiteral("dbus-launch"),QStringLiteral("steam"),
            QStringLiteral("node"),QStringLiteral("nodejs"),
            QStringLiteral("deno"),QStringLiteral("bun")};
        if(wrappers.contains(base)) return true;
        for(const QString& pre:{QStringLiteral("python"),
                QStringLiteral("perl"),QStringLiteral("ruby"),
                QStringLiteral("php"),QStringLiteral("lua"),
                QStringLiteral("tclsh")})
            if(base.startsWith(pre)) return true;
        return false;
    };
    // Backend batch33 follow-through: a blanket generic refusal
    // makes Quit a dead row for every python3/node/java/electron
    // app. An interpreter whose Exec carries an identifying arg
    // (script path, -jar file, flatpak app id) can quit safely:
    // the process exe must be that interpreter AND its cmdline
    // must carry the arg verbatim. Shells/wrappers (sh, sudo,
    // xdg-open, ...) and bare interpreters still refuse.
    auto interpreterLike=[](const QString& base){
        static const QSet<QString> interpreters={
            QStringLiteral("mono"),QStringLiteral("dotnet"),
            QStringLiteral("java"),QStringLiteral("javaw"),
            QStringLiteral("electron"),QStringLiteral("node"),
            QStringLiteral("nodejs"),QStringLiteral("deno"),
            QStringLiteral("bun"),QStringLiteral("flatpak")};
        if(interpreters.contains(base)) return true;
        for(const QString& pre:{QStringLiteral("python"),
                QStringLiteral("perl"),QStringLiteral("ruby"),
                QStringLiteral("php"),QStringLiteral("lua"),
                QStringLiteral("tclsh")})
            if(base.startsWith(pre)) return true;
        return false;
    };
    auto isStrongArg=[](const QString& a){
        static const QRegularExpression appId(
            QStringLiteral("^[A-Za-z][A-Za-z0-9_-]*"
                           "(\\.[A-Za-z0-9_-]+){2,}$"));
        return (a.startsWith(QLatin1Char('/'))&&a.size()>2)
            ||a.contains(QStringLiteral("://"))
            ||appId.match(a).hasMatch();
    };
    auto collectIdentifying=[&]{
        QStringList out;
        bool seenStrong=false;
        for(const QString& a:parts.mid(programIndex+1)){
            // Code-exec before the first STRONG identifier:
            // the "arg" is code text, not identity -- refuse
            // even if a later strong arg would pass the
            // batch34 check. Batch35 closes the bypasses of
            // the batch34 out.isEmpty() test: joined forms
            // (python3 -cCODE /abs/x, node -eCODE, php -rCODE
            // -- code never enters identifying, so the strong
            // arg alone matched any interpreter carrying it),
            // a flag value first (python3 -W ignore -c ...),
            // and deno/bun eval. After a strong script path,
            // -c is the app's own config flag and the code/
            // config arg itself joins identifying (ALL-match
            // stays specific). Joined -r also refuses
            // pre-strong (php -rCODE; node -r<preload> loses
            // Quit honestly rather than guess).
            const bool joinedCode=a.size()>2
                &&a[0]==QLatin1Char('-')
                &&a[1]!=QLatin1Char('-')
                &&(a[1]==QLatin1Char('c')
                   ||a[1]==QLatin1Char('e')
                   ||a[1]==QLatin1Char('r'));
            if(!seenStrong
                    &&(a==QStringLiteral("-c")
                       ||a==QStringLiteral("-e")
                       ||a==QStringLiteral("--eval")
                       ||a.startsWith(QStringLiteral("--eval="))
                       ||joinedCode
                       ||(out.isEmpty()
                          &&a==QStringLiteral("eval"))))
                return QStringList();
            if(a.size()>1&&!a.startsWith(QLatin1Char('-'))
                    &&a!=QStringLiteral("run")){
                out<<a;
                if(isStrongArg(a)) seenStrong=true;
            }
        }
        return out;
    };
    QStringList identifying;
    if(generic(baseName(program))){
        if(!interpreterLike(baseName(program))) return false;
        identifying=collectIdentifying();
        if(identifying.isEmpty()) return false;
    }
    QString expected;
    if(program.contains(QLatin1Char('/'))){
        // Desktop Exec with a slash is an absolute path; a
        // relative one would resolve against the shell cwd,
        // which is not the app's -- refuse rather than guess.
        if(!program.startsWith(QLatin1Char('/'))) return false;
        expected=QFileInfo(program).canonicalFilePath();
    }else{
        const QString found=QStandardPaths::findExecutable(program);
        if(found.isEmpty()) return false;
        expected=QFileInfo(found).canonicalFilePath();
    }
    // Unresolvable (deleted/upgraded-away binary, script whose
    // /proc exe is its interpreter): no safe identity, refuse.
    // A symlink to a generic interpreter is generic too.
    if(expected.isEmpty()) return false;
    if(generic(baseName(expected))){
        // Symlink to an interpreter: same identifying-arg rule.
        if(!interpreterLike(baseName(expected))) return false;
        if(identifying.isEmpty()) identifying=collectIdentifying();
        if(identifying.isEmpty()) return false;
    }
    if(!identifying.isEmpty()){
        // Security batch34: batch33 matched ANY identifying arg,
        // so identity was only as strong as the weakest one --
        // Exec=python3 /opt/app/main.py 8080 SIGTERMed every
        // same-uid python3 with argv "8080", and a relative
        // script (node index.js, python3 main.py, deno task dev)
        // matched the same name in any directory. Require at
        // least one STRONG identifier (absolute path, URL, or
        // reverse-DNS app id / main class with >=2 dots) and,
        // below, ALL identifying args verbatim in cmdline.
        // Weak-only entries refuse honestly (fail closed).
        bool strong=false;
        for(const QString& a:identifying)
            if(isStrongArg(a)) strong=true;
        if(!strong) return false;
    }
    auto procExe=[](long pid){
        char path[64];
        std::snprintf(path,sizeof(path),"/proc/%ld/exe",pid);
        char target[PATH_MAX];
        const ssize_t n=::readlink(path,target,sizeof(target)-1);
        // At the buffer cap the path may be truncated; never
        // match (or signal) on a partial identity.
        if(n<=0||n>=ssize_t(sizeof(target)-1)) return QString();
        target[n]='\0';
        return QString::fromUtf8(target);
    };
    // Never quit the shell itself or its ancestors (supervisor,
    // compositor, session leader) even if an entry points at
    // the same binary.
    QSet<long> skip;
    long walk=::getpid();
    for(int depth=0;depth<64&&walk>1;++depth){
        skip.insert(walk);
        QFile status(QStringLiteral("/proc/%1/status").arg(walk));
        if(!status.open(QIODevice::ReadOnly)) break;
        long parent=0;
        for(const QByteArray& line:status.readAll().split('\n'))
            if(line.startsWith("PPid:"))
                parent=line.mid(5).trimmed().toLong();
        if(parent<=1||skip.contains(parent)) break;
        walk=parent;
    }
    {
        QString selfExe=procExe(::getpid());
        if(selfExe.endsWith(QStringLiteral(" (deleted)")))
            selfExe.chop(10);
        if(!selfExe.isEmpty()
                &&QFileInfo(selfExe).canonicalFilePath()==expected)
            return false;
    }
    DIR* proc=::opendir("/proc");
    if(!proc) return false;
    bool signalled=false;
    const uid_t uid=::getuid();
    while(const dirent* e=::readdir(proc)){
        const char* name=e->d_name;
        if(name[0]<'0'||name[0]>'9') continue;
        char* end=nullptr;
        const long pid=std::strtol(name,&end,10);
        if(!end||*end||pid<=1||skip.contains(pid)) continue;
        // pidfd first: it pins this exact process, so the
        // uid/exe checks below cannot race PID reuse between
        // check and signal (kill(pid) could hit a recycled
        // same-uid pid). No pidfd = fail closed.
        const int pidfd=int(::syscall(SYS_pidfd_open,pid_t(pid),0));
        if(pidfd<0) continue;
        char path[64];
        std::snprintf(path,sizeof(path),"/proc/%ld",pid);
        struct stat st{};
        QString exe;
        if(::stat(path,&st)==0&&st.st_uid==uid) exe=procExe(pid);
        bool match=false;
        if(!exe.isEmpty()){
            if(QFileInfo(exe).canonicalFilePath()==expected)
                match=true;
            else if(exe.endsWith(QStringLiteral(" (deleted)"))
                    &&!QFileInfo::exists(exe)){
                // Deleted-but-running (upgraded) binary: the
                // stripped path is its real former path. The
                // exists() guard keeps a literal file named
                // "<path> (deleted)" from matching by suffix.
                QString stripped=exe; stripped.chop(10);
                match=(stripped==expected);
            }
        }
        if(match&&!identifying.isEmpty()){
            match=false;
            std::snprintf(path,sizeof(path),
                          "/proc/%ld/cmdline",pid);
            QFile f(QString::fromLatin1(path));
            if(f.open(QIODevice::ReadOnly)){
                // Exact argv elements only (no substring/prefix
                // collision), and ALL identifying args must be
                // present (batch34: ANY let a common trailing
                // arg like a port number match unrelated apps).
                const QList<QByteArray> argv=
                    f.readAll().split('\0');
                match=true;
                for(const QString& a:identifying)
                    if(!argv.contains(a.toUtf8())) match=false;
            }
        }
        if(match&&::syscall(SYS_pidfd_send_signal,pidfd,
                             SIGTERM,nullptr,0)==0)
            signalled=true;
        ::close(pidfd);
    }
    ::closedir(proc);
    if(signalled){
        // Quit is the real close (mac grammar, Pratik Dec
        // 23): a non-pinned app's icon leaves the Dock
        // instead of lingering as a "recent" forever. Drop
        // every alias form of this app from recents.
        const int qi = appIndexForExec(exec);
        if(qi>=0){
            QStringList recent=m_dockRecentExecs;
            recent.removeIf([this,qi](const QString& e){
                return appIndexForExec(e)==qi; });
            if(recent!=m_dockRecentExecs){
                m_dockRecentExecs=recent;
                QSettings st; st.setValue(
                    QStringLiteral("dock/recentExecs"),recent);
                if(m_settings) m_settings->setValue(
                    QStringLiteral("dock/recentExecs"),recent);
                if(m_recentSyncTimer) m_recentSyncTimer->stop();
                st.sync();
            }
        }
        m_dockDirty=true;
        refreshRunning();
        // SIGTERM is async: re-check once the process is
        // actually gone so dot/icon clear promptly.
        QTimer::singleShot(600,this,[this]{refreshRunning();});
        QTimer::singleShot(1800,this,[this]{refreshRunning();});
    }
    return signalled;
}
bool AppsModel::setDockPinned(const QString& execIn,bool keep){
    const int appIdx=appIndexForExec(execIn);
    if(appIdx<0
            ||execIn==QStringLiteral("glass-launcher")) return false;
    const QString exec=m_apps[appIdx].exec;
    const auto it=m_byExec.constFind(exec);
    // Files stays like Finder on macOS: no Remove row, and
    // the backend refuses too so no caller can strand it.
    if(!keep&&m_apps[it.value()].bin==QStringLiteral("glass-files"))
        return false;
    QSettings s;
    s.sync(); // pick up external writes before read-modify-write
    QStringList kept=s.value(QStringLiteral("dock/keptExecs"))
                         .toStringList();
    QStringList removed=s.value(
        QStringLiteral("dock/removedExecs")).toStringList();
    QStringList recent=s.value(
        QStringLiteral("dock/recentExecs")).toStringList();
    QStringList order=s.value(
        QStringLiteral("dock/orderExecs")).toStringList();
    // Exec strings are only ever lookup keys into m_byExec
    // (never executed from config), but keep the stored
    // lists duplicate-free so a hand-edited config cannot
    // grow dock() work unboundedly.
    kept.removeDuplicates(); removed.removeDuplicates();
    recent.removeDuplicates(); order.removeDuplicates();
    for(QStringList* list:{&kept,&removed,&recent,&order}){
        list->removeAll(QString());
        *list=list->mid(0,128);
    }
    // Purge every alias form (bare/absolute/with-args) of
    // this app from all lists, then store canonical only:
    // an alias left in recents resurfaced as a duplicate
    // recent icon next to the pinned one (Pratik Dec 23).
    for(QStringList* list:{&kept,&removed,&recent,&order})
        list->removeIf([this,appIdx](const QString& e){
            return appIndexForExec(e)==appIdx; });
    if(keep){ kept<<exec; }
    else { removed<<exec; }
    s.setValue(QStringLiteral("dock/keptExecs"),kept);
    s.setValue(QStringLiteral("dock/removedExecs"),removed);
    s.setValue(QStringLiteral("dock/recentExecs"),recent);
    s.setValue(QStringLiteral("dock/orderExecs"),order);
    s.sync();
    // Honest failure: a failed sync (full/read-only config)
    // must not report Keep/Remove success that will vanish
    // on relogin; in-memory lists stay at the old state.
    if(s.status()!=QSettings::NoError) return false;
    // recordRecent's deferred m_settings sync must not resurrect
    // a just-removed recent (launch -> Remove inside the 1.5 s
    // coalesce window flushes m_settings' stale cached list):
    // mirror the new lists there and cancel the pending sync.
    if(m_settings){
        m_settings->setValue(QStringLiteral("dock/keptExecs"),kept);
        m_settings->setValue(QStringLiteral("dock/removedExecs"),removed);
        m_settings->setValue(QStringLiteral("dock/recentExecs"),recent);
        m_settings->setValue(QStringLiteral("dock/orderExecs"),order);
    }
    if(m_recentSyncTimer) m_recentSyncTimer->stop();
    const QVariantList before=m_dockCache;
    m_dockKeptExecs=kept; m_dockRemovedExecs=removed;
    m_dockRecentExecs=recent; m_dockOrderExecs=order;
    m_dockDirty=true;
    if(dock()!=before) emit countChanged();
    return true;
}
bool AppsModel::showInFiles(const QString& exec) const {
    const auto it=m_byExec.constFind(exec);
    if(it==m_byExec.constEnd()) return false;
    const QString desktop=m_apps[it.value()].desktopPath;
    // Empty desktopPath would make absolutePath() the shell
    // cwd and open that instead of refusing; a since-deleted
    // .desktop (uninstalled after scan) refuses too instead
    // of opening its old folder as if the app still existed.
    if(desktop.isEmpty()
            ||!desktop.endsWith(QStringLiteral(".desktop"))
            ||!QFileInfo(desktop).isFile())
        return false;
    const QString dir=QFileInfo(desktop).absolutePath();
    if(!dir.startsWith(QLatin1Char('/'))
            ||!QFileInfo(dir).isDir()) return false;
    if(launchProgram(QStringLiteral("glass-files"),{dir}))
        return true;
    return openPath(dir);
}

// --- Open at Login (batch1017 F9) ---
static QString autostartDir1017(){
    const QString cfg=qEnvironmentVariable("XDG_CONFIG_HOME");
    return (cfg.isEmpty()?QDir::homePath()+QStringLiteral("/.config"):cfg)
        +QStringLiteral("/autostart");
}
static bool desktopKey1017(const QString& content,const QString& key,
                           QString* value){
    bool inEntry=false;
    for(const QString& line:content.split(QLatin1Char('\n'))){
        const QString t=line.trimmed();
        if(t.startsWith(QLatin1Char('['))){
            inEntry=t==QStringLiteral("[Desktop Entry]"); continue; }
        if(!inEntry) continue;
        const int eq=t.indexOf(QLatin1Char('='));
        if(eq>0&&t.left(eq).trimmed()==key){
            if(value)*value=t.mid(eq+1).trimmed();
            return true; }
    }
    return false;
}
static QString setDesktopKeys1017(QString content,bool on){
    // Replace/append Hidden + X-GNOME-Autostart-enabled inside
    // [Desktop Entry] only (Settings backend grammar).
    QStringList lines=content.split(QLatin1Char('\n'));
    const QPair<QString,QString> keys[2]={
        {QStringLiteral("Hidden"),on?QStringLiteral("false"):QStringLiteral("true")},
        {QStringLiteral("X-GNOME-Autostart-enabled"),
         on?QStringLiteral("true"):QStringLiteral("false")}};
    for(const auto& kv:keys){
        bool inEntry=false,done=false; int entryEnd=-1;
        for(int i=0;i<lines.size();++i){
            const QString t=lines[i].trimmed();
            if(t.startsWith(QLatin1Char('['))){
                if(inEntry&&entryEnd<0)entryEnd=i;
                inEntry=t==QStringLiteral("[Desktop Entry]"); continue; }
            if(!inEntry)continue;
            const int eq=t.indexOf(QLatin1Char('='));
            if(eq>0&&t.left(eq).trimmed()==kv.first){
                lines[i]=kv.first+QLatin1Char('=')+kv.second; done=true; }
        }
        if(!done){
            const QString add=kv.first+QLatin1Char('=')+kv.second;
            if(entryEnd>=0)lines.insert(entryEnd,add);
            else lines.append(add);
        }
    }
    return lines.join(QLatin1Char('\n'));
}
static bool autostartEnabled1017(const QString& path){
    // Security batch1150: a FIFO/device entry blocked the
    // Dock menu on open; only a regular file can be enabled.
    if(!QFileInfo(path).isFile())return false;
    QFile f(path); if(!f.open(QIODevice::ReadOnly))return false;
    const QString c=QString::fromUtf8(f.read(262144));
    QString v;
    if(desktopKey1017(c,QStringLiteral("Hidden"),&v)
            &&v.compare(QStringLiteral("true"),Qt::CaseInsensitive)==0)
        return false;
    if(desktopKey1017(c,QStringLiteral("X-GNOME-Autostart-enabled"),&v)
            &&v.compare(QStringLiteral("false"),Qt::CaseInsensitive)==0)
        return false;
    return true;
}
bool AppsModel::opensAtLogin(const QString& exec) const {
    const int i=appIndexForExec(exec); if(i<0)return false;
    const QString id=QFileInfo(m_apps[i].desktopPath).fileName();
    if(id.isEmpty()||id.contains(QLatin1Char('/')))return false;
    const QString user=autostartDir1017()+QLatin1Char('/')+id;
    const QFileInfo userInfo(user);
    if(userInfo.exists()||userInfo.isSymLink())
        return autostartEnabled1017(user);
    // System autostart counts until a user override hides it.
    for(const QString& d:QStandardPaths::standardLocations(
            QStandardPaths::GenericConfigLocation)){
        const QString sys=d+QStringLiteral("/autostart/")+id;
        if(sys!=user&&QFileInfo::exists(sys))
            return autostartEnabled1017(sys);
    }
    return false;
}
bool AppsModel::setOpensAtLogin(const QString& exec,bool on){
    const int i=appIndexForExec(exec); if(i<0)return false;
    const QString src=m_apps[i].desktopPath;
    const QString id=QFileInfo(src).fileName();
    if(id.isEmpty()||id.contains(QLatin1Char('/'))
            ||!id.endsWith(QStringLiteral(".desktop")))return false;
    const QString dir=autostartDir1017();
    const QString dest=dir+QLatin1Char('/')+id;
    // Security batch1150: the entry is replaced itself, never
    // written through (Settings batch626 shape). The old bare
    // QFile WriteOnly|Truncate followed a planted symlink at
    // the autostart path, truncating its target outside the
    // autostart folder on a mere Dock toggle, created a
    // dangling link's target, and blocked opening a FIFO
    // entry. Read only a regular non-link entry (else the
    // app's own .desktop), write a temp file in the
    // autostart folder and rename it over the entry name:
    // rename replaces a symlink/FIFO itself, so no target is
    // ever touched.
    const QFileInfo destInfo(dest);
    const bool destRegular=destInfo.isFile()&&!destInfo.isSymLink();
    if(!destRegular&&!QFileInfo(src).isFile())return false;
    QString content;
    QFile in(destRegular?dest:src);
    if(!in.open(QIODevice::ReadOnly))return false;
    content=QString::fromUtf8(in.read(262144)); in.close();
    if(!content.contains(QStringLiteral("[Desktop Entry]")))return false;
    if(!QDir().mkpath(dir))return false;
    // QSaveFile follows a symlink at the destination, so it
    // cannot be used here; mkstemp + rename (batch626) can.
    const QByteArray bytes=setDesktopKeys1017(content,on).toUtf8();
    QByteArray tmpl=(dir+QStringLiteral(
        "/.vision-autostart-XXXXXX")).toUtf8();
    const int fd=::mkstemp(tmpl.data());
    if(fd<0)return false;
    mode_t mode=0644;
    struct stat st{};
    if(destRegular&&::lstat(dest.toUtf8().constData(),&st)==0
            &&S_ISREG(st.st_mode))
        mode=st.st_mode&0777;
    bool ok=::fchmod(fd,mode)==0;
    qint64 done=0;
    while(ok&&done<bytes.size()){
        const ssize_t n=::write(fd,bytes.constData()+done,
                                size_t(bytes.size()-done));
        if(n<0&&errno==EINTR)continue;
        if(n<=0)ok=false; else done+=n;
    }
    if(::close(fd)!=0)ok=false;
    if(ok)ok=::rename(tmpl.constData(),
                      dest.toUtf8().constData())==0;
    ::unlink(tmpl.constData());
    if(!ok)return false;
    return opensAtLogin(exec)==on; // re-read confirm, never claim
}

QVariantList AppsModel::downloadsItems(int limit) const {
    QVariantList out;
    const QString dir=QStandardPaths::writableLocation(
        QStandardPaths::DownloadLocation);
    if (dir.isEmpty()) return out;
    QFileInfoList items=QDir(dir).entryInfoList(
        QDir::AllEntries|QDir::NoDotAndDotDot);
    std::sort(items.begin(), items.end(),
        [](const QFileInfo& x, const QFileInfo& y){
            return x.lastModified()>y.lastModified(); });
    for (const QFileInfo& fi : items) {
        if (out.size()>=qMax(1,limit)) break;
        out.push_back(QVariantMap{
            {QStringLiteral("name"),fi.fileName()},
            {QStringLiteral("path"),fi.absoluteFilePath()},
            {QStringLiteral("isDir"),fi.isDir()}});
    }
    return out;
}
void AppsModel::refreshRunning(){
    const QVariantList before=m_dockCache;
    m_dockDirty=true;
    if(dock()!=before) emit countChanged();
}
QVariantList AppsModel::dock() const {
    // Pref/recent changes invalidate the cache by file stamp,
    // so a Settings toggle applies without a timer forcing a
    // full rebuild (and dock() stays honest when called direct).
    const DockFileStamp prefStamp=dockFileStamp(
        GlassWallpaper::sharedConfigPath());
    if(m_dockSettingsFile.isEmpty())
        m_dockSettingsFile=QSettings().fileName();
    const DockFileStamp recentStamp=dockFileStamp(m_dockSettingsFile);
    if(!(prefStamp==m_dockPrefStamp)
            || !(recentStamp==m_dockRecentStamp))
        m_dockDirty=true;
    if (!m_dockDirty) return m_dockCache;
    if(!(recentStamp==m_dockRecentStamp)){
        m_dockRecentStamp=recentStamp;
        QSettings s;
        m_dockRecentExecs=s.value(
            QStringLiteral("dock/recentExecs")).toStringList();
        m_dockOrderExecs=s.value(
            QStringLiteral("dock/orderExecs")).toStringList();
        m_dockKeptExecs=s.value(
            QStringLiteral("dock/keptExecs")).toStringList();
        m_dockRemovedExecs=s.value(
            QStringLiteral("dock/removedExecs")).toStringList();
    }
    // Pinned Dock: first-party Glass apps in macOS-like order,
    // only if installed (indices resolved in reload()).
    struct Pick { const AppEntry* app; QString bin; bool recent; };
    QVector<Pick> picks; QSet<QString> wanted;
    // Identity is the scanned app INDEX, never the raw exec
    // string: pinned "/usr/bin/glass-settings" vs recent
    // "glass-settings" (menu-bar launch) compared unequal,
    // so every opened pinned app duplicated as a recent
    // with Keep in Dock / no Quit (Pratik Dec 23).
    QSet<int> pickedIdx, removedIdx;
    for (const QString& e : m_dockRemovedExecs) {
        const int i = appIndexForExec(e);
        if (i >= 0) removedIdx.insert(i);
    }
    for (int i : m_pinnedIndices) {
        if (removedIdx.contains(i) || pickedIdx.contains(i)) continue;
        const AppEntry& a = m_apps[i];
        pickedIdx.insert(i);
        picks.push_back({&a, a.bin, false}); wanted.insert(a.bin);
    }
    // Keep in Dock: user-kept apps join the pinned group
    // (drag-reorderable, not recents) until removed.
    for (const QString& exec : m_dockKeptExecs) {
        const int i = appIndexForExec(exec);
        if (i < 0 || removedIdx.contains(i)
                || pickedIdx.contains(i)) continue;
        const AppEntry& a = m_apps[i];
        pickedIdx.insert(i);
        picks.push_back({&a, a.bin, false}); wanted.insert(a.bin);
    }
    // User drag-reorder wins over the default pinned order;
    // apps not in the saved list keep default order after it.
    if (!m_dockOrderExecs.isEmpty()) {
        QHash<int,int> orderOf;
        for (int n = 0; n < m_dockOrderExecs.size(); ++n) {
            const int i = appIndexForExec(m_dockOrderExecs[n]);
            if (i >= 0 && !orderOf.contains(i)) orderOf.insert(i, n);
        }
        std::stable_sort(picks.begin(), picks.end(),
            [this, &orderOf](const Pick& x, const Pick& y){
                const int xi = orderOf.value(
                    int(x.app - m_apps.constData()), 1000000);
                const int yi = orderOf.value(
                    int(y.app - m_apps.constData()), 1000000);
                return xi < yi;
            });
    }
    if(!(prefStamp==m_dockPrefStamp)){
        m_dockPrefStamp=prefStamp;
        const QVariant pref = GlassWallpaper::sharedGet(
            QStringLiteral(
                "customize/desktop-dock-show-suggested-and-recent-apps-in-dock"),
            QVariant());
        m_dockShowRecent = !pref.isValid() || pref.toBool()
            || pref.toString() == QLatin1String("true")
            || pref.toString() == QLatin1String("1");
    }
    // Unpinned apps show ONLY while running (Pratik Dec 23
    // 18:50: "after closing it, it should not be kept in
    // the dock"). No persistent recents clutter, no silent
    // auto-pin: the running section is derived from live
    // processes, so close/quit removes the icon and next
    // login does not resurrect it. Resident apps (window
    // closed, process alive) honestly keep icon + dot
    // until Dock Quit. Remove-from-Dock on a running
    // pinned app lands here as running-only, then leaves
    // on quit -- removedIdx suppresses pinning, never the
    // running icon. Recent-list order first, then any
    // other running app (opened outside the shell).
    {
        QSet<QString> allBins;
        for (const AppEntry& a : m_apps) allBins.insert(a.bin);
        const QSet<QString> runningAll = runningComms(allBins);
        int added = 0;
        auto addRunning = [&](int i) {
            if (added >= 8 || i < 0 || pickedIdx.contains(i))
                return;
            const AppEntry& a = m_apps[i];
            if (!runningAll.contains(a.bin)) return;
            pickedIdx.insert(i);
            picks.push_back({&a, a.bin, true});
            wanted.insert(a.bin);
            ++added;
        };
        if (m_dockShowRecent)
            for (const QString& exec : m_dockRecentExecs)
                addRunning(appIndexForExec(exec));
        for (int i = 0; i < m_apps.size(); ++i)
            addRunning(i);
    }
    const QSet<QString> running = runningComms(wanted);
    // The 3 s tick rebuilds this list even when nothing
    // changed: same picks (exec + recent flag, in order) and
    // same running set = the cached list is already exact,
    // so skip the QVariantMap allocations entirely.
    QStringList picksKey;
    picksKey.reserve(picks.size());
    for (const Pick& p : picks)
        picksKey << p.app->exec
                     + (p.recent ? QStringLiteral("\x01r")
                                 : QString());
    if (picksKey == m_dockPicksKey && running == m_dockRunning
            && !m_dockCache.isEmpty()) {
        m_dockDirty = false;
        return m_dockCache;
    }
    m_dockPicksKey = picksKey;
    m_dockRunning = running;
    QVariantList out; out.reserve(picks.size());
    for (const Pick& p : picks)
        out.push_back(QVariantMap{{QStringLiteral("name"),p.app->name},
            {QStringLiteral("exec"),p.app->exec},{QStringLiteral("icon"),p.app->icon},
            {QStringLiteral("running"),running.contains(p.bin)},
            {QStringLiteral("desktopId"),
             QFileInfo(p.app->desktopPath).completeBaseName()},
            {QStringLiteral("recent"),p.recent}});
    m_dockCache = out; m_dockDirty = false;
    return out;
}
