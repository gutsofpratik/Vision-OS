#pragma once
// Upstream-compat guard (Dec 26 2026, Pratik: after a
// Linux/driver/KWin update "mouse not working, click
// anywhere crashes"). An in-session update replaces
// KWin/Qt/Mesa/plugin files on disk while the running
// compositor keeps the old code mapped. Asking that old
// KWin to LOAD a plugin now reads the NEW .so/QML into
// the old ABI -- a compositor crash on the next click.
// glass-auto-update (and glass-shell.install) drop
// /run/glassos/restart-needed when the core stack
// changes; while that marker is newer than this shell,
// the shell must not trigger fresh plugin loads or a
// KWin reconfigure. Already-loaded effects keep running
// their old code, which is safe. After relogin the new
// shell starts after the marker, so the guard lifts
// itself (same mtime rule as NotificationServer's
// restart banner). main.cpp stamps GLASS_SHELL_START_MS
// before engine.load; absent stamp = marker alone
// counts (conservative).
#include <QDateTime>
#include <QFileInfo>
#include <QString>
#include <QtGlobal>

namespace GlassCompat {

inline bool restartMarkerPending(qint64 markerMtimeMs,
                                 qint64 shellStartMs) {
    if (markerMtimeMs <= 0)
        return false;
    return shellStartMs <= 0 || markerMtimeMs > shellStartMs;
}

inline bool coreUpdatePending() {
    const QString marker = qEnvironmentVariable(
        "GLASS_SHELL_RESTART_MARKER",
        QStringLiteral("/run/glassos/restart-needed"));
    const QFileInfo fi(marker);
    if (!fi.isFile() || fi.isSymLink())
        return false;
    const qint64 startMs = qEnvironmentVariable(
        "GLASS_SHELL_START_MS").toLongLong();
    return restartMarkerPending(
        fi.lastModified().toMSecsSinceEpoch(), startMs);
}

} // namespace GlassCompat
