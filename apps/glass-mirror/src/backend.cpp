// Mirroring backend: kdeconnect-cli + per-device config + D-Bus
// battery, all real, all honest about absence. See backend.h.
#include "backend.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostInfo>
#include <QProcess>
#include <QElapsedTimer>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <functional>

namespace {

// Security batch960: Settings Privacy > Local Network master
// switch. Local Network has no portal table, so Settings
// enforces OFF against nothing (saved choice only); native
// Mirroring never read the switch, so opening it still ran
// LAN discovery (--list-available), and pair/ping/ring/
// send-file/send-text/plugin-enable/battery all still talked
// to phones on the local network. Mirror Settings'
// privacyMasterOn() exactly (shared store first, legacy
// Settings-local copy second, default on). Unpairing and
// turning a plugin OFF revoke trust and stay available;
// USB scrcpy mirroring is wired, not local network.
bool sharedPrefBool(const QString& rowKey, bool fallback) {
    const QVariant v = QSettings(QStringLiteral("GlassOS"),
                                 QStringLiteral("glass-ui"))
        .value(QStringLiteral("customize/") + rowKey);
    if (v.isValid()) return v.toBool();
    return QSettings(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-settings"))
        .value(QStringLiteral("glass-settings-team1/") + rowKey,
               fallback).toBool();
}
bool localNetworkMasterOn() {
    return sharedPrefBool(
        QStringLiteral(
            "privacy-cap-allow-apps-to-request-app-local-network"),
        true);
}
const QString kLocalNetworkOffNote = QStringLiteral(
    "Local Network is off in Settings, so Mirroring can't "
    "look for or talk to phones on your network. Turn it on "
    "in Settings, under Privacy, then try again. Nothing "
    "was sent.");

// Trusted system dirs only (same rule as Settings/shell): a
// ~/.local/bin shadow must never impersonate kdeconnect-cli and
// fake a paired phone. Fixture hooks (security batch331) are
// honoured ONLY under explicit GLASS_MIRROR_TEST_HARNESS=1 and
// only for a canonical temp path: ungated, a planted
// GLASS_MIRROR_KDECONNECT_CLI ran an arbitrary executable on
// open and GLASS_MIRROR_CONFIG_DIR redirected the per-device
// config reads/writes. A home shadow never is accepted.
bool harnessGate() {
    return qEnvironmentVariable("GLASS_MIRROR_TEST_HARNESS")
        == QStringLiteral("1");
}
bool isHarnessFake(const QString& canon) {
    return canon.startsWith(QStringLiteral("/tmp/"))
        || canon.startsWith(QStringLiteral("/var/tmp/"))
        || canon.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedExe(const QString& name) {
    if (harnessGate()) {
        if (name == QLatin1String("kdeconnect-cli")) {
            const QString fixture = qEnvironmentVariable(
                "GLASS_MIRROR_KDECONNECT_CLI");
            const QString canon =
                QFileInfo(fixture).canonicalFilePath();
            if (!canon.isEmpty() && isHarnessFake(canon)
                && QFileInfo(canon).isExecutable())
                return canon;
        }
        const QString found =
            QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (isHarnessFake(canon)) return canon;
        }
    }
    for (const QString& dir : {QStringLiteral("/usr/local/sbin"),
                               QStringLiteral("/usr/local/bin"),
                               QStringLiteral("/usr/sbin"),
                               QStringLiteral("/usr/bin"),
                               QStringLiteral("/sbin"),
                               QStringLiteral("/bin")}) {
        const QString p = dir + QLatin1Char('/') + name;
        if (QFileInfo(p).isExecutable()) return p;
    }
    return QString();
}
// Every child (kdeconnect-cli, scrcpy, systemctl) runs scrubbed
// (batch331): loader/Qt/shell hook env planted in the session
// must not ride into them; session env is kept, PATH is fixed
// trusted. Same list as the other apps' scrubbedEnvironment().
QProcessEnvironment scrubbedEnvironment() {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
// Backend batch733: the daemon negates in place --
// "(paired but not reachable)" and "(not paired)" both contain
// the positive substring, so a substring check read an offline
// paired phone as reachable (shown Connected, battery probed)
// and a nearby unpaired stranger as paired (Pair never
// offered). A negated phrase wins over the bare word.
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH",
                            "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH",
                            "VK_ICD_FILENAMES", "VK_LAYER_PATH",
                            "FONTCONFIG_FILE", "FONTCONFIG_PATH",
                            "SSL_CERT_FILE", "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}

QString configRoot() {
    if (harnessGate()) {
        const QString fixture =
            qEnvironmentVariable("GLASS_MIRROR_CONFIG_DIR");
        const QString canon =
            QFileInfo(fixture).canonicalFilePath();
        if (!canon.isEmpty() && isHarnessFake(canon))
            return canon;
    }
    return QStandardPaths::writableLocation(
               QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/kdeconnect");
}

QString deviceConfig(const QString& id) {
    // Device ids are daemon-issued hex/uuid-ish; refuse anything
    // that could walk out of the config root.
    static const QRegularExpression ok(
        QStringLiteral("^[A-Za-z0-9_-]+$"));
    if (!ok.match(id).hasMatch()) return QString();
    return configRoot() + QLatin1Char('/') + id
        + QStringLiteral("/config");
}

bool pluginEnabled(const QString& id, const QString& key) {
    const QString path = deviceConfig(id);
    if (path.isEmpty() || !QFile::exists(path)) return true;
    QSettings ini(path, QSettings::IniFormat);
    ini.beginGroup(QStringLiteral("Plugins"));
    // Absent key = KDE Connect's default: enabled.
    const bool on = ini.value(key, true).toBool();
    ini.endGroup();
    return on;
}

QString pluginKey(const QString& plugin) {
    if (plugin == QLatin1String("notifications"))
        return QStringLiteral("kdeconnect_notificationsEnabled");
    if (plugin == QLatin1String("clipboard"))
        return QStringLiteral("kdeconnect_clipboardEnabled");
    if (plugin == QLatin1String("share"))
        return QStringLiteral("kdeconnect_shareEnabled");
    return QString();
}

// "- Pixel 8: abc123 (paired and reachable)" / "(paired)" /
// "(reachable)". The "0 devices found" line is not a device.
// batch711 consumer contract: the name is LAN-peer-chosen
// text (unpaired nearby devices are listed before any
// pairing) and is kept verbatim, literal '<'/'>' included,
// so QML must render it Text.PlainText -- AutoText would
// parse markup in it and fetch an <img> URL on app open.
// Same for the status/error banner (cli stderr verbatim,
// sent file names embedded).
struct CliDevice { QString name, id; bool paired, reachable; };
QList<CliDevice> parseCli(const QString& out) {
    QList<CliDevice> list;
    static const QRegularExpression re(QStringLiteral(
        "^\\s*-\\s+(.+):\\s+([A-Za-z0-9_-]+)\\s*\\(([^)]*)\\)"));
    for (const QString& line :
         out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const auto m = re.match(line);
        if (!m.hasMatch()) continue;
        CliDevice d;
        d.name = m.captured(1).trimmed();
        d.id = m.captured(2);
        const QString flags = m.captured(3);
        d.paired = flags.contains(QLatin1String("paired"))
            && !flags.contains(QLatin1String("not paired"));
        d.reachable = flags.contains(QLatin1String("reachable"))
            && !flags.contains(QLatin1String("not reachable"));
        list << d;
    }
    return list;
}

} // namespace

MirrorBackend::MirrorBackend(QObject* parent) : QObject(parent) {
    m_thisDevice = QHostInfo::localHostName();
    m_mirrorTool = !trustedExe(QStringLiteral("scrcpy")).isEmpty();
    QTimer::singleShot(0, this, [this] { refresh(); });
    // batch992 F9: poll so pairing accepted on the phone,
    // reachability and battery do not go stale until a manual
    // refresh. Skipped while scanning/busy (refresh guards).
    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(15000);
    connect(m_pollTimer, &QTimer::timeout, this, [this] {
        if (!busy()) refresh();
    });
    m_pollTimer->start();
}

void MirrorBackend::runCli(
    const QStringList& args,
    const std::function<void(bool, const QString&,
                             const QString&)>& done) {
    const QString exe =
        trustedExe(QStringLiteral("kdeconnect-cli"));
    if (exe.isEmpty()) {
        done(false, QString(),
             tr("KDE Connect is not installed on this computer, "
                "so no phone can connect yet."));
        return;
    }
    auto* proc = new QProcess(this);
    proc->setProcessEnvironment(scrubbedEnvironment());
    auto* timeout = new QTimer(proc);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, proc, [proc] {
        proc->kill();
    });
    connect(proc, &QProcess::finished, this,
            [proc, done](int code, QProcess::ExitStatus st) {
                const QString out = QString::fromUtf8(
                    proc->readAllStandardOutput());
                const QString err = QString::fromUtf8(
                    proc->readAllStandardError()).trimmed();
                proc->deleteLater();
                done(st == QProcess::NormalExit && code == 0,
                     out, err);
            });
    connect(proc, &QProcess::errorOccurred, this,
            [proc, done](QProcess::ProcessError e) {
                if (e != QProcess::FailedToStart) return;
                proc->deleteLater();
                done(false, QString(),
                     tr("KDE Connect could not be started."));
            });
    proc->start(exe, args);
    timeout->start(8000);
}

bool MirrorBackend::masterOn() const {
    return localNetworkMasterOn();
}
bool MirrorBackend::refuseIfMasterOff() {
    if (localNetworkMasterOn()) return false;
    m_scanning = false;
    m_devices.clear();
    setError(kLocalNetworkOffNote);
    return true;
}

void MirrorBackend::refresh() {
    if (refuseIfMasterOff()) return;
    if (m_scanning) return;
    m_scanning = true;
    emit changed();
    const int gen = ++m_refreshGen;
    // Paired list first, then available (reachable, incl.
    // unpaired) so a nearby unpaired phone can be paired here.
    runCli({QStringLiteral("--list-devices")},
           [this, gen](bool ok, const QString& pairedOut,
                       const QString& err) {
               if (gen != m_refreshGen) return;
               if (!ok && pairedOut.isEmpty()) {
                   m_scanning = false;
                   m_daemonAvailable = false;
                   m_devices.clear();
                   setError(err.isEmpty()
                       ? tr("KDE Connect is not responding. "
                            "Check that it is installed, then "
                            "try again.")
                       : err);
                   return;
               }
               runCli({QStringLiteral("--list-available")},
                      [this, gen, pairedOut](
                          bool ok2, const QString& availOut,
                          const QString&) {
                          if (gen != m_refreshGen) return;
                          finishRefresh(pairedOut,
                                        ok2 ? availOut
                                            : QString(),
                                        true);
                      });
           });
}

void MirrorBackend::finishRefresh(const QString& pairedOut,
                                  const QString& availableOut,
                                  bool ok) {
    // Master flipped OFF while discovery was in flight:
    // drop the results instead of showing/using them.
    if (!localNetworkMasterOn()) {
        refuseIfMasterOff();
        return;
    }
    m_scanning = false;
    m_daemonAvailable = ok;
    // batch992 F9: a successful refresh clears a stale error
    // banner (status, e.g. pairing instructions, is kept).
    if (ok) m_error.clear();
    QMap<QString, QVariantMap> byId;
    QStringList order;
    auto merge = [&](const QList<CliDevice>& list,
                     bool listImpliesReachable = false) {
        for (const CliDevice& d : list) {
            if (!byId.contains(d.id)) {
                order << d.id;
                QVariantMap m;
                m[QStringLiteral("id")] = d.id;
                m[QStringLiteral("name")] = d.name;
                m[QStringLiteral("type")] =
                    QStringLiteral("phone");
                m[QStringLiteral("paired")] = false;
                m[QStringLiteral("reachable")] = false;
                m[QStringLiteral("battery")] = -1;
                m[QStringLiteral("charging")] = false;
                byId[d.id] = m;
            }
            QVariantMap& m = byId[d.id];
            if (d.paired) m[QStringLiteral("paired")] = true;
            // --list-available only lists reachable devices, and
            // its "(not paired)" phrase carries no reachable
            // word (batch733): presence in that list is the
            // reachability fact.
            if (d.reachable || listImpliesReachable)
                m[QStringLiteral("reachable")] = true;
            if (!d.name.isEmpty())
                m[QStringLiteral("name")] = d.name;
        }
    };
    merge(parseCli(pairedOut));
    merge(parseCli(availableOut), true);
    // Paired devices the daemon did not list (daemon just
    // started) still exist in config; show them as paired and
    // not reachable rather than pretending they are gone.
    QDir root(configRoot());
    for (const QString& name :
         root.entryList(QDir::Dirs | QDir::NoDotAndDotDot,
                        QDir::Name)) {
        if (byId.contains(name)) continue;
        const QString cfg = deviceConfig(name);
        if (cfg.isEmpty() || !QFile::exists(cfg)) continue;
        QSettings ini(cfg, QSettings::IniFormat);
        ini.beginGroup(QStringLiteral("General"));
        QString label = ini.value(QStringLiteral("name"))
                            .toString();
        ini.endGroup();
        if (label.isEmpty()) label = tr("Paired phone");
        QVariantMap m;
        m[QStringLiteral("id")] = name;
        m[QStringLiteral("name")] = label;
        m[QStringLiteral("type")] = QStringLiteral("phone");
        m[QStringLiteral("paired")] = true;
        m[QStringLiteral("reachable")] = false;
        m[QStringLiteral("battery")] = -1;
        m[QStringLiteral("charging")] = false;
        byId[name] = m;
        order << name;
    }
    // batch992 F4: paired+reachable first, then paired, then
    // nearby -- a config-only paired phone never sits behind
    // an unpaired nearby one in the auto-selected head.
    auto pairedFirst = [&byId](const QString& a,
                               const QString& b) {
        auto rank = [&byId](const QString& id) {
            const QVariantMap m = byId.value(id);
            if (m.value(QStringLiteral("paired")).toBool())
                return m.value(
                           QStringLiteral("reachable")).toBool()
                    ? 0 : 1;
            return 2;
        };
        return rank(a) < rank(b);
    };
    std::stable_sort(order.begin(), order.end(), pairedFirst);
    m_devices.clear();
    for (const QString& id : order) {
        QVariantMap m = byId[id];
        m[QStringLiteral("notifications")] = pluginEnabled(
            id, pluginKey(QStringLiteral("notifications")));
        m[QStringLiteral("clipboard")] = pluginEnabled(
            id, pluginKey(QStringLiteral("clipboard")));
        m[QStringLiteral("share")] = pluginEnabled(
            id, pluginKey(QStringLiteral("share")));
        m_devices << m;
    }
    emit changed();
    for (const QVariant& v : m_devices) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("reachable")).toBool())
            fetchBattery(m.value(QStringLiteral("id"))
                             .toString());
    }
}

