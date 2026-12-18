#include "settingsbackend.h"
#include "glasswallpaper.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QStorageInfo>
#include <QLocale>
#include <QDateTime>
#include <QTimeZone>
#include <QFile>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QGuiApplication>
#include <QImageReader>
#include <QUrl>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>
#include <QSettings>
#include <QTimer>
#include <QVariantMap>
#include <algorithm>
#include <pwd.h>
#include <unistd.h>
#include <memory>

SettingsBackend::SettingsBackend(QObject* parent) : QObject(parent) {
    // Defaults + login items are cheap and shown on several panes;
    // read them once at startup (deferred: the singleton is created
    // during QML binding evaluation). Known Wi-Fi stays on-demand.
    QTimer::singleShot(0, this, [this] {
        refreshDefaultApps();
        refreshLoginItems();
    });
}

QVariant SettingsBackend::prefGet(const QString& category, const QString& key,
                                  const QVariant& fallback) const {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-settings"));
    return s.value(category + QLatin1Char('/') + key, fallback);
}
void SettingsBackend::prefSet(const QString& category, const QString& key,
                              const QVariant& value) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-settings"));
    s.setValue(category + QLatin1Char('/') + key, value);
    s.sync();
}
QVariant SettingsBackend::sharedGet(const QString& key,
                                    const QVariant& fallback) const {
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v;
    // Migration: customize/* choices saved in the Settings-local store
    // before the shared store existed still count until re-saved.
    if (key.startsWith(QStringLiteral("customize/")))
        return prefGet(QStringLiteral("glass-settings-team1"),
                       key.mid(10), fallback);
    return fallback;
}
void SettingsBackend::sharedSet(const QString& key, const QVariant& value) {
    GlassWallpaper::sharedSet(key, value);
}
QVariantList SettingsBackend::wallpaperBuiltins() const {
    QVariantList out;
    int n = 0;
    const GlassWallpaper::Builtin* list = GlassWallpaper::builtins(&n);
    for (int i = 0; i < n; ++i) {
        const QString id = QLatin1String(list[i].id);
        const QString dark = GlassWallpaper::builtinPath(id, true, QString());
        const QString light = GlassWallpaper::builtinPath(id, false, QString());
        out.push_back(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"), QLatin1String(list[i].name)},
            {QStringLiteral("darkUrl"), QUrl::fromLocalFile(dark).toString()},
            {QStringLiteral("lightUrl"),
             QUrl::fromLocalFile(light).toString()},
            {QStringLiteral("exists"),
             QFile::exists(dark) || QFile::exists(light)}});
    }
    return out;
}
QVariantMap SettingsBackend::importWallpaper(const QString& url) {
    auto fail = [](const QString& error) {
        return QVariantMap{{QStringLiteral("ok"), false},
                           {QStringLiteral("path"), QString()},
                           {QStringLiteral("error"), error}};
    };
    const QString src = QUrl(url).toLocalFile();
    if (src.isEmpty() || !QFile::exists(src))
        return fail(tr("That picture could not be found."));
    QImageReader reader(src);
    if (!reader.canRead())
        return fail(tr("That file is not a picture Vision can use (%1).")
                        .arg(reader.errorString()));
    const QString dir = QStandardPaths::writableLocation(
                            QStandardPaths::GenericDataLocation)
                        + QStringLiteral("/GlassOS/wallpapers");
    if (!QDir().mkpath(dir))
        return fail(tr("Could not create %1.").arg(dir));
    const QFileInfo info(src);
    QString base = info.completeBaseName();
    base.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]+")),
                 QStringLiteral("-"));
    if (base.isEmpty()) base = QStringLiteral("wallpaper");
    const QString suffix = info.suffix().toLower();
    // Content-hash name: re-picking the same picture reuses the copy,
    // a different picture with the same file name never overwrites it.
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly))
        return fail(tr("That picture could not be read."));
    const QByteArray hash = QCryptographicHash::hash(
        in.readAll(), QCryptographicHash::Sha256).toHex().left(12);
    in.close();
    const QString dest = dir + QLatin1Char('/') + base + QLatin1Char('-')
                         + QString::fromLatin1(hash) + QLatin1Char('.')
                         + suffix;
    if (!QFile::exists(dest) && !QFile::copy(src, dest))
        return fail(tr("Could not copy the picture into %1.").arg(dir));
    return QVariantMap{{QStringLiteral("ok"), true},
                       {QStringLiteral("path"), dest},
                       {QStringLiteral("error"), QString()}};
}
QStringList SettingsBackend::panes() const {
    return {tr("Wi-Fi"), tr("Bluetooth"), tr("Network"), tr("Energy"),
            tr("General"), tr("Accessibility"), tr("Appearance"),
            tr("Menu Bar"), tr("Desktop & Dock"), tr("Displays"),
            tr("Search"), tr("Wallpaper"), tr("Notifications"), tr("Sound"), tr("Focus"), tr("Screen Time"), tr("Lock Screen"),
            tr("Users"), tr("Privacy"), tr("Internet Accounts"), tr("Keyboard"), tr("Mouse"), tr("Printers & Scanners"),
            tr("VPN"), tr("Family"), tr("Apps"), tr("Passwords & Keys"),
            tr("Trackpad"), tr("Devices"), tr("Security"), tr("Advanced")};
}
QVariantList SettingsBackend::paneGroups() const {
    auto group = [](const QString& title, const QStringList& panes) {
        QVariantMap m; m[QStringLiteral("title")] = title;
        m[QStringLiteral("panes")] = panes; return m;
    };
    // Ref order (Pratik Dec 18): connections first, then the
    // personalisation block, then sound/account. Group titles are
    // quiet separators, not macOS copy.
    return {group(QString(), {tr("Wi-Fi"), tr("Bluetooth"), tr("Network"),
                              tr("VPN"), tr("Energy")}),
            group(QString(), {tr("General"), tr("Accessibility"),
                              tr("Appearance"), tr("Menu Bar"),
                              tr("Desktop & Dock"), tr("Displays"),
                              tr("Search"), tr("Wallpaper"), tr("Notifications")}),
            group(QString(), {tr("Sound"), tr("Focus"), tr("Screen Time"), tr("Lock Screen"), tr("Family"), tr("Users"), tr("Privacy"), tr("Security")}),
            group(QString(), {tr("Internet Accounts"), tr("Passwords & Keys"), tr("Apps"), tr("Devices")}),
            group(QString(), {tr("Keyboard"), tr("Trackpad"), tr("Mouse"), tr("Printers & Scanners"), tr("Advanced")})};
}
QString SettingsBackend::paneSubtitle(const QString& pane) const {
    static const QMap<QString, QString> subs = {
        {QStringLiteral("Appearance"), tr("Dark or light, accent colour, Liquid Glass")},
        {QStringLiteral("Accessibility"), tr("Transparency and motion comfort")},
        {QStringLiteral("Wi-Fi"), tr("Networks, joining and disconnecting")},
        {QStringLiteral("Bluetooth"), tr("Power, discovery and nearby devices")},
        {QStringLiteral("Sound"), tr("Output, input and default devices")},
        {QStringLiteral("Displays"), tr("Screens and brightness")},
        {QStringLiteral("Network"), tr("Ethernet, firewall and interfaces")},
        {QStringLiteral("Energy"), tr("Battery, power and performance")},
        {QStringLiteral("Menu Bar"), tr("Clock and status items")},
        {QStringLiteral("Desktop & Dock"), tr("Dock size, position and desktop")},
        {QStringLiteral("Search"), tr("Search results and privacy")},
        {QStringLiteral("Wallpaper"), tr("Desktop picture")},
        {QStringLiteral("Printers & Scanners"), tr("Printers, scanners and paper")},
        {QStringLiteral("Mouse"), tr("Tracking, scrolling and buttons")},
        {QStringLiteral("Keyboard"), tr("Repeat, shortcuts, input sources and dictation")},
        {QStringLiteral("Internet Accounts"), tr("Mail, calendar and cloud accounts")},
        {QStringLiteral("Lock Screen"), tr("Display, password and login options")},
        {QStringLiteral("Screen Time"), tr("Limits, communication and restrictions")},
        {QStringLiteral("Focus"), tr("Do Not Disturb and Focus modes")},
        {QStringLiteral("Notifications"), tr("Alerts, banners and app notifications")},
        {QStringLiteral("Users"), tr("Accounts on this computer")},
        {QStringLiteral("Privacy"), tr("Permissions apps have been granted")},
        {QStringLiteral("General"), tr("About this computer and your account")},
        {QStringLiteral("VPN"), tr("Private network configurations")},
        {QStringLiteral("Family"), tr("Members, sharing and child controls")},
        {QStringLiteral("Apps"), tr("Installed, defaults and startup")},
        {QStringLiteral("Passwords & Keys"), tr("Passwords, passkeys and codes")},
        {QStringLiteral("Trackpad"), tr("Point, click, scroll and gestures")},
        {QStringLiteral("Devices"), tr("Phone, continuity and cameras")},
        {QStringLiteral("Security"), tr("Firewall, encryption and protection")},
        {QStringLiteral("Advanced"), tr("Developer, diagnostics and reset")},
    };
    return subs.value(pane);
}
QString SettingsBackend::initialPane() const {
    // Deep link: glass-settings --pane=Sound  (also GLASS_SETTINGS_PANE,
    // used by screenshot QA). Unknown names fall back to Appearance.
    QString want = qEnvironmentVariable("GLASS_SETTINGS_PANE");
    for (const QString& a : QCoreApplication::arguments())
        if (a.startsWith(QStringLiteral("--pane="))) want = a.mid(7);
    for (const QString& pane : panes())
        if (pane.compare(want, Qt::CaseInsensitive) == 0) return pane;
    return QStringLiteral("Wi-Fi");
}
QString SettingsBackend::initialSub() const {
    QString want = qEnvironmentVariable("GLASS_SETTINGS_SUB");
    for (const QString& a : QCoreApplication::arguments())
        if (a.startsWith(QStringLiteral("--sub="))) want = a.mid(6);
    return want;
}
QString SettingsBackend::initialSheet() const {
    QString want = qEnvironmentVariable("GLASS_SETTINGS_SHEET");
    for (const QString& a : QCoreApplication::arguments())
        if (a.startsWith(QStringLiteral("--sheet="))) want = a.mid(8);
    return want;
}
QString SettingsBackend::initialSubTitle() const {
    return qEnvironmentVariable("GLASS_SETTINGS_SUB_TITLE");
}
QStringList SettingsBackend::search(const QString& query) const {
    // Every hit must land on a row that exists in the UI. Keywords are
    // matched after folding case + common Hinglish spelling variants,
    // so "awaz", "aawaz" and "आवाज़" all find Sound.
    struct Row { const char* label; const char* keys; };
    static const Row rows[] = {
        {"Appearance › Dark mode", "dark light theme andhera roshni mode appearance"},
        {"Appearance › Accent colour", "accent color colour rang blue neela"},
        {"Appearance › Liquid Glass (Clear/Tinted)", "glass liquid clear tinted sheesha transparency pardarshita"},
        {"Accessibility › Reduce Transparency", "accessibility transparency pardarshita reduce"},
        {"Accessibility › Reduce Motion", "accessibility motion animation harkat reduce"},
        {"Wi-Fi › Wi-Fi on/off", "wifi wi-fi internet net network jodna connect"},
        {"Wi-Fi › Networks", "wifi networks ssid internet aas paas nearby"},
        {"Wi-Fi › Join a network", "wifi join password connect jodna"},
        {"Wi-Fi › Known Networks", "wifi known saved networks forget auto-join autoconnect remembered bhulna"},
        {"Bluetooth › Bluetooth on/off", "bluetooth blue tooth wireless"},
        {"Bluetooth › Devices", "bluetooth devices pair jodna earbuds headphones"},
        {"Bluetooth › Scan for devices", "bluetooth scan search dhundho discover"},
        {"Bluetooth › Discoverable", "bluetooth discoverable dikhai visible"},
        {"Sound › Output volume (awaz)", "sound volume awaz aawaz awaaz speaker output आवाज़ आवाज"},
        {"Sound › Input volume", "sound mic microphone input awaz आवाज़"},
        {"Sound › Output device", "sound speaker headphones output device awaz"},
        {"Sound › Input device", "sound microphone mic input device"},
        {"Sound › Mute", "sound mute band chup silent awaz"},
        {"Displays › Brightness", "display brightness roshni chamak screen light ujala रोशनी"},
        {"Displays › Screens", "display screen monitor resolution hz refresh"},
        {"Privacy › Permission Ledger", "privacy permission ledger gopniyata anumati"},
        {"Users › Accounts", "users accounts user account login istemal"},
        {"General › About this computer", "general about computer system jankari"},
        {"General › Language", "general language bhasha hindi hinglish भाषा"},
        {"Network › Ethernet", "network ethernet cable lan firewall"},
        {"Energy › Battery", "energy battery power saver bijli"},
        {"Wallpaper › Desktop picture", "wallpaper desktop picture background"},
        {"Search › Results", "spotlight search dhundho"},
        {"Desktop & Dock › Dock", "dock desktop magnification"},
        {"VPN › Add VPN Configuration", "vpn wireguard openvpn ikev2 tunnel private"},
        {"VPN › Kill switch", "vpn kill switch block traffic"},
        {"Family › Add Member", "family members child kids purchase sharing parivar"},
        {"Apps › Default apps", "apps default browser mail file manager files folder music photos terminal"},
        {"Apps › Open at login", "apps startup login items background"},
        {"Passwords & Keys › Passkeys", "passwords passkeys codes autofill vault chabi"},
        {"Trackpad › Tap to click", "trackpad tap click gestures natural scrolling"},
        {"Devices › Pair a device", "devices phone pair continuity clipboard cast camera"},
        {"Security › Firewall", "security firewall stealth block incoming suraksha"},
        {"Security › Disk encryption", "security encryption luks filevault recovery key"},
        {"Advanced › Developer mode", "advanced developer diagnostics reset export settings"},
        {"General › Sharing", "general sharing file screen remote login ssh"},
        {"General › Backup", "general backup time machine snapshot restore"},
        {"General › Date & Time", "general date time timezone clock samay"},
        {"General › Language & Region", "general language region hindi marathi bhasha"},
        {"General › Login Items", "general login items startup background extensions"},
        {"General › Startup Disk", "general startup disk boot volume"},
        {"Privacy › Camera", "privacy camera microphone location permissions anumati"},
        {"Notifications › Per-app notifications", "notifications per app banner badge sound"},
        {"Keyboard › Shortcuts", "keyboard shortcuts hotkeys dictation input sources"},
        {"Printers & Scanners › Add printer", "printers scanners paper cups scan"},
        {"Menu Bar › Clock", "menu bar clock status items ghadi"},
        {"Desktop & Dock › Dock size", "desktop dock size magnification position"},
        {"Focus › Do Not Disturb", "focus do not disturb dnd silent"},
        {"Screen Time › App Limits", "screen time limits downtime restrictions"},
        {"Lock Screen › Require password", "lock screen password sleep saver tala"},
        {"Mouse › Tracking speed", "mouse tracking scrolling buttons pointer"},
        {"Accessibility › Zoom", "accessibility zoom magnify screen reader captions"},
        {"Wallpaper › Desktop picture", "wallpaper desktop picture background tasveer"},
        {"Energy › Low Power Mode", "energy battery low power mode bijli"},
        {"Sound › Alert sound", "sound alert chime effects awaz"},
        {"General › Software Update", "general software update upgrade check"},
        {"General › Storage", "general storage disk space trash"},
    };
    auto fold = [](QString t) {
        t = t.trimmed().toLower();
        t.replace(QStringLiteral("aa"), QStringLiteral("a"));
        t.replace(QStringLiteral("ee"), QStringLiteral("i"));
        t.replace(QStringLiteral("oo"), QStringLiteral("u"));
        t.remove(QLatin1Char('-')); t.remove(QLatin1Char(' '));
        return t;
    };
    const QString q = fold(query);
    QStringList hits;
    if (q.isEmpty()) return hits;
    // Rank: label prefix, then label contains, then keyword contains.
    QStringList first, second, third;
    for (const Row& row : rows) {
        const QString label = QString::fromUtf8(row.label);
        const QString fl = fold(label), fk = fold(QString::fromUtf8(row.keys));
        if (fl.startsWith(q)) first.append(label);
        else if (fl.contains(q)) second.append(label);
        else if (fk.contains(q)) third.append(label);
    }
    return first + second + third;
}

