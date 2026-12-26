#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QVariantList>
#include <QTimer>
#include <QHash>
#include <QSet>
#include <QString>
#include <QDBusContext>
#include <QDBusObjectPath>
#include <functional>

// Menu-bar compatibility layer (Pratik Dec 18): the top menu bar follows
// the FOCUSED app like macOS -- app name + that app's File/Edit/View/
// Window/Help menus -- and Glass custom controls (back/undo) ride along
// automatically, without editing each app's own style.
//
// Menu sources, in order of fidelity:
//  1. "glass"    First-party apps publish menus via glass-ui GlassAppMenu
//                (org.glassos.ShellMenu.SetFocusedApp on the session bus).
//  2. "dbusmenu" Foreign Qt/KDE apps exporting com.canonical.dbusmenu and
//                registering with com.canonical.AppMenu.Registrar (the
//                KDE/Unity appmenu protocol). We implement the registrar,
//                fetch GetLayout, render it, dispatch Event(clicked).
//  3. "profile"  First-run auto profile for any other window class
//                (Linux, Wine/Windows, Waydroid/Android, Darling/macOS
//                host windows): generic menus with real shell actions,
//                honest disabled items where the shell cannot inject.
// Every focused window also gets an ORIGIN classification
// (glass / linux / windows-wine / android-waydroid / macos-darling /
// desktop) from resourceClass/resourceName/caption, exposed to QML
// (origin/isForeign) and written into the first-run profile with the
// decoration/shadow/glass policy for that origin. Pratik's rule:
// every app rides the compat layer (top bar changes, 3 traffic
// lights, shadow) but glass is NOT forced onto foreign apps.
// Foreign Window-menu verbs (minimise/zoom/fullscreen/close) are
// REAL: invokeAction runs a one-shot KWin script
// (data/kwin/glass-window-action/*.js) via org.kde.kwin.Scripting
// on the compositor's active window -- the one place a Wayland
// shell can legitimately move another app's window.
// Focus itself comes from the KWin script in data/kwin/glass-focus-
// reporter (Wayland clients cannot see other windows; the compositor
// can). It also reports the active window's caption/fullscreen/
// minimized changes, so the title stays live and the Window menu
// shows real state (windowFullScreen/windowMinimized). Glass apps
// also self-report on activation, so menus work even before the
// KWin script is enabled.
// SECURITY (compat menu publish auth): every D-Bus entry point
// below is authenticated before it can move the menu bar.
// SetFocusedWindow/ClearFocusedWindow are accepted only from
// the compositor process itself (the KWin focus reporter runs
// inside kwin_wayland/kwin_x11, verified via the bus daemon's
// peer credentials + /proc/<pid>/exe), and its pid is the
// authoritative focused-window binding. SetFocusedApp is
// accepted only from the process that owns that focused window
// (or, before the reporter has spoken, from the installed
// glass-<app> binary matching the claimed appId, held pending
// until the reporter confirms its pid is focused). Published
// menus are sanitized to app:<verb> actions only -- no
// recent:/shell actions, no forged dbusId -- and clicks are
// dispatched only to the verified publisher / dbusmenu owner.
// In-process calls (QA fixtures, tests) are trusted: they are
// already inside the shell process.
class FocusedApp : public QObject, protected QDBusContext {
    Q_OBJECT
    QML_NAMED_ELEMENT(FocusedApp)
    QML_SINGLETON
    Q_CLASSINFO("D-Bus Interface", "org.glassos.ShellMenu")
    Q_PROPERTY(QString appId READ appId NOTIFY changed)
    Q_PROPERTY(QString appName READ appName NOTIFY changed)
    Q_PROPERTY(QString windowTitle READ windowTitle NOTIFY changed)
    Q_PROPERTY(QString menuSource READ menuSource NOTIFY changed)
    Q_PROPERTY(QVariantList menus READ menus NOTIFY changed)
    Q_PROPERTY(bool canBack READ canBack NOTIFY changed)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(bool isGlass READ isGlass NOTIFY changed)
    Q_PROPERTY(QString origin READ origin NOTIFY changed)
    Q_PROPERTY(bool isForeign READ isForeign NOTIFY changed)
    // Short lane name for the same classification (glass / linux /
    // wine / waydroid / darling / desktop): an alias of origin
    // (windows-wine -> wine, android-waydroid -> waydroid,
    // macos-darling -> darling), never a second classification.
    Q_PROPERTY(QString runtime READ runtime NOTIFY changed)
    // Focused window state from the KWin reporter (extra
    // SetFocusedWindow args): the Window menu and any future
    // fullscreen menu-bar behaviour read these, not a guess.
    Q_PROPERTY(bool windowFullScreen READ windowFullScreen NOTIFY changed)
    Q_PROPERTY(bool windowMinimized READ windowMinimized NOTIFY changed)
    // All open windows from the KWin reporter (Dock hover
    // previews / App Exposé, Pratik Dec 23): [{caption,
    // resourceClass, desktopFileName, pid, minimized,
    // internalId}]. Empty until the reporter speaks.
    Q_PROPERTY(QVariantList windows READ windows NOTIFY windowsChanged)
    // Tiling (glass-tile-manager KWin script reports): active
    // window's zone ("" untiled) + whether Restore previous
    // size has a rect to return to; drag-to-edge preview rect
    // for the wallpaper accent overlay (prototype grammar).
    Q_PROPERTY(QString tileZone READ tileZone NOTIFY changed)
    Q_PROPERTY(bool tileHasPrev READ tileHasPrev NOTIFY changed)
    Q_PROPERTY(QString tilePreviewZone READ tilePreviewZone NOTIFY changed)
    Q_PROPERTY(QString tilePreviewLabel READ tilePreviewLabel NOTIFY changed)
    Q_PROPERTY(int tilePreviewX READ tilePreviewX NOTIFY changed)
    Q_PROPERTY(int tilePreviewY READ tilePreviewY NOTIFY changed)
    Q_PROPERTY(int tilePreviewWidth READ tilePreviewWidth NOTIFY changed)
    Q_PROPERTY(int tilePreviewHeight READ tilePreviewHeight NOTIFY changed)
    // Foreign-window Columns3 button (native decoration) ->
    // glass-tile-manager reports the button anchor -> shell
    // overlay Tile menu opens there (TileMenu.qml).
    Q_PROPERTY(bool tileMenuOpen READ tileMenuOpen NOTIFY changed)
    Q_PROPERTY(int tileMenuX READ tileMenuX NOTIFY changed)
    Q_PROPERTY(int tileMenuY READ tileMenuY NOTIFY changed)
public:
    explicit FocusedApp(QObject* parent = nullptr);
    QString appId() const { return m_appId; }
    QString appName() const { return m_appName; }
    QString windowTitle() const { return m_title; }
    QString menuSource() const { return m_source; }
    QVariantList menus() const { return m_menus; }
    bool canBack() const { return m_canBack; }
    bool canUndo() const { return m_canUndo; }
    bool canRedo() const { return m_canRedo; }
    bool isGlass() const { return m_isGlass; }
    QString origin() const { return m_origin; }
    // Foreign = a real app window that is not first-party Glass
    // (Linux/Wine/Waydroid/Darling). The desktop fallback is
    // neither: no window is focused, so -- exactly like macOS,
    // where Finder owns the menu bar on the desktop -- Files is
    // the active app (appId org.glassos.files, Finder-grammar
    // menus incl. Go). "Desktop" is never an app name.
    bool isForeign() const {
        return m_origin != QLatin1String("glass")
            && m_origin != QLatin1String("desktop");
    }
    QString runtime() const {
        if (m_origin == QLatin1String("windows-wine"))
            return QStringLiteral("wine");
        if (m_origin == QLatin1String("android-waydroid"))
            return QStringLiteral("waydroid");
        if (m_origin == QLatin1String("macos-darling"))
            return QStringLiteral("darling");
        return m_origin; // glass / linux / desktop
    }
    bool windowFullScreen() const { return m_windowFullScreen; }
    bool windowMinimized() const { return m_windowMinimized; }
    QVariantList windows() const { return m_windows; }
    QString tileZone() const { return m_tileZone; }
    bool tileHasPrev() const { return m_tileHasPrev; }
    QString tilePreviewZone() const { return m_tilePreviewZone; }
    QString tilePreviewLabel() const { return m_tilePreviewLabel; }
    int tilePreviewX() const { return m_tilePreviewX; }
    int tilePreviewY() const { return m_tilePreviewY; }
    int tilePreviewWidth() const { return m_tilePreviewWidth; }
    int tilePreviewHeight() const { return m_tilePreviewHeight; }
    bool tileMenuOpen() const { return m_tileMenuOpen; }
    int tileMenuX() const { return m_tileMenuX; }
    int tileMenuY() const { return m_tileMenuY; }
    Q_INVOKABLE void closeTileMenu() {
        if (!m_tileMenuOpen) return;
        m_tileMenuOpen = false;
        emit changed();
    }
    // Origin classification from the KWin reporter's identity
    // triple. Static + public so QA/tests can pin the table.
    static QString classifyOrigin(const QString& resourceClass,
                                  const QString& resourceName,
                                  const QString& caption);