// Battery from the daemon's battery plugin over D-Bus. Any
// failure leaves battery at -1 (unknown) — never invented.
void MirrorBackend::fetchBattery(const QString& id) {
    if (!localNetworkMasterOn()) return;
    if (deviceConfig(id).isEmpty()) return;
    // The daemon's bus name is org.kde.kdeconnect (daemon is
    // the interface at /modules/kdeconnect, not a service),
    // and charge/isCharging are PROPERTIES of
    // org.kde.kdeconnect.device.battery, not methods: calling
    // charge() on org.kde.kdeconnect.daemon could never answer,
    // so battery stayed -1 and charging stayed false forever
    // (batch558). Read both properties in one async GetAll;
    // any failure leaves battery at -1, never invented.
    QDBusMessage getAll = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.kdeconnect"),
        QStringLiteral("/modules/kdeconnect/devices/") + id
            + QStringLiteral("/battery"),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("GetAll"));
    getAll << QStringLiteral(
        "org.kde.kdeconnect.device.battery");
    auto* watcher = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(getAll), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, id](QDBusPendingCallWatcher* w) {
                QDBusPendingReply<QVariantMap> reply = *w;
                w->deleteLater();
                if (reply.isError()) return;
                const QVariantMap props = reply.value();
                const QVariant chargeVar =
                    props.value(QStringLiteral("charge"));
                if (chargeVar.metaType().id()
                    != QMetaType::Int)
                    return;
                const int charge = chargeVar.toInt();
                if (charge < 0 || charge > 100) return;
                const QVariant chargingVar =
                    props.value(QStringLiteral("isCharging"));
                const bool charging =
                    chargingVar.metaType().id()
                            == QMetaType::Bool
                        && chargingVar.toBool();
                for (int i = 0; i < m_devices.size(); ++i) {
                    QVariantMap m = m_devices[i].toMap();
                    if (m.value(QStringLiteral("id"))
                            .toString() != id)
                        continue;
                    m[QStringLiteral("battery")] = charge;
                    m[QStringLiteral("charging")] = charging;
                    m_devices[i] = m;
                    emit changed();
                    break;
                }
            });
}