// --- command runner -------------------------------------------------------
void SettingsBackend::run(const QString& program, const QStringList& args,
                          int timeoutMs, const QString& missingHint,
                          CmdCallback cb) {
    const QString exe = QStandardPaths::findExecutable(program);
    if (exe.isEmpty()) {
        CmdResult r;
        r.error = tr("%1 is not installed, so this pane cannot work yet. %2")
                      .arg(program, missingHint);
        cb(r);
        return;
    }
    auto* proc = new QProcess(this);
    auto done = std::make_shared<bool>(false);
    auto finish = [this, proc, done, cb](CmdResult r) {
        if (*done) return;
        *done = true;
        proc->deleteLater();
        cb(r);
    };
    QTimer::singleShot(timeoutMs, proc, [proc, finish, program, timeoutMs] {
        proc->kill();
        CmdResult r;
        r.out = QString::fromUtf8(proc->readAllStandardOutput());
        r.err = QString::fromUtf8(proc->readAllStandardError());
        r.error = tr("%1 did not answer within %2 seconds and was stopped.")
                      .arg(program).arg(timeoutMs / 1000);
        finish(r);
    });
    connect(proc, &QProcess::finished, this,
            [proc, finish, program](int exitCode, QProcess::ExitStatus status) {
        CmdResult r;
        r.out = QString::fromUtf8(proc->readAllStandardOutput());
        r.err = QString::fromUtf8(proc->readAllStandardError());
        r.ok = (status == QProcess::NormalExit && exitCode == 0);
        if (!r.ok) {
            const QString detail = !r.err.trimmed().isEmpty() ? r.err.trimmed()
                                                              : r.out.trimmed();
            r.error = detail.isEmpty()
                ? tr("%1 failed (exit %2) with no message.").arg(program).arg(exitCode)
                : detail;
        }
        finish(r);
    });
    connect(proc, &QProcess::errorOccurred, this,
            [finish, program](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return; // finished/timeout cover the rest
        CmdResult r;
        r.error = tr("%1 could not be started.").arg(program);
        finish(r);
    });
    proc->setStandardInputFile(QProcess::nullDevice());
    proc->start(exe, args);
}

// nmcli -t escapes ':' and '\' inside fields with a backslash.
static QStringList splitTerse(const QString& line) {
    QStringList fields;
    QString cur;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (c == QLatin1Char('\\') && i + 1 < line.size()) { cur += line.at(++i); continue; }
        if (c == QLatin1Char(':')) { fields.append(cur); cur.clear(); continue; }
        cur += c;
    }
    fields.append(cur);
    return fields;
}
static const QString kNmHint = QStringLiteral(
    "Install NetworkManager (it is in the Vision package list) and make "
    "sure NetworkManager.service is running.");
static const QString kBtHint = QStringLiteral(
    "Install bluez-utils (it is in the Vision package list) and make "
    "sure bluetooth.service is running.");
static const QString kWpHint = QStringLiteral(
    "Install WirePlumber (it is in the Vision package list) with "
    "PipeWire running in your session.");