    // org.glassos.ShellMenu (also QML-callable for QA)
public slots:
    void SetFocusedApp(const QString& appId, const QString& appName,
                                   const QString& title, const QString& menusJson,
                                   bool canBack, bool canUndo);
    // Redo-aware overload: redo availability differs from undo
    // (nothing to redo until an undo happens), so the menu-bar
    // Redo control must not be gated on canUndo. The 6-arg form
    // stays for older glass-ui senders and mirrors canUndo.
    void SetFocusedApp(const QString& appId, const QString& appName,
                                   const QString& title, const QString& menusJson,
                                   bool canBack, bool canUndo, bool canRedo);
    void ClearFocusedApp(const QString& appId);
    // KWin reporter: no window is active any more (last window
    // closed / desktop focused). Without this the menu bar kept
    // showing the closed app's name and menus indefinitely.
    void ClearFocusedWindow();
    // Called by the KWin focus-reporter script on windowActivated
    // (and on the active window's captionChanged /
    // fullScreenChanged / minimizedChanged, plus windowAdded /
    // windowRemoved re-reports). The 4-arg form is the original
    // reporter signature and stays forever: an older reporter
    // against this shell keeps working, it just cannot report
    // window state (treated as neither fullscreen nor minimized).
    // D-Bus distinguishes the overloads by signature (sssi vs
    // sssibb); reporter and shell ship in one package.
    void SetFocusedWindow(const QString& caption,
                                      const QString& resourceClass,
                                      const QString& resourceName, int pid);
    void SetFocusedWindow(const QString& caption,
                                      const QString& resourceClass,
                                      const QString& resourceName, int pid,
                                      bool fullScreen, bool minimized);
    // KWin reporter: full window list as JSON (Dock previews).
    // Same compositor-only authentication as SetFocusedWindow.
    void SetWindowList(const QString& windowsJson);
    // glass-tile-manager (inside KWin, authenticated like the
    // focus reporter): active window tile zone / restore
    // availability, and the drag-to-edge preview rect.
    void SetTileState(const QString& zone, bool hasPrev);
    void SetTilePreview(const QString& zone, const QString& label,
                        int x, int y, int width, int height);
    // First-party titlebar Tile button / green hold menu (via
    // glass-ui GlassAppMenu.invokeTile): sender must be the
    // compositor-reported focused window process.
    void InvokeTileAction(const QString& zone);
    // glass-tile-manager (KWin-authenticated): open the shell
    // overlay Tile menu at the foreign window's Columns3
    // button anchor (global compositor coordinates).
    void OpenTileMenuAt(int x, int y);
public:
    // Dispatch a menu item. actionId "app:<id>" goes to the focused app
    // (directed MenuAction or dbusmenu Event); false if undeliverable.
    Q_INVOKABLE bool invokeAction(const QString& actionId, int dbusMenuId);
    // Dock preview card actions, by KWin internalId (UUID,
    // validated before it reaches the generated script).
    Q_INVOKABLE bool focusWindow(const QString& internalId);
    Q_INVOKABLE bool closeWindow(const QString& internalId);
    // com.canonical.AppMenu.Registrar target (via adaptor below).
    // senderService/senderPid are the bus-authenticated identity
    // of the registering process; its menu is shown only while
    // the compositor reports that pid as the focused window.
    void registerAppMenu(uint windowId, const QString& service,
                         const QString& path, int senderPid);
    void unregisterAppMenu(uint windowId, const QString& senderService);
    // Authenticate a D-Bus sender (same-user peer credentials
    // from the bus daemon) and invoke cb(pid, exePath) on this
    // thread; pid 0 = rejected. Async because a synchronous
    // credential query inside a D-Bus slot deadlocks Qt's
    // dispatch; cached senders answer immediately, in order.
    void withAuthenticatedSender(
        const QString& service,
        std::function<void(int, const QString&)> cb);
    QString menuPathForWindow(uint windowId) const;
private slots:
    void onDbusLayoutUpdated(uint revision, int parent);
signals:
    void changed();
    void windowsChanged();
    // No ActionInvoked broadcast signal: menu verbs are
    // dispatched only as directed, credential-checked
    // org.glassos.AppMenu.MenuAction calls to the verified
    // publisher connection (see invokeAction). A broadcast
    // let whoever squatted org.glassos.ShellMenu before the
    // shell started send close/undo/any verb to every Glass
    // app, and delivered each real click up to three times.
private:
    // Peer credentials for the current D-Bus call: unique sender
    // name, pid and uid from the bus daemon (never from the
    // message payload), plus the sender's real executable path
    // from /proc. False when not called over D-Bus or the sender
    // is not same-user.
    // Current D-Bus call -> authenticated sender -> apply().
    // Sends the (delayed) reply after apply() runs.
    void authenticatedCall(
        std::function<void(int, const QString&, const QString&)> apply);
    void applySetFocusedApp(const QString& appId, const QString& appName,
                            const QString& title, const QString& menusJson,
                            bool canBack, bool canUndo, bool canRedo,
                            int publisherPid, const QString& publisherService);
    void applyClearFocusedApp(const QString& appId);
    void applyClearFocusedWindow();
    void applySetFocusedWindow(const QString& caption,
                               const QString& resourceClass,
                               const QString& resourceName, int pid,
                               bool fullScreen, bool minimized);
    // Swap a registered dbusmenu into the bar iff its owner pid
    // is the compositor-reported focused window. True if shown.
    bool applyDbusMenuForFocused();
    // Directed menu-verb dispatch: re-resolve the target
    // connection's bus credentials and send MenuAction only
    // if pid still matches, /proc owner is this uid, and the
    // exe is the installed glass-<app> binary for appId
    // (trusted /usr|/opt path). onUndelivered (if set) runs
    // instead when the check fails -- never a broadcast.
    void dispatchMenuAction(const QString& service, int pid,
                            const QString& appId,
                            const QString& verb,
                            std::function<void()> onUndelivered);
    // Desktop fallback verb: Files was just launched; poll
    // (bounded) for its verified publisher connection --
    // applied+focus-bound, or a fresh pending publish from
    // the activation race -- and deliver directed. Drops
    // the verb when no verified Files appears in time.
    void deliverDesktopFilesVerb(const QString& verb,
                                 int attemptsLeft);
    QVariantList withWindowMenu(const QVariantList& menus);
    void applyQaFixture(const QString& which);
    QVariantList genericMenus(const QString& appId, const QString& name,
                              const QString& origin,
                              bool fullScreen = false,
                              bool minimized = false);
    void writeFirstRunProfile(const QString& appId, const QString& name,
                              const QString& source,
                              const QString& origin);
    void setIdentity(const QString& appId, const QString& origin);
    // One-shot KWin script for a foreign window verb
    // (minimise/zoom/fullscreen/close). False when the script
    // file or the session bus is unavailable -- never faked.
    bool runKwinWindowAction(const QString& verb);
    bool runKwinWindowIdAction(const QString& internalId,
                               bool close);
    QVariantList m_windows;
    int m_windowIdActionCounter = 0;
    // Tile verb (tile-left ... tile-restore): fire the
    // glass-tile-manager kglobalaccel action; if it does not
    // answer (script not loaded), fall back to the one-shot
    // glass-window-action/tile-<zone>.js script.
    bool runTileAction(const QString& verb);
    // Patch checkmark/Restore enablement into the shown
    // Window > Tile submenu from m_tileZone/m_tileHasPrev,
    // whatever menu source built it.
    void patchTileMenuState();
    void fetchDbusMenu(const QString& key, const QString& service,
                       const QString& path);
    // Desktop fallback identity (login / desktop click / last
    // window closed): Files, like Finder on macOS.
    QString m_appId = QStringLiteral("org.glassos.files");
    QString m_appName = QStringLiteral("Files");
    QString m_title, m_source = QStringLiteral("profile");
    QVariantList m_menus;
    bool m_canBack = false, m_canUndo = false, m_canRedo = false;
    QString m_dbusService, m_dbusPath;
    QVariantList m_dbusMenus;
    // Verified dbusmenu owner: only ids the owner's own
    // GetLayout returned may be dispatched, and only while that
    // owner pid is the focused window.
    int m_dbusPid = 0;
    QSet<int> m_dbusIds;
    // Authoritative focused window (KWin reporter): pid + class.
    // 0 = reporter has not spoken / desktop.
    int m_windowPid = 0;
    QString m_windowClass;
    // Verified Glass publisher of the menus currently shown:
    // clicks go to this exact connection, nobody else.
    int m_publisherPid = 0;
    QString m_publisherService;
    // Authenticated Glass publish that arrived before the
    // reporter confirmed its pid focused (activation race):
    // held, never shown, until SetFocusedWindow matches it.
    struct PendingPublish {
        QString appId, appName, title, menusJson, service;
        bool canBack = false, canUndo = false, canRedo = false;
        int pid = 0;
        qint64 atMs = 0;
    };
    PendingPublish m_pending;
    bool m_havePending = false;
    // Bus-daemon peer credentials cached by unique sender name
    // (unique names are never reused within a bus lifetime).
    struct SenderCred { int pid = 0; uint uid = 0; };
    QHash<QString, SenderCred> m_senderCreds;
    // Registrar bookkeeping: windowId -> registration, so
    // UnregisterWindow can drop a dead app's menu (only its
    // owner may unregister it) and GetMenuForWindow answers for
    // the window asked about, not whichever app registered last.
    struct RegisteredMenu {
        QString service, path;
        uint windowId = 0;
        int pid = 0;
        QVariantList menus;
        QSet<int> ids;
    };
    // Keyed by owner connection + windowId: Wayland registrants
    // may all report windowId 0, and one app must not evict
    // another's registration by reusing its id.
    QHash<QString, RegisteredMenu> m_registeredMenus;
    bool m_isGlass = false; // cached; desktop fallback has no window
    QString m_origin = QStringLiteral("desktop");
    bool m_windowFullScreen = false, m_windowMinimized = false;
    QString m_tileZone;
    bool m_tileHasPrev = false;
    QString m_tilePreviewZone, m_tilePreviewLabel;
    // batch877 F8: preview expiry -- a missed drag-finished or
    // script disable must not leave the accent rect stuck.
    QTimer m_tilePreviewTimer;
    int m_tilePreviewX = 0, m_tilePreviewY = 0;
    int m_tilePreviewWidth = 0, m_tilePreviewHeight = 0;
    bool m_tileMenuOpen = false;
    int m_tileMenuX = 0, m_tileMenuY = 0;
    int m_kwinActionCounter = 0; // unique one-shot script names
    // Last published menusJson: Glass apps republish on title /
    // canUndo flips while typing, and re-parsing identical JSON
    // (plus a profile stat) per publish was pure hot-path waste.
    QString m_lastMenusJson;
    bool m_haveMenusJson = false;
    // Generic-menu cache by appId + name (Help carries the name);
    // bounded, cleared wholesale when full.
    QHash<QString, QVariantList> m_genericCache;
    // App ids whose first-run profile is known to exist (or was
    // just written): no mkpath + stat on every focus publish.
    QSet<QString> m_profileKnown;
};

// com.canonical.AppMenu.Registrar: Qt/KDE apps call RegisterWindow with
// their dbusmenu object path when appmenu export is enabled.
class AppMenuRegistrar : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.AppMenu.Registrar")
public:
    explicit AppMenuRegistrar(FocusedApp* owner) : QObject(owner), m_owner(owner) {}
public slots:
    void RegisterWindow(uint windowId, const QDBusObjectPath& menuObjectPath);
    void UnregisterWindow(uint windowId);
    QDBusObjectPath GetMenuForWindow(uint windowId);
private:
    FocusedApp* m_owner;
};
