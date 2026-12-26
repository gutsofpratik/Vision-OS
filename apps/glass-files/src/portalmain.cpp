// Vision OS file-chooser portal backend (Dec 23 2026, Pratik:
// "Save Image As compatibility dialog must be designed too --
// glass, sidebar, proper buttons, not raw GTK/Qt chooser look").
//
// Implements org.freedesktop.impl.portal.FileChooser so every
// foreign app that goes through xdg-desktop-portal (Firefox
// Save Image As / Open / Save with
// widget.use-xdg-desktop-portal.file-picker=1, Flatpaks, Qt and
// GTK portal users) gets the Vision Files picker -- sidebar
// places, glass plate, mac Save/Cancel grammar -- instead of the
// KDE/GTK chooser. glass-portals.conf prefers this backend for
// FileChooser only and keeps kde for every other interface
// (screencast, screenshot, settings), with kde as the fallback
// if this service ever fails to start.
//
// Honest limits, named not faked:
//  * parent_window ("wayland:<xdg-foreign handle>") cannot be
//    turned into a Qt transient parent cross-process without the
//    xdg-foreign protocol, so the picker is a centred dialog
//    window (KWin dialog rule: VisionGlass chrome, centred on
//    the parent screen) rather than a sheet attached to the
//    browser window, and the parent is not dimmed by us. Modal
//    grammar comes from the portal contract: the requesting app
//    blocks on the reply.
//  * "choices" (extra combo/check options some apps pass) are
//    not rendered; an empty choices result is returned, which
//    the portal spec allows (apps fall back to their default).
//  * Filters: glob patterns (type 0) are applied; MIME patterns
//    (type 1) are mapped for the common image/text families and
//    otherwise shown unfiltered rather than hiding files the
//    user may legitimately pick.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDBusPendingCallWatcher>
#include <QDBusArgument>
#include <QVariantMap>
#include <QQueue>
#include <algorithm>
#include "glassscreenshot.h"
#include "portalnames.h"
#include "portalprivacy.h"
#include <glasspreferences.h>

