#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QVariantList>
#include <QHash>
#include <QDBusContext>

// StatusNotifier (tray) host for the compat layer: foreign apps
// (Linux/Wine/Waydroid bridges) that park a tray icon get a real
// menu-bar presence like macOS menu extras, instead of vanishing
// because no watcher owned org.kde.StatusNotifierWatcher.
// Items register, we read Id/Title/IconName/Status/Menu, render
// in MenuBar's right cluster, and dispatch Activate /
// SecondaryActivate / Scroll back to the item. Context menus
// ride the item's own dbusmenu path (Menu property) via
// SecondaryActivate where the app offers no menu object.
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
    void fetchItem(const QString& service, const QString& path);
    void rebuild();
    QStringList m_registered; // "service/path" strings for the watcher API
    QHash<QString, QVariantMap> m_byKey; // service\npath -> item map
    QVariantList m_items;
    bool m_hostRegistered = false;
};