void MirrorBackend::pair(const QString& id) {
    if (refuseIfMasterOff()) return;
    if (deviceConfig(id).isEmpty() || m_busy) return;
    m_busy = true;
    setStatus(tr("Pairing… accept the request on your phone."));
    runCli({QStringLiteral("--pair"),
            QStringLiteral("-d"), id},
           [this](bool ok, const QString&,
                  const QString& err) {
               m_busy = false;
               if (ok)
                   setStatus(tr("Pairing requested. Accept it "
                                "on your phone, then refresh."));
               else
                   setError(err.isEmpty()
                       ? tr("Pairing could not be started. "
                            "Make sure the phone is nearby "
                            "and unlocked.")
                       : err);
               refresh();
           });
}

void MirrorBackend::unpair(const QString& id) {
    if (deviceConfig(id).isEmpty() || m_busy) return;
    m_busy = true;
    runCli({QStringLiteral("--unpair"),
            QStringLiteral("-d"), id},
           [this](bool ok, const QString&,
                  const QString& err) {
               m_busy = false;
               if (ok) setStatus(tr("Phone unpaired."));
               else setError(err.isEmpty()
                       ? tr("Could not unpair the phone.")
                       : err);
               // Unpair works while the master is off; a
               // refresh then would only clobber this status
               // with the off note.
               if (localNetworkMasterOn()) refresh();
           });
}