namespace {

struct Request {
    QDBusMessage message;      // delayed reply target
    QDBusObjectPath handle;    // Request object path (Close)
    QString mode;              // open | save | savefiles
    QString title;
    QString acceptLabel;
    QString initialFolder;
    QString initialName;
    QStringList saveNames;     // savefiles: names to place
    QStringList nameFilters;   // globs, may be empty
    // Filter groups for the Format chooser (batch644 F12):
    // label + globs per app-supplied filter, in app order.
    QList<QPair<QString, QStringList>> filterGroups;
    int initialFilterIndex = 0;
    bool multiple = false;
    bool directory = false;
    bool modal = true;
    bool handleRegistered = false; // we own handle.path() on the bus
    QString sender;            // unique name that opened it (batch676)
};

// ay / aay options arrive as QByteArray with a trailing NUL.
QString pathFromBytes(const QVariant& v) {
    QByteArray b = v.toByteArray();
    if (b.endsWith('\0')) b.chop(1);
    return QString::fromUtf8(b);
}

// a(sa(us)) filters -> glob list. Type 0 = glob, 1 = MIME type.
QStringList globsFromFilters(const QVariant& v) {
    QStringList globs;
    const QDBusArgument arg = v.value<QDBusArgument>();
    if (arg.currentType() != QDBusArgument::ArrayType) return globs;
    arg.beginArray();
    while (!arg.atEnd()) {
        arg.beginStructure();
        QString name; arg >> name;
        arg.beginArray();
        while (!arg.atEnd()) {
            arg.beginStructure();
            uint type = 0; QString pattern;
            arg >> type >> pattern;
            arg.endStructure();
            if (globs.size() >= portalnames::kMaxFilters) continue;
            if (type == 0 && !pattern.isEmpty()
                && pattern.size() <= portalnames::kMaxNameBytes) {
                globs << pattern;
            } else if (type == 1) {
                // Common families only; unknown MIME stays
                // unfiltered (see header note).
                if (pattern == QLatin1String("image/*"))
                    globs << QStringLiteral("*.png") << QStringLiteral("*.jpg")
                          << QStringLiteral("*.jpeg") << QStringLiteral("*.gif")
                          << QStringLiteral("*.webp") << QStringLiteral("*.svg")
                          << QStringLiteral("*.bmp") << QStringLiteral("*.avif");
                else if (pattern == QLatin1String("text/*"))
                    globs << QStringLiteral("*.txt") << QStringLiteral("*.md");
                else if (pattern == QLatin1String("application/pdf"))
                    globs << QStringLiteral("*.pdf");
            }
        }
        arg.endArray();
        arg.endStructure();
    }
    arg.endArray();
    globs.removeDuplicates();
    return globs;
}

// a(sa(us)) filters -> labelled groups for the chooser. Same
// glob/MIME mapping as globsFromFilters, per group; a group
// whose patterns map to nothing is dropped (never a chooser
// entry that hides every file).
QList<QPair<QString, QStringList>> groupsFromFilters(const QVariant& v) {
    QList<QPair<QString, QStringList>> groups;
    const QDBusArgument arg = v.value<QDBusArgument>();
    if (arg.currentType() != QDBusArgument::ArrayType) return groups;
    arg.beginArray();
    while (!arg.atEnd()) {
        arg.beginStructure();
        QString name; arg >> name;
        QStringList globs;
        arg.beginArray();
        while (!arg.atEnd()) {
            arg.beginStructure();
            uint type = 0; QString pattern;
            arg >> type >> pattern;
            arg.endStructure();
            if (globs.size() >= portalnames::kMaxFilters) continue;
            if (type == 0 && !pattern.isEmpty()
                && pattern.size() <= portalnames::kMaxNameBytes) {
                globs << pattern;
            } else if (type == 1) {
                if (pattern == QLatin1String("image/*"))
                    globs << QStringLiteral("*.png") << QStringLiteral("*.jpg")
                          << QStringLiteral("*.jpeg") << QStringLiteral("*.gif")
                          << QStringLiteral("*.webp") << QStringLiteral("*.svg")
                          << QStringLiteral("*.bmp") << QStringLiteral("*.avif");
                else if (pattern == QLatin1String("text/*"))
                    globs << QStringLiteral("*.txt") << QStringLiteral("*.md");
                else if (pattern == QLatin1String("application/pdf"))
                    globs << QStringLiteral("*.pdf");
            }
        }
        arg.endArray();
        arg.endStructure();
        globs.removeDuplicates();
        if (!globs.isEmpty()
            && groups.size() < portalnames::kMaxFilters)
            groups.append({name.isEmpty()
                               ? globs.join(QStringLiteral(", "))
                               : portalnames::boundedLabel(name),
                           globs});
    }
    arg.endArray();
    return groups;
}

} // namespace

// One in-flight request at a time; further calls queue in order
// (two apps saving at once get two pickers, never a lost reply).
class FileChooserPortal : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString acceptLabel READ acceptLabel NOTIFY changed)
    Q_PROPERTY(QString initialFolder READ initialFolder NOTIFY changed)
    Q_PROPERTY(QString initialName READ initialName NOTIFY changed)
    Q_PROPERTY(QStringList nameFilters READ nameFilters NOTIFY changed)
    Q_PROPERTY(bool multiple READ multiple NOTIFY changed)
    Q_PROPERTY(bool directory READ directory NOTIFY changed)
    Q_PROPERTY(QStringList saveNames READ saveNames NOTIFY changed)
    Q_PROPERTY(QVariantList filterGroups READ filterGroups NOTIFY changed)
    Q_PROPERTY(int initialFilterIndex READ initialFilterIndex NOTIFY changed)