// --- Wi-Fi (nmcli) --------------------------------------------------------
void SettingsBackend::refreshWifi(bool rescan) {
    if (m_wifiBusy) return;
    m_wifiBusy = true; m_wifiError.clear(); emit wifiChanged();
    auto list = [this] {
        run(QStringLiteral("nmcli"), {QStringLiteral("-t"), QStringLiteral("-f"),
            QStringLiteral("WIFI"), QStringLiteral("radio")}, 8000, kNmHint,
            [this](const CmdResult& r) {
            if (!r.ok) {
                m_wifiBusy = false; m_wifiStateKnown = false;
                m_wifiError = r.error; m_wifiNetworks.clear();
                emit wifiChanged(); return;
            }
            m_wifiStateKnown = true;
            m_wifiEnabled = r.out.trimmed() == QStringLiteral("enabled");
            if (!m_wifiEnabled) {
                m_wifiBusy = false; m_wifiNetworks.clear();
                emit wifiChanged(); return;
            }
            listWifiNetworks();
        });
    };
    if (!rescan) { list(); return; }
    // Rescan errors (e.g. scanning throttled by NetworkManager) are
    // surfaced, but the cached list is still shown underneath.
    run(QStringLiteral("nmcli"), {QStringLiteral("device"), QStringLiteral("wifi"),
        QStringLiteral("rescan")}, 15000, kNmHint,
        [this, list](const CmdResult& r) {
        if (!r.ok) m_wifiError = r.error;
        list();
    });
}
void SettingsBackend::listWifiNetworks() {
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("IN-USE,SSID,SIGNAL,SECURITY"),
         QStringLiteral("device"), QStringLiteral("wifi"),
         QStringLiteral("list"), QStringLiteral("--rescan"), QStringLiteral("no")},
        10000, kNmHint, [this](const CmdResult& r) {
        m_wifiBusy = false;
        if (!r.ok) { m_wifiError = r.error; emit wifiChanged(); return; }
        QMap<QString, QVariantMap> best; // one row per SSID, strongest wins
        for (const QString& line : r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = splitTerse(line);
            if (f.size() < 4) continue;
            const bool inUse = f.at(0).trimmed() == QStringLiteral("*");
            const QString ssid = f.at(1);
            if (ssid.isEmpty()) continue; // hidden network: join via Join Other Network
            const int signal = f.at(2).toInt();
            const QString security = f.at(3).trimmed();
            QVariantMap m;
            m[QStringLiteral("ssid")] = ssid;
            m[QStringLiteral("signal")] = signal;
            m[QStringLiteral("security")] = security;
            m[QStringLiteral("secured")] = !security.isEmpty() &&
                                           security != QStringLiteral("--");
            m[QStringLiteral("inUse")] = inUse;
            const auto it = best.constFind(ssid);
            if (it == best.constEnd() || inUse ||
                (!it.value()[QStringLiteral("inUse")].toBool() &&
                 signal > it.value()[QStringLiteral("signal")].toInt()))
                best[ssid] = m;
        }
        QVariantList rows;
        for (const QVariantMap& m : best) rows.append(m);
        std::sort(rows.begin(), rows.end(), [](const QVariant& a, const QVariant& b) {
            const QVariantMap ma = a.toMap(), mb = b.toMap();
            if (ma[QStringLiteral("inUse")].toBool() != mb[QStringLiteral("inUse")].toBool())
                return ma[QStringLiteral("inUse")].toBool();
            return ma[QStringLiteral("signal")].toInt() >
                   mb[QStringLiteral("signal")].toInt();
        });
        m_wifiNetworks = rows;
        emit wifiChanged();
    });
}
void SettingsBackend::setWifiEnabled(bool on) {
    if (m_wifiBusy) return;
    m_wifiBusy = true; m_wifiError.clear(); emit wifiChanged();
    run(QStringLiteral("nmcli"), {QStringLiteral("radio"), QStringLiteral("wifi"),
        on ? QStringLiteral("on") : QStringLiteral("off")}, 10000, kNmHint,
        [this, on](const CmdResult& r) {
        m_wifiBusy = false;
        if (!r.ok) { m_wifiError = r.error; emit wifiChanged(); return; }
        refreshWifi(false); // toggle only moves once nmcli confirms
        if (on) // radios need a moment before networks appear
            QTimer::singleShot(2000, this, [this] { refreshWifi(false); });
    });
}
void SettingsBackend::connectWifi(const QString& ssid, const QString& password) {
    if (m_wifiBusy || ssid.isEmpty()) return;
    m_wifiBusy = true; m_wifiError.clear(); emit wifiChanged();
    QStringList args{QStringLiteral("device"), QStringLiteral("wifi"),
                     QStringLiteral("connect"), ssid};
    if (!password.isEmpty()) args << QStringLiteral("password") << password;
    run(QStringLiteral("nmcli"), args, 45000, kNmHint,
        [this](const CmdResult& r) {
        m_wifiBusy = false;
        if (!r.ok) m_wifiError = r.error;
        emit wifiChanged();
        refreshWifi(false);
    });
}
void SettingsBackend::disconnectWifi() {
    if (m_wifiBusy) return;
    m_wifiBusy = true; m_wifiError.clear(); emit wifiChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("DEVICE,TYPE,STATE"), QStringLiteral("device"),
         QStringLiteral("status")}, 8000, kNmHint,
        [this](const CmdResult& r) {
        QString device;
        if (r.ok) {
            for (const QString& line : r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList f = splitTerse(line);
                if (f.size() >= 3 && f.at(1) == QStringLiteral("wifi") &&
                    f.at(2) == QStringLiteral("connected")) { device = f.at(0); break; }
            }
        }
        if (device.isEmpty()) {
            m_wifiBusy = false;
            m_wifiError = r.ok ? tr("No connected Wi-Fi device to disconnect.")
                               : r.error;
            emit wifiChanged(); return;
        }
        run(QStringLiteral("nmcli"), {QStringLiteral("device"),
            QStringLiteral("disconnect"), device}, 15000, kNmHint,
            [this](const CmdResult& r2) {
            m_wifiBusy = false;
            if (!r2.ok) m_wifiError = r2.error;
            emit wifiChanged();
            refreshWifi(false);
        });
    });
}

// --- Bluetooth (bluetoothctl) ---------------------------------------------
// bluetoothctl often exits 0 on failure and prints "Failed to ...";
// treat that line as the error, verbatim.
static QString btFailure(bool ok, const QString& out, const QString& err,
                         const QString& error) {
    if (!ok) return error;
    for (const QString& line : (out + err).split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t.startsWith(QStringLiteral("Failed")) ||
            t.contains(QStringLiteral("No default controller")))
            return t;
    }
    return {};
}
void SettingsBackend::refreshBluetooth() {
    if (m_btBusy) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    run(QStringLiteral("bluetoothctl"), {QStringLiteral("show")}, 8000, kBtHint,
        [this](const CmdResult& r) {
        const QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (!fail.isEmpty()) {
            m_btBusy = false; m_btPowerKnown = false; m_btDevices.clear();
            m_btError = fail; emit bluetoothChanged(); return;
        }
        m_btPowerKnown = true;
        m_btPowered = r.out.contains(QStringLiteral("Powered: yes"));
        m_btDiscoverable = r.out.contains(QStringLiteral("Discoverable: yes"));
        for (const QString& line : r.out.split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (t.startsWith(QStringLiteral("Name:")))
                m_btController = t.mid(5).trimmed();
        }
        // Three listings merged by address: all / paired / connected.
        auto sets = std::make_shared<QMap<QString, QSet<QString>>>();
        auto names = std::make_shared<QMap<QString, QString>>();
        auto step = std::make_shared<std::function<void(int)>>();
        *step = [this, sets, names, step](int i) {
            static const QStringList kinds = {QStringLiteral(""),
                QStringLiteral("Paired"), QStringLiteral("Connected")};
            if (i >= kinds.size()) {
                QVariantList rows;
                for (auto it = names->constBegin(); it != names->constEnd(); ++it) {
                    QVariantMap m;
                    m[QStringLiteral("address")] = it.key();
                    m[QStringLiteral("name")] = it.value();
                    m[QStringLiteral("paired")] =
                        sets->value(QStringLiteral("Paired")).contains(it.key());
                    m[QStringLiteral("connected")] =
                        sets->value(QStringLiteral("Connected")).contains(it.key());
                    rows.append(m);
                }
                std::sort(rows.begin(), rows.end(),
                          [](const QVariant& a, const QVariant& b) {
                    const QVariantMap ma = a.toMap(), mb = b.toMap();
                    if (ma[QStringLiteral("connected")].toBool() !=
                        mb[QStringLiteral("connected")].toBool())
                        return ma[QStringLiteral("connected")].toBool();
                    if (ma[QStringLiteral("paired")].toBool() !=
                        mb[QStringLiteral("paired")].toBool())
                        return ma[QStringLiteral("paired")].toBool();
                    return ma[QStringLiteral("name")].toString().toLower() <
                           mb[QStringLiteral("name")].toString().toLower();
                });
                m_btBusy = false; m_btDevices = rows;
                emit bluetoothChanged();
                return;
            }
            QStringList args{QStringLiteral("devices")};
            if (!kinds.at(i).isEmpty()) args << kinds.at(i);
            run(QStringLiteral("bluetoothctl"), args, 8000, kBtHint,
                [this, sets, names, step, i, kinds](const CmdResult& r2) {
                const QString fail2 = btFailure(r2.ok, r2.out, r2.err, r2.error);
                if (!fail2.isEmpty()) m_btError = fail2;
                static const QRegularExpression re(
                    QStringLiteral("^Device\\s+([0-9A-Fa-f:]{17})\\s*(.*)$"));
                for (const QString& line : r2.out.split(QLatin1Char('\n'))) {
                    const auto match = re.match(line.trimmed());
                    if (!match.hasMatch()) continue;
                    const QString addr = match.captured(1).toUpper();
                    QString name = match.captured(2).trimmed();
                    if (name.isEmpty()) name = addr;
                    if (!kinds.at(i).isEmpty()) (*sets)[kinds.at(i)].insert(addr);
                    if (!names->contains(addr) ||
                        names->value(addr) == addr)
                        (*names)[addr] = name;
                }
                (*step)(i + 1);
            });
        };
        (*step)(0);
    });
}
void SettingsBackend::setBluetoothPowered(bool on) {
    if (m_btBusy) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    run(QStringLiteral("bluetoothctl"), {QStringLiteral("power"),
        on ? QStringLiteral("on") : QStringLiteral("off")}, 10000, kBtHint,
        [this](const CmdResult& r) {
        m_btBusy = false;
        const QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (!fail.isEmpty()) m_btError = fail;
        emit bluetoothChanged();
        refreshBluetooth();
    });
}
void SettingsBackend::setBluetoothDiscoverable(bool on) {
    if (m_btBusy) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    run(QStringLiteral("bluetoothctl"), {QStringLiteral("discoverable"),
        on ? QStringLiteral("on") : QStringLiteral("off")}, 10000, kBtHint,
        [this](const CmdResult& r) {
        m_btBusy = false;
        const QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (!fail.isEmpty()) m_btError = fail;
        emit bluetoothChanged();
        refreshBluetooth(); // toggle settles on re-read state
    });
}
void SettingsBackend::scanBluetooth() {
    if (m_btBusy) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    run(QStringLiteral("bluetoothctl"),
        {QStringLiteral("--timeout"), QStringLiteral("10"),
         QStringLiteral("scan"), QStringLiteral("on")}, 16000, kBtHint,
        [this](const CmdResult& r) {
        m_btBusy = false;
        const QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (!fail.isEmpty()) m_btError = fail;
        emit bluetoothChanged();
        refreshBluetooth();
    });
}
void SettingsBackend::bluetoothDeviceAction(const QString& verb,
                                            const QString& address) {
    static const QStringList allowed = {QStringLiteral("connect"),
        QStringLiteral("disconnect"), QStringLiteral("pair"),
        QStringLiteral("remove")};
    if (m_btBusy || !allowed.contains(verb) || address.isEmpty()) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    // Pairing may wait on the other device confirming; give it longer.
    // There is no pairing agent UI yet, so a confirmation-code pairing
    // will time out here and say so exactly (see README gap).
    run(QStringLiteral("bluetoothctl"), {verb, address},
        verb == QStringLiteral("pair") ? 30000 : 20000, kBtHint,
        [this](const CmdResult& r) {
        m_btBusy = false;
        const QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (!fail.isEmpty()) m_btError = fail;
        emit bluetoothChanged();
        refreshBluetooth();
    });
}

