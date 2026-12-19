#include "glassappmenu.h"
#include <QDBusConnection>
#include <QDBusInterface>
#include <QGuiApplication>

GlassAppMenu::GlassAppMenu(QObject* parent) : QObject(parent) {
    // Menu clicks from the shell menu bar arrive as a broadcast signal;
    // filter to this app. No shell running (offscreen QA) = no-op.
    QDBusConnection::sessionBus().connect(
        QStringLiteral("org.glassos.ShellMenu"),
        QStringLiteral("/org/glassos/ShellMenu"),
        QStringLiteral("org.glassos.ShellMenu"),
        QStringLiteral("ActionInvoked"), this,
        SLOT(onShellAction(QString,QString)));
}

void GlassAppMenu::publishFocused(const QString& appId, const QString& appName,
                                  const QString& title, const QString& menusJson,
                                  bool canBack, bool canUndo, bool canRedo) {
    m_appId = appId; m_appName = appName; emit changed();
    QDBusInterface shell(QStringLiteral("org.glassos.ShellMenu"),
                         QStringLiteral("/org/glassos/ShellMenu"),
                         QStringLiteral("org.glassos.ShellMenu"),
                         QDBusConnection::sessionBus());
    if (shell.isValid())
        shell.asyncCall(QStringLiteral("SetFocusedApp"), appId, appName,
                        title, menusJson, canBack, canUndo, canRedo);
}

void GlassAppMenu::resignFocused(const QString& appId) {
    QDBusInterface shell(QStringLiteral("org.glassos.ShellMenu"),
                         QStringLiteral("/org/glassos/ShellMenu"),
                         QStringLiteral("org.glassos.ShellMenu"),
                         QDBusConnection::sessionBus());
    if (shell.isValid())
        shell.asyncCall(QStringLiteral("ClearFocusedApp"), appId);
}