public:
    explicit FileChooserPortal(QObject* parent = nullptr) : QObject(parent) {}

    bool active() const { return m_current.has_value(); }
    QString mode() const { return m_current ? m_current->mode : QString(); }
        // Security batch985: master turned OFF while the picker
        // was open -- the pick must not become a grant.
        if (m_current && !portalprivacy::filesAndFoldersMasterOn()) {
            finish(2, {}); return;
        }
    QString title() const { return m_current ? m_current->title : QString(); }
    QString acceptLabel() const {
        if (!m_current) return QString();
        if (!m_current->acceptLabel.isEmpty()) return m_current->acceptLabel;
        return m_current->mode == QLatin1String("open")
            ? tr("Open") : tr("Save");
    }
    QString initialFolder() const {
        if (m_current && !m_current->initialFolder.isEmpty()
            && QFileInfo(m_current->initialFolder).isDir())
            return m_current->initialFolder;
        const QString dl = QStandardPaths::writableLocation(
            QStandardPaths::DownloadLocation);
        return dl.isEmpty() ? QDir::homePath() : dl;
    }
    QString initialName() const {
        return m_current ? m_current->initialName : QString();
    }
    QStringList nameFilters() const {
        return m_current ? m_current->nameFilters : QStringList();
    }
    bool multiple() const { return m_current && m_current->multiple; }
    bool directory() const { return m_current && m_current->directory; }
    // SaveFiles names being placed, so the picker can show
    // them (and collisions) before committing (batch644 F5).
    QStringList saveNames() const {
        return m_current ? m_current->saveNames : QStringList();
    }
    QVariantList filterGroups() const {
        QVariantList out;
        if (!m_current) return out;
        for (const auto& g : m_current->filterGroups) {
            QVariantMap m;
            m[QStringLiteral("label")] = g.first;
            m[QStringLiteral("globs")] = g.second;
            out << m;
        }
        return out;
    }
    int initialFilterIndex() const {
        return m_current ? m_current->initialFilterIndex : 0;
    }

    // Sidebar places for the picker: label + path, only places
    // that exist on this machine (never a dead row).
    Q_INVOKABLE QVariantList places() const {
        QVariantList out;
        // Icon names are GlassIcon/IconMap names (vendored
        // MacTahoe symbolic set), never hand-drawn glyphs.
        const struct { const char* label; const char* icon;
                       QStandardPaths::StandardLocation loc; }
        rows[] = {
            {"Home", "home", QStandardPaths::HomeLocation},
            {"Desktop", "display", QStandardPaths::DesktopLocation},
            {"Documents", "document", QStandardPaths::DocumentsLocation},
            {"Downloads", "downloads", QStandardPaths::DownloadLocation},
            {"Pictures", "gallery", QStandardPaths::PicturesLocation},
            {"Music", "music", QStandardPaths::MusicLocation},
            {"Videos", "film", QStandardPaths::MoviesLocation},
        };
        // Coinciding XDG dirs (Downloads == Home on a bare
        // profile) must not paint two selected rows (F10).
        QStringList seenPaths;
        for (const auto& r : rows) {
            const QString p = QStandardPaths::writableLocation(r.loc);
            if (p.isEmpty() || !QFileInfo(p).isDir()) continue;
            const QString canon = QFileInfo(p).canonicalFilePath();
            const QString key = canon.isEmpty() ? p : canon;
            if (seenPaths.contains(key)) continue;
            seenPaths << key;
            QVariantMap m;
            m[QStringLiteral("label")] = tr(r.label);
            m[QStringLiteral("path")] = p;
            m[QStringLiteral("icon")] = QString::fromLatin1(r.icon);
        // Security batch985: Files and Folders master OFF -- no
        // picker, no queue slot, no URIs; answer at once.
        if (!portalprivacy::filesAndFoldersMasterOn()) {
            reply(r, 2, {});
            return;
        }
            out << m;
        }
        return out;
    }

    Q_INVOKABLE bool exists(const QString& path) const {
        return QFileInfo::exists(path);
    }
    Q_INVOKABLE bool isDir(const QString& path) const {
        return QFileInfo(path).isDir();
    }
    // ok | missing | unreadable | readonly, for the empty/
    // error states and the disabled-accept reason (F9/F12).
    Q_INVOKABLE QString folderState(const QString& path) const {
        const QFileInfo fi(path);
        if (!fi.exists() || !fi.isDir())
            return QStringLiteral("missing");
        if (!fi.isReadable() || !fi.isExecutable())
            return QStringLiteral("unreadable");
        if (!fi.isWritable())
            return QStringLiteral("readonly");
        return QStringLiteral("ok");
    }
    // Go-to-folder (Cmd+Shift+G): ~, file:// and plain paths;
    // a file resolves to its folder. Empty = does not exist.
    Q_INVOKABLE QString expandPath(const QString& raw) const {
        QString p = raw.trimmed();
        if (p.startsWith(QLatin1String("file://")))
            p = QUrl(p).toLocalFile();
        if (p == QLatin1String("~"))
            p = QDir::homePath();
        else if (p.startsWith(QLatin1String("~/")))
            p = QDir::homePath() + p.mid(1);
        if (!p.startsWith(QLatin1Char('/'))) return QString();
        const QFileInfo fi(p);
        if (fi.isDir()) return fi.absoluteFilePath();
        if (fi.isFile()) return fi.absolutePath();
        return QString();
    }
    // New Folder in save mode: one plain name inside the shown
    // folder, never an existing path (F6).
    Q_INVOKABLE bool makeFolder(const QString& parent,
                                 const QString& rawName) const {
        const QString target =
            portalnames::saveTarget(parent, rawName);
        if (target.isEmpty() || QFileInfo::exists(target))
            return false;
        return QDir(parent).mkdir(QFileInfo(target).fileName());
    }

    // QML accept: absolute paths chosen in the picker. For
    // savefiles the picker returns the chosen folder and the
    // requested names are placed inside it here.
    // Returns false (request stays open, picker shows why)
    // when the chosen paths no longer validate: stale open
    // selection, save name escaping the folder, read-only or
    // deleted target folder (batch644 F3/F9).
    Q_INVOKABLE bool accept(const QStringList& paths) {
        if (!m_current || paths.isEmpty()) return false;
        QStringList uris;
        if (m_current->mode == QLatin1String("save")) {
            const QFileInfo fi(paths.first());
            const QString target = portalnames::saveTarget(
                fi.absolutePath(), fi.fileName());
            if (target.isEmpty() || target != paths.first()
                || !QFileInfo(fi.absolutePath()).isDir()
                || fi.isDir())
                return false;
            uris << QUrl::fromLocalFile(target).toString();
        } else if (m_current->mode == QLatin1String("savefiles")) {
            if (!QFileInfo(paths.first()).isDir()) return false;
            // Names are app-supplied: re-validate at the join so
            // ".." / "." can never turn the picked folder into a
            // grant on its parent or itself (batch431).
            uris = portalnames::saveFileUris(paths.first(),
                                             m_current->saveNames);
            if (uris.isEmpty()) return false;
        } else {
            for (const QString& p : paths) {
                if (!QFileInfo::exists(p)) return false;
                if (m_current->directory && !QFileInfo(p).isDir())
                    return false;
                uris << QUrl::fromLocalFile(p).toString();
            }
        }
        finish(0, uris);
        return true;
    }

    Q_INVOKABLE void cancel() { finish(1, {}); }