void MirrorBackend::ping(const QString& id) {
    if (refuseIfMasterOff()) return;
    if (deviceConfig(id).isEmpty() || m_busy) return;
    m_busy = true;
    runCli({QStringLiteral("-d"), id,
            QStringLiteral("--ping-msg"),
            tr("Ping from %1").arg(m_thisDevice)},
           [this](bool ok, const QString&,
                  const QString& err) {
               m_busy = false;
               if (ok) setStatus(tr("Ping sent to your phone."));
               else setError(err.isEmpty()
                       ? tr("Ping failed. Is the phone "
                            "reachable?")
                       : err);
           });
}

void MirrorBackend::ring(const QString& id) {
    if (refuseIfMasterOff()) return;
    if (deviceConfig(id).isEmpty() || m_busy) return;
    m_busy = true;
    runCli({QStringLiteral("-d"), id,
            QStringLiteral("--ring")},
           [this](bool ok, const QString&,
                  const QString& err) {
               m_busy = false;
               if (ok)
                   setStatus(tr("Your phone is ringing."));
               else
                   setError(err.isEmpty()
                       ? tr("Could not ring the phone. Is it "
                            "reachable?")
                       : err);
           });
}

void MirrorBackend::sendFile(const QString& id,
                             const QString& path) {
    if (refuseIfMasterOff()) return;
    if (deviceConfig(id).isEmpty() || m_busy) return;
    QString local = path;
    if (local.startsWith(QLatin1String("file://")))
        local = QUrl(local).toLocalFile();
    if (!QFileInfo(local).isFile()) {
        setError(tr("That file could not be found."));
        return;
    }
    m_busy = true;
    setStatus(tr("Sending %1…")
                  .arg(QFileInfo(local).fileName()));
    runCli({QStringLiteral("-d"), id,
            QStringLiteral("--share"), local},
           [this](bool ok, const QString&,
                  const QString& err) {
               m_busy = false;
               if (ok) setStatus(tr("File sent to your phone."));
               else setError(err.isEmpty()
                       ? tr("Sending failed. Is the phone "
                            "reachable and Share turned on?")
                       : err);
           });
}

