#pragma once
// Download policy shared by Settings and Store.
//
// Settings rows (apps/glass-settings/qml/Team1InputPane.qml) write
//   customize/apps-download-apps-over-metered-connections (bool)
//   customize/apps-offload-unused-apps-automatically      (bool)
// into the shared personalisation store QSettings("GlassOS",
// "glass-ui") -> ~/.config/GlassOS/glass-ui.conf (see
// common/glasswallpaper.h; the "apps-" prefix routes those rows to
// the shared store). Store is the consumer that enforces both.
//
// This header is the pure decision logic, kept free of QObject /
// QProcess so tests/downloadpolicy_test.cpp can exercise it alone:
// NetworkManager metered values, the pause decision, and the exact
// systemd user unit text for the weekly offload timer.
#include <QList>
#include <QString>

namespace StoreDownloadPolicy {

enum class MeteredState { Unknown, Metered, Unmetered };

// NetworkManager GENERAL.METERED values (nmcli -g GENERAL.METERED
// device show <dev>): yes / no / guess-yes / guess-no / unknown.
// A "guess" is NetworkManager's own inference (e.g. mobile
// broadband defaults to metered); honour it the same way GNOME
// does, and treat anything unrecognised as Unknown, never guessed.
inline MeteredState parseMeteredValue(const QString& raw) {
    const QString v = raw.trimmed().toLower();
    if (v == QStringLiteral("yes") || v == QStringLiteral("guess-yes"))
        return MeteredState::Metered;
    if (v == QStringLiteral("no") || v == QStringLiteral("guess-no"))
        return MeteredState::Unmetered;
    return MeteredState::Unknown;
}

// Combine the connected devices. The default route is not known
// here, so any metered connected device pauses downloads (the
// traffic might well leave through it); unmetered only wins when
// no connected device is metered and at least one says so.
inline MeteredState combineMetered(const QList<MeteredState>& states) {
    bool anyUnmetered = false;
    for (MeteredState s : states) {
        if (s == MeteredState::Metered) return MeteredState::Metered;
        if (s == MeteredState::Unmetered) anyUnmetered = true;
    }
    return anyUnmetered ? MeteredState::Unmetered
                        : MeteredState::Unknown;
}

// The gate itself. Pause only on a positively metered connection
// when the user has not allowed metered downloads. Unknown (no
// NetworkManager, no connected device reports, nmcli failed)
// proceeds: pausing forever on systems without NetworkManager
// would brick installs, and the UI labels the state unknown
// instead of pretending it checked.
inline bool shouldPauseDownloads(bool allowMetered, MeteredState state) {
    return !allowMetered && state == MeteredState::Metered;
}

// Weekly offload timer units (systemd user). Only unused Flatpak
// runtimes are removed (--unused never touches installed apps or
// runtimes still in use). The flatpak path is resolved by Store at
// reconcile time so the unit never points at a missing binary.
inline QString offloadServiceUnit(const QString& flatpakExe) {
    return QStringLiteral(
               "[Unit]\n"
               "Description=Vision offload unused Flatpak runtimes\n"
               "\n"
               "[Service]\n"
               "Type=oneshot\n"
               // Batch86: user-manager env must not redirect
               // the --user installation this unit prunes.
               "UnsetEnvironment=FLATPAK_USER_DIR "
               "FLATPAK_SYSTEM_DIR FLATPAK_CONFIG_DIR "
               "FLATPAK_RUN_DIR FLATPAK_SYSTEM_CACHE_DIR "
               "XDG_DATA_HOME\n"
               "Environment=HOME=%h\n"
               "ExecStart=%1 uninstall --unused --user -y\n")
        .arg(flatpakExe);
}
inline QString offloadTimerUnit() {
    return QStringLiteral(
        "[Unit]\n"
        "Description=Vision offload unused Flatpak runtimes weekly\n"
        "\n"
        "[Timer]\n"
        "OnCalendar=weekly\n"
        "Persistent=true\n"
        "\n"
        "[Install]\n"
        "WantedBy=timers.target\n");
}

} // namespace StoreDownloadPolicy