// --- Sound (wpctl) ----------------------------------------------------------
static bool parseVolume(const QString& out, double& volume, bool& muted) {
    static const QRegularExpression re(QStringLiteral("Volume:\\s*([0-9]*\\.?[0-9]+)"));
    const auto m = re.match(out);
    if (!m.hasMatch()) return false;
    volume = m.captured(1).toDouble();
    muted = out.contains(QStringLiteral("MUTED"));
    return true;
}
void SettingsBackend::refreshSound() { refreshVolumes(true); }
void SettingsBackend::refreshVolumes(bool fullStatus) {
    if (m_soundBusy) return;
    m_soundBusy = true; m_soundError.clear(); emit soundChanged();
    run(QStringLiteral("wpctl"), {QStringLiteral("get-volume"),
        QStringLiteral("@DEFAULT_AUDIO_SINK@")}, 8000, kWpHint,
        [this, fullStatus](const CmdResult& r) {
        if (!r.ok || !parseVolume(r.out, m_outputVolume, m_outputMuted)) {
            m_soundBusy = false;
            m_soundError = r.ok ? tr("wpctl gave no output volume: %1")
                                      .arg(r.out.trimmed())
                                : r.error;
            emit soundChanged(); return;
        }
        run(QStringLiteral("wpctl"), {QStringLiteral("get-volume"),
            QStringLiteral("@DEFAULT_AUDIO_SOURCE@")}, 8000, kWpHint,
            [this, fullStatus](const CmdResult& r2) {
            // A machine with no microphone is not an error worth a
            // banner: input stays unknown (-1) and the pane says so.
            if (!r2.ok || !parseVolume(r2.out, m_inputVolume, m_inputMuted)) {
                m_inputVolume = -1; m_inputMuted = false;
            }
            if (!fullStatus) {
                m_soundBusy = false; emit soundChanged();
                if (m_pendingOutputVolume >= 0) {
                    const double v = m_pendingOutputVolume;
                    m_pendingOutputVolume = -1; applyVolume(true, v);
                } else if (m_pendingInputVolume >= 0) {
                    const double v = m_pendingInputVolume;
                    m_pendingInputVolume = -1; applyVolume(false, v);
                }
                return;
            }
            run(QStringLiteral("wpctl"), {QStringLiteral("status")}, 8000, kWpHint,
                [this](const CmdResult& r3) {
                m_soundBusy = false;
                if (!r3.ok) { m_soundError = r3.error; emit soundChanged(); return; }
                QVariantList sinks, sources;
                int section = 0; // 1 sinks, 2 sources
                static const QRegularExpression entry(
                    QStringLiteral("^(\\*)?\\s*(\\d+)\\.\\s+(.*?)(?:\\s*\\[vol:.*)?$"));
                for (const QString& raw : r3.out.split(QLatin1Char('\n'))) {
                    const QString line = raw.trimmed()
                        .remove(QRegularExpression(QStringLiteral("^[│├└─\\s]+")));
                    if (line.startsWith(QStringLiteral("Sinks:"))) { section = 1; continue; }
                    if (line.startsWith(QStringLiteral("Sources:"))) { section = 2; continue; }
                    if (line.startsWith(QStringLiteral("Filters:")) ||
                        line.startsWith(QStringLiteral("Streams:")) ||
                        line.startsWith(QStringLiteral("Devices:")) ||
                        line == QStringLiteral("Video") ||
                        line == QStringLiteral("Settings")) { section = 0; continue; }
                    if (section == 0) continue;
                    const auto m = entry.match(line);
                    if (!m.hasMatch()) continue;
                    QVariantMap dev;
                    dev[QStringLiteral("id")] = m.captured(2).toInt();
                    dev[QStringLiteral("name")] = m.captured(3).trimmed();
                    dev[QStringLiteral("isDefault")] = !m.captured(1).isEmpty();
                    (section == 1 ? sinks : sources).append(dev);
                }
                m_sinks = sinks; m_sources = sources;
                emit soundChanged();
                // Drain a slider drag that landed during the refresh.
                if (m_pendingOutputVolume >= 0) {
                    const double v = m_pendingOutputVolume;
                    m_pendingOutputVolume = -1; applyVolume(true, v);
                } else if (m_pendingInputVolume >= 0) {
                    const double v = m_pendingInputVolume;
                    m_pendingInputVolume = -1; applyVolume(false, v);
                }
            });
        });
    });
}
void SettingsBackend::applyVolume(bool output, double v) {
    v = qBound(0.0, v, 1.0);
    if (m_soundBusy) { // coalesce slider drags: only the last value lands
        (output ? m_pendingOutputVolume : m_pendingInputVolume) = v;
        return;
    }
    m_soundBusy = true; m_soundError.clear(); emit soundChanged();
    run(QStringLiteral("wpctl"), {QStringLiteral("set-volume"),
        output ? QStringLiteral("@DEFAULT_AUDIO_SINK@")
               : QStringLiteral("@DEFAULT_AUDIO_SOURCE@"),
        QString::number(v, 'f', 2)}, 8000, kWpHint,
        [this](const CmdResult& r) {
        m_soundBusy = false;
        if (!r.ok) { m_soundError = r.error; emit soundChanged(); return; }
        refreshVolumes(false); // slider settles on the confirmed value
    });
}
void SettingsBackend::setOutputVolume(double v) { applyVolume(true, v); }
void SettingsBackend::setInputVolume(double v) { applyVolume(false, v); }
void SettingsBackend::setOutputMuted(bool muted) {
    if (m_soundBusy) return;
    m_soundBusy = true; m_soundError.clear(); emit soundChanged();
    run(QStringLiteral("wpctl"), {QStringLiteral("set-mute"),
        QStringLiteral("@DEFAULT_AUDIO_SINK@"),
        muted ? QStringLiteral("1") : QStringLiteral("0")}, 8000, kWpHint,
        [this](const CmdResult& r) {
        m_soundBusy = false;
        if (!r.ok) { m_soundError = r.error; emit soundChanged(); return; }
        refreshVolumes(false);
    });
}
void SettingsBackend::setInputMuted(bool muted) {
    if (m_soundBusy) return;
    m_soundBusy = true; m_soundError.clear(); emit soundChanged();
    run(QStringLiteral("wpctl"), {QStringLiteral("set-mute"),
        QStringLiteral("@DEFAULT_AUDIO_SOURCE@"),
        muted ? QStringLiteral("1") : QStringLiteral("0")}, 8000, kWpHint,
        [this](const CmdResult& r) {
        m_soundBusy = false;
        if (!r.ok) { m_soundError = r.error; emit soundChanged(); return; }
        refreshVolumes(false);
    });
}
void SettingsBackend::setDefaultSoundDevice(int id) {
    if (m_soundBusy || id <= 0) return;
    m_soundBusy = true; m_soundError.clear(); emit soundChanged();
    run(QStringLiteral("wpctl"), {QStringLiteral("set-default"),
        QString::number(id)}, 8000, kWpHint,
        [this](const CmdResult& r) {
        m_soundBusy = false;
        if (!r.ok) { m_soundError = r.error; emit soundChanged(); return; }
        refreshVolumes(true);
    });
}

// --- Display (backlight sysfs + QScreen) ------------------------------------
static int readIntFile(const QString& path, bool& ok) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { ok = false; return 0; }
    const int v = QString::fromUtf8(f.readAll()).trimmed().toInt(&ok);
    return v;
}
void SettingsBackend::refreshDisplay() {
    QVariantList lights;
    const QDir base(QStringLiteral("/sys/class/backlight"));
    const QStringList names = base.entryList(QDir::Dirs | QDir::NoDotAndDotDot,
                                             QDir::Name);
    for (const QString& name : names) {
        bool okCur = false, okMax = false;
        const QString dir = base.filePath(name);
        const int cur = readIntFile(dir + QStringLiteral("/brightness"), okCur);
        const int max = readIntFile(dir + QStringLiteral("/max_brightness"), okMax);
        if (!okCur || !okMax || max <= 0) continue;
        QVariantMap m;
        m[QStringLiteral("name")] = name;
        m[QStringLiteral("percent")] = qRound(100.0 * cur / max);
        m[QStringLiteral("writable")] =
            QFileInfo(dir + QStringLiteral("/brightness")).isWritable();
        lights.append(m);
    }
    m_backlights = lights;
    QVariantList scr;
    for (QScreen* s : QGuiApplication::screens()) {
        QVariantMap m;
        m[QStringLiteral("name")] = s->name();
        m[QStringLiteral("width")] = s->geometry().width();
        m[QStringLiteral("height")] = s->geometry().height();
        m[QStringLiteral("refreshHz")] = qRound(s->refreshRate());
        m[QStringLiteral("primary")] = (s == QGuiApplication::primaryScreen());
        m[QStringLiteral("scale")] = s->devicePixelRatio();
        scr.append(m);
    }
    m_screens = scr;
    emit displayChanged();
}
void SettingsBackend::setBrightness(const QString& name, int percent) {
    // Floor of 1%: a 0% write can black out the only screen.
    percent = qBound(1, percent, 100);
    if (name.isEmpty() || name.contains(QLatin1Char('/'))
            || name.contains(QStringLiteral(".."))) {
        m_displayError = tr("Invalid backlight name: %1").arg(name);
        emit displayChanged(); return;
    }
    const QString dir = QStringLiteral("/sys/class/backlight/") + name;
    bool okMax = false;
    const int max = readIntFile(dir + QStringLiteral("/max_brightness"), okMax);
    if (!okMax || max <= 0) {
        m_displayError = tr("Backlight %1 vanished or reports no maximum.").arg(name);
        emit displayChanged(); return;
    }
    m_displayError.clear();
    const QString brightnessPath = dir + QStringLiteral("/brightness");
    if (QFileInfo(brightnessPath).isWritable()) {
        QFile f(brightnessPath);
        const int raw = qMax(1, qRound(percent / 100.0 * max));
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text) ||
            f.write(QByteArray::number(raw)) < 0) {
            m_displayError = tr("Writing %1 failed: %2")
                                 .arg(brightnessPath, f.errorString());
            emit displayChanged(); return;
        }
        f.close();
        refreshDisplay(); // slider settles on the value read back
        return;
    }
    if (!QStandardPaths::findExecutable(QStringLiteral("brightnessctl")).isEmpty()) {
        if (m_displayBusy) return;
        m_displayBusy = true; emit displayChanged();
        run(QStringLiteral("brightnessctl"),
            {QStringLiteral("-d"), name, QStringLiteral("set"),
             QString::number(percent) + QStringLiteral("%")}, 8000,
            QStringLiteral("Install brightnessctl."), [this](const CmdResult& r) {
            m_displayBusy = false;
            if (!r.ok) m_displayError = r.error;
            emit displayChanged();
            refreshDisplay();
        });
        return;
    }
    // Neither route exists: attempt the write anyway so the pane shows
    // the exact OS error, plus what would fix it. No fake success.
    QFile f(brightnessPath);
    QString osError;
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) osError = f.errorString();
    else { f.write(QByteArray::number(qMax(1, qRound(percent / 100.0 * max))));
           osError = f.errorString(); f.close(); refreshDisplay(); return; }
    m_displayError = tr("Cannot set brightness: %1 (%2). brightnessctl is "
                        "not installed and the backlight is not writable by "
                        "your user — this needs brightnessctl in the ISO or "
                        "a logind SetBrightness backend.")
                         .arg(osError, brightnessPath);
    emit displayChanged();
}

