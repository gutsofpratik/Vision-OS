#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QVariantList>
#include <QHash>
#include <QSet>
#include <QDBusContext>
class QDBusServiceWatcher;

// StatusNotifier (tray) host for the compat layer: foreign apps
// (Linux/Wine/Waydroid bridges) that park a tray icon get a real
// menu-bar presence like macOS menu extras, instead of vanishing
// because no watcher owned org.kde.StatusNotifierWatcher.
// Items register, we read Id/Title/IconName/Status/Menu, render
// in MenuBar's right cluster, and dispatch Activate /
// SecondaryActivate / Scroll back to the item. Context menus
// ride the item's own dbusmenu path (Menu property) via
// SecondaryActivate where the app offers no menu object.
//
// Provenance (security batch 10 MEDIUM): a tray item sits beside
// the real system indicators, so it must never be anonymous or
// impersonate one. Registration is bound to the bus-authenticated
// caller -- a foreign service name is refused unless the caller
// provably owns that name (GetNameOwner == caller) -- the item
// carries its authenticated owner (pid + full exe path from
// /proc, resolved via GetConnectionUnixProcessID) first in
// appName/tooltip for MenuBar to show on hover, and system-indicator
// glyphs (vpn/lock/shield/wifi/battery/...) are reserved: a tray
// item asking for one renders the generic app glyph instead.
class TrayHost : public QObject, protected QDBusContext {
    Q_OBJECT
    QML_NAMED_ELEMENT(TrayHost)
    QML_SINGLETON
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierWatcher")
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(QStringList registeredItems READ registeredItems NOTIFY changed)
    Q_PROPERTY(bool hostRegistered READ hostRegistered NOTIFY changed)
    Q_PROPERTY(int protocolVersion READ protocolVersion CONSTANT)
    // The watcher D-Bus interface names these properties exactly;
    // ExportAllProperties exports the Q_PROPERTY names verbatim, so
    // camelCase-only names meant spec clients (and items checking
    // IsStatusNotifierHostRegistered before registering) read
    // nothing. Same values, spec names.
    Q_PROPERTY(QStringList RegisteredStatusNotifierItems
               READ registeredItems NOTIFY changed)
    Q_PROPERTY(bool IsStatusNotifierHostRegistered
               READ hostRegistered NOTIFY changed)
    Q_PROPERTY(int ProtocolVersion READ protocolVersion CONSTANT)
public:
    explicit TrayHost(QObject* parent = nullptr);
    QVariantList items() const { return m_items; }
    QStringList registeredItems() const { return m_registered; }
    bool hostRegistered() const { return m_hostRegistered; }
    int protocolVersion() const { return 0; }
    Q_INVOKABLE void activate(const QString& service, const QString& path,
                              int x, int y);
    Q_INVOKABLE void secondaryActivate(const QString& service,
                                       const QString& path, int x, int y);
    Q_INVOKABLE void scroll(const QString& service, const QString& path,
                            int delta, const QString& orientation);
public slots:
    void RegisterStatusNotifierItem(const QString& serviceOrPath);
    void RegisterStatusNotifierHost(const QString& service);
signals:
    void changed();
    void StatusNotifierItemRegistered(const QString& service);
    void StatusNotifierItemUnregistered(const QString& service);
    void StatusNotifierHostRegistered();
private slots:
    // Item change signals (NewIcon/NewTitle/NewStatus/NewToolTip):
    // refetch that item instead of rendering the first snapshot
    // forever (a muted/playing icon never updated).
    void onItemChanged();
    void onItemStatusChanged(const QString& status);
private:
    // Register an already-authenticated (service, path); false when
    // a cap refuses a NEW item (re-registering a known item is an
    // update and always allowed).
    bool registerItem(const QString& service, const QString& path,
                      const QString& caller);
    // Authenticated owner identity for the tooltip: pid from the
    // bus daemon, full exe path from /proc/<pid>/exe (basename
    // alone is spoofable from ~/). The item's
    // own Title/Id are self-claimed and never stand alone.
    void resolveOwner(const QString& key, const QString& caller,
                      quint64 generation);
    void disconnectItem(const QString& service, const QString& path);
    void fetchItem(const QString& service, const QString& path);
    // Map a change signal's authenticated unique sender back to
    // the registered key(s) it owns (batch 17 LOW: well-known-name
    // items are keyed by that name, signals arrive from the unique
    // name, so sender != key).
    void fetchFromSender();
    // Remove items keyed by `service` (unregistration), or only
    // those whose authenticated owner is not `keepOwner` (name
    // transferred to keepOwner). Also prunes the service watcher's
    // watched list to names still referenced.
    void pruneItems(const QString& service,
                    const QString& keepOwner);
    void rebuild();
    QStringList m_registered; // "service/path" strings for the watcher API
    QHash<QString, QVariantMap> m_byKey; // service\npath -> item map
    QVariantList m_items;
    QDBusServiceWatcher* m_watcher = nullptr;
    bool m_hostRegistered = false;
    bool m_ownsWatcher = false;
    // One property-fetch round in flight per item; signals during
    // it mark the item dirty for exactly one refetch (no
    // signal-flood storm).
    QSet<QString> m_fetchInFlight;
    QSet<QString> m_fetchDirty;
    // Registration generation per key (batch 15 LOW): async
    // completions (owner resolve, property fetch) capture the
    // generation they started under and must not write into a
    // later registration of the same service+path. Values come
    // from a monotonic counter and are never reused, so erasing
    // on unregister cannot make a stale completion match again.
    QHash<QString, quint64> m_generation;
    quint64 m_nextGeneration = 0;
};