public slots:
    // org.freedesktop.impl.portal.FileChooser. Caller must be
    // the xdg-desktop-portal frontend itself (batch681, see
    // portalnames::callerIsPortalFrontend): resolve the owner
    // of org.freedesktop.portal.Desktop async (a synchronous
    // query inside a D-Bus slot deadlocks Qt dispatch) and
    // refuse anyone else with response 2, no picker shown.
    void OpenFile(const QDBusObjectPath& handle, const QString& appId,
                  const QString& parentWindow, const QString& title,
                  const QVariantMap& options, uint& response,
                  QVariantMap& results) {
        Q_UNUSED(appId); Q_UNUSED(parentWindow);
        authenticateThenEnqueue(handle, QStringLiteral("open"),
                                title, options);
        setDelayedReply(true);
        response = 2; results.clear();
    }
    void SaveFile(const QDBusObjectPath& handle, const QString& appId,
                  const QString& parentWindow, const QString& title,
                  const QVariantMap& options, uint& response,
                  QVariantMap& results) {
        Q_UNUSED(appId); Q_UNUSED(parentWindow);
        authenticateThenEnqueue(handle, QStringLiteral("save"),
                                title, options);
        setDelayedReply(true);
        response = 2; results.clear();
    }
    void SaveFiles(const QDBusObjectPath& handle, const QString& appId,
                   const QString& parentWindow, const QString& title,
                   const QVariantMap& options, uint& response,
                   QVariantMap& results) {
        Q_UNUSED(appId); Q_UNUSED(parentWindow);
        authenticateThenEnqueue(handle, QStringLiteral("savefiles"),
                                title, options);
        setDelayedReply(true);
        response = 2; results.clear();
    }

    // org.freedesktop.impl.portal.Request.Close, exported at the
    // handle path while its request is in flight or queued.
    void Close() {
        const QString path = message().path();
        // Sender-bound (security batch676): only the connection
        // that opened this request may close it; a foreign
        // Close on an enumerated/guessed handle is ignored.
        const QString caller = message().service();
        if (m_current && m_current->handle.path() == path
                && portalnames::closeAllowed(m_current->sender,
                                             caller)) {
            finish(1, {});
            return;
        }
        for (int i = 0; i < m_queue.size(); ++i) {
            if (m_queue[i].handle.path() == path
                    && portalnames::closeAllowed(m_queue[i].sender,
                                                 caller)) {
                Request r = m_queue.takeAt(i);
                reply(r, 1, {});
                unregisterRequest(r);
                return;
            }
        }
    }

