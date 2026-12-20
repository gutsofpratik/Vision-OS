#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QVariantList>
#include <QHash>
#include <QSet>
#include <QString>
#include <QDBusContext>
#include <QDBusObjectPath>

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
class FocusedApp : public QObject {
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
public:
    // Dispatch a menu item. actionId "app:<id>" goes to the focused app
    // (Glass signal or dbusmenu Event); returns false for shell actions.
    Q_INVOKABLE bool invokeAction(const QString& actionId, int dbusMenuId);
    // com.canonical.AppMenu.Registrar target (via adaptor below)
    void registerAppMenu(uint windowId, const QString& service, const QString& path);
    void unregisterAppMenu(uint windowId);
    QString menuPathForWindow(uint windowId) const;
signals:
    void changed();
    // Broadcast on the session bus; Glass apps filter by appId.
    void ActionInvoked(const QString& appId, const QString& actionId);
private:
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
    void fetchDbusMenu(const QString& service, const QString& path);
    // Desktop fallback identity (login / desktop click / last
    // window closed): Files, like Finder on macOS.
    QString m_appId = QStringLiteral("org.glassos.files");
    QString m_appName = QStringLiteral("Files");
    QString m_title, m_source = QStringLiteral("profile");
    QVariantList m_menus;
    bool m_canBack = false, m_canUndo = false, m_canRedo = false;
    QString m_dbusService, m_dbusPath;
    QVariantList m_dbusMenus;
    // Registrar bookkeeping: windowId -> "service\npath", so
    // UnregisterWindow can drop a dead app's menu and
    // GetMenuForWindow answers for the window asked about,
    // not whichever app registered last.
    QHash<uint, QString> m_registeredMenus;
    bool m_isGlass = false; // cached; desktop fallback has no window
    QString m_origin = QStringLiteral("desktop");
    bool m_windowFullScreen = false, m_windowMinimized = false;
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
