#pragma once
#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QDBusContext>
#include <QHash>
#include <QVariantList>
class QTimer;

// Glass app menu API (menu-bar compatibility layer, Pratik Dec 18).
// Every GlassWindow publishes itself to the shell menu bar on
// activation -- app name + menus + back/undo capability -- with zero
// per-app wiring. Apps customise by setting GlassWindow.appId /
// appName / appMenus; actions come back as actionInvoked(actionId)
// and GlassWindow handles the standard ones (close/minimise/zoom/
// fullscreen/back/undo/redo) itself, re-emitting the rest as
// menuAction(actionId) for the app.
class GlassAppMenu : public QObject, protected QDBusContext {
    Q_OBJECT
    QML_NAMED_ELEMENT(GlassAppMenu)
    QML_SINGLETON
    Q_CLASSINFO("D-Bus Interface", "org.glassos.AppMenu")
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
    // Token variants: GlassWindow passes itself, so a window
    // deactivating/closing can resign ITS publish without
    // clearing the menus a newer window of the same app (same
    // appId) just published -- resignFocused(appId) cannot tell
    // the two apart. Nobody resigned at all before: the menu
    // bar kept a closed app's menus until another app published.
    Q_INVOKABLE void publishFocusedFrom(QObject* publisher,
                                        const QString& appId,
                                        const QString& appName,
                                        const QString& title,
                                        const QString& menusJson,
                                        bool canBack, bool canUndo,
                                        bool canRedo);
    Q_INVOKABLE void resignFocusedFrom(QObject* publisher);
    // Titlebar Tile button / green hold menu: ask the shell to
    // tile this (focused) window via the KWin tile manager.
    // Zone is a prototype zone id (left/right/third-l/.../
    // fill/center/pair/restore); the shell authenticates the
    // sender as the focused window process before acting.
    Q_INVOKABLE void invokeTile(const QString& zone);
    // org.glassos.AppMenu.MenuAction: the shell dispatches a
    // menu click only to the verified publisher connection
    // (this object), never as a broadcast any listener can
    // claim by appId. Caller is authenticated as the shell
    // process (same-user peer credentials + glass-shell exe).
public slots:
    void MenuAction(const QString& appId, const QString& actionId);
signals:
    void changed();
    void actionInvoked(const QString& actionId);
private slots:
    // org.freedesktop.DBus.NameOwnerChanged for the shell's
    // well-known name: the verified-owner cache is only valid
    // for one owner, and a held publish must be re-verified
    // (and a live publish re-sent) when the owner changes.
    void onShellNameOwnerChanged(const QString& name,
                                 const QString& oldOwner,
                                 const QString& newOwner);
    void onShellAction(const QString& appId, const QString& actionId) {
        // m_published + non-empty: after resign m_appId is empty
        // and an empty-id action matched it forever.
        if (m_published && !appId.isEmpty() && appId == m_appId
                && !actionId.isEmpty() && actionId.size() <= 128)
            emit actionInvoked(actionId);
    }
private:
    void publishImpl(QObject* publisher, const QString& appId,
                     const QString& appName, const QString& title,
                     const QString& menusJson, bool canBack,
                     bool canUndo, bool canRedo);
    // Publish-side shell-owner verification: SetFocusedApp /
    // ClearFocusedApp carry appId/title/menus, so they must
    // never be sent to whoever squatted org.glassos.ShellMenu
    // before the shell started. The well-known name's owner
    // is resolved to its unique name, its pid is credential-
    // checked (same uid + installed glass-shell exe under
    // /usr|/opt as MenuAction), and the call goes to the
    // UNIQUE name so the owner cannot change between verify
    // and send. Unverified/absent owner: the latest payload
    // is held and retried bounded (plus on owner change),
    // never leaked to the squatter.
    void sendToShell(const QString& method,
                     const QVariantList& args);
    void verifyAndFlush();
    void scheduleVerifyRetry();
    void flushPendingToVerifiedShell();
    QString m_appId, m_appName;
    // QPointer: a publisher destroyed without resigning left
    // a dangling raw pointer, and a new window allocated at
    // the same address could false-match resignFocusedFrom.
    QPointer<QObject> m_publisher; // last token publisher
    // Last payload: publishFocused fires on every canUndo/canRedo
    // flip (i.e. while typing); re-sending an identical payload
    // each time was pure churn on the input path. Calls go out as
    // bare QDBusMessages (see .cpp): no QDBusInterface, so no
    // introspection round-trip and no cached-invalid interface if
    // the shell was not up yet at first publish.
    QString m_lastTitle, m_lastMenus;
    bool m_lastBack = false, m_lastUndo = false, m_lastRedo = false;
    bool m_published = false;
    QHash<QString, int> m_shellPids; // verified shell senders
    bool m_registered = false; // AppMenu object registration
                               // deferred to first publish (.cpp)
    // Verified shell owner (unique bus name + pid); cleared
    // on every NameOwnerChanged for the well-known name and
    // re-checked against /proc on each send (pid reuse).
    QString m_verifiedShell;
    int m_verifiedShellPid = 0;
    bool m_ownerWatch = false; // NameOwnerChanged subscribed
    // Latest unsent publish/clear (full-state payloads, so
    // latest wins) + last payload for re-send to a shell
    // that restarted under a new owner.
    QString m_pendingMethod, m_lastMethod;
    QVariantList m_pendingArgs, m_lastArgs;
    bool m_hasPending = false;
    bool m_verifyInFlight = false;
    int m_verifyGeneration = 0; // bumped on owner change;
                                // stale verify results dropped
    int m_verifyAttempts = 0;
    QTimer* m_retryTimer = nullptr;
};
