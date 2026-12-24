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
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <functional>

namespace {

// Trusted system dirs only (same rule as Settings/shell): a
// ~/.local/bin shadow must never impersonate kdeconnect-cli and
// fake a paired phone. The harness fixture hook mirrors the
// shell's GLASS_SHELL_KDECONNECT_CLI: inert unless explicitly set.
QString trustedExe(const QString& name) {
    if (name == QLatin1String("kdeconnect-cli")) {
        const QString fixture = qEnvironmentVariable(
            "GLASS_MIRROR_KDECONNECT_CLI");
        if (!fixture.isEmpty() && QFileInfo(fixture).isExecutable())
            return fixture;
    }
    for (const QString& dir : {QStringLiteral("/usr/bin"),
                               QStringLiteral("/usr/local/bin"),
                               QStringLiteral("/bin")}) {
        const QString p = dir + QLatin1Char('/') + name;
        if (QFileInfo(p).isExecutable()) return p;
    }
    return QString();
}

QString configRoot() {
    const QString fixture =
        qEnvironmentVariable("GLASS_MIRROR_CONFIG_DIR");
    if (!fixture.isEmpty()) return fixture;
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
        d.paired = flags.contains(QLatin1String("paired"));
        d.reachable = flags.contains(QLatin1String("reachable"));
        list << d;
    }
    return list;
}

} // namespace

MirrorBackend::MirrorBackend(QObject* parent) : QObject(parent) {
    m_thisDevice = QHostInfo::localHostName();
    m_mirrorTool = !trustedExe(QStringLiteral("scrcpy")).isEmpty();
    QTimer::singleShot(0, this, [this] { refresh(); });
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
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PATH"),
               QStringLiteral("/usr/local/bin:/usr/bin:/bin"));
    env.remove(QStringLiteral("LD_PRELOAD"));
    env.remove(QStringLiteral("LD_LIBRARY_PATH"));
    proc->setProcessEnvironment(env);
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

void MirrorBackend::refresh() {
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
    m_scanning = false;
    m_daemonAvailable = ok;
    QMap<QString, QVariantMap> byId;
    QStringList order;
    auto merge = [&](const QList<CliDevice>& list) {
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
            if (d.reachable)
                m[QStringLiteral("reachable")] = true;
            if (!d.name.isEmpty())
                m[QStringLiteral("name")] = d.name;
        }
    };
    merge(parseCli(pairedOut));
    merge(parseCli(availableOut));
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
    if (deviceConfig(id).isEmpty()) return;
    setStatus(tr("Pairing… accept the request on your phone."));
    runCli({QStringLiteral("--pair"),
            QStringLiteral("-d"), id},
           [this](bool ok, const QString&,
                  const QString& err) {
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
    if (deviceConfig(id).isEmpty()) return;
    runCli({QStringLiteral("--unpair"),
            QStringLiteral("-d"), id},
           [this](bool ok, const QString&,
                  const QString& err) {
               if (ok) setStatus(tr("Phone unpaired."));
               else setError(err.isEmpty()
                       ? tr("Could not unpair the phone.")
                       : err);
               refresh();
           });
}

void MirrorBackend::ping(const QString& id) {
    if (deviceConfig(id).isEmpty()) return;
    runCli({QStringLiteral("-d"), id,
            QStringLiteral("--ping-msg"),
            tr("Ping from %1").arg(m_thisDevice)},
           [this](bool ok, const QString&,
                  const QString& err) {
               if (ok) setStatus(tr("Ping sent to your phone."));
               else setError(err.isEmpty()
                       ? tr("Ping failed. Is the phone "
                            "reachable?")
                       : err);
           });
}

void MirrorBackend::ring(const QString& id) {
    if (deviceConfig(id).isEmpty()) return;
    runCli({QStringLiteral("-d"), id,
            QStringLiteral("--ring")},
           [this](bool ok, const QString&,
                  const QString& err) {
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
    if (deviceConfig(id).isEmpty()) return;
    QString local = path;
    if (local.startsWith(QLatin1String("file://")))
        local = QUrl(local).toLocalFile();
    if (!QFileInfo(local).isFile()) {
        setError(tr("That file could not be found."));
        return;
    }
    setStatus(tr("Sending %1…")
                  .arg(QFileInfo(local).fileName()));
    runCli({QStringLiteral("-d"), id,
            QStringLiteral("--share"), local},
           [this](bool ok, const QString&,
                  const QString& err) {
               if (ok) setStatus(tr("File sent to your phone."));
               else setError(err.isEmpty()
                       ? tr("Sending failed. Is the phone "
                            "reachable and Share turned on?")
                       : err);
           });
}

void MirrorBackend::sendText(const QString& id,
                             const QString& text) {
    if (deviceConfig(id).isEmpty() || text.trimmed().isEmpty())
        return;
    runCli({QStringLiteral("-d"), id,
            QStringLiteral("--share-text"), text},
           [this](bool ok, const QString&,
                  const QString& err) {
               if (ok) setStatus(tr("Text sent to your phone."));
               else setError(err.isEmpty()
                       ? tr("Sending failed. Is the phone "
                            "reachable?")
                       : err);
           });
}

void MirrorBackend::setPlugin(const QString& id,
                              const QString& plugin, bool on) {
    const QString key = pluginKey(plugin);
    const QString path = deviceConfig(id);
    if (key.isEmpty() || path.isEmpty()) return;
    if (!QFile::exists(path)) {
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
            setError(tr("The setting could not be written."));
            return;
        }
    }
    if (pluginEnabled(id, key) != on) {
        setError(tr("The setting did not re-read as written."));
        return;
    }
    // Best-effort daemon restart so the plugin change applies
    // now; the written config applies at next start regardless.
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (!systemctl.isEmpty()) {
        auto* proc = new QProcess(this);
        connect(proc, &QProcess::finished, proc,
                &QObject::deleteLater);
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
    refresh();
}

void MirrorBackend::startMirror(const QString& id) {
    Q_UNUSED(id)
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
    if (!QProcess::startDetached(scrcpy, {})) {
        setError(tr("scrcpy could not be started. Connect "
                    "the phone by USB with USB debugging on."));
        return;
    }
    setStatus(tr("Mirroring started with scrcpy over USB."));
}

void MirrorBackend::clearMessage() {
    m_status.clear();
    m_error.clear();
    emit changed();
}