// --- General ----------------------------------------------------------------
QString SettingsBackend::hostName() const { return QSysInfo::machineHostName(); }
QString SettingsBackend::osName() const { return QSysInfo::prettyProductName(); }
QString SettingsBackend::kernel() const {
    return QSysInfo::kernelType() + QLatin1Char(' ') + QSysInfo::kernelVersion();
}
QString SettingsBackend::cpuArch() const { return QSysInfo::currentCpuArchitecture(); }
QString SettingsBackend::qtVersion() const { return QString::fromLatin1(qVersion()); }
QString SettingsBackend::userName() const {
    QString u = qEnvironmentVariable("USER");
    if (u.isEmpty()) u = qEnvironmentVariable("LOGNAME");
    if (u.isEmpty()) {
        if (const passwd* pw = getpwuid(getuid()))
            u = QString::fromUtf8(pw->pw_name);
    }
    return u.isEmpty() ? tr("(unknown)") : u;
}
QString SettingsBackend::homePath() const { return QDir::homePath(); }

QString SettingsBackend::uptime() const {
    QFile f(QStringLiteral("/proc/uptime"));
    if (!f.open(QIODevice::ReadOnly)) return tr("Unknown");
    const qint64 secs = qint64(QString::fromUtf8(f.readAll())
                                   .split(QLatin1Char(' ')).first().toDouble());
    if (secs <= 0) return tr("Unknown");
    const qint64 d = secs / 86400, h = (secs % 86400) / 3600, m = (secs % 3600) / 60;
    if (d > 0) return tr("%1d %2h %3m").arg(d).arg(h).arg(m);
    if (h > 0) return tr("%1h %2m").arg(h).arg(m);
    return tr("%1m").arg(m);
}
QString SettingsBackend::memory() const {
    QFile f(QStringLiteral("/proc/meminfo"));
    if (!f.open(QIODevice::ReadOnly)) return tr("Unknown");
    qint64 totalKb = 0, availKb = 0;
    for (const QString& line : QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        if (line.startsWith(QStringLiteral("MemTotal:")))
            totalKb = line.split(QRegularExpression(QStringLiteral("\\s+")),
                                 Qt::SkipEmptyParts).value(1).toLongLong();
        if (line.startsWith(QStringLiteral("MemAvailable:")))
            availKb = line.split(QRegularExpression(QStringLiteral("\\s+")),
                                 Qt::SkipEmptyParts).value(1).toLongLong();
    }
    if (totalKb <= 0) return tr("Unknown");
    auto gb = [](qint64 kb) { return QString::number(kb / 1048576.0, 'f', 1); };
    return availKb > 0 ? tr("%1 GB of %2 GB available").arg(gb(availKb), gb(totalKb))
                       : tr("%1 GB").arg(gb(totalKb));
}

static QString readTextFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}
QString SettingsBackend::processor() const {
    for (const QString& line : readTextFile(QStringLiteral("/proc/cpuinfo"))
                                    .split(QLatin1Char('\n')))
        if (line.startsWith(QStringLiteral("model name")))
            return line.section(QLatin1Char(':'), 1).trimmed().simplified();
    return tr("Unknown");
}
QString SettingsBackend::graphics() const {
    static const QMap<QString, QString> vendors = {
        {QStringLiteral("0x10de"), QStringLiteral("NVIDIA")},
        {QStringLiteral("0x8086"), QStringLiteral("Intel")},
        {QStringLiteral("0x1002"), QStringLiteral("AMD")},
        {QStringLiteral("0x1af4"), QStringLiteral("Virtio (virtual GPU)")},
        {QStringLiteral("0x1234"), QStringLiteral("QEMU/Bochs (virtual GPU)")},
    };
    QStringList out;
    QDir drm(QStringLiteral("/sys/class/drm"));
    for (const QString& card : drm.entryList({QStringLiteral("card[0-9]")},
                                             QDir::Dirs | QDir::NoDotAndDotDot)) {
        QString base = drm.filePath(card) + QStringLiteral("/device/");
        QString vendor = readTextFile(base + QStringLiteral("vendor")).toLower();
        QString device = readTextFile(base + QStringLiteral("device")).toLower();
        if (vendor.isEmpty()) continue;
        QString name = vendors.value(vendor);
        QString ids = QStringLiteral("PCI ") + vendor + QLatin1Char(':') + device;
        out << (name.isEmpty() ? ids : name + QStringLiteral(" (") + ids
                                            + QLatin1Char(')'));
    }
    return out.isEmpty() ? tr("No GPU found in /sys/class/drm")
                         : out.join(QStringLiteral(", "));
}
QString SettingsBackend::displaySummary() const {
    QStringList out;
    for (QScreen* s : QGuiApplication::screens()) {
        QSize px = s->size() * s->devicePixelRatio();
        QString v = QStringLiteral("%1 × %2").arg(px.width()).arg(px.height());
        if (s->refreshRate() > 0)
            v += QStringLiteral(" · %1 Hz")
                     .arg(QString::number(s->refreshRate(), 'f', 0));
        out << v;
    }
    return out.isEmpty() ? tr("No display detected")
                         : out.join(QStringLiteral(", "));
}
QString SettingsBackend::storageSummary() const {
    QStorageInfo root(QStringLiteral("/"));
    if (!root.isValid() || root.bytesTotal() <= 0) return tr("Unknown");
    auto gb = [](qint64 b) { return QString::number(b / 1e9, 'f', 1); };
    return tr("%1 GB available of %2 GB")
        .arg(gb(root.bytesAvailable()), gb(root.bytesTotal()));
}
QString SettingsBackend::dateTime() const {
    return QDateTime::currentDateTime().toString(
        QStringLiteral("ddd d MMM yyyy · hh:mm"));
}
QString SettingsBackend::timeZone() const {
    return QString::fromUtf8(QTimeZone::systemTimeZoneId());
}
QString SettingsBackend::language() const {
    QString lang = qEnvironmentVariable("LANG");
    return lang.isEmpty() ? QLocale::system().name() : lang;
}
QVariantList SettingsBackend::networkInterfaces() const {
    QVariantList out;
    QDir net(QStringLiteral("/sys/class/net"));
    for (const QString& e : net.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QString base = net.filePath(e) + QLatin1Char('/');
        bool wireless = QDir(base + QStringLiteral("wireless")).exists();
        QVariantMap m;
        m[QStringLiteral("name")] = e;
        m[QStringLiteral("kind")] = e == QStringLiteral("lo")
            ? tr("Loopback") : wireless ? tr("Wi-Fi") : tr("Ethernet");
        m[QStringLiteral("state")] =
            readTextFile(base + QStringLiteral("operstate"));
        out << m;
    }
    return out;
}
QString SettingsBackend::firewallStatus() const {
    if (!QStandardPaths::findExecutable(QStringLiteral("ufw")).isEmpty())
        return tr("ufw is installed");
    if (!QStandardPaths::findExecutable(QStringLiteral("firewall-cmd")).isEmpty())
        return tr("firewalld is installed");
    if (!QStandardPaths::findExecutable(QStringLiteral("nft")).isEmpty())
        return tr("nftables is installed");
    return tr("No firewall tool found (ufw / firewalld / nftables)");
}
QString SettingsBackend::energyStatus() const {
    QDir ps(QStringLiteral("/sys/class/power_supply"));
    for (const QString& e : ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QString base = ps.filePath(e) + QLatin1Char('/');
        if (readTextFile(base + QStringLiteral("type"))
                != QStringLiteral("Battery"))
            continue;
        QString cap = readTextFile(base + QStringLiteral("capacity"));
        QString status = readTextFile(base + QStringLiteral("status"));
        if (!cap.isEmpty())
            return cap + QStringLiteral("%")
                + (status.isEmpty() ? QString()
                                    : QStringLiteral(" (") + status
                                          + QLatin1Char(')'));
    }
    return tr("No battery detected (desktop or virtual machine)");
}
QString SettingsBackend::cpuGovernor() const {
    QString g = readTextFile(QStringLiteral(
        "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"));
    return g.isEmpty() ? tr("Unknown") : g;
}

static qint64 dirSizeCapped(const QString& path, int cap = 30000) {
    qint64 total = 0; int seen = 0;
    QDirIterator it(path, QDir::Files | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext() && seen < cap) {
        it.next(); total += it.fileInfo().size(); ++seen;
    }
    return total;
}
static QString fmtGB(qint64 b) {
    return b >= qint64(1e9) ? QString::number(b / 1e9, 'f', 1) + QStringLiteral(" GB")
                            : QString::number(b / 1e6, 'f', 0) + QStringLiteral(" MB");
}
double SettingsBackend::storageUsedFraction() const {
    QStorageInfo root(QStringLiteral("/"));
    if (!root.isValid() || root.bytesTotal() <= 0) return -1;
    return double(root.bytesTotal() - root.bytesAvailable())
           / double(root.bytesTotal());
}
QVariantList SettingsBackend::storageCategories() const {
    const QString home = QDir::homePath();
    const QList<QPair<QString, QString>> cats = {
        {tr("Applications"), QStringLiteral("/usr/share/applications")},
        {tr("Documents"), home + QStringLiteral("/Documents")},
        {tr("Pictures"), home + QStringLiteral("/Pictures")},
        {tr("Music"), home + QStringLiteral("/Music")},
        {tr("Downloads"), home + QStringLiteral("/Downloads")},
        {tr("Trash"), home + QStringLiteral("/.local/share/Trash")},
    };
    QVariantList out;
    for (const auto& c : cats) {
        QVariantMap m;
        m[QStringLiteral("name")] = c.first;
        m[QStringLiteral("size")] = QDir(c.second).exists()
            ? fmtGB(dirSizeCapped(c.second)) : tr("Not present");
        out << m;
    }
    return out;
}
QString SettingsBackend::trashSize() const {
    QString p = QDir::homePath() + QStringLiteral("/.local/share/Trash");
    return QDir(p).exists() ? fmtGB(dirSizeCapped(p)) : tr("Empty");
}
QString SettingsBackend::defaultBrowser() const {
    if (!m_defaultBrowserName.isEmpty()) return m_defaultBrowserName;
    // Before the first xdg read lands: the mimeapps.list value, as
    // before. refreshDefaultApps() replaces this with the xdg truth.
    QString cfg = readTextFile(QDir::homePath()
                               + QStringLiteral("/.config/mimeapps.list"));
    for (const QString& line : cfg.split(QLatin1Char('\n')))
        if (line.startsWith(QStringLiteral("x-scheme-handler/http=")))
            return line.section(QLatin1Char('='), 1).trimmed()
                       .section(QLatin1Char(';'), 0, 0);
    return tr("Not set");
}