signals:
    void changed();

private:
    void authenticateThenEnqueue(const QDBusObjectPath& handle,
                                 const QString& mode,
                                 const QString& title,
                                 const QVariantMap& options) {
        const QDBusMessage msg = message();
        const QString sender = msg.service();
        QDBusMessage query = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("/org/freedesktop/DBus"),
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("GetNameOwner"));
        query << QStringLiteral("org.freedesktop.portal.Desktop");
        auto* watcher = new QDBusPendingCallWatcher(
            QDBusConnection::sessionBus().asyncCall(query, 2000),
            this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, watcher, msg, sender, handle, mode, title,
                 options] {
            watcher->deleteLater();
            const QString owner =
                !watcher->isError()
                        && !watcher->reply().arguments().isEmpty()
                    ? watcher->reply().arguments().at(0).toString()
                    : QString();
            if (!portalnames::callerIsPortalFrontend(sender,
                                                     owner)) {
                Request refused;
                refused.message = msg;
                reply(refused, 2, {});
                return;
            }
            enqueue(handle, mode, title, options, msg);
        });
    }

    void enqueue(const QDBusObjectPath& handle, const QString& mode,
                 const QString& title, const QVariantMap& options,
                 const QDBusMessage& msg) {
        Request r;
        r.message = msg;
        r.sender = message().service();
        r.handle = handle;
        r.mode = mode;
        // The handle path is caller-named. Refuse the portal's
        // own object path and duplicates of in-flight handles:
        // registering over them fails silently, and the later
        // unregister would tear down the real portal object
        // (or another request's Close) while the service name
        // stays owned, so no fallback ever engages. A bounded
        // queue likewise keeps one caller from stacking
        // unbounded pickers (batch431).
        const bool duplicateHandle =
            handle.path() == QStringLiteral("/org/freedesktop/portal/desktop")
            || (m_current && m_current->handle.path() == handle.path())
            || std::any_of(m_queue.begin(), m_queue.end(),
                           [&handle](const Request& q) {
                               return q.handle.path() == handle.path();
                           });
        if (duplicateHandle
            || m_queue.size() >= portalnames::kMaxQueuedRequests) {
            reply(r, 2, {});
            return;
        }
        r.title = title.isEmpty()
            ? (mode == QLatin1String("open") ? tr("Open") : tr("Save"))
            : portalnames::boundedLabel(title);
        r.acceptLabel = options.value(
            QStringLiteral("accept_label")).toString()
            .left(portalnames::kMaxAcceptLabelChars);
        r.multiple = options.value(QStringLiteral("multiple")).toBool();
        r.directory = options.value(QStringLiteral("directory")).toBool();
        r.modal = options.value(QStringLiteral("modal"), true).toBool();
        // current_name is a name, not a path: "../../x.desktop"
        // must prefill as "x.desktop", never join out of the
        // folder the user picks (batch431).
        r.initialName = portalnames::plainFileName(
            options.value(QStringLiteral("current_name")).toString());
        if (options.contains(QStringLiteral("current_folder")))
            r.initialFolder = pathFromBytes(
                options.value(QStringLiteral("current_folder")));
        if (options.contains(QStringLiteral("current_file"))) {
            const QFileInfo fi(pathFromBytes(
                options.value(QStringLiteral("current_file"))));
            if (r.initialFolder.isEmpty()) r.initialFolder = fi.absolutePath();
            if (r.initialName.isEmpty())
                r.initialName = portalnames::plainFileName(fi.fileName());
        }
        if (options.contains(QStringLiteral("files"))) {
            const QVariantList files =
                options.value(QStringLiteral("files")).toList();
            for (const QVariant& f : files) {
                const QString name =
                    portalnames::plainFileName(pathFromBytes(f));
                if (!name.isEmpty() && !r.saveNames.contains(name))
                    r.saveNames << name;
                if (r.saveNames.size() >= portalnames::kMaxSaveNames)
                    break;
            }
        }
        if (options.contains(QStringLiteral("filters")))
            r.filterGroups = groupsFromFilters(
                options.value(QStringLiteral("filters")));
        if (options.contains(QStringLiteral("current_filter"))) {
            r.nameFilters = globsFromFilters(
                options.value(QStringLiteral("current_filter")));
            // Preselect the chooser group the app asked for.
            for (int i = 0; i < r.filterGroups.size(); ++i) {
                if (r.filterGroups[i].second == r.nameFilters) {
                    r.initialFilterIndex = i;
                    break;
                }
            }
            if (r.filterGroups.isEmpty() && !r.nameFilters.isEmpty())
                r.filterGroups.append(
                    {tr("Format"), r.nameFilters});
        }
        if (r.nameFilters.isEmpty() && !r.filterGroups.isEmpty())
            r.nameFilters = r.filterGroups.first().second;
        // Export the Request object so the portal can Close us.
        r.handleRegistered =
            QDBusConnection::sessionBus().registerObject(
                handle.path(), this,
                QDBusConnection::ExportAllSlots
                    | QDBusConnection::ExportAllSignals);
        if (m_current) {
            m_queue.enqueue(r);
        } else {
            m_current = r;
            emit changed();
        }
    }

    void unregisterRequest(const Request& r) {
        // Only ever unregister a path we actually registered:
        // a failed registration must not tear down an object
        // someone else owns (batch431).
        if (r.handleRegistered)
            QDBusConnection::sessionBus().unregisterObject(
                r.handle.path());
    }

    void reply(const Request& r, uint response, const QStringList& uris) {
        QVariantMap results;
        if (response == 0)
            results[QStringLiteral("uris")] = uris;
        QDBusMessage msg = r.message.createReply(
            QVariantList{response, results});
        QDBusConnection::sessionBus().send(msg);
    }

    void finish(uint response, const QStringList& uris) {
        if (!m_current) return;
        Request done = *m_current;
        m_current.reset();
        reply(done, response, uris);
        unregisterRequest(done);
        // Security batch985: requests queued while the master was
        // ON do not surface after it goes OFF.
        while (!m_queue.isEmpty()
               && !portalprivacy::filesAndFoldersMasterOn()) {
            Request denied = m_queue.dequeue();
            reply(denied, 2, {});
            unregisterRequest(denied);
        }
        if (!m_queue.isEmpty())
            m_current = m_queue.dequeue();
        emit changed();
    }

    std::optional<Request> m_current;
    QQueue<Request> m_queue;
};

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-file-portal"));
    app.setDesktopFileName(QStringLiteral("org.glassos.Files"));
    // Portal backends must outlive one request: the picker window
    // closing between requests must not quit the service.
    app.setQuitOnLastWindowClosed(false);

    FileChooserPortal portal;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerService(
            QStringLiteral("org.freedesktop.impl.portal.desktop.glass"))) {
        qWarning("glass-file-portal: service name taken, exiting");
        return 1;
    }
    bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"),
                       &portal, QDBusConnection::ExportAllSlots
                           | QDBusConnection::ExportAllSignals
                           | QDBusConnection::ExportAllProperties);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("Portal"),
                                            &portal);
    engine.addImportPath(QStringLiteral("qrc:/"));
    engine.load(QUrl(QStringLiteral("qrc:/GlassFiles/qml/PortalPicker.qml")));
    if (engine.rootObjects().isEmpty()) return 1;
    glassInstallScreenshotHook(engine);
    return app.exec();
}

#include "portalmain.moc"
