#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>

// Glass app menu API (menu-bar compatibility layer, Pratik Dec 18).
// Every GlassWindow publishes itself to the shell menu bar on
// activation -- app name + menus + back/undo capability -- with zero
// per-app wiring. Apps customise by setting GlassWindow.appId /
// appName / appMenus; actions come back as actionInvoked(actionId)
// and GlassWindow handles the standard ones (close/minimise/zoom/
// fullscreen/back/undo/redo) itself, re-emitting the rest as
// menuAction(actionId) for the app.
class GlassAppMenu : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(GlassAppMenu)
    QML_SINGLETON
    Q_PROPERTY(QString appId READ appId NOTIFY changed)
    Q_PROPERTY(QString appName READ appName NOTIFY changed)
public:
    explicit GlassAppMenu(QObject* parent = nullptr);
    ~GlassAppMenu() override;
    QString appId() const { return m_appId; }
    QString appName() const { return m_appName; }
    // menusJson: [{title, items:[{label, action, enabled, detail, sep,
    // checked}]}]; empty = shell builds the generic profile menus.
    Q_INVOKABLE void publishFocused(const QString& appId, const QString& appName,
                                    const QString& title, const QString& menusJson,
                                    bool canBack, bool canUndo, bool canRedo);
    Q_INVOKABLE void resignFocused(const QString& appId);
signals:
    void changed();
    void actionInvoked(const QString& actionId);
private slots:
    void onShellAction(const QString& appId, const QString& actionId) {
        // m_published + non-empty: after resign m_appId is empty
        // and an empty-id action matched it forever.
        if (m_published && !appId.isEmpty() && appId == m_appId)
            emit actionInvoked(actionId);
    }
private:
    QString m_appId, m_appName;
    // Last payload: publishFocused fires on every canUndo/canRedo
    // flip (i.e. while typing); re-sending an identical payload
    // each time was pure churn on the input path. Calls go out as
    // bare QDBusMessages (see .cpp): no QDBusInterface, so no
    // introspection round-trip and no cached-invalid interface if
    // the shell was not up yet at first publish.
    QString m_lastTitle, m_lastMenus;
    bool m_lastBack = false, m_lastUndo = false, m_lastRedo = false;
    bool m_published = false;
    bool m_connected = false; // ActionInvoked hookup deferred to
                              // first publish (see .cpp)
};