// ---- System Update (Arch) ----
// Check is read-only: checkupdates (pacman-contrib) syncs into a temp
// DB; fallback pacman -Qu reads the existing sync DB (may be stale —
// said out loud). Never `pacman -Sy` alone (partial-upgrade risk).
// Apply is snapshot-first: snapper snapshot, then pkexec pacman -Syu.
// No snapshot tool = no apply, explained — never fake, never silent.
QString SettingsBackend::snapshotStatus() const {
    if (!QStandardPaths::findExecutable(QStringLiteral("snapper")).isEmpty())
        return tr("Snapper found — a snapshot is taken before updating");
    if (!QStandardPaths::findExecutable(QStringLiteral("timeshift")).isEmpty())
        return tr("Timeshift found — snapshot support is not wired yet, updates will not apply");
    return tr("No snapshot tool (snapper) found — updates can be checked but not applied");
}
static bool isCorePackage(const QString& n) {
    static const QStringList core = {
        QStringLiteral("linux"), QStringLiteral("linux-lts"),
        QStringLiteral("linux-zen"), QStringLiteral("linux-hardened"),
        QStringLiteral("linux-firmware"), QStringLiteral("systemd"),
        QStringLiteral("glibc"), QStringLiteral("pacman"),
        QStringLiteral("mesa"), QStringLiteral("nvidia-open"),
        QStringLiteral("nvidia"), QStringLiteral("kwin"),
        QStringLiteral("qt6-base"), QStringLiteral("pipewire"),
        QStringLiteral("networkmanager"), QStringLiteral("bluez")};
    return core.contains(n) || n.startsWith(QStringLiteral("linux-"));
}
void SettingsBackend::checkSystemUpdates() {
    if (m_sysBusy) return;
    const QString cu = QStandardPaths::findExecutable(QStringLiteral("checkupdates"));
    const QString pac = QStandardPaths::findExecutable(QStringLiteral("pacman"));
    if (cu.isEmpty() && pac.isEmpty()) {
        m_sysChecked = true; m_sysUpdates.clear();
        m_sysStatus = tr("pacman is not installed here — system updates cannot be checked, nothing invented.");
        emit systemUpdateChanged(); return;
    }
    m_sysBusy = true;
    m_sysStatus = cu.isEmpty()
        ? tr("Checking with pacman -Qu (existing sync database, may be stale)…")
        : tr("Checking Arch repositories (read-only)…");
    emit systemUpdateChanged();
    run(cu.isEmpty() ? QStringLiteral("pacman") : QStringLiteral("checkupdates"),
        cu.isEmpty() ? QStringList{QStringLiteral("-Qu")} : QStringList{},
        120000, tr("pacman"),
        [this, cu](const CmdResult& r) {
            m_sysBusy = false; m_sysChecked = true;
            // checkupdates exits 2 = no updates; run() marks !ok.
            const bool none = !r.ok && !cu.isEmpty()
                && r.error.contains(QStringLiteral("exit 2"));
            if (!r.ok && !none) {
                m_sysUpdates.clear();
                m_sysStatus = tr("Update check failed: %1").arg(r.error);
                emit systemUpdateChanged(); return;
            }
            m_sysUpdates.clear();
            static const QRegularExpression re(
                QStringLiteral("^(\\S+)\\s+(\\S+)\\s+->\\s+(\\S+)"));
            int coreCount = 0;
            if (!none) {
                for (const QString& line : r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                    const auto m = re.match(line.trimmed());
                    if (!m.hasMatch()) continue;
                    const bool core = isCorePackage(m.captured(1));
                    if (core) ++coreCount;
                    m_sysUpdates.append(QVariantMap{
                        {QStringLiteral("name"), m.captured(1)},
                        {QStringLiteral("from"), m.captured(2)},
                        {QStringLiteral("to"), m.captured(3)},
                        {QStringLiteral("core"), core}});
                }
            }
            m_sysStatus = m_sysUpdates.isEmpty()
                ? tr("Vision is up to date — no Arch updates available.")
                : tr("%1 Arch update(s) available (%2 kernel/core). App updates also appear in the Store.")
                      .arg(m_sysUpdates.size()).arg(coreCount);
            emit systemUpdateChanged();
        });
}
void SettingsBackend::applySystemUpdates() {
    if (m_sysBusy) return;
    if (!m_sysChecked || m_sysUpdates.isEmpty()) {
        m_sysStatus = tr("Check for updates first — nothing to apply yet.");
        emit systemUpdateChanged(); return;
    }
    const QString pk = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    const QString snapper = QStandardPaths::findExecutable(QStringLiteral("snapper"));
    if (pk.isEmpty()) {
        m_sysStatus = tr("pkexec is not installed — admin authorisation unavailable, update not applied.");
        emit systemUpdateChanged(); return;
    }
    if (QStandardPaths::findExecutable(QStringLiteral("pacman")).isEmpty()) {
        m_sysStatus = tr("pacman is not installed — update not applied.");
        emit systemUpdateChanged(); return;
    }
    if (snapper.isEmpty()) {
        m_sysStatus = tr("Snapshot-first: no snapper found, so the update was not applied. Install snapper on Btrfs, then retry.");
        emit systemUpdateChanged(); return;
    }
    m_sysBusy = true;
    m_sysStatus = tr("Taking a pre-update snapshot…");
    emit systemUpdateChanged();
    run(QStringLiteral("pkexec"),
        {snapper, QStringLiteral("-c"), QStringLiteral("root"),
         QStringLiteral("create"), QStringLiteral("--description"),
         QStringLiteral("Vision pre-update")},
        300000, tr("pkexec"),
        [this](const CmdResult& r) {
            if (!r.ok) {
                m_sysBusy = false;
                m_sysStatus = tr("Snapshot failed, update not applied: %1").arg(r.error);
                emit systemUpdateChanged(); return;
            }
            m_sysStatus = tr("Snapshot taken. Updating the system (pacman -Syu)…");
            emit systemUpdateChanged();
            run(QStringLiteral("pkexec"),
                {QStandardPaths::findExecutable(QStringLiteral("pacman")),
                 QStringLiteral("-Syu"), QStringLiteral("--noconfirm")},
                3600000, tr("pkexec"),
                [this](const CmdResult& r2) {
                    m_sysBusy = false;
                    if (!r2.ok) {
                        m_sysStatus = tr("System update failed (snapshot kept for rollback): %1")
                                          .arg(r2.error);
                        emit systemUpdateChanged(); return;
                    }
                    m_sysUpdates.clear(); m_sysChecked = false;
                    m_sysStatus = tr("System updated. Restart to use the new kernel/core packages.");
                    emit systemUpdateChanged();
                });
        });
}

// --- Known Wi-Fi networks (nmcli connection profiles) ---------------------
// Saved 802-11-wireless profiles: list, forget (connection delete),
// per-profile auto-join (connection.autoconnect). Every change is
// confirmed by re-reading nmcli; failures surface nmcli's exact stderr.
static bool validUuid(const QString& uuid) {
    static const QRegularExpression re(QStringLiteral(
        "^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-"
        "[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$"));
    return re.match(uuid).hasMatch();
}
void SettingsBackend::refreshKnownWifi() {
    if (m_knownWifiBusy) return;
    m_knownWifiBusy = true; m_knownWifiError.clear();
    emit knownWifiChanged();
    listKnownWifi();
}
void SettingsBackend::listKnownWifi(std::function<void()> done) {
    // Caller owns m_knownWifiBusy (true on entry); cleared here.
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("NAME,UUID,TYPE,AUTOCONNECT,ACTIVE,DEVICE"),
         QStringLiteral("connection"), QStringLiteral("show")},
        10000, kNmHint, [this, done](const CmdResult& r) {
        if (!r.ok) {
            m_knownWifiBusy = false; m_knownWifiError = r.error;
            m_knownWifi.clear(); emit knownWifiChanged();
            if (done) done();
            return;
        }
        auto rows = std::make_shared<QVariantList>();
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = splitTerse(line);
            if (f.size() < 6 || f.at(2) != QStringLiteral("802-11-wireless"))
                continue;
            QVariantMap m;
            m[QStringLiteral("name")] = f.at(0);
            m[QStringLiteral("uuid")] = f.at(1);
            m[QStringLiteral("ssid")] = QString();
            m[QStringLiteral("autoconnect")] =
                f.at(3).trimmed() == QStringLiteral("yes");
            m[QStringLiteral("active")] =
                f.at(4).trimmed() == QStringLiteral("yes");
            m[QStringLiteral("device")] = f.at(5).trimmed();
            rows->append(m);
        }
        // Profile name is not always the SSID; read the real SSID per
        // profile. A failed SSID read leaves the profile name shown —
        // the list itself already proved nmcli works.
        auto step = std::make_shared<std::function<void(int)>>();
        *step = [this, rows, step, done](int i) {
            if (i >= rows->size()) {
                std::sort(rows->begin(), rows->end(),
                          [](const QVariant& a, const QVariant& b) {
                    const QVariantMap ma = a.toMap(), mb = b.toMap();
                    if (ma[QStringLiteral("active")].toBool() !=
                        mb[QStringLiteral("active")].toBool())
                        return ma[QStringLiteral("active")].toBool();
                    return ma[QStringLiteral("name")].toString().toLower() <
                           mb[QStringLiteral("name")].toString().toLower();
                });
                m_knownWifi = *rows;
                m_knownWifiBusy = false;
                emit knownWifiChanged();
                if (done) done();
                return;
            }
            const QString uuid =
                rows->at(i).toMap()[QStringLiteral("uuid")].toString();
            run(QStringLiteral("nmcli"),
                {QStringLiteral("-g"),
                 QStringLiteral("802-11-wireless.ssid"),
                 QStringLiteral("connection"), QStringLiteral("show"),
                 QStringLiteral("uuid"), uuid},
                8000, kNmHint,
                [rows, step, i](const CmdResult& r2) {
                if (r2.ok) {
                    QString ssid = r2.out.split(QLatin1Char('\n')).first();
                    if (ssid.endsWith(QLatin1Char('\r'))) ssid.chop(1);
                    QVariantMap m = rows->at(i).toMap();
                    m[QStringLiteral("ssid")] = ssid;
                    (*rows)[i] = m;
                }
                (*step)(i + 1);
            });
        };
        (*step)(0);
    });
}
void SettingsBackend::forgetKnownWifi(const QString& uuid) {
    if (m_knownWifiBusy) return;
    if (!validUuid(uuid)) {
        m_knownWifiError = tr("Not a saved-network id: %1").arg(uuid);
        emit knownWifiChanged(); return;
    }
    m_knownWifiBusy = true; m_knownWifiError.clear();
    emit knownWifiChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("delete"),
         QStringLiteral("uuid"), uuid},
        15000, kNmHint, [this, uuid](const CmdResult& r) {
        const QString deleteError = r.ok ? QString() : r.error;
        // Re-read either way: the list must show what nmcli now holds.
        listKnownWifi([this, uuid, deleteError] {
            if (!deleteError.isEmpty()) {
                m_knownWifiError = deleteError;
            } else {
                for (const QVariant& v : m_knownWifi)
                    if (v.toMap()[QStringLiteral("uuid")].toString() == uuid)
                        m_knownWifiError = tr(
                            "NetworkManager reported the profile deleted, "
                            "but it is still listed (%1).").arg(uuid);
                refreshWifi(false); // forgetting the active net drops it
            }
            emit knownWifiChanged();
        });
    });
}
void SettingsBackend::setKnownWifiAutoJoin(const QString& uuid, bool on) {
    if (m_knownWifiBusy) return;
    if (!validUuid(uuid)) {
        m_knownWifiError = tr("Not a saved-network id: %1").arg(uuid);
        emit knownWifiChanged(); return;
    }
    m_knownWifiBusy = true; m_knownWifiError.clear();
    emit knownWifiChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("modify"),
         QStringLiteral("uuid"), uuid,
         QStringLiteral("connection.autoconnect"),
         on ? QStringLiteral("yes") : QStringLiteral("no")},
        15000, kNmHint, [this, uuid, on](const CmdResult& r) {
        if (!r.ok) {
            const QString modifyError = r.error;
            listKnownWifi([this, modifyError] {
                m_knownWifiError = modifyError;
                emit knownWifiChanged();
            });
            return;
        }
        // Confirm by re-reading this profile's autoconnect value.
        run(QStringLiteral("nmcli"),
            {QStringLiteral("-g"),
             QStringLiteral("connection.autoconnect"),
             QStringLiteral("connection"), QStringLiteral("show"),
             QStringLiteral("uuid"), uuid},
            8000, kNmHint, [this, uuid, on](const CmdResult& r2) {
            QString confirmError;
            if (!r2.ok) {
                confirmError = r2.error;
            } else {
                const QString got =
                    r2.out.split(QLatin1Char('\n')).first().trimmed();
                if ((got == QStringLiteral("yes")) != on)
                    confirmError = tr(
                        "Auto-join was set to %1, but NetworkManager "
                        "still reports connection.autoconnect=%2.")
                        .arg(on ? QStringLiteral("yes")
                                : QStringLiteral("no"), got);
            }
            listKnownWifi([this, confirmError] {
                if (!confirmError.isEmpty())
                    m_knownWifiError = confirmError;
                emit knownWifiChanged();
            });
        });
    });
}