void MirrorBackend::sendText(const QString& id,
                             const QString& text) {
    if (refuseIfMasterOff()) return;
    if (deviceConfig(id).isEmpty() || text.trimmed().isEmpty()
            || m_busy)
        return;
    m_busy = true;
    runCli({QStringLiteral("-d"), id,
            QStringLiteral("--share-text"), text},
           [this](bool ok, const QString&,
                  const QString& err) {
               m_busy = false;
               if (ok) setStatus(tr("Text sent to your phone."));
               else setError(err.isEmpty()
                       ? tr("Sending failed. Is the phone "
                            "reachable?")
                       : err);
               emit sendTextFinished(ok);
           });
}

void MirrorBackend::setPlugin(const QString& id,
                              const QString& plugin, bool on) {
    // Enabling a plugin opens a LAN channel; disabling
    // one revokes it and must work while the master is off.
    if (on && refuseIfMasterOff()) return;
    const QString key = pluginKey(plugin);
    const QString path = deviceConfig(id);
    // batch992 F8: one plugin change at a time -- rapid flips
    // must not spawn overlapping daemon restarts.
    if (key.isEmpty() || path.isEmpty() || m_pluginBusy)
        return;
    m_pluginBusy = true;
    emit changed();
    if (!QFile::exists(path)) {
        m_pluginBusy = false;
        setError(tr("Pair this phone first — there is no "
                    "device config to apply this to yet."));
        return;
    }
    {
        QSettings ini(path, QSettings::IniFormat);
        ini.beginGroup(QStringLiteral("Plugins"));
        ini.setValue(key, on);
        ini.endGroup();
        ini.sync();
        if (ini.status() != QSettings::NoError) {
            m_pluginBusy = false;
            setError(tr("The setting could not be written."));
            return;
        }
    }
    if (pluginEnabled(id, key) != on) {
        m_pluginBusy = false;
        setError(tr("The setting did not re-read as written."));
        return;
    }
    // Best-effort daemon restart so the plugin change applies
    // now; the written config applies at next start regardless.
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (!systemctl.isEmpty()) {
        auto* proc = new QProcess(this);
        connect(proc, &QProcess::finished, this,
                [this, proc](int, QProcess::ExitStatus) {
                    proc->deleteLater();
                    m_pluginBusy = false;
                    refresh();
                });
        proc->setProcessEnvironment(scrubbedEnvironment());
        proc->start(systemctl,
                    {QStringLiteral("--user"),
                     QStringLiteral("restart"),
                     QStringLiteral(
                         "app-org.kde.kdeconnect.daemon"
                         "@autostart.service")});
    }
    setStatus(on ? tr("Turned on. The same plugin must also "
                      "be on in KDE Connect on the phone.")
                 : tr("Turned off for this phone."));
    if (systemctl.isEmpty()) {
        m_pluginBusy = false;
        if (localNetworkMasterOn()) refresh();
    }
}

