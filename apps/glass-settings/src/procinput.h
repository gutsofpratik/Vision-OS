#pragma once
// Shared /proc/bus/input/devices reader for both Settings
// backends (SettingsBackend + PersonalInputBackend had drifted
// copies). Security batch501: the GLASS_SETTINGS_PROC_INPUT
// fixture hook was honoured unconditionally in both copies and
// in the embedded trackpad-guard timer script, and read with
// unbounded readAll()/open().read(). A leaked session env
// (environment.d, dbus activation, systemctl --user
// set-environment) could point Settings at a FIFO (GUI hang on
// open), an unbounded device stream, or a spoofed device list
// -- a fake mouse makes the guard disable the real trackpad
// every 20s, and a device name containing "][" injects an
// arbitrary kcminputrc section. The hook is now honoured ONLY
// under GLASS_SETTINGS_TEST_HARNESS=1 for a canonical temp
// regular file (mirrors the trustedExe harness allowance);
// production always reads the real proc node, bounded.
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QString>
#include <QVector>
#include <sys/stat.h>

namespace GlassSettingsProcInput {

inline QString procInputPath() {
    const QString real = QStringLiteral("/proc/bus/input/devices");
    if (qEnvironmentVariable("GLASS_SETTINGS_TEST_HARNESS")
        != QStringLiteral("1"))
        return real;
    const QString env =
        qEnvironmentVariable("GLASS_SETTINGS_PROC_INPUT");
    if (env.isEmpty() || !env.startsWith(QLatin1Char('/')))
        return real;
    const QFileInfo fi(env);
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty()) return real;
    for (const QString& base : {QStringLiteral("/tmp/"),
                                QStringLiteral("/var/tmp/"),
                                QStringLiteral("/dev/shm/")}) {
        if (!canon.startsWith(base)) continue;
        struct stat st;
        if (::stat(canon.toUtf8().constData(), &st) == 0
            && S_ISREG(st.st_mode))
            return canon;
        return real;
    }
    return real;
}

struct SettingsInputDevice {
    QString name, section;
    bool touchpad = false, mouse = false;
};

inline QVector<SettingsInputDevice> settingsInputDevices() {
    QFile f(procInputPath());
    QVector<SettingsInputDevice> out;
    if (!f.open(QIODevice::ReadOnly)) return out;
    // Real proc node is a few KiB; cap so no source can stream
    // unbounded into the GUI thread.
    const QByteArray bytes = f.read(256 * 1024);
    SettingsInputDevice cur;
    int vendor = 0, product = 0;
    QString handlers;
    auto flush = [&] {
        if (cur.name.isEmpty()) return;
        const QString lower = cur.name.toLower();
        cur.touchpad = lower.contains(QStringLiteral("touchpad"))
            || lower.contains(QStringLiteral("trackpad"))
            || lower.contains(QStringLiteral("glidepoint"))
            || lower.contains(QStringLiteral("touch pad"));
        cur.mouse = !cur.touchpad
            && handlers.contains(QStringLiteral("mouse"))
            && !lower.contains(QStringLiteral("keyboard"));
        // Name becomes a kcminputrc [Libinput][v][p][name]
        // section: brackets/control chars would inject an
        // arbitrary section, so such a device is dropped.
        bool nameOk = cur.name.size() <= 128;
        for (const QChar c : cur.name)
            if (c == QLatin1Char('[') || c == QLatin1Char(']')
                || c.unicode() < 0x20 || c.unicode() == 0x7f)
                nameOk = false;
        if (nameOk && (cur.touchpad || cur.mouse)
            && out.size() < 64) {
            cur.section = QStringLiteral("Libinput][%1][%2][%3")
                              .arg(vendor).arg(product).arg(cur.name);
            out.append(cur);
        }
        cur = SettingsInputDevice(); vendor = product = 0;
        handlers.clear();
    };
    for (const QString& line :
         QString::fromUtf8(bytes).split(QLatin1Char('\n'))) {
        if (line.trimmed().isEmpty()) { flush(); continue; }
        if (line.startsWith(QStringLiteral("I:"))) {
            static const QRegularExpression vre(
                QStringLiteral("Vendor=([0-9a-fA-F]+)"));
            static const QRegularExpression pre(
                QStringLiteral("Product=([0-9a-fA-F]+)"));
            vendor = vre.match(line).captured(1).toInt(nullptr, 16);
            product = pre.match(line).captured(1).toInt(nullptr, 16);
        } else if (line.startsWith(QStringLiteral("N: Name="))) {
            cur.name = line.mid(8).trimmed();
            if (cur.name.startsWith(QLatin1Char('"'))
                && cur.name.endsWith(QLatin1Char('"'))
                && cur.name.size() >= 2)
                cur.name = cur.name.mid(1, cur.name.size() - 2);
        } else if (line.startsWith(QStringLiteral("H: Handlers="))) {
            handlers = line.mid(12).trimmed();
        }
    }
    flush();
    return out;
}

} // namespace GlassSettingsProcInput
