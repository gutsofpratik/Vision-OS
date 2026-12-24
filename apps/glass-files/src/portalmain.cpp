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
#include <QDBusArgument>
#include <QVariantMap>
#include <QQueue>
#include <algorithm>
#include "glassscreenshot.h"
#include "portalnames.h"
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
    bool multiple = false;
    bool directory = false;
    bool modal = true;
    bool handleRegistered = false; // we own handle.path() on the bus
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
public:
    explicit FileChooserPortal(QObject* parent = nullptr) : QObject(parent) {}

    bool active() const { return m_current.has_value(); }
    QString mode() const { return m_current ? m_current->mode : QString(); }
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

    // Sidebar places for the picker: label + path, only places
    // that exist on this machine (never a dead row).
    Q_INVOKABLE QVariantList places() const {
        QVariantList out;
        const struct { const char* label; QStandardPaths::StandardLocation loc; }
        rows[] = {
            {"Home", QStandardPaths::HomeLocation},
            {"Desktop", QStandardPaths::DesktopLocation},
            {"Documents", QStandardPaths::DocumentsLocation},
            {"Downloads", QStandardPaths::DownloadLocation},
            {"Pictures", QStandardPaths::PicturesLocation},
            {"Music", QStandardPaths::MusicLocation},
            {"Videos", QStandardPaths::MoviesLocation},
        };
        for (const auto& r : rows) {
            const QString p = QStandardPaths::writableLocation(r.loc);
            if (p.isEmpty() || !QFileInfo(p).isDir()) continue;
            QVariantMap m;
            m[QStringLiteral("label")] = tr(r.label);
            m[QStringLiteral("path")] = p;
            out << m;
        }
        return out;
    }

    Q_INVOKABLE bool exists(const QString& path) const {
        return QFileInfo::exists(path);
    }

    // QML accept: absolute paths chosen in the picker. For
    // savefiles the picker returns the chosen folder and the
    // requested names are placed inside it here.
    Q_INVOKABLE void accept(const QStringList& paths) {
        if (!m_current || paths.isEmpty()) { cancel(); return; }
        QStringList uris;
        if (m_current->mode == QLatin1String("savefiles")) {
            // Names are app-supplied: re-validate at the join so
            // ".." / "." can never turn the picked folder into a
            // grant on its parent or itself (batch431).
            uris = portalnames::saveFileUris(paths.first(),
                                             m_current->saveNames);
            if (uris.isEmpty()) { finish(2, {}); return; }
        } else {
            for (const QString& p : paths)
                uris << QUrl::fromLocalFile(p).toString();
        }
        finish(0, uris);
    }

    Q_INVOKABLE void cancel() { finish(1, {}); }

public slots:
    // org.freedesktop.impl.portal.FileChooser
    void OpenFile(const QDBusObjectPath& handle, const QString& appId,
                  const QString& parentWindow, const QString& title,
                  const QVariantMap& options, uint& response,
                  QVariantMap& results) {
        Q_UNUSED(appId); Q_UNUSED(parentWindow);
        enqueue(handle, QStringLiteral("open"), title, options);
        setDelayedReply(true);
        response = 2; results.clear();
    }
    void SaveFile(const QDBusObjectPath& handle, const QString& appId,
                  const QString& parentWindow, const QString& title,
                  const QVariantMap& options, uint& response,
                  QVariantMap& results) {
        Q_UNUSED(appId); Q_UNUSED(parentWindow);
        enqueue(handle, QStringLiteral("save"), title, options);
        setDelayedReply(true);
        response = 2; results.clear();
    }
    void SaveFiles(const QDBusObjectPath& handle, const QString& appId,
                   const QString& parentWindow, const QString& title,
                   const QVariantMap& options, uint& response,
                   QVariantMap& results) {
        Q_UNUSED(appId); Q_UNUSED(parentWindow);
        enqueue(handle, QStringLiteral("savefiles"), title, options);
        setDelayedReply(true);
        response = 2; results.clear();
    }

    // org.freedesktop.impl.portal.Request.Close, exported at the
    // handle path while its request is in flight or queued.
    void Close() {
        const QString path = message().path();
        if (m_current && m_current->handle.path() == path) {
            finish(1, {});
            return;
        }
        for (int i = 0; i < m_queue.size(); ++i) {
            if (m_queue[i].handle.path() == path) {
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
    void enqueue(const QDBusObjectPath& handle, const QString& mode,
                 const QString& title, const QVariantMap& options) {
        Request r;
        r.message = message();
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
        r.acceptLabel = portalnames::boundedLabel(
            options.value(QStringLiteral("accept_label")).toString());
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
        if (options.contains(QStringLiteral("current_filter")))
            r.nameFilters = globsFromFilters(
                options.value(QStringLiteral("current_filter")));
        if (r.nameFilters.isEmpty()
            && options.contains(QStringLiteral("filters")))
            r.nameFilters = globsFromFilters(
                options.value(QStringLiteral("filters")));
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