// --- .desktop scanning (default-app candidates + login picker) ------------
struct DesktopApp {
    QString id, name, exec, path;
    QStringList mimeTypes, categories;
    bool noDisplay = false, hidden = false;
};
static QMap<QString, QString> parseDesktopEntry(const QString& path) {
    QMap<QString, QString> keys;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return keys;
    bool inEntry = false;
    for (const QString& raw :
         QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            inEntry = line == QStringLiteral("[Desktop Entry]");
            continue;
        }
        if (!inEntry || line.startsWith(QLatin1Char('#'))) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString key = line.left(eq).trimmed();
        if (!keys.contains(key))
            keys[key] = line.mid(eq + 1).trimmed();
    }
    return keys;
}
static QString desktopName(const QMap<QString, QString>& keys,
                           const QString& fallback) {
    QString name = keys.value(QStringLiteral("Name"));
    name.replace(QStringLiteral("\\s"), QStringLiteral(" "));
    return name.isEmpty() ? fallback : name;
}
static QStringList xdgDirs(const char* env, const QString& fallback) {
    const QString v = qEnvironmentVariable(env);
    return (v.isEmpty() ? fallback : v).split(QLatin1Char(':'),
                                              Qt::SkipEmptyParts);
}
static QMap<QString, DesktopApp> scanApplications() {
    QStringList dirs;
    const QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    dirs << (dataHome.isEmpty()
                 ? QDir::homePath() + QStringLiteral("/.local/share")
                 : dataHome) + QStringLiteral("/applications");
    for (const QString& d : xdgDirs("XDG_DATA_DIRS",
                                    QStringLiteral("/usr/local/share:/usr/share")))
        dirs << d + QStringLiteral("/applications");
    QMap<QString, DesktopApp> apps; // first (highest precedence) wins
    for (const QString& dir : dirs) {
        QDirIterator it(dir, {QStringLiteral("*.desktop")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QString rel = QDir(dir).relativeFilePath(path);
            const QString id = rel.replace(QLatin1Char('/'),
                                           QLatin1Char('-'));
            if (apps.contains(id)) continue;
            const auto keys = parseDesktopEntry(path);
            const QString type = keys.value(QStringLiteral("Type"));
            if (!type.isEmpty() && type != QStringLiteral("Application"))
                continue;
            DesktopApp app;
            app.id = id; app.path = path;
            app.name = desktopName(keys, id);
            app.exec = keys.value(QStringLiteral("Exec"));
            app.mimeTypes = keys.value(QStringLiteral("MimeType"))
                                .split(QLatin1Char(';'), Qt::SkipEmptyParts);
            app.categories = keys.value(QStringLiteral("Categories"))
                                 .split(QLatin1Char(';'), Qt::SkipEmptyParts);
            app.noDisplay = keys.value(QStringLiteral("NoDisplay"))
                                .toLower() == QStringLiteral("true");
            app.hidden = keys.value(QStringLiteral("Hidden"))
                             .toLower() == QStringLiteral("true");
            apps[id] = app;
        }
    }
    return apps;
}
static QVariantList candidateList(const QMap<QString, DesktopApp>& apps,
                                  const std::function<bool(const DesktopApp&)>& match,
                                  const QString& currentId) {
    QVariantList out;
    bool currentListed = false;
    for (const DesktopApp& app : apps) {
        if (app.hidden || app.exec.isEmpty()) continue;
        if (!match(app) && app.id != currentId) continue;
        if (app.id == currentId) currentListed = true;
        out.append(QVariantMap{{QStringLiteral("id"), app.id},
                               {QStringLiteral("name"), app.name}});
    }
    if (!currentId.isEmpty() && !currentListed)
        out.append(QVariantMap{{QStringLiteral("id"), currentId},
                               {QStringLiteral("name"), currentId}});
    std::sort(out.begin(), out.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap()[QStringLiteral("name")].toString().toLower() <
               b.toMap()[QStringLiteral("name")].toString().toLower();
    });
    return out;
}

// --- Default apps (xdg-settings / xdg-mime) --------------------------------
// Browser via xdg-settings (fallback read: xdg-mime http handler),
// mail + file manager via xdg-mime. Sets are confirmed by re-reading.
static const QString kXdgHint = QStringLiteral(
    "Install xdg-utils (it is in the Vision package list).");
void SettingsBackend::refreshDefaultApps() {
    if (m_defaultsBusy) return;
    m_defaultsBusy = true; m_defaultsError.clear();
    emit defaultsChanged();
    readDefaultApps([this] {
        m_defaultsBusy = false; emit defaultsChanged();
    });
}
void SettingsBackend::readDefaultApps(std::function<void()> done) {
    // Caller owns m_defaultsBusy. Collects exact tool errors; a role
    // whose read fails keeps its previous value and says why.
    auto errors = std::make_shared<QStringList>();
    auto finish = [this, errors, done] {
        const auto apps = scanApplications();
        auto nameFor = [&apps](const QString& id) {
            if (id.isEmpty()) return tr("Not set");
            const auto it = apps.constFind(id);
            return it == apps.constEnd() ? id : it.value().name;
        };
        m_defaultBrowserName = nameFor(m_defaultBrowserId);
        m_defaultMailName = nameFor(m_defaultMailId);
        m_defaultFileManagerName = nameFor(m_defaultFileManagerId);
        m_browserApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay && (a.mimeTypes.contains(QStringLiteral("x-scheme-handler/http"))
                || a.mimeTypes.contains(QStringLiteral("x-scheme-handler/https"))
                || a.mimeTypes.contains(QStringLiteral("text/html"))
                || a.categories.contains(QStringLiteral("WebBrowser")));
        }, m_defaultBrowserId);
        m_mailApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay && (a.mimeTypes.contains(QStringLiteral("x-scheme-handler/mailto"))
                || a.categories.contains(QStringLiteral("Email")));
        }, m_defaultMailId);
        m_fileManagerApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay && (a.mimeTypes.contains(QStringLiteral("inode/directory"))
                || a.categories.contains(QStringLiteral("FileManager")));
        }, m_defaultFileManagerId);
        m_defaultsError = errors->join(QLatin1Char('\n'));
        emit defaultsChanged();
        if (done) done();
    };
    auto readMime = [this, errors, finish](const QString& mime,
                                           QString* slot,
                                           std::function<void()> next) {
        run(QStringLiteral("xdg-mime"),
            {QStringLiteral("query"), QStringLiteral("default"), mime},
            8000, kXdgHint, [errors, slot, next, mime](const CmdResult& r) {
            if (r.ok) *slot = r.out.split(QLatin1Char('\n')).first().trimmed();
            else errors->append(r.error);
            (void)mime;
            next();
        });
    };
    auto readFiles = [this, readMime, finish] {
        readMime(QStringLiteral("inode/directory"),
                 &m_defaultFileManagerId, finish);
    };
    auto readMail = [this, readMime, readFiles] {
        readMime(QStringLiteral("x-scheme-handler/mailto"),
                 &m_defaultMailId, readFiles);
    };
    run(QStringLiteral("xdg-settings"),
        {QStringLiteral("get"), QStringLiteral("default-web-browser")},
        8000, kXdgHint, [this, errors, readMail](const CmdResult& r) {
        if (r.ok) {
            m_defaultBrowserId =
                r.out.split(QLatin1Char('\n')).first().trimmed();
            readMail();
            return;
        }
        // xdg-settings missing/failing: the http handler is the same
        // default by another route. Only report if both fail.
        const QString settingsError = r.error;
        run(QStringLiteral("xdg-mime"),
            {QStringLiteral("query"), QStringLiteral("default"),
             QStringLiteral("x-scheme-handler/http")},
            8000, kXdgHint,
            [this, errors, readMail, settingsError](const CmdResult& r2) {
            if (r2.ok)
                m_defaultBrowserId =
                    r2.out.split(QLatin1Char('\n')).first().trimmed();
            else
                errors->append(settingsError + QLatin1Char('\n') + r2.error);
            readMail();
        });
    });
}
void SettingsBackend::setDefaultApp(const QString& role,
                                    const QString& desktopId) {
    const QVariantList* candidates =
        role == QStringLiteral("browser") ? &m_browserApps
        : role == QStringLiteral("mail") ? &m_mailApps
        : role == QStringLiteral("fileManager") ? &m_fileManagerApps
        : nullptr;
    if (!candidates) {
        m_defaultsError = tr("Unknown default-app role: %1").arg(role);
        emit defaultsChanged(); return;
    }
    bool known = false;
    for (const QVariant& v : *candidates)
        if (v.toMap()[QStringLiteral("id")].toString() == desktopId)
            known = true;
    if (!known) {
        m_defaultsError = tr("%1 is not an installed app that can be the "
                             "default %2.").arg(desktopId, role);
        emit defaultsChanged(); return;
    }
    if (m_defaultsBusy) {
        m_defaultsError = tr("Default apps are still being read — "
                             "try again in a moment.");
        emit defaultsChanged(); return;
    }
    m_defaultsBusy = true; m_defaultsError.clear();
    emit defaultsChanged();
    const QString program = role == QStringLiteral("browser")
        ? QStringLiteral("xdg-settings") : QStringLiteral("xdg-mime");
    const QStringList args = role == QStringLiteral("browser")
        ? QStringList{QStringLiteral("set"),
                      QStringLiteral("default-web-browser"), desktopId}
        : QStringList{QStringLiteral("default"), desktopId,
                      role == QStringLiteral("mail")
                          ? QStringLiteral("x-scheme-handler/mailto")
                          : QStringLiteral("inode/directory")};
    run(program, args, 10000, kXdgHint,
        [this, role, desktopId](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readDefaultApps([this, role, desktopId, setError] {
            m_defaultsBusy = false;
            if (!setError.isEmpty()) {
                m_defaultsError = m_defaultsError.isEmpty()
                    ? setError
                    : setError + QLatin1Char('\n') + m_defaultsError;
            } else {
                const QString got =
                    role == QStringLiteral("browser") ? m_defaultBrowserId
                    : role == QStringLiteral("mail") ? m_defaultMailId
                    : m_defaultFileManagerId;
                if (got != desktopId)
                    m_defaultsError = tr(
                        "The default %1 was set to %2, but re-reading "
                        "still reports %3.")
                        .arg(role, desktopId,
                             got.isEmpty() ? tr("(not set)") : got);
            }
            emit defaultsChanged();
        });
    });
}