void MirrorBackend::startMirror(const QString& id) {
    if (refuseIfMasterOff()) return;
    // batch992 F7: mirror only the selected paired+reachable
    // phone, and never claim success on spawn -- scrcpy exits
    // instantly with no USB device/debugging, and that failure
    // is reported. (scrcpy has no KDE Connect id to pass; the
    // USB-connected Android phone is the one mirrored, which
    // the pane detail states.)
    QString name;
    bool eligible = false;
    for (const QVariant& v : m_devices) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id)
            continue;
        name = m.value(QStringLiteral("name")).toString();
        eligible = m.value(QStringLiteral("paired")).toBool()
            && m.value(QStringLiteral("reachable")).toBool();
    }
    if (!eligible) {
        setError(tr("Pair this phone and make sure it is "
                    "reachable before mirroring."));
        return;
    }
    const QString scrcpy =
        trustedExe(QStringLiteral("scrcpy"));
    if (scrcpy.isEmpty()) {
        setError(tr("Screen mirroring is not available: KDE "
                    "Connect cannot mirror the phone screen, "
                    "and scrcpy is not installed. Connect the "
                    "phone by USB and install scrcpy to mirror "
                    "an Android phone."));
        return;
    }
    if (m_mirrorProc) {
        setStatus(tr("Mirroring is already running."));
        return;
    }
    auto* proc = new QProcess(this);
    m_mirrorProc = proc;
    auto* elapsed = new QElapsedTimer;
    elapsed->start();
    connect(proc, &QProcess::finished, this,
            [this, proc, elapsed, name](
                int code, QProcess::ExitStatus st) {
                const QString err = QString::fromUtf8(
                    proc->readAllStandardError()).trimmed();
                const qint64 ms = elapsed->elapsed();
                delete elapsed;
                if (m_mirrorProc == proc) m_mirrorProc = nullptr;
                proc->deleteLater();
                if (ms < 3000
                        && (st != QProcess::NormalExit
                            || code != 0))
                    setError(err.isEmpty()
                        ? tr("Mirroring could not start. "
                             "Connect %1 by USB with USB "
                             "debugging on.").arg(name)
                        : err);
                else
                    setStatus(tr("Mirroring ended."));
            });
    connect(proc, &QProcess::errorOccurred, this,
            [this, proc, elapsed](QProcess::ProcessError e) {
                if (e != QProcess::FailedToStart) return;
                delete elapsed;
                if (m_mirrorProc == proc) m_mirrorProc = nullptr;
                proc->deleteLater();
                setError(tr("scrcpy could not be started. "
                            "Connect the phone by USB with "
                            "USB debugging on."));
            });
    proc->setProcessEnvironment(scrubbedEnvironment());
    proc->start(scrcpy, {});
    setStatus(tr("Starting mirroring for %1 over USB…")
                  .arg(name));
}

void MirrorBackend::clearMessage() {
    m_status.clear();
    m_error.clear();
    emit changed();
}