// --- Login items (~/.config/autostart) -------------------------------------
// User items are enable/disable/remove/add; system items from
// /etc/xdg/autostart (XDG_CONFIG_DIRS) are listed read-only. A user
// file shadows a system file of the same name, per the autostart spec.
static QString userAutostartDir() {
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    return (cfg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config")
                          : cfg) + QStringLiteral("/autostart");
}
static QString setDesktopKeys(const QString& content,
                              const QMap<QString, QString>& set) {
    QStringList lines = content.split(QLatin1Char('\n'));
    int header = -1, sectionEnd = lines.size();
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (header < 0 && t == QStringLiteral("[Desktop Entry]"))
            header = i;
        else if (header >= 0 && t.startsWith(QLatin1Char('['))) {
            sectionEnd = i; break;
        }
    }
    if (header < 0) {
        QStringList head{QStringLiteral("[Desktop Entry]")};
        for (auto it = set.constBegin(); it != set.constEnd(); ++it)
            head << it.key() + QLatin1Char('=') + it.value();
        return head.join(QLatin1Char('\n')) + QLatin1Char('\n') + content;
    }
    QStringList out;
    for (int i = 0; i < lines.size(); ++i) {
        if (i > header && i < sectionEnd) {
            const QString key =
                lines.at(i).section(QLatin1Char('='), 0, 0).trimmed();
            if (set.contains(key)) continue; // replaced below
        }
        out << lines.at(i);
        if (i == header)
            for (auto it = set.constBegin(); it != set.constEnd(); ++it)
                out << it.key() + QLatin1Char('=') + it.value();
    }
    QString joined = out.join(QLatin1Char('\n'));
    if (!joined.endsWith(QLatin1Char('\n'))) joined += QLatin1Char('\n');
    return joined;
}
static bool readRawFile(const QString& path, QString& content,
                        QString& error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QObject::tr("Reading %1 failed: %2")
                    .arg(path, f.errorString());
        return false;
    }
    content = QString::fromUtf8(f.readAll());
    if (content.trimmed().isEmpty()) {
        error = QObject::tr("%1 is empty — refusing to rewrite it.")
                    .arg(path);
        return false;
    }
    return true;
}
static bool writeTextFile(const QString& path, const QString& content,
                          QString& error) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)
            || f.write(content.toUtf8()) < 0) {
        error = QObject::tr("Writing %1 failed: %2").arg(path, f.errorString());
        return false;
    }
    f.close();
    return true;
}
void SettingsBackend::refreshLoginItems() {
    m_loginError.clear();
    QMap<QString, QVariantMap> byFile; // user shadows system
    auto scanDir = [&byFile](const QString& dir, const QString& scope) {
        const QStringList files = QDir(dir).entryList(
            {QStringLiteral("*.desktop")}, QDir::Files, QDir::Name);
        for (const QString& file : files) {
            const auto keys = parseDesktopEntry(dir + QLatin1Char('/') + file);
            const bool hidden = keys.value(QStringLiteral("Hidden"))
                                    .toLower() == QStringLiteral("true");
            const bool enabled = !hidden
                && keys.value(QStringLiteral("X-GNOME-Autostart-enabled"))
                       .toLower() != QStringLiteral("false");
            QVariantMap m;
            m[QStringLiteral("name")] = desktopName(keys, file);
            m[QStringLiteral("exec")] = keys.value(QStringLiteral("Exec"));
            m[QStringLiteral("comment")] =
                keys.value(QStringLiteral("Comment"));
            m[QStringLiteral("fileName")] = file;
            m[QStringLiteral("scope")] = scope;
            m[QStringLiteral("enabled")] = enabled;
            byFile[file] = m;
        }
    };
    for (const QString& d : xdgDirs("XDG_CONFIG_DIRS",
                                    QStringLiteral("/etc/xdg")))
        scanDir(d + QStringLiteral("/autostart"),
                QStringLiteral("system"));
    scanDir(userAutostartDir(), QStringLiteral("user"));
    QVariantList items;
    for (const QVariantMap& m : byFile) items.append(m);
    std::sort(items.begin(), items.end(),
              [](const QVariant& a, const QVariant& b) {
        return a.toMap()[QStringLiteral("name")].toString().toLower() <
               b.toMap()[QStringLiteral("name")].toString().toLower();
    });
    m_loginItems = items;
    m_loginApps = candidateList(scanApplications(),
        [](const DesktopApp& a) { return !a.noDisplay; }, QString());
    emit loginChanged();
}
static bool validAutostartName(const QString& fileName) {
    return !fileName.isEmpty() && !fileName.contains(QLatin1Char('/'))
        && fileName.endsWith(QStringLiteral(".desktop"));
}
void SettingsBackend::setLoginItemEnabled(const QString& fileName, bool on) {
    if (!validAutostartName(fileName)) {
        m_loginError = tr("Not a login item file: %1").arg(fileName);
        emit loginChanged(); return;
    }
    const QString path = userAutostartDir() + QLatin1Char('/') + fileName;
    if (!QFile::exists(path)) {
        m_loginError = tr("%1 is not a user login item — system items "
                          "in /etc/xdg/autostart are read-only here.")
                           .arg(fileName);
        emit loginChanged(); return;
    }
    QString content, readError;
    if (!readRawFile(path, content, readError)) {
        m_loginError = readError; emit loginChanged(); return;
    }
    // Hidden=true is the spec's "treat as deleted" switch and
    // X-GNOME-Autostart-enabled=false is GNOME's; set both so every
    // autostart implementation agrees, and clear both to enable.
    const QString updated = setDesktopKeys(content, {
        {QStringLiteral("Hidden"), on ? QStringLiteral("false")
                                      : QStringLiteral("true")},
        {QStringLiteral("X-GNOME-Autostart-enabled"),
         on ? QStringLiteral("true") : QStringLiteral("false")}});
    QString error;
    if (!writeTextFile(path, updated, error)) {
        m_loginError = error; emit loginChanged(); return;
    }
    refreshLoginItems(); // re-read confirm; error below if it disagrees
    for (const QVariant& v : m_loginItems) {
        const QVariantMap m = v.toMap();
        if (m[QStringLiteral("fileName")].toString() == fileName
                && m[QStringLiteral("enabled")].toBool() != on) {
            m_loginError = tr("%1 was written, but re-reading still "
                              "shows it %2.")
                               .arg(fileName, on ? tr("disabled")
                                                 : tr("enabled"));
            emit loginChanged();
        }
    }
}
void SettingsBackend::removeLoginItem(const QString& fileName) {
    if (!validAutostartName(fileName)) {
        m_loginError = tr("Not a login item file: %1").arg(fileName);
        emit loginChanged(); return;
    }
    const QString path = userAutostartDir() + QLatin1Char('/') + fileName;
    if (!QFile::exists(path)) {
        m_loginError = tr("%1 is not a user login item — system items "
                          "in /etc/xdg/autostart are read-only here.")
                           .arg(fileName);
        emit loginChanged(); return;
    }
    QFile f(path);
    if (!f.remove()) {
        m_loginError = tr("Removing %1 failed: %2")
                           .arg(path, f.errorString());
        emit loginChanged(); return;
    }
    refreshLoginItems();
    for (const QVariant& v : m_loginItems) {
        const QVariantMap m = v.toMap();
        if (m[QStringLiteral("fileName")].toString() == fileName
                && m[QStringLiteral("scope")].toString()
                       == QStringLiteral("user")) {
            m_loginError = tr("%1 was removed, but re-reading still "
                              "lists it as a user login item.").arg(fileName);
            emit loginChanged();
        }
    }
}
void SettingsBackend::addLoginItem(const QString& desktopId) {
    const auto apps = scanApplications();
    const auto it = apps.constFind(desktopId);
    if (it == apps.constEnd() || it.value().hidden
            || it.value().noDisplay || it.value().exec.isEmpty()) {
        m_loginError = tr("%1 is not an installed app that can open "
                          "at login.").arg(desktopId);
        emit loginChanged(); return;
    }
    const QString dir = userAutostartDir();
    const QString dest = dir + QLatin1Char('/') + desktopId;
    if (QFile::exists(dest)) {
        m_loginError = tr("%1 already opens at login.").arg(it.value().name);
        emit loginChanged(); return;
    }
    if (!QDir().mkpath(dir)) {
        m_loginError = tr("Could not create %1.").arg(dir);
        emit loginChanged(); return;
    }
    QString source, readError;
    if (!readRawFile(it.value().path, source, readError)) {
        m_loginError = readError; emit loginChanged(); return;
    }
    const QString updated = setDesktopKeys(source, {
        {QStringLiteral("Hidden"), QStringLiteral("false")},
        {QStringLiteral("X-GNOME-Autostart-enabled"),
         QStringLiteral("true")}});
    QString error;
    if (!writeTextFile(dest, updated, error)) {
        m_loginError = error; emit loginChanged(); return;
    }
    refreshLoginItems();
    bool found = false;
    for (const QVariant& v : m_loginItems) {
        const QVariantMap m = v.toMap();
        if (m[QStringLiteral("fileName")].toString() == desktopId
                && m[QStringLiteral("scope")].toString()
                       == QStringLiteral("user")
                && m[QStringLiteral("enabled")].toBool())
            found = true;
    }
    if (!found) {
        m_loginError = tr("%1 was written to %2, but re-reading does "
                          "not list it as an enabled login item.")
                           .arg(desktopId, dir);
        emit loginChanged();
    }
}
