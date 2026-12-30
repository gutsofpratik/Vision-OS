#include "settingsbackend.h"
#include "blockall.h"
#include "dnsplan.h"
#include "sambaguest.h"
#include "procinput.h"  // batch501
#include "automationprivacy.h"
#include "remotelogin.h"
#include "bluetoothsharing.h"
#include "screensharing.h"
#include "glasswallpaper.h"
#include "settingsfixturegate.h"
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
#include <QClipboard>
#include <QMimeData>
#include <QHostInfo>
#include <QHostAddress>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QMap>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>
#include <QSettings>
#include <QTimer>
#include <QVariantMap>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <pwd.h>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cmath>
#include <memory>
#include <mutex>
#include <thread>
#include <QPointer>

// Defined with the network section below; declared here so the
// Bluetooth wake sysfs read (earlier in the file) can use it.
static QString sysRootDir();
// Defined with the Connect/System extras below; declared here
// so the Beta-updates pacman.conf read can use it.
static QString etcRootDir();
static QString procRootDir();
// Defined with the network section below; declared here so the
// snapshot mount check (earlier in the file) can use it.
static QString gatedTestRoot(const char* envName,
                             const QString& systemPath);

// Beta updates: Arch testing repositories in pacman.conf.
// Enabled = an uncommented [core-testing] / [extra-testing]
// section header. Both on reads as the picker label, neither
// as Off, exactly one verbatim (hand-edited partial state).
static QString pacmanConfPath() {
    return etcRootDir() + QStringLiteral("/pacman.conf");
}
// Security batch1120: USB authorized_default is runtime sysfs
// and the kernel resets it to 1 at boot, so Deny (and
// Lockdown's USB half) silently stopped holding new
// accessories unauthorised after a restart. Persistence is a
// udev rule reapplying 0 when each root hub appears (same
// pattern as optimised charging); Allow/Lockdown-off removes
// it. Settle checks the rule, not just the live sysfs value.
static QString usbDenyRulePath() {
    return etcRootDir() + QStringLiteral(
        "/udev/rules.d/99-vision-usb-accessories.rules");
}
static QString usbDenyRuleContent() {
    return QStringLiteral(
        "# Managed by Vision Settings: USB accessories Deny /\n"
        "# Lockdown. authorized_default is runtime sysfs and\n"
        "# resets to 1 at boot; this rule reapplies Deny when\n"
        "# each root hub appears. Removing it (Allow, or\n"
        "# Lockdown off) restores automatic authorisation.\n"
        "SUBSYSTEM==\"usb\", KERNEL==\"usb*\", "
        "ATTR{authorized_default}=\"0\"\n");
}
static bool usbDenyRuleInstalled() {
    QFile f(usbDenyRulePath());
    return f.open(QIODevice::ReadOnly)
        && QString::fromUtf8(f.readAll()).contains(
               QStringLiteral("ATTR{authorized_default}=\"0\""));
}
static QString betaUpdatesFromText(const QString& text) {
    bool core = false, extra = false;
    for (const QString& raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line == QStringLiteral("[core-testing]")) core = true;
        else if (line == QStringLiteral("[extra-testing]"))
            extra = true;
    }
    if (core && extra)
        return QStringLiteral("Arch testing repositories");
    if (core) return QStringLiteral("core-testing only");
    if (extra) return QStringLiteral("extra-testing only");
    return QStringLiteral("Off");
}
// Uncomment (on) or comment (off) the two testing sections and
// their Include lines. Sections pacman.conf does not carry are
// appended in the standard form when turning on; turning off
// never invents sections. Everything else is byte-preserved.
static QString betaUpdatesEdited(const QString& text, bool on) {
    QStringList lines = text.split(QLatin1Char('\n'));
    const QStringList repos = {QStringLiteral("core-testing"),
                               QStringLiteral("extra-testing")};
    for (const QString& repo : repos) {
        const QString header = QLatin1Char('[') + repo
            + QLatin1Char(']');
        bool found = false;
        for (int i = 0; i < lines.size(); ++i) {
            QString t = lines.at(i).trimmed();
            const bool commented = t.startsWith(QLatin1Char('#'));
            if (commented) t = t.mid(1).trimmed();
            if (t != header) continue;
            found = true;
            lines[i] = on ? header
                          : QStringLiteral("#") + header;
            // The Include line directly under the header (the
            // standard pacman.conf layout) follows the header.
            if (i + 1 < lines.size()) {
                QString next = lines.at(i + 1).trimmed();
                const bool nextCommented =
                    next.startsWith(QLatin1Char('#'));
                if (nextCommented) next = next.mid(1).trimmed();
                if (next.startsWith(QStringLiteral("Include"))) {
                    lines[i + 1] = on
                        ? next
                        : QStringLiteral("#") + next;
                }
            }
            break;
        }
        if (!found && on) {
            if (!lines.isEmpty() && !lines.last().isEmpty())
                lines << QString();
            lines << header
                  << QStringLiteral(
                         "Include = /etc/pacman.d/mirrorlist");
        }
    }
    QString out = lines.join(QLatin1Char('\n'));
    if (!out.endsWith(QLatin1Char('\n'))) out += QLatin1Char('\n');
    return out;
}

// Restart-required latch, shared with Store (batch38 parity):
// Store latches restart/bootId in its own QSettings after a
// kernel/core apply and clears it once the boot id changes, so
// its banner survives relaunch until the machine reboots.
// Settings' restart advice was transient status text only -- a
// kernel applied here never latched Store's banner, reopening
// Settings forgot the advice, and a later non-core update read
// "No restart needed" while the kernel restart was still
// pending. Same key, same boot-id rule, both apps.
static QString currentBootId() {
    QFile f(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readAll()).trimmed();
}
static bool restartLatchActive() {
    QSettings st(QStringLiteral("GlassOS"),
                 QStringLiteral("glass-store"));
    st.sync(); // Store may have latched while Settings runs
    const QString latchBoot =
        st.value(QStringLiteral("restart/bootId")).toString();
    if (latchBoot.isEmpty()) return false;
    const QString boot = currentBootId();
    if (boot.isEmpty() || boot == latchBoot) return true;
    st.remove(QStringLiteral("restart/bootId")); // rebooted
    st.sync();
    return false;
}
static void latchRestart() {
    QSettings st(QStringLiteral("GlassOS"),
                 QStringLiteral("glass-store"));
    st.sync();
    const QString boot = currentBootId();
    // An unreadable boot id must not erase a valid earlier
    // latch by overwriting it with empty (batch39).
    if (boot.isEmpty()
            && !st.value(QStringLiteral("restart/bootId"))
                    .toString().isEmpty())
        return;
    st.setValue(QStringLiteral("restart/bootId"), boot);
    st.sync();
}
// Settings has no restart banner property (Store keeps
// m_restartRequired), so the status text is its only restart
// surface: every final status overwriting it must carry this
// note while an earlier update's latch is pending this boot,
// or a plain failure hides the pending kernel restart until
// Settings is reopened (batch39: failed check; batch40:
// tool-missing preflights were the last overwrites without
// it; failed apply fixed in security39).
static QString restartLatchNote() {
    return restartLatchActive()
        ? QObject::tr(" Restart to use the new kernel/core "
                      "packages from an earlier update.")
        : QString();
}

SettingsBackend::SettingsBackend(QObject* parent) : QObject(parent) {
    if (restartLatchActive())
        m_sysStatus = tr("Restart to use the new kernel/core "
                         "packages from an earlier update.");
    // Defaults + login items are cheap and shown on several panes;
    // read them once at startup (deferred: the singleton is created
    // during QML binding evaluation). Known Wi-Fi stays on-demand.
    // Idle warm-up only, well after first paint: at 0 ms these
    // three probe chains competed with pane incubation and the
    // wanted pane's own refreshReal (which re-reads defaults
    // itself), feeding the open lag + timeout banners (Dec 23).
    QTimer::singleShot(25000, this, [this] {
        refreshDefaultApps();
        refreshLoginItems();
        // Network and Security request firewall state on entry.
    });
}

QSettings& SettingsBackend::localSettings() const {
    if (!m_localSettings) {
        m_localSettings = new QSettings(QStringLiteral("GlassOS"),
                                        QStringLiteral("glass-settings"));
        m_localFile = m_localSettings->fileName();
    }
    const QFileInfo fi(m_localFile);
    const qint64 stamp = fi.exists()
        ? fi.lastModified().toMSecsSinceEpoch() : -1;
    if (stamp != m_localStamp) {
        m_localSettings->sync(); // reload other writers' changes
        m_localStamp = stamp;
    }
    return *m_localSettings;
}
void SettingsBackend::noteLocalWritten() const {
    const QFileInfo fi(m_localFile);
    m_localStamp = fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : -1;
}
QVariant SettingsBackend::prefGet(const QString& category, const QString& key,
                                  const QVariant& fallback) const {
    return localSettings().value(category + QLatin1Char('/') + key,
                                 fallback);
}
void SettingsBackend::prefSet(const QString& category, const QString& key,
                              const QVariant& value) {
    QSettings& s = localSettings();
    const QString full = category + QLatin1Char('/') + key;
    const QVariant from = s.value(full);
    if (from == value && value.isValid()) return; // no write, no sync
    s.setValue(full, value);
    // History entry rides the same cached store; one sync total
    // (was: prefSet sync + recordSettingChange parse+sync).
    if (from != value)
        recordSettingChange(QStringLiteral("local"), full, from,
                            from.isValid(), value, false);
    s.sync();
    noteLocalWritten();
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
    const QVariant from = GlassWallpaper::sharedGet(key, QVariant());
    GlassWallpaper::sharedSet(key, value);
    if (from != value)
        recordSettingChange(QStringLiteral("shared"), key, from,
                            from.isValid(), value);
}
// --- Settings history + diagnostics payload (Advanced) -----------------
// History lives in the Settings-local store under settings-history/,
// written directly (never via prefSet, so recording cannot recurse).
// Values are stored as JSON so undo restores the exact type; the
// summary only ever shows a truncated rendering. Keys naming a
// password/hint/secret are never recorded.
static bool historyKeyExcluded(const QString& key) {
    const QString k = key.toLower();
    return k.contains(QStringLiteral("password"))
        || k.contains(QStringLiteral("hint"))
        || k.contains(QStringLiteral("secret"))
        || k.startsWith(QStringLiteral("settings-history/"));
}
static QJsonArray historyEntries(QSettings& s) {
    return QJsonDocument::fromJson(
        s.value(QStringLiteral("settings-history/entries"))
            .toString().toUtf8()).array();
}
void SettingsBackend::recordSettingChange(const QString& store,
                                          const QString& key,
                                          const QVariant& from,
                                          bool fromValid,
                                          const QVariant& to,
                                          bool syncAfter) {
    if (m_historySuppress || historyKeyExcluded(key)) return;
    QSettings& s = localSettings();
    QJsonArray entries = historyEntries(s);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // Coalesce a slider drag / rapid re-toggle of the same key:
    // keep the original "from", update "to" and the time.
    if (!entries.isEmpty()) {
        QJsonObject last = entries.last().toObject();
        if (last.value(QStringLiteral("store")).toString() == store
            && last.value(QStringLiteral("key")).toString() == key
            && now - qint64(last.value(QStringLiteral("t"))
                                .toDouble()) < 5000) {
            last[QStringLiteral("to")] =
                QJsonValue::fromVariant(to);
            last[QStringLiteral("t")] = double(now);
            entries[entries.size() - 1] = last;
            s.setValue(QStringLiteral("settings-history/entries"),
                QString::fromUtf8(QJsonDocument(entries)
                    .toJson(QJsonDocument::Compact)));
            if (syncAfter) { s.sync(); noteLocalWritten(); }
            emit wiredChanged();
            return;
        }
    }
    QJsonObject e;
    e[QStringLiteral("t")] = double(now);
    e[QStringLiteral("store")] = store;
    e[QStringLiteral("key")] = key;
    e[QStringLiteral("fromValid")] = fromValid;
    if (fromValid)
        e[QStringLiteral("from")] = QJsonValue::fromVariant(from);
    e[QStringLiteral("to")] = QJsonValue::fromVariant(to);
    entries.append(e);
    while (entries.size() > 100) entries.removeFirst();
    s.setValue(QStringLiteral("settings-history/entries"),
        QString::fromUtf8(QJsonDocument(entries)
            .toJson(QJsonDocument::Compact)));
    if (syncAfter) { s.sync(); noteLocalWritten(); }
    emit wiredChanged();
}
static QString historyValueText(const QJsonValue& v) {
    QString text = v.isBool() ? (v.toBool() ? QStringLiteral("on")
                                            : QStringLiteral("off"))
        : v.isDouble() ? QString::number(v.toDouble(), 'g', 4)
        : v.toString();
    if (text.size() > 40) text = text.left(39) + QStringLiteral("…");
    return text.isEmpty() ? QStringLiteral("(empty)") : text;
}
QString SettingsBackend::settingsHistorySummary() const {
    QSettings& s = localSettings();
    const QJsonArray entries = historyEntries(s);
    if (entries.isEmpty())
        return tr("No changes recorded yet");
    const QJsonObject last = entries.last().toObject();
    QString key = last.value(QStringLiteral("key")).toString();
    const int slash = key.lastIndexOf(QLatin1Char('/'));
    if (slash >= 0) key = key.mid(slash + 1);
    const QDateTime when = QDateTime::fromMSecsSinceEpoch(
        qint64(last.value(QStringLiteral("t")).toDouble()));
    return tr("%1 change(s) · last: %2 → %3, %4")
        .arg(entries.size()).arg(key,
            historyValueText(last.value(QStringLiteral("to"))),
            when.toString(QStringLiteral("d MMM HH:mm")));
}
void SettingsBackend::undoLastSettingChange() {
    QSettings& s = localSettings();
    QJsonArray entries = historyEntries(s);
    if (entries.isEmpty()) return;
    const QJsonObject last = entries.last().toObject();
    entries.removeLast();
    s.setValue(QStringLiteral("settings-history/entries"),
        QString::fromUtf8(QJsonDocument(entries)
            .toJson(QJsonDocument::Compact)));
    const QString store = last.value(QStringLiteral("store")).toString();
    const QString key = last.value(QStringLiteral("key")).toString();
    const bool fromValid =
        last.value(QStringLiteral("fromValid")).toBool();
    const QVariant from =
        last.value(QStringLiteral("from")).toVariant();
    m_historySuppress = true;
    if (store == QStringLiteral("shared")) {
        if (fromValid) GlassWallpaper::sharedSet(key, from);
        else GlassWallpaper::sharedSet(key, QVariant());
    } else if (fromValid) {
        s.setValue(key, from);
    } else {
        s.remove(key);
    }
    s.sync();
    noteLocalWritten();
    m_historySuppress = false;
    emit wiredChanged();
}
QString SettingsBackend::diagnosticsSummary() const {
    // The toggle installs a weekly local-report timer
    // (PersonalInputBackend::setDiagnosticsReport); the timer
    // file is the store. Reports stay in Documents/Vision
    // Diagnostics for the user to share by hand -- no sender
    // exists and nothing is uploaded.
    QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (cfg.isEmpty())
        cfg = QDir::homePath() + QStringLiteral("/.config");
    const bool timerInstalled = QFile::exists(
        cfg + QStringLiteral(
                  "/systemd/user/glass-diagnostics.timer"));
    return timerInstalled
        ? tr("Weekly local report in Documents/Vision "
             "Diagnostics · nothing is uploaded")
        : tr("Off · nothing collected");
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
    // Copy-only; applyWallpaper below is the full contract. Both
    // delegate to common/glasswallpaper.h so Settings and Files
    // ("Set as Wallpaper") validate, cap and store identically.
    const auto r = GlassWallpaper::importCustomWallpaper(url);
    return QVariantMap{{QStringLiteral("ok"), r.ok},
                       {QStringLiteral("path"), r.path},
                       {QStringLiteral("error"), r.error},
                       {QStringLiteral("warning"), r.warning}};
}
QVariantMap SettingsBackend::applyWallpaper(const QString& target,
                                            const QString& url) {
    const auto r = GlassWallpaper::applyCustomWallpaper(target, url);
    return QVariantMap{{QStringLiteral("ok"), r.ok},
                       {QStringLiteral("path"), r.path},
                       {QStringLiteral("error"), r.error},
                       {QStringLiteral("warning"), r.warning}};
}
void SettingsBackend::syncGreeterWallpaper() {
    // Built-in / lockSame picks write keys directly from QML;
    // keep the SDDM greeter mirror following the lock choice.
    GlassWallpaper::syncGreeterMirror();
}
QStringList SettingsBackend::panes() const {
    // Stable untranslated pane ids (batch857): identity for
    // routing, deep links and PaneIcon chips. Display labels
    // are localised in Main.qml displayName(); returning tr()
    // here collapsed every chip/routing check to the fallback
    // in any non-English locale.
    // Video sidebar order (24:45): connections, personalisation
    // (Desktop & Dock before Displays before Menu Bar), then
    // sound/account, accounts, input. Internal names stay stable
    // for deep links; Main.qml displays Spotlight / Privacy &
    // Security / Users & Groups.
    return {QStringLiteral("Wi-Fi"), QStringLiteral("Bluetooth"), QStringLiteral("Network"), QStringLiteral("Energy"),
            QStringLiteral("General"), QStringLiteral("Accessibility"), QStringLiteral("Appearance"),
            QStringLiteral("Desktop & Dock"), QStringLiteral("Displays"), QStringLiteral("Menu Bar"),
            QStringLiteral("Search"), QStringLiteral("Wallpaper"), QStringLiteral("Notifications"),
            QStringLiteral("Sound"), QStringLiteral("Focus"), QStringLiteral("Screen Time"),
            QStringLiteral("Lock Screen"), QStringLiteral("Privacy"), QStringLiteral("Security"),
            QStringLiteral("Users"), QStringLiteral("Family"), QStringLiteral("Internet Accounts"),
            QStringLiteral("Passwords & Keys"), QStringLiteral("Apps"), QStringLiteral("Devices"),
            QStringLiteral("VPN"), QStringLiteral("Keyboard"), QStringLiteral("Trackpad"), QStringLiteral("Mouse"),
            QStringLiteral("Printers & Scanners"), QStringLiteral("Advanced")};
}
QVariantList SettingsBackend::paneGroups() const {
    auto group = [](const QString& title, const QStringList& panes) {
        QVariantMap m; m[QStringLiteral("title")] = title;
        m[QStringLiteral("panes")] = panes; return m;
    };
    // Ref order (Pratik Dec 18): connections first, then the
    // personalisation block, then sound/account. Group titles are
    // quiet separators, not macOS copy.
    return {group(QString(), {QStringLiteral("Wi-Fi"), QStringLiteral("Bluetooth"),
                              QStringLiteral("Network"), QStringLiteral("Energy")}),
            group(QString(), {QStringLiteral("General"), QStringLiteral("Accessibility"),
                              QStringLiteral("Appearance"), QStringLiteral("Desktop & Dock"),
                              QStringLiteral("Displays"), QStringLiteral("Menu Bar"),
                              QStringLiteral("Search"), QStringLiteral("Wallpaper")}),
            // Notifications heads the Sound/Focus section
            // (frame f-1486 grouping, Dec 23 audit).
            group(QString(), {QStringLiteral("Notifications"), QStringLiteral("Sound"),
                              QStringLiteral("Focus"),
                              QStringLiteral("Screen Time"), QStringLiteral("Lock Screen"),
                              QStringLiteral("Privacy"), QStringLiteral("Security"),
                              QStringLiteral("Users"), QStringLiteral("Family")}),
            group(QString(), {QStringLiteral("Internet Accounts"),
                              QStringLiteral("Passwords & Keys"), QStringLiteral("Apps"),
                              QStringLiteral("Devices"), QStringLiteral("VPN")}),
            group(QString(), {QStringLiteral("Keyboard"), QStringLiteral("Trackpad"),
                              QStringLiteral("Mouse"),
                              QStringLiteral("Printers & Scanners"),
                              QStringLiteral("Advanced")})};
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
    // used by screenshot QA). Unknown names fall back to General (frame).
    QString want = qEnvironmentVariable("GLASS_SETTINGS_PANE");
    for (const QString& a : QCoreApplication::arguments())
        if (a.startsWith(QStringLiteral("--pane="))) want = a.mid(7);
    for (const QString& pane : panes())
        if (pane.compare(want, Qt::CaseInsensitive) == 0) return pane;
    return QStringLiteral("General");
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
        {"Appearance › Auto appearance", "auto dark light theme andhera roshni mode appearance schedule sunset"},
        {"Menu Bar › Add Controls", "add controls control centre center menu bar widgets customize"},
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
        {"Wallpaper › Desktop picture", "wallpaper desktop picture background tasveer"},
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
        {"Energy › Power profile", "energy battery low power mode profile saver bijli"},
        {"Sound › Balance", "sound balance left right speaker awaz"},
        {"Bluetooth › Discoverable timeout", "bluetooth discoverable timeout visible"},
        {"Printers & Scanners › Default printer", "printer default cups print"},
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
    if (q.isEmpty()) return {};
    // Rank: label prefix, then label contains, then keyword contains.
    QStringList first, second, third;
    for (const Row& row : rows) {
        const QString label = QString::fromUtf8(row.label);
        const QString fl = fold(label), fk = fold(QString::fromUtf8(row.keys));
        if (fl.startsWith(q)) first.append(label);
        else if (fl.contains(q)) second.append(label);
        else if (fk.contains(q)) third.append(label);
    }
    QStringList hits;
    for (const QString& label : first + second + third)
        if (!hits.contains(label)) hits.append(label);
    return hits;
}


// --- pkexec hardening -----------------------------------------------------
// pkexec and the tool it runs as root must never be PATH-resolved
// from the inherited environment: a user-writable directory early
// in PATH (~/.local/bin in many session setups) could shadow
// pkexec itself (a fake administrator prompt harvesting the
// password) or the root tool (sh/systemctl/pacman/...). Both are
// resolved only in trusted system directories, the root shell
// gets a fixed PATH, and pkexec runs with a sanitized
// environment (no LD_*/interpreter hooks; only what the polkit
// agent needs to reach the session). The one exception mirrors
// the gatedTestRoot temp allowance: a PATH-resolved binary under
// a temp dir is accepted ONLY when the fake-tool test harness
// explicitly opts in with GLASS_SETTINGS_TEST_HARNESS=1 (the
// harnesses cannot write /usr/bin). Mere absence of a trusted
// binary never enables it: on a system where polkit was removed,
// a planted /tmp/pkexec early in PATH must not become the
// "administrator prompt". A home-directory shadow is never
// accepted either way.
static const QString kTrustedPath = QStringLiteral(
    "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin");
static bool inTrustedDir(const QString& path) {
    const QString dir = QFileInfo(path).absolutePath();
    for (const QString& d : kTrustedPath.split(QLatin1Char(':')))
        if (dir == d) return true;
    return false;
}
static QString trustedExe(const QString& name) {
    if (name.contains(QLatin1Char('/'))) {
        const QFileInfo fi(name);
        if (!fi.isAbsolute() || !fi.isExecutable())
            return QString();
        if (inTrustedDir(name)) return name;
        // Already-resolved harness fake (e.g. balooctl path
        // handed to runCapture): canonical temp only, opt-in
        // only -- a home shadow path is never honoured.
        if (qEnvironmentVariable("GLASS_SETTINGS_TEST_HARNESS")
            == QStringLiteral("1")) {
            const QString canon = fi.canonicalFilePath();
            for (const QString& base : {QStringLiteral("/tmp/"),
                                        QStringLiteral("/var/tmp/"),
                                        QStringLiteral("/dev/shm/")})
                if (canon.startsWith(base)) return canon;
        }
        return QString();
    }
    // Fake-tool harness (temp dirs only, explicit opt-in only,
    // see above): with the flag set a temp-dir fake wins even
    // over a real trusted binary -- systemctl/busctl exist on
    // every CI box, so trusted-first would silently bypass the
    // fakes the harnesses assert on. Without the flag a temp
    // shadow is never consulted at all.
    if (qEnvironmentVariable("GLASS_SETTINGS_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found =
            QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            for (const QString& base : {QStringLiteral("/tmp/"),
                                        QStringLiteral("/var/tmp/"),
                                        QStringLiteral("/dev/shm/")})
                if (canon.startsWith(base)) return canon;
        }
    }
    for (const QString& d : kTrustedPath.split(QLatin1Char(':'))) {
        const QString cand = d + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
static bool pkexecIsHarnessFake() {
    const QString pk = trustedExe(QStringLiteral("pkexec"));
    return pk.startsWith(QStringLiteral("/tmp/"))
        || pk.startsWith(QStringLiteral("/var/tmp/"))
        || pk.startsWith(QStringLiteral("/dev/shm/"));
}
// Security batch92 (shell+Store batch91 twin): pin the
// session runtime/bus. trustedToolEnv kept inherited
// XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS and
// sanitizedPkexecEnv copied them -- a planted value
// (environment.d import, dbus activation, systemctl --user
// set-environment) steered systemctl/busctl --user,
// wpctl/pactl, secret-tool and the pkexec polkit-agent
// lookup at a fake session bus/runtime (fake unit/audio/
// keyring state, fake success). logind always creates
// /run/user/<uid> with the user bus at <runtime>/bus, so
// pin exactly that; absent canonical dir = no logind
// session to trust, remove both fail-closed.
static void pinSessionBusEnv(QProcessEnvironment& env) {
    const QString runtime = QStringLiteral("/run/user/%1")
        .arg(static_cast<qulonglong>(getuid()));
    if (QFileInfo(runtime).isDir()) {
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), runtime);
        env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                   QStringLiteral("unix:path=") + runtime
                       + QStringLiteral("/bus"));
    } else {
        env.remove(QStringLiteral("XDG_RUNTIME_DIR"));
        env.remove(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));
    }
}

// Display env for pkexec (security batch93): DISPLAY,
// WAYLAND_DISPLAY and XAUTHORITY were copied verbatim, so a
// planted value steered the polkit agent / root tool at an
// attacker display (fake prompt surface, X11 keylogging of the
// password) or an attacker cookie file. Validate multi-seat-
// safe (any display number, never pinned to :0/wayland-0):
// WAYLAND_DISPLAY only as a bare wayland-N whose socket exists
// in the canonical /run/user/<uid>; DISPLAY only as local :N
// (optional .screen) with /tmp/.X11-unix/X<N> present;
// XAUTHORITY only as a canonical owned regular file under the
// runtime dir or ~/.Xauthority. Anything else is dropped
// (fail-closed: agent falls back, never a planted display).
static bool displaySocketExists(const QString& path) {
    struct stat st;
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISSOCK(st.st_mode);
}
static bool allDigits(const QString& s) {
    if (s.isEmpty()) return false;
    for (const QChar c : s)
        if (!c.isDigit()) return false;
    return true;
}
static QString canonicalRuntimeDir() {
    return QStringLiteral("/run/user/")
        + QString::number(::getuid());
}
static QString validatedWaylandDisplay(const QString& v) {
    const QString prefix = QStringLiteral("wayland-");
    if (!v.startsWith(prefix)
        || !allDigits(v.mid(prefix.size())))
        return QString();
    return displaySocketExists(canonicalRuntimeDir()
                               + QLatin1Char('/') + v)
        ? v : QString();
}
static QString validatedDisplay(const QString& v) {
    if (!v.startsWith(QLatin1Char(':'))) return QString();
    const QString rest = v.mid(1);
    const int dot = rest.indexOf(QLatin1Char('.'));
    const QString num = dot < 0 ? rest : rest.left(dot);
    if (!allDigits(num)
        || (dot >= 0 && !allDigits(rest.mid(dot + 1))))
        return QString();
    return displaySocketExists(
               QStringLiteral("/tmp/.X11-unix/X") + num)
        ? v : QString();
}
static QString validatedXauthority(const QString& v) {
    const QFileInfo fi(v);
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty() || !fi.isFile()) return QString();
    struct stat st;
    if (::stat(canon.toUtf8().constData(), &st) != 0
        || !S_ISREG(st.st_mode) || st.st_uid != ::getuid())
        return QString();
    if (canon.startsWith(canonicalRuntimeDir()
                         + QLatin1Char('/')))
        return canon;
    const struct passwd* pw = ::getpwuid(::getuid());
    if (pw && pw->pw_dir
        && canon == QString::fromUtf8(pw->pw_dir)
                        + QStringLiteral("/.Xauthority"))
        return canon;
    return QString();
}
static void insertValidatedDisplayEnv(QProcessEnvironment& env) {
    const QString wayland = validatedWaylandDisplay(
        qEnvironmentVariable("WAYLAND_DISPLAY"));
    if (!wayland.isEmpty())
        env.insert(QStringLiteral("WAYLAND_DISPLAY"), wayland);
    const QString display = validatedDisplay(
        qEnvironmentVariable("DISPLAY"));
    if (!display.isEmpty())
        env.insert(QStringLiteral("DISPLAY"), display);
    const QString xauth = validatedXauthority(
        qEnvironmentVariable("XAUTHORITY"));
    if (!xauth.isEmpty())
        env.insert(QStringLiteral("XAUTHORITY"), xauth);
}

static QProcessEnvironment sanitizedPkexecEnv() {
    QProcessEnvironment env;
    // Harness fake pkexec (temp dir): keep the harness PATH
    // reachable for its stub tools. A trusted pkexec always
    // gets the fixed PATH alone.
    env.insert(QStringLiteral("PATH"),
               pkexecIsHarnessFake()
                   ? kTrustedPath + QLatin1Char(':')
                         + qEnvironmentVariable("PATH")
                   : kTrustedPath);
    // Only what the polkit authentication agent needs to find
    // the session/display; everything else (LD_PRELOAD,
    // PYTHONPATH, session-bus steering beyond the address
    // itself, ...) is dropped.
    insertValidatedDisplayEnv(env);
    for (const char* key : {"XDG_RUNTIME_DIR",
                            "DBUS_SESSION_BUS_ADDRESS", "LANG",
                            "LC_ALL"}) {
        const QString v = qEnvironmentVariable(key);
        if (!v.isEmpty()) env.insert(QLatin1String(key), v);
    }
    pinSessionBusEnv(env);
    return env;
}
// Rewrite a pkexec invocation in place: exe becomes the trusted
// pkexec, args[0] the trusted absolute tool, and a root `sh -c`
// script gets the fixed PATH before anything else runs. False =
// refuse to run (honest error at the call site, never a
// PATH-resolved fallback).
static bool hardenPkexec(QString& exe, QStringList& args) {
    const QString pk = trustedExe(QStringLiteral("pkexec"));
    if (pk.isEmpty() || args.isEmpty()) return false;
    const QString tool = trustedExe(args.first());
    if (tool.isEmpty()) return false;
    exe = pk;
    args[0] = tool;
    if ((tool.endsWith(QStringLiteral("/sh"))
         || tool.endsWith(QStringLiteral("/bash")))
        && args.size() >= 3
        && args.at(1) == QStringLiteral("-c"))
        args[2] = QStringLiteral("PATH=") + kTrustedPath
            + (pkexecIsHarnessFake()
                   ? QLatin1Char(':')
                         + qEnvironmentVariable("PATH")
                   : QString())
            + QStringLiteral("; export PATH; ") + args.at(2);
    return true;
}

// Secret-bearing / privileged / system-mutating tools (batch22
// P1-3, extended Dec 20 keepalive -- security batch28 residual:
// the non-listed tools were still PATH-resolved). nmcli receives
// the Wi-Fi password on stdin (--ask) and can read saved secrets;
// checkupdates/pacman/flatpak/fwupdmgr decide update/install
// claims; systemctl/busctl/timedatectl/resolvectl/cupsctl/
// powerprofilesctl/kscreen-doctor/brightnessctl mutate system
// state through polkit/D-Bus; firewall-cmd/ufw/nft are the
// firewall; cryptsetup/efibootmgr/snapper/timeshift read or
// steer disk/boot/snapshot state; bluetoothctl pairs devices;
// getent steers account identity into privileged writes;
// secret-tool reads the keyring; parecord captures the
// microphone; geoclue-where-am-i reports location; wayvnc is
// baked into a user unit as the screen-sharing server. None of
// them may be PATH-resolved -- a ~/.local/bin shadow early in
// PATH would harvest a secret or fake a privileged result.
// They resolve through trustedExe only (same temp-dir harness
// exception as pkexec), and run with a fixed trusted PATH so
// their own child lookups (checkupdates -> fakeroot/pacman)
// cannot be shadowed either; loader/interpreter hooks are
// stripped for the same reason. Absent from trusted dirs =
// honest refusal, never a PATH fallback. Security batch54
// extends this to the accessibility/helper launches that were
// still PATH-resolved (orca, spd-say/espeak, xdg-open,
// whisper-cli, notify-send, eviacam, glass-help, password /
// account / pairing / disk managers, balooctl, glass-installer
// and the remaining run() helpers id/ip/net/xdg-mime/
// xdg-settings/avahi-browse/pgrep): a ~/.local/bin shadow ran
// as the screen reader/head pointer, was baked into autostart
// entries, systemd units and the live-captions script, and
// could fake the CUPS/help launch -- same class as the tools
// above, so they resolve through trustedExe only and launch
// with trustedToolEnv. Generated shell scripts pin the fixed
// trusted PATH so their bare coreutils/tool calls cannot be
// shadowed either.
static bool trustedOnlyTool(const QString& program) {
    return program == QStringLiteral("nmcli")
        || program == QStringLiteral("checkupdates")
        || program == QStringLiteral("pacman")
        || program == QStringLiteral("systemctl")
        || program == QStringLiteral("busctl")
        || program == QStringLiteral("firewall-cmd")
        || program == QStringLiteral("ufw")
        || program == QStringLiteral("nft")
        || program == QStringLiteral("timedatectl")
        || program == QStringLiteral("cupsctl")
        || program == QStringLiteral("cryptsetup")
        || program == QStringLiteral("flatpak")
        || program == QStringLiteral("bluetoothctl")
        || program == QStringLiteral("getent")
        || program == QStringLiteral("resolvectl")
        || program == QStringLiteral("powerprofilesctl")
        || program == QStringLiteral("efibootmgr")
        || program == QStringLiteral("snapper")
        || program == QStringLiteral("secret-tool")
        || program == QStringLiteral("timeshift")
        || program == QStringLiteral("kscreen-doctor")
        || program == QStringLiteral("brightnessctl")
        || program == QStringLiteral("parecord")
        || program == QStringLiteral("fwupdmgr")
        || program == QStringLiteral("wayvnc")
        || program == QStringLiteral("geoclue-where-am-i")
        || program == QStringLiteral("pactl")
        || program == QStringLiteral("wpctl")
        || program == QStringLiteral("parec")
        || program == QStringLiteral("pkill")
        || program == QStringLiteral("lpstat")
        || program == QStringLiteral("lpoptions")
        || program == QStringLiteral("upower")
        || program == QStringLiteral("testparm")
        || program == QStringLiteral("ss")
        || program == QStringLiteral("orca")
        || program == QStringLiteral("spd-say")
        || program == QStringLiteral("espeak-ng")
        || program == QStringLiteral("espeak")
        || program == QStringLiteral("xdg-open")
        || program == QStringLiteral("whisper-cli")
        || program == QStringLiteral("notify-send")
        || program == QStringLiteral("eviacam")
        || program == QStringLiteral("glass-help")
        || program == QStringLiteral("glass-passwords")
        || program == QStringLiteral("kwalletmanager6")
        || program == QStringLiteral("kwalletmanager5")
        || program == QStringLiteral("seahorse")
        || program == QStringLiteral("gnome-secrets")
        || program == QStringLiteral("balooctl6")
        || program == QStringLiteral("balooctl")
        || program == QStringLiteral("glass-installer")
        || program == QStringLiteral("kcmshell6")
        || program == QStringLiteral("systemsettings")
        || program == QStringLiteral("gnome-control-center")
        || program == QStringLiteral("bluedevil-wizard")
        || program == QStringLiteral("glass-settings")
        || program == QStringLiteral("partitionmanager")
        || program == QStringLiteral("gparted")
        || program == QStringLiteral("avahi-browse")
        || program == QStringLiteral("pgrep")
        || program == QStringLiteral("id")
        || program == QStringLiteral("ip")
        || program == QStringLiteral("net")
        || program == QStringLiteral("xdg-mime")
        || program == QStringLiteral("xdg-settings")
        || program == QStringLiteral("pipewire")
        || program == QStringLiteral("kdeconnect-cli")
        || program == QStringLiteral("keyd")
        || program == QStringLiteral("vdirsyncer")
        || program == QStringLiteral("uxplay");
}
static bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
// Security batch87: flatpak env-redirect strip (mirrors
// batch86 Store stripFlatpakRedirect). trustedToolEnv kept
// FLATPAK_*/XDG_DATA_HOME/HOME, so a planted session redirect
// (user manager environment.d import, dbus activation) steered
// the Privacy permission ledger (flatpak permission-list/set/
// reset) at an attacker-prepared installation/permission
// store -- the pane would show/edit a fake ledger while the
// portal kept using the real one. Applied only when the
// launched exe is flatpak, so other trusted tools keep their
// session env. Tradeoff (batch83/84/86 class): a custom
// XDG_DATA_HOME/FLATPAK_USER_DIR installation is ignored here.
static void stripSettingsFlatpakRedirect(
        QProcessEnvironment& env) {
    for (const char* key : {"FLATPAK_USER_DIR",
                            "FLATPAK_SYSTEM_DIR",
                            "FLATPAK_CONFIG_DIR",
                            "FLATPAK_RUN_DIR",
                            "FLATPAK_SYSTEM_CACHE_DIR",
                            "XDG_DATA_HOME"})
        env.remove(QLatin1String(key));
    if (const passwd* pw = getpwuid(getuid());
        pw && pw->pw_dir && pw->pw_dir[0])
        env.insert(QStringLiteral("HOME"),
                   QString::fromUtf8(pw->pw_dir));
}

// Display env for trusted (non-pkexec) launches (security
// batch95; batch93 did pkexec only): DISPLAY/WAYLAND_DISPLAY/
// XAUTHORITY were inherited verbatim, so a planted session
// value steered glass-passwords/kwallet/seahorse/Settings at
// an attacker compositor/X server (screen + keystroke capture
// of the vault) or attacker cookie. Validate multi-seat-safe
// (any display number): WAYLAND_DISPLAY only bare wayland-N
// with socket in canonical /run/user/<uid>; DISPLAY only
// local :N[.screen] with /tmp/.X11-unix/X<N>; XAUTHORITY only
// canonical uid-owned regular file under runtime or
// ~/.Xauthority. Else dropped fail-closed (GUI launch fails
// honest, never on a planted display). LANDING: batch93 adds
// the same validator for pkexec in Settings/Store -- keep ONE
// copy per file at hand-merge.
static bool displaySocketExists95(const QString& path) {
    struct stat st;
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISSOCK(st.st_mode);
}
static bool allDigits95(const QString& s) {
    if (s.isEmpty()) return false;
    for (const QChar c : s)
        if (!c.isDigit()) return false;
    return true;
}
static QString canonicalRuntimeDir95() {
    return QStringLiteral("/run/user/")
        + QString::number(::getuid());
}
static QString validatedWaylandDisplay95(const QString& v) {
    const QString prefix = QStringLiteral("wayland-");
    if (!v.startsWith(prefix)
        || !allDigits95(v.mid(prefix.size())))
        return QString();
    return displaySocketExists95(canonicalRuntimeDir95()
                                 + QLatin1Char('/') + v)
        ? v : QString();
}
static QString validatedDisplay95(const QString& v) {
    if (!v.startsWith(QLatin1Char(':'))) return QString();
    const QString rest = v.mid(1);
    const int dot = rest.indexOf(QLatin1Char('.'));
    const QString num = dot < 0 ? rest : rest.left(dot);
    if (!allDigits95(num)
        || (dot >= 0 && !allDigits95(rest.mid(dot + 1))))
        return QString();
    return displaySocketExists95(
               QStringLiteral("/tmp/.X11-unix/X") + num)
        ? v : QString();
}
static QString validatedXauthority95(const QString& v) {
    const QFileInfo fi(v);
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty() || !fi.isFile()) return QString();
    struct stat st;
    if (::stat(canon.toUtf8().constData(), &st) != 0
        || !S_ISREG(st.st_mode) || st.st_uid != ::getuid())
        return QString();
    if (canon.startsWith(canonicalRuntimeDir95()
                         + QLatin1Char('/')))
        return canon;
    const struct passwd* pw = ::getpwuid(::getuid());
    if (pw && pw->pw_dir
        && canon == QString::fromUtf8(pw->pw_dir)
                        + QStringLiteral("/.Xauthority"))
        return canon;
    return QString();
}
static void insertValidatedDisplayEnv95(QProcessEnvironment& env) {
    for (const char* key : {"DISPLAY", "WAYLAND_DISPLAY",
                            "XAUTHORITY"})
        env.remove(QLatin1String(key));
    const QString wayland = validatedWaylandDisplay95(
        qEnvironmentVariable("WAYLAND_DISPLAY"));
    if (!wayland.isEmpty())
        env.insert(QStringLiteral("WAYLAND_DISPLAY"), wayland);
    const QString display = validatedDisplay95(
        qEnvironmentVariable("DISPLAY"));
    if (!display.isEmpty())
        env.insert(QStringLiteral("DISPLAY"), display);
    const QString xauth = validatedXauthority95(
        qEnvironmentVariable("XAUTHORITY"));
    if (!xauth.isEmpty())
        env.insert(QStringLiteral("XAUTHORITY"), xauth);
}

// Security batch98: XDG_DATA_DIRS/XDG_CONFIG_DIRS steering.
// Trusted launches include xdg-open/gio (shell + Settings),
// which resolve .desktop handlers, mimeapps and autostart
// entries through these dirs -- a planted user-writable entry
// (/tmp/evil, ~/.local/share is XDG_DATA_HOME by design and
// stays) first in the list shadows the packaged handler, so
// its Exec runs on a trusted open. Keep only system entries
// (/usr, /etc/xdg, flatpak exports); drop relative, .. and
// user-writable entries. None left = remove the key, so the
// spec default (/usr/local/share:/usr/share, /etc/xdg) applies.
static void sanitizeXdgDirs(QProcessEnvironment& env) {
    for (const char* key : {"XDG_DATA_DIRS", "XDG_CONFIG_DIRS"}) {
        if (!env.contains(QLatin1String(key))) continue;
        QStringList kept;
        for (const QString& e :
             env.value(QLatin1String(key))
                 .split(QLatin1Char(':'), Qt::SkipEmptyParts)) {
            const bool sys =
                e == QStringLiteral("/usr")
                || e.startsWith(QStringLiteral("/usr/"))
                || e == QStringLiteral("/etc/xdg")
                || e.startsWith(QStringLiteral("/etc/xdg/"))
                || e == QStringLiteral(
                       "/var/lib/flatpak/exports/share")
                || e.startsWith(QStringLiteral(
                       "/var/lib/flatpak/exports/share/"));
            if (sys && !e.contains(QStringLiteral("/../"))
                && !e.endsWith(QStringLiteral("/..")))
                kept << e;
        }
        if (kept.isEmpty())
            env.remove(QLatin1String(key));
        else
            env.insert(QLatin1String(key),
                       kept.join(QLatin1Char(':')));
    }
}
static QProcessEnvironment trustedToolEnv(const QString& exe) {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    // Security batch96: LOCPATH/NLSPATH join the scrub list
    // (batch96 shell list) -- glibc setlocale()/catgets()
    // load locale archives/message catalogs from those
    // dirs, so a planted user-writable path would steer
    // locale/catalog parsing inside trusted launches.
    // LANG/LC_ALL stay (name only; i18n).
    // Security batch99: BROWSER joins the scrub list
    // (batch99 shell list) -- xdg-open execs $BROWSER
    // as a command for URLs, so a planted value would
    // steer trusted URL opens to an arbitrary command.
    // Default-browser choice unaffected: unset BROWSER
    // falls back to the mimeapps.list handler.
    // Security batch100: AT_SPI_BUS_ADDRESS and
    // SPEECHD_ADDRESS/HOST/PORT join the scrub list
    // (batch100 shell list) -- orca/spd-say are trusted
    // launches carrying screen/notification/selected
    // text; a planted a11y-bus or speech-server address
    // would steer that text to a fake registry/server.
    // Unset, both use session defaults.
    // Security batch101 (shell list): LOCPATH/NLSPATH join the scrub
    // list. Every trusted launch is a glibc process:
    // LOCPATH steers setlocale to user-writable locale
    // definitions (a planted locale redefines e.g. the
    // yes/no expressions and date/number formats trusted
    // tools parse/print), NLSPATH steers catgets message
    // catalogs. LANG/LC_ALL/LANGUAGE/TZ are legit user
    // settings and stay; unset, system locales/catalogs
    // are used. EDITOR/VISUAL/PAGER family judged not
    // scrubbed here: no man/less/sudoedit/systemctl-edit
    // consumer, piped output never pages, and konsole/
    // glass-terminal/glass-code launches legitimately
    // carry the user's editor/pager preference.
    // Security batch102 (shell list): GCONV_PATH/CHARSETALIASDIR join
    // the scrub list. Every trusted launch is a glibc
    // process: GCONV_PATH steers iconv_open to user-writable
    // gconv modules (a planted gconv-modules + .so is loaded
    // into the trusted process on first iconv conversion --
    // same class as LD_*/GLIBC_TUNABLES), CHARSETALIASDIR
    // steers the charset.alias file iconv resolves names
    // through. XCURSOR_PATH/XKB_CONFIG_ROOT/LANG/LC_ALL/TZ
    // are legit user settings (cursor theme, keyboard
    // layout data, locale, timezone) and stay; unset,
    // system gconv modules/aliases are used.
    // Security batch104: interpreter steering env joins the
    // scrub list (Store list, batch103 candidate). Trusted
    // launches include Python tools (orca, firewall-cmd/ufw,
    // powerprofilesctl) and xdg-open handlers: PYTHONPATH/
    // PYTHONHOME/PYTHONSTARTUP, PERL5LIB/PERL5OPT, RUBYLIB/
    // RUBYOPT and NODE_OPTIONS let a planted session value
    // load user-writable code into them. Unset, interpreters
    // use their system library paths.
    // Security batch105: JVM + breakpoint hook env joins the
    // scrub list. JAVA_TOOL_OPTIONS/_JAVA_OPTIONS/
    // JDK_JAVA_OPTIONS are read by every JVM launch (a planted
    // -javaagent loads user-writable code into a Java xdg-open
    // handler / Store-launched app); PYTHONBREAKPOINT names an
    // imported callable breakpoint() invokes in Python trusted
    // tools (orca, firewall-cmd/ufw, powerprofilesctl).
    // OPENSSL_CONF/OPENSSL_MODULES are batch79 pile, not here.
    // Security batch74: Qt plugin/QML import paths and
    // GLIBC_TUNABLES join the scrub list (batch73 shell
    // list). Session scripts unset them at login, but a
    // value reaching this app's env afterwards (user
    // manager environment.d import, dbus activation) must
    // not ride into trusted launches -- a user-writable
    // QT_PLUGIN_PATH/QML2_IMPORT_PATH shadows packaged Qt
    // plugins/QML imports inside the launched app.
    // Security batch94: audio-server redirect env joins the
    // scrub list. PULSE_SERVER/PULSE_CLIENTCONFIG/PULSE_COOKIE
    // and PIPEWIRE_REMOTE/PIPEWIRE_RUNTIME_DIR steer wpctl/
    // pactl/pw-record/parecord at a fake audio server (fake
    // volume/mute/module success, mic capture to an attacker
    // remote), bypassing the batch91/92 runtime pin;
    // PIPEWIRE_CONFIG_DIR/PIPEWIRE_MODULE_DIR steer libpipewire
    // client config/module loading at planted files. Unset
    // falls back to the real session audio server.
    // Security batch97: GTK/GIO module-loading env joins
    // the scrub list (the GTK twin of batch73/74 Qt plugin
    // paths). GIO_MODULE_DIR/GIO_EXTRA_MODULES load .so
    // extensions into every GIO process (seahorse/gnome-
    // secrets vault, secret-tool, flatpak, xdg-open GTK
    // handlers), GTK_PATH/GTK_EXE_PREFIX/GTK_DATA_PREFIX
    // and GTK_IM_MODULE_FILE steer GTK module/theme/IM
    // loading, GDK_PIXBUF_MODULE_FILE/MODULEDIR name
    // pixbuf loader .so files, GSETTINGS_SCHEMA_DIR
    // steers compiled-schema lookup -- a user-writable
    // dir planted in the session env would run code
    // inside trusted launches. GTK_THEME stays (name
    // only; theming), unset falls back to system dirs.
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS",
                            "JAVA_TOOL_OPTIONS",
                            "_JAVA_OPTIONS", "JDK_JAVA_OPTIONS",
                            "PYTHONBREAKPOINT",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "CHECKUPDATES_DB", "CHECKUPDATES_DIFF",
                            // Security batch88: planted
                            // system-bus redirect must not
                            // steer timedatectl/systemctl/
                            // nmcli/bluetoothctl and friends
                            // at a fake bus; unset falls
                            // back to the fixed system
                            // socket. Session-bus address
                            // is legit per-session, kept.
                            "DBUS_SYSTEM_BUS_ADDRESS",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR",
                            "QT_PLUGIN_PATH",
                            "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "PULSE_SERVER",
                            "PULSE_CLIENTCONFIG",
                            "PULSE_COOKIE", "PIPEWIRE_REMOTE",
                            "PIPEWIRE_RUNTIME_DIR",
                            "PIPEWIRE_CONFIG_DIR",
                            "PIPEWIRE_MODULE_DIR",
"GIO_MODULE_DIR", "GIO_EXTRA_MODULES",
                            "GTK_PATH", "GTK_EXE_PREFIX",
                            "GTK_DATA_PREFIX",
                            "GTK_IM_MODULE_FILE",
                            "GDK_PIXBUF_MODULE_FILE",
                            "GDK_PIXBUF_MODULEDIR",
                            "GSETTINGS_SCHEMA_DIR",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "LOCPATH", "NLSPATH", "BROWSER",
                            "AT_SPI_BUS_ADDRESS",
                            "SPEECHD_ADDRESS", "SPEECHD_HOST",
                            "SPEECHD_PORT", "GCONV_PATH",
                            "CHARSETALIASDIR"})
        env.remove(QLatin1String(key));
    if (exe == QStringLiteral("flatpak")
        || exe.endsWith(QStringLiteral("/flatpak")))
        stripSettingsFlatpakRedirect(env);
    insertValidatedDisplayEnv95(env);
    sanitizeXdgDirs(env);
    env.insert(QStringLiteral("PATH"),
               exeIsHarnessFake(exe)
                   ? kTrustedPath + QLatin1Char(':')
                         + qEnvironmentVariable("PATH")
                   : kTrustedPath);
    pinSessionBusEnv(env);
    return env;
}
// Detached launch with the scrubbed trusted env (batch54):
// The static QProcess detached launch inherits the full session
// env, so LD_PRELOAD/BASH_ENV rode into orca/eviacam/xdg-open/
// glass-help and friends. Session env (display/bus) is kept by
// trustedToolEnv; loader/shell hooks and PATH are not.
static bool startTrustedDetached(const QString& exe,
                                 const QStringList& args) {
    if (exe.isEmpty()) return false;
    QProcess p;
    p.setProcessEnvironment(trustedToolEnv(exe));
    p.setProgram(exe);
    p.setArguments(args);
    qint64 pid = 0;
    return p.startDetached(&pid);
}

// Root-install without a user-writable staging file (TOCTOU): the
// old pattern wrote content to a predictable cache path and let
// pkexec `install` it by pathname, so any same-user process could
// swap the file (or plant a symlink) between the write and the
// administrator prompt and have root install attacker content --
// systemd units and polkit rules included. Content now travels as
// an argv value into the root shell, which writes it to a root-owned
// mktemp sibling in the destination directory, chmods, and renames
// atomically. No pathname in a user-writable directory is ever
// re-opened by root. Contents are small config text (well under
// the per-argument limit); secrets never travel this way (stdin).
static const QString kRootInstallFn = QStringLiteral(
    "vi(){ d=$1; m=$2; c=$3; mkdir -p \"$(dirname \"$d\")\" "
    "|| return 1; t=$(mktemp \"$d.vision.XXXXXX\") || return 1; "
    "printf %s \"$c\" > \"$t\" && chmod \"$m\" \"$t\" "
    "&& mv -f \"$t\" \"$d\" || { rm -f \"$t\"; return 1; }; }; ");
static QStringList rootInstallArgs(const QString& content,
                                   const QString& dest,
                                   const QString& mode
                                   = QStringLiteral("0644")) {
    return {QStringLiteral("sh"), QStringLiteral("-c"),
            kRootInstallFn
                + QStringLiteral("vi \"$2\" \"$3\" \"$1\""),
            QStringLiteral("sh"), content, dest, mode};
}

// --- command runner -------------------------------------------------------
void SettingsBackend::run(const QString& program, const QStringList& args,
                          int timeoutMs, const QString& missingHint,
                          CmdCallback cb, const QByteArray& stdinData) {
    // Batch54: every runner program is trusted-only now (the
    // list above documents the classes; no PATH fallback for
    // id/ip/net/xdg-mime/xdg-settings or anything else).
    Q_UNUSED(trustedOnlyTool(program))
    const bool trustedOnly = true;
    QString exe = trustedExe(program);
    QStringList runArgs = args;
    const bool privileged =
        program == QStringLiteral("pkexec");
    // Never invoke cb synchronously inside run(): callers set
    // busy flags around the call and a re-entrant settle
    // (busy=true -> emit -> cb -> busy=false) churned state
    // inside onToggled. Defer every immediate result.
    auto defer = [this, cb](const CmdResult& r) {
        QTimer::singleShot(0, this, [cb, r] { cb(r); });
    };
    if (privileged && GlassWallpaper::adminPromptInFlight()) {
        CmdResult r;
        r.error = tr("Another administrator approval is "
                     "already waiting — answer or cancel that "
                     "prompt first, then try again.");
        defer(r);
        return;
    }
    if (privileged && !hardenPkexec(exe, runArgs)) {
        // Never fall back to a PATH-resolved pkexec/root tool.
        CmdResult r;
        r.error = tr("pkexec or the administrator tool it would "
                     "run was not found in a trusted system "
                     "directory, so this change was not attempted. %1")
                      .arg(missingHint);
        defer(r);
        return;
    }
    if (exe.isEmpty()) {
        CmdResult r;
        if (trustedOnly) {
            // Fail honest: a PATH shadow is not a substitute for
            // the system tool, especially with a secret on stdin.
            r.error = tr("%1 was not found in a trusted system "
                         "directory, so this was not attempted. %2")
                          .arg(program, missingHint);
        } else {
            Q_UNUSED(missingHint)
            r.error = tr("This setting is unavailable on this computer.");
        }
        defer(r);
        return;
    }
    // A tool must never echo a stdin secret (Wi-Fi password,
    // chpasswd line) back into the pane/log via stdout/stderr:
    // redact every stdin line (and its after-':' secret part)
    // from captured output before any caller sees it.
    auto redact = [stdinData](QString text) {
        for (const QByteArray& line : stdinData.split('\n')) {
            const QString secret =
                QString::fromUtf8(line).trimmed();
            if (secret.size() >= 4)
                text.replace(secret, QStringLiteral("••••"));
            const int colon = secret.indexOf(QLatin1Char(':'));
            if (colon >= 0 && secret.size() - colon - 1 >= 4)
                text.replace(secret.mid(colon + 1),
                             QStringLiteral("••••"));
        }
        return text;
    };
    auto* proc = new QProcess(this);
    if (privileged)
        proc->setProcessEnvironment(sanitizedPkexecEnv());
    else if (trustedOnly)
        proc->setProcessEnvironment(trustedToolEnv(exe));
    if (privileged) GlassWallpaper::adminPromptInFlight() = true;
    auto done = std::make_shared<bool>(false);
    auto finish = [this, proc, done, cb, privileged](CmdResult r) {
        if (*done) return;
        *done = true;
        if (privileged) GlassWallpaper::adminPromptInFlight() = false;
        proc->deleteLater();
        cb(r);
    };
    QTimer::singleShot(timeoutMs, proc,
            [proc, finish, program, timeoutMs, redact] {
        proc->kill();
        CmdResult r;
        r.out = redact(QString::fromUtf8(proc->readAllStandardOutput()));
        r.err = redact(QString::fromUtf8(proc->readAllStandardError()));
        r.error = tr("This is taking too long. Try again.");
        finish(r);
    });
    connect(proc, &QProcess::finished, this,
            [proc, finish, program, redact](int exitCode, QProcess::ExitStatus status) {
        CmdResult r;
        r.out = redact(QString::fromUtf8(proc->readAllStandardOutput()));
        r.err = redact(QString::fromUtf8(proc->readAllStandardError()));
        r.exitCode = exitCode;
        r.ok = (status == QProcess::NormalExit && exitCode == 0);
        if (!r.ok) {
            const QString detail = !r.err.trimmed().isEmpty() ? r.err.trimmed()
                                                              : r.out.trimmed();
            r.error = detail.isEmpty()
                ? tr("The change could not be completed.")
                : detail;
        }
        finish(r);
    });
    connect(proc, &QProcess::errorOccurred, this,
            [finish, program](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return; // finished/timeout cover the rest
        CmdResult r;
        r.error = tr("This setting is unavailable on this computer.");
        finish(r);
    });
    if (stdinData.isEmpty())
        proc->setStandardInputFile(QProcess::nullDevice());
    proc->start(exe, runArgs);
    if (!stdinData.isEmpty()) {
        // Secrets (chpasswd input) travel on the pipe, never argv
        // and never a staged file root re-opens by pathname.
        proc->write(stdinData);
        proc->closeWriteChannel();
    }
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
    if (password.contains(QLatin1Char('\n'))
        || password.contains(QLatin1Char('\r'))) {
        // --ask reads one line from stdin; a line break would
        // truncate the secret and feed the rest to nmcli as a
        // second prompt answer.
        m_wifiError = tr("Wi-Fi passwords cannot contain a line break.");
        emit wifiChanged(); return;
    }
    m_wifiBusy = true; m_wifiError.clear(); emit wifiChanged();
    // Password on stdin via --ask, never argv (world-readable in
    // /proc/<pid>/cmdline for the whole connect).
    QStringList args;
    if (!password.isEmpty()) args << QStringLiteral("--ask");
    args << QStringLiteral("device") << QStringLiteral("wifi")
         << QStringLiteral("connect") << ssid;
    run(QStringLiteral("nmcli"), args, 45000, kNmHint,
        [this](const CmdResult& r) {
        m_wifiBusy = false;
        if (!r.ok) m_wifiError = r.error;
        emit wifiChanged();
        refreshWifi(false);
    }, password.isEmpty() ? QByteArray()
                          : password.toUtf8() + '\n');
}
void SettingsBackend::connectWifiOptions(const QString& ssid,
        const QString& password, const QString& security,
        bool remember, bool hidden) {
    if (m_wifiBusy || ssid.isEmpty()) return;
    if (password.contains(QLatin1Char('\n'))
        || password.contains(QLatin1Char('\r'))) {
        m_wifiError = tr("Wi-Fi passwords cannot contain a line break.");
        emit wifiChanged(); return;
    }
    if (security == tr("WPA2 Enterprise")) {
        m_wifiError = tr("WPA2 Enterprise needs an identity and "
            "certificate — set those up on the 802.1X page first; "
            "this form cannot join it yet.");
        emit wifiChanged(); return;
    }
    if (security == tr("None") && !password.isEmpty()) {
        m_wifiError = tr("Security is None (open network) but a "
            "password was entered — clear the password or pick "
            "WPA2/WPA3 Personal.");
        emit wifiChanged(); return;
    }
    if (security != tr("None") && password.isEmpty()) {
        m_wifiError = tr("Enter the password for this %1 network.")
                          .arg(security);
        emit wifiChanged(); return;
    }
    m_wifiBusy = true; m_wifiError.clear(); emit wifiChanged();
    // Password on stdin via --ask, never argv (see connectWifi).
    QStringList args;
    if (!password.isEmpty()) args << QStringLiteral("--ask");
    args << QStringLiteral("device") << QStringLiteral("wifi")
         << QStringLiteral("connect") << ssid;
    if (hidden) args << QStringLiteral("hidden") << QStringLiteral("yes");
    run(QStringLiteral("nmcli"), args, 45000, kNmHint,
        [this, ssid, remember, hidden](const CmdResult& r) {
        if (!r.ok) {
            m_wifiBusy = false; m_wifiError = r.error;
            emit wifiChanged(); refreshWifi(false); return;
        }
        // Joined. Now write remember/hidden onto the saved profile
        // (nmcli names it after the SSID) so the toggles are the
        // profile's real autoconnect/hidden flags, not a preference.
        run(QStringLiteral("nmcli"),
            {QStringLiteral("-t"), QStringLiteral("-f"),
             QStringLiteral("NAME,UUID,TYPE"),
             QStringLiteral("connection"), QStringLiteral("show")},
            10000, kNmHint,
            [this, ssid, remember, hidden](const CmdResult& r2) {
            QString uuid;
            if (r2.ok)
                for (const QString& line :
                     r2.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                    const QStringList f = splitTerse(line);
                    if (f.size() >= 3 && f.at(0) == ssid
                        && f.at(2) == QStringLiteral("802-11-wireless"))
                        uuid = f.at(1);
                }
            if (uuid.isEmpty()) {
                m_wifiBusy = false;
                m_wifiError = tr("Joined %1, but your Remember "
                    "and Hidden choices could not be saved.")
                    .arg(ssid);
                emit wifiChanged(); refreshWifi(false); return;
            }
            nmModifyMany(
                {{uuid, QStringLiteral("connection.autoconnect"),
                  remember ? QStringLiteral("yes")
                           : QStringLiteral("no")},
                 {uuid, QStringLiteral("802-11-wireless.hidden"),
                  hidden ? QStringLiteral("yes")
                         : QStringLiteral("no")}},
                [this](const QString& writeError) {
                m_wifiBusy = false;
                if (!writeError.isEmpty())
                    // Raw tool text stays out of the pane
                    // (BackendError grammar): one human line.
                    Q_UNUSED(writeError);
                    m_wifiError = tr("Joined, but your Remember "
                        "and Hidden choices could not be saved.");
                emit wifiChanged(); refreshWifi(false);
            });
        });
    }, password.isEmpty() ? QByteArray()
                          : password.toUtf8() + '\n');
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
// Security batch1110: no Bluetooth radio at all (bluez-utils
// absent, or no controller) is not a failure to silence one --
// airplane mode can still be on. Anything else unreadable is
// unknown, never a guessed off.
static bool btNoRadio(const QString& out, const QString& err,
                      const QString& error) {
    return out.contains(QStringLiteral("No default controller"))
        || err.contains(QStringLiteral("No default controller"))
        || error.contains(QStringLiteral(
               "was not found in a trusted system directory"));
}
void SettingsBackend::readBluetoothWake() {
    // /sys/class/bluetooth/hci*/device/power/wakeup: "enabled" lets
    // a paired device wake the machine from suspend. No adapter
    // exposing the file = unknown, never a guessed off.
    m_btWakeKnown = false; m_btWake = false;
    QDir bt(sysRootDir() + QStringLiteral("/class/bluetooth"));
    for (const QString& e :
         bt.entryList({QStringLiteral("hci*")},
                      QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile f(bt.filePath(e)
                + QStringLiteral("/device/power/wakeup"));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QString v = QString::fromUtf8(f.readAll()).trimmed();
        if (v == QStringLiteral("enabled")
            || v == QStringLiteral("disabled")) {
            m_btWakeKnown = true;
            if (v == QStringLiteral("enabled")) m_btWake = true;
        }
    }
}
void SettingsBackend::refreshBluetooth() {
    readBluetoothWake();
    readBtPairingAgent();
    readBtAudio();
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
        m_btPairable = r.out.contains(QStringLiteral("Pairable: yes"))
                ? QStringLiteral("yes")
            : r.out.contains(QStringLiteral("Pairable: no"))
                ? QStringLiteral("no") : QString();
        readBtPairingAgent();
        // "DiscoverableTimeout: 0x000000b4 (180)" — seconds in parens.
        m_btDiscTimeout = -1;
        static const QRegularExpression discRe(
            QStringLiteral("DiscoverableTimeout:\\s*0x[0-9a-fA-F]+\\s*\\((\\d+)\\)"));
        const auto discMatch = discRe.match(r.out);
        if (discMatch.hasMatch())
            m_btDiscTimeout = discMatch.captured(1).toInt();
        m_btAlias.clear();
        for (const QString& line : r.out.split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (t.startsWith(QStringLiteral("Controller ")))
                // "Controller AA:BB:CC:DD:EE:FF (public)"
                m_btAddress = t.mid(11).section(
                    QLatin1Char(' '), 0, 0).trimmed();
            else if (t.startsWith(QStringLiteral("Name:")))
                m_btController = t.mid(5).trimmed();
            else if (t.startsWith(QStringLiteral("Alias:")))
                m_btAlias = t.mid(6).trimmed();
        }
        if (m_btAlias.isEmpty()) m_btAlias = m_btController;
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
        [this, on](const CmdResult& r) {
        m_btBusy = false;
        QString fail = btFailure(r.ok, r.out, r.err, r.error);
        // bluetoothctl exits 0 and only prints "succeeded" on success;
        // anything else is shown verbatim rather than assumed on/off.
        if (fail.isEmpty() &&
            !r.out.contains(QStringLiteral("succeeded")))
            fail = r.out.trimmed().isEmpty()
                ? tr("bluetoothctl did not confirm power %1.")
                      .arg(on ? tr("on") : tr("off"))
                : r.out.trimmed();
        if (!fail.isEmpty()) m_btError = fail;
        emit bluetoothChanged();
        refreshBluetooth(); // toggle settles on re-read state
    });
}
void SettingsBackend::setBluetoothDiscoverable(bool on) {
    if (m_btBusy) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    run(QStringLiteral("bluetoothctl"), {QStringLiteral("discoverable"),
        on ? QStringLiteral("on") : QStringLiteral("off")}, 10000, kBtHint,
        [this, on](const CmdResult& r) {
        m_btBusy = false;
        QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (fail.isEmpty() &&
            !r.out.contains(QStringLiteral("succeeded")))
            fail = r.out.trimmed().isEmpty()
                ? tr("bluetoothctl did not confirm discoverable %1.")
                      .arg(on ? tr("on") : tr("off"))
                : r.out.trimmed();
        if (!fail.isEmpty()) m_btError = fail;
        emit bluetoothChanged();
        refreshBluetooth(); // toggle settles on re-read state
    });
}
void SettingsBackend::setBluetoothPairable(bool on) {
    if (m_btBusy) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    run(QStringLiteral("bluetoothctl"), {QStringLiteral("pairable"),
        on ? QStringLiteral("on") : QStringLiteral("off")}, 10000, kBtHint,
        [this, on](const CmdResult& r) {
        m_btBusy = false;
        QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (fail.isEmpty() &&
            !r.out.contains(QStringLiteral("succeeded")))
            fail = r.out.trimmed().isEmpty()
                ? tr("bluetoothctl did not confirm pairable %1.")
                      .arg(on ? tr("on") : tr("off"))
                : r.out.trimmed();
        if (!fail.isEmpty()) m_btError = fail;
        emit bluetoothChanged();
        refreshBluetooth(); // toggle settles on re-read state
    });
}
void SettingsBackend::setBluetoothDiscoverableTimeout(int seconds) {
    if (m_btBusy || seconds < 0) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    run(QStringLiteral("bluetoothctl"),
        {QStringLiteral("discoverable-timeout"), QString::number(seconds)},
        10000, kBtHint, [this, seconds](const CmdResult& r) {
        QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (fail.isEmpty() &&
            !r.out.contains(QStringLiteral("succeeded")))
            fail = r.out.trimmed().isEmpty()
                ? tr("bluetoothctl did not confirm the discoverable "
                     "timeout.")
                : r.out.trimmed();
        if (!fail.isEmpty()) {
            m_btBusy = false; m_btError = fail;
            emit bluetoothChanged();
            refreshBluetooth();
            return;
        }
        // Re-read the controller: the picker settles on the timeout
        // BlueZ reports, and a mismatch is named, not snapped back.
        run(QStringLiteral("bluetoothctl"), {QStringLiteral("show")},
            8000, kBtHint, [this, seconds](const CmdResult& r2) {
            m_btBusy = false;
            static const QRegularExpression re(QStringLiteral(
                "DiscoverableTimeout:\\s*0x[0-9a-fA-F]+\\s*\\((\\d+)\\)"));
            const auto match = re.match(r2.out);
            if (match.hasMatch()) {
                m_btDiscTimeout = match.captured(1).toInt();
                if (m_btDiscTimeout != seconds)
                    m_btError = tr("Discoverable timeout is %1s, not "
                                   "the %2s requested.")
                                    .arg(m_btDiscTimeout).arg(seconds);
            }
            emit bluetoothChanged();
            refreshBluetooth();
        });
    });
}
// Parse `bluetoothctl info <addr>` into the details map. Battery is
// -1 when the device does not report it — never shown as 0%.
static QVariantMap parseBtInfo(const QString& address, const QString& out) {
    QVariantMap m;
    m[QStringLiteral("address")] = address.toUpper();
    m[QStringLiteral("name")] = QString();
    QString alias;
    m[QStringLiteral("paired")] = false;
    m[QStringLiteral("bonded")] = false;
    m[QStringLiteral("trusted")] = false;
    m[QStringLiteral("connected")] = false;
    m[QStringLiteral("batteryPercent")] = -1;
    for (const QString& raw : out.split(QLatin1Char('\n'))) {
        const QString t = raw.trimmed();
        auto yes = [&t](const char* key) {
            return t.startsWith(QLatin1String(key)) &&
                   t.endsWith(QStringLiteral("yes"));
        };
        if (t.startsWith(QStringLiteral("Name:")))
            m[QStringLiteral("name")] = t.mid(5).trimmed();
        else if (t.startsWith(QStringLiteral("Alias:")))
            alias = t.mid(6).trimmed();
        else if (yes("Paired:")) m[QStringLiteral("paired")] = true;
        else if (yes("Bonded:")) m[QStringLiteral("bonded")] = true;
        else if (yes("Trusted:")) m[QStringLiteral("trusted")] = true;
        else if (yes("Connected:")) m[QStringLiteral("connected")] = true;
        else if (t.startsWith(QStringLiteral("Battery Percentage:"))) {
            static const QRegularExpression re(
                QStringLiteral("\\((\\d+)\\)"));
            const auto match = re.match(t);
            if (match.hasMatch())
                m[QStringLiteral("batteryPercent")] =
                    match.captured(1).toInt();
        }
    }
    // Alias is the name shown on this computer (what a rename
    // sets); the device-reported Name is only the fallback.
    if (!alias.isEmpty())
        m[QStringLiteral("name")] = alias;
    if (m[QStringLiteral("name")].toString().isEmpty())
        m[QStringLiteral("name")] = address.toUpper();
    return m;
}
// PipeWire card for a Bluetooth device: bluez_card.<ADDR with
// underscores>. `pactl list cards` blocks carry Name:/Active
// Profile: lines; the label is "" when no such card exists (device
// disconnected or not audio) — never a guessed profile.
static QString btCardName(const QString& address) {
    QString a = address.toUpper();
    a.replace(QLatin1Char(':'), QLatin1Char('_'));
    return QStringLiteral("bluez_card.") + a;
}
static QString parseBtAudioProfile(const QString& out,
                                   const QString& address) {
    const QString card = btCardName(address);
    bool inCard = false;
    for (const QString& raw : out.split(QLatin1Char('\n'))) {
        const QString t = raw.trimmed();
        if (t.startsWith(QStringLiteral("Name:")))
            inCard = t.mid(5).trimmed() == card;
        else if (inCard
                 && t.startsWith(QStringLiteral("Active Profile:"))) {
            const QString profile = t.mid(15).trimmed();
            if (profile.startsWith(QStringLiteral("a2dp")))
                return QStringLiteral("High quality (A2DP)");
            if (profile.startsWith(QStringLiteral("headset"))
                || profile.startsWith(QStringLiteral("handsfree"))
                || profile.startsWith(QStringLiteral("hfp"))
                || profile.startsWith(QStringLiteral("hsp")))
                return QStringLiteral("Calls (HFP)");
            return profile; // off/other shown verbatim
        }
    }
    return QString();
}
static const QString kPactlHint = QStringLiteral(
    "Install pipewire-pulse (it is in the Vision package list) "
    "for Bluetooth audio profiles.");
void SettingsBackend::refreshBluetoothDevice(const QString& address) {
    static const QRegularExpression addrRe(
        QStringLiteral("^[0-9A-Fa-f]{2}(:[0-9A-Fa-f]{2}){5}$"));
    if (m_btBusy || !addrRe.match(address).hasMatch()) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    run(QStringLiteral("bluetoothctl"), {QStringLiteral("info"), address},
        8000, kBtHint, [this, address](const CmdResult& r) {
        m_btBusy = false;
        const QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (!fail.isEmpty()) {
            m_btDetails.clear(); m_btError = fail;
        } else if (!r.out.contains(QStringLiteral("Device "))) {
            m_btDetails.clear();
            m_btError = r.out.trimmed().isEmpty()
                ? tr("bluetoothctl reported no device %1.").arg(address)
                : r.out.trimmed();
        } else {
            m_btDetails = parseBtInfo(address, r.out);
        }
        // Audio profile rides along: a missing pactl/card clears
        // the label without masking the BlueZ read above.
        m_btAudioProfile.clear();
        run(QStringLiteral("pactl"),
            {QStringLiteral("list"), QStringLiteral("cards")},
            8000, kPactlHint, [this, address](const CmdResult& r2) {
            if (r2.ok)
                m_btAudioProfile =
                    parseBtAudioProfile(r2.out, address);
            emit bluetoothChanged();
        });
        emit bluetoothChanged();
    });
}
void SettingsBackend::setBluetoothAudioProfile(
        const QString& address, const QString& label) {
    static const QRegularExpression addrRe(
        QStringLiteral("^[0-9A-Fa-f]{2}(:[0-9A-Fa-f]{2}){5}$"));
    const QString profile = label == tr("High quality (A2DP)")
            ? QStringLiteral("a2dp-sink")
        : label == tr("Calls (HFP)")
            ? QStringLiteral("headset-head-unit") : QString();
    if (!addrRe.match(address).hasMatch() || profile.isEmpty()) {
        m_btError = tr("Unknown Bluetooth audio profile: %1")
                        .arg(label);
        emit bluetoothChanged();
        return;
    }
    if (m_btBusy) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    run(QStringLiteral("pactl"),
        {QStringLiteral("set-card-profile"), btCardName(address),
         profile},
        10000, kPactlHint,
        [this, address, label](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        run(QStringLiteral("pactl"),
            {QStringLiteral("list"), QStringLiteral("cards")},
            8000, kPactlHint,
            [this, address, label, setError](const CmdResult& r2) {
            m_btBusy = false;
            m_btAudioProfile = r2.ok
                ? parseBtAudioProfile(r2.out, address) : QString();
            if (!setError.isEmpty()) m_btError = setError;
            else if (m_btAudioProfile != label)
                m_btError = tr(
                    "Audio profile was set to %1, but PipeWire "
                    "still reports %2.")
                    .arg(label, m_btAudioProfile.isEmpty()
                                    ? tr("no audio card for this "
                                         "device")
                                    : m_btAudioProfile);
            emit bluetoothChanged();
        });
    });
}
void SettingsBackend::setBluetoothWake(bool on) {
    if (m_btBusy) return;
    QStringList paths;
    QDir bt(sysRootDir() + QStringLiteral("/class/bluetooth"));
    for (const QString& e :
         bt.entryList({QStringLiteral("hci*")},
                      QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString f = bt.filePath(e)
            + QStringLiteral("/device/power/wakeup");
        if (QFile::exists(f)) paths << f;
    }
    if (paths.isEmpty()) {
        m_btError = tr("No Bluetooth adapter exposes a wakeup "
            "switch (/sys/class/bluetooth/hci*/device/power/wakeup), "
            "so wake-from-suspend cannot be set on this machine.");
        emit bluetoothChanged(); return;
    }
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    // One pkexec for every adapter; paths are enumerated from sysfs
    // here and passed as arguments, never interpolated into the
    // script text.
    QStringList args{QStringLiteral("sh"), QStringLiteral("-c"),
        QStringLiteral("v=$1; shift; for f; do printf %s \"$v\" "
                       "> \"$f\" || exit 1; done"),
        QStringLiteral("sh"),
        on ? QStringLiteral("enabled") : QStringLiteral("disabled")};
    args += paths;
    run(QStringLiteral("pkexec"), args, 120000,
        tr("Install polkit (it is in the Vision package list) so "
           "Settings can ask for administrator approval."),
        [this, on](const CmdResult& r) {
        m_btBusy = false;
        const QString setError = r.ok ? QString() : r.error;
        readBluetoothWake();
        if (!setError.isEmpty()) m_btError = setError;
        else if (!m_btWakeKnown || m_btWake != on)
            m_btError = tr("Bluetooth wake was turned %1, but the "
                "adapter still reports %2.")
                .arg(on ? tr("on") : tr("off"),
                     m_btWakeKnown ? (m_btWake ? tr("enabled")
                                               : tr("disabled"))
                                   : tr("unknown"));
        emit bluetoothChanged();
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
        QStringLiteral("remove"), QStringLiteral("trust"),
        QStringLiteral("untrust")};
    if (m_btBusy || !allowed.contains(verb) || address.isEmpty()) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    // Pairing may wait on the other device confirming; give it longer.
    // There is no pairing agent UI yet, so a confirmation-code pairing
    // will time out here and say so exactly (see README gap).
    run(QStringLiteral("bluetoothctl"), {verb, address},
        verb == QStringLiteral("pair") ? 30000 : 20000, kBtHint,
        [this, verb, address](const CmdResult& r) {
        const QString fail = btFailure(r.ok, r.out, r.err, r.error);
        if (!fail.isEmpty()) {
            m_btBusy = false; m_btError = fail;
            emit bluetoothChanged();
            refreshBluetooth();
            return;
        }
        // Confirm by re-reading the device, not by trusting exit 0:
        // bluetoothctl prints success lines inconsistently per verb.
        run(QStringLiteral("bluetoothctl"),
            {QStringLiteral("info"), address}, 8000, kBtHint,
            [this, verb, address](const CmdResult& r2) {
            m_btBusy = false;
            const bool known =
                r2.out.contains(QStringLiteral("Device "));
            const QVariantMap d = known ? parseBtInfo(address, r2.out)
                                        : QVariantMap();
            if (known) m_btDetails = d;
            QString mismatch;
            if (verb == QStringLiteral("connect") &&
                !d.value(QStringLiteral("connected")).toBool())
                mismatch = tr("%1 did not connect.").arg(address);
            else if (verb == QStringLiteral("disconnect") &&
                     d.value(QStringLiteral("connected")).toBool())
                mismatch = tr("%1 is still connected.").arg(address);
            else if (verb == QStringLiteral("pair") &&
                     !d.value(QStringLiteral("paired")).toBool())
                mismatch = tr("%1 did not pair.").arg(address);
            else if (verb == QStringLiteral("trust") &&
                     !d.value(QStringLiteral("trusted")).toBool())
                mismatch = tr("%1 was not trusted.").arg(address);
            else if (verb == QStringLiteral("untrust") &&
                     d.value(QStringLiteral("trusted")).toBool())
                mismatch = tr("%1 is still trusted.").arg(address);
            else if (verb == QStringLiteral("remove") && known &&
                     d.value(QStringLiteral("paired")).toBool())
                mismatch = tr("%1 is still paired.").arg(address);
            if (verb == QStringLiteral("remove") && !known)
                m_btDetails.clear(); // forgotten: BlueZ no longer knows it
            if (!mismatch.isEmpty()) m_btError = mismatch;
            emit bluetoothChanged();
            refreshBluetooth();
        });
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
// Balance via pactl (PipeWire's PulseAudio compat): wpctl has no
// per-channel balance. "Volume: front-left: 32768 /  50% / -18.06 dB,
// front-right: ..." — balance is R/(L+R), 0.5 = centred. A missing
// pactl only clears the balance, never the wpctl volume state.
static bool parseBalance(const QString& out, double& balance,
                         double& leftPct, double& rightPct) {
    static const QRegularExpression re(QStringLiteral(
        "(\\d+(?:\\.\\d+)?)%"));
    const auto matches = re.globalMatch(out);
    QList<double> pcts;
    for (const auto& m : matches) pcts.append(m.captured(1).toDouble());
    if (pcts.size() < 2) return false;
    leftPct = pcts.at(0); rightPct = pcts.at(1);
    balance = (leftPct + rightPct) > 0
        ? rightPct / (leftPct + rightPct) : 0.5;
    return true;
}
void SettingsBackend::readBalance(std::function<void()> done) {
    run(QStringLiteral("pactl"),
        {QStringLiteral("get-sink-volume"),
         QStringLiteral("@DEFAULT_SINK@")}, 8000,
        QStringLiteral("Install libpulse (pactl) for balance; volume "
                       "and devices work without it."),
        [this, done](const CmdResult& r) {
        double bal = -1, l = 0, rr = 0;
        if (r.ok && parseBalance(r.out, bal, l, rr)) {
            m_outputBalance = bal; m_balanceError.clear();
        } else {
            m_outputBalance = -1;
            m_balanceError = r.ok
                ? tr("pactl gave no channel volumes: %1")
                      .arg(r.out.trimmed())
                : r.error;
        }
        emit soundChanged();
        if (done) done();
    });
}
void SettingsBackend::setOutputBalance(double v) {
    v = qBound(0.0, v, 1.0);
    if (m_soundBusy) return;
    m_soundBusy = true; m_balanceError.clear(); emit soundChanged();
    // Read the current channel total first so balancing preserves
    // overall loudness instead of resetting volume to a fixed level.
    run(QStringLiteral("pactl"),
        {QStringLiteral("get-sink-volume"),
         QStringLiteral("@DEFAULT_SINK@")}, 8000,
        QStringLiteral("Install libpulse (pactl) for balance."),
        [this, v](const CmdResult& r) {
        double bal = 0, l = 0, rr = 0;
        if (!r.ok || !parseBalance(r.out, bal, l, rr)) {
            m_soundBusy = false;
            m_balanceError = r.ok
                ? tr("pactl gave no channel volumes: %1")
                      .arg(r.out.trimmed())
                : r.error;
            emit soundChanged(); return;
        }
        const double total = qMax(1.0, l + rr);
        const int newL = qRound(total * (1.0 - v));
        const int newR = qRound(total * v);
        run(QStringLiteral("pactl"),
            {QStringLiteral("set-sink-volume"),
             QStringLiteral("@DEFAULT_SINK@"),
             QString::number(newL) + QStringLiteral("%"),
             QString::number(newR) + QStringLiteral("%")}, 8000,
            QStringLiteral("Install libpulse (pactl) for balance."),
            [this, v](const CmdResult& r2) {
            if (!r2.ok) {
                m_soundBusy = false; m_balanceError = r2.error;
                emit soundChanged(); return;
            }
            readBalance([this, v] {
                m_soundBusy = false;
                if (m_outputBalance >= 0 &&
                    qAbs(m_outputBalance - v) > 0.03)
                    m_balanceError =
                        tr("Balance settled at %1, not the %2 "
                           "requested.")
                            .arg(m_outputBalance, 0, 'f', 2)
                            .arg(v, 0, 'f', 2);
                emit soundChanged();
                refreshVolumes(false); // volume readout follows too
            });
        });
    });
}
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
                readBalance({}); readSpatial({});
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
                readBalance({}); readSpatial({});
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

// Spatial audio: PipeWire's PulseAudio compat implements
// module-virtual-surround-sink (HRIR virtual surround for
// headphones). On = module loaded as sink glass-spatial and made
// the default; off = previous default restored, module unloaded.
// State is only ever what `pactl list short modules` re-reads.
void SettingsBackend::readSpatial(std::function<void()> done) {
    run(QStringLiteral("pactl"),
        {QStringLiteral("list"), QStringLiteral("short"),
         QStringLiteral("modules")},
        8000, kPactlHint, [this, done](const CmdResult& r) {
        m_spatialKnown = r.ok;
        m_spatial = false; m_spatialModule.clear();
        if (r.ok)
            for (const QString& line :
                 r.out.split(QLatin1Char('\n'))) {
                const QStringList f = line.split(QLatin1Char('\t'));
                if (f.size() >= 3 && f.at(1)
                        == QStringLiteral("module-virtual-surround-sink")
                    && f.at(2).contains(
                           QStringLiteral("glass-spatial"))) {
                    m_spatial = true; m_spatialModule = f.at(0);
                }
            }
        emit soundChanged();
        if (done) done();
    });
}
void SettingsBackend::setSpatialAudio(bool on) {
    if (m_soundBusy) return;
    m_soundBusy = true; m_soundError.clear(); emit soundChanged();
    auto settle = [this, on](const QString& setError) {
        readSpatial([this, on, setError] {
            m_soundBusy = false;
            if (!setError.isEmpty()) m_soundError = setError;
            else if (!m_spatialKnown || m_spatial != on)
                m_soundError = tr("Spatial audio was turned %1, "
                    "but pactl still reports the virtual-surround "
                    "module %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_spatialKnown
                             ? (m_spatial ? tr("loaded")
                                          : tr("not loaded"))
                             : tr("unknown"));
            emit soundChanged();
            refreshVolumes(true); // default sink list follows
        });
    };
    if (!on) {
        auto unload = [this, settle] {
            if (m_spatialModule.isEmpty()) { settle(QString()); return; }
            run(QStringLiteral("pactl"),
                {QStringLiteral("unload-module"), m_spatialModule},
                8000, kPactlHint,
                [settle](const CmdResult& r) {
                    settle(r.ok ? QString() : r.error); });
        };
        if (m_prevSink.isEmpty()
            || m_prevSink == QStringLiteral("glass-spatial")) {
            unload(); return;
        }
        run(QStringLiteral("pactl"),
            {QStringLiteral("set-default-sink"), m_prevSink},
            8000, kPactlHint,
            [unload](const CmdResult&) { unload(); });
        return;
    }
    run(QStringLiteral("pactl"),
        {QStringLiteral("get-default-sink")}, 8000, kPactlHint,
        [this, settle](const CmdResult& r) {
        if (r.ok && r.out.trimmed()
                != QStringLiteral("glass-spatial"))
            m_prevSink = r.out.trimmed();
        run(QStringLiteral("pactl"),
            {QStringLiteral("load-module"),
             QStringLiteral("module-virtual-surround-sink"),
             QStringLiteral("sink_name=glass-spatial"),
             QStringLiteral("sink_properties=device.description="
                            "\"Vision Spatial\"")},
            10000, kPactlHint,
            [this, settle](const CmdResult& r2) {
            if (!r2.ok) { settle(r2.error); return; }
            run(QStringLiteral("pactl"),
                {QStringLiteral("set-default-sink"),
                 QStringLiteral("glass-spatial")},
                8000, kPactlHint,
                [settle](const CmdResult& r3) {
                    settle(r3.ok ? QString() : r3.error); });
        });
    });
}
void SettingsBackend::sampleInputLevel() {
    if (m_inputSampling) return;
    const QString exe = trustedExe(QStringLiteral("parecord"));
    if (exe.isEmpty()) {
        m_inputLevel = tr("parecord not installed");
        emit soundChanged(); return;
    }
    m_inputSampling = true;
    auto* proc = new QProcess(this);
    proc->setStandardInputFile(QProcess::nullDevice());
    // parecord captures the microphone and is a trustedOnlyTool,
    // but this direct launch bypasses run(): give it the same
    // trusted-tool environment run() would (fixed PATH, LD_*/
    // shell hooks stripped), never the full session env.
    proc->setProcessEnvironment(trustedToolEnv(exe));
    connect(proc, &QProcess::errorOccurred, this,
            [this, proc](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        // FailedToStart emits no finished() and the 700 ms
        // timer below is tied to proc, so without this the
        // sample was reported as "No microphone signal" -- a
        // claim about a microphone that was never sampled --
        // and the sampling flag stayed set until the timer.
        m_inputSampling = false;
        m_inputLevel = tr("Microphone unavailable: parecord "
                          "could not start");
        proc->deleteLater();
        emit soundChanged();
    });
    // Raw s16le mono 8 kHz from the default source; killed after
    // 700 ms and the peak of what arrived is the meter reading.
    // Binary output, so this cannot go through run() (QString).
    proc->start(exe, {QStringLiteral("--raw"),
                      QStringLiteral("--format=s16le"),
                      QStringLiteral("--rate=8000"),
                      QStringLiteral("--channels=1"),
                      QStringLiteral("--latency-msec=50")});
    QTimer::singleShot(700, proc, [this, proc] {
        proc->kill();
        proc->waitForFinished(1000);
        const QByteArray data = proc->readAllStandardOutput();
        const QString err = QString::fromUtf8(
            proc->readAllStandardError()).trimmed();
        proc->deleteLater();
        m_inputSampling = false;
        int peak = 0;
        for (int i = 0; i + 1 < data.size(); i += 2) {
            const qint16 v = qint16(quint8(data.at(i))
                | (quint16(quint8(data.at(i + 1))) << 8));
            peak = qMax(peak, qAbs(int(v)));
        }
        if (data.size() < 1600) { // under ~0.1s of audio
            m_inputLevel = err.isEmpty()
                ? tr("No microphone signal")
                : tr("Microphone unavailable: %1").arg(err);
        } else if (peak == 0) {
            m_inputLevel = tr("Silent");
        } else {
            const double db = 20.0 * std::log10(peak / 32768.0);
            m_inputLevel = tr("%1 dB peak")
                               .arg(QString::number(db, 'f', 0));
        }
        emit soundChanged();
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
        for (const QVariant& entry : m_backlights) {
            const QVariantMap m = entry.toMap();
            if (m.value(QStringLiteral("name")).toString() == name &&
                qAbs(m.value(QStringLiteral("percent")).toInt() -
                     percent) > 2) {
                m_displayError =
                    tr("Brightness is %1%, not the %2% requested.")
                        .arg(m.value(QStringLiteral("percent")).toInt())
                        .arg(percent);
                emit displayChanged();
            }
        }
        return;
    }
    if (!trustedExe(QStringLiteral("brightnessctl")).isEmpty()) {
        if (m_displayBusy) return;
        m_displayBusy = true; emit displayChanged();
        run(QStringLiteral("brightnessctl"),
            {QStringLiteral("-d"), name, QStringLiteral("set"),
             QString::number(percent) + QStringLiteral("%")}, 8000,
            QStringLiteral("Install brightnessctl."),
            [this, name, percent](const CmdResult& r) {
            m_displayBusy = false;
            if (!r.ok) m_displayError = r.error;
            emit displayChanged();
            refreshDisplay(); // slider settles on the value read back
            if (r.ok)
                for (const QVariant& entry : m_backlights) {
                    const QVariantMap m = entry.toMap();
                    if (m.value(QStringLiteral("name")).toString() ==
                            name &&
                        qAbs(m.value(QStringLiteral("percent"))
                                 .toInt() - percent) > 2) {
                        m_displayError = tr(
                            "Brightness is %1%, not the %2% requested.")
                            .arg(m.value(QStringLiteral("percent"))
                                     .toInt())
                            .arg(percent);
                        emit displayChanged();
                    }
                }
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
    // Identity comes from the uid, never $USER/$LOGNAME: this
    // name steers pkexec chpasswd (own-password change) and the
    // SDDM autologin User= line, so an inherited/forged
    // environment must not be able to aim either at another
    // account.
    if (const passwd* pw = getpwuid(getuid());
        pw && pw->pw_name && pw->pw_name[0])
        return QString::fromUtf8(pw->pw_name);
    return tr("(unknown)");
}
QString SettingsBackend::userDisplayName() const {
    // Person name for the sidebar, never the raw login: the
    // account's full name (GECOS) when set, else the login name.
    // Root (live/harness sessions) and unknown uids have no
    // person to name, so the sidebar shows its generic label
    // instead of leaking "root". userName() stays the uid-derived
    // login for the security-sensitive callers.
    const passwd* pw = getpwuid(getuid());
    if (!pw || !pw->pw_name || !pw->pw_name[0]
            || qstrcmp(pw->pw_name, "root") == 0)
        return QString();
    if (pw->pw_gecos && pw->pw_gecos[0]) {
        const QString full = QString::fromUtf8(pw->pw_gecos)
                                 .section(QLatin1Char(','), 0, 0)
                                 .trimmed();
        if (!full.isEmpty() && !full.contains(QLatin1Char('&')))
            return full;
    }
    return QString::fromUtf8(pw->pw_name);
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
    if (!m_firewallStatus.isEmpty()) return m_firewallStatus;
    // Before the first read lands, installed-tool detection is all
    // that can honestly be said (the read replaces this at startup).
    if (!trustedExe(QStringLiteral("firewall-cmd")).isEmpty())
        return tr("firewalld is installed — reading state…");
    if (!trustedExe(QStringLiteral("ufw")).isEmpty())
        return tr("ufw is installed — reading state…");
    if (!trustedExe(QStringLiteral("nft")).isEmpty())
        return tr("nftables is installed — reading state…");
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
    if (!m_governor.isEmpty()) return m_governor;
    QString g = readTextFile(sysRootDir() + QStringLiteral(
        "/devices/system/cpu/cpu0/cpufreq/scaling_governor"));
    return g.isEmpty() ? tr("Unknown") : g;
}
void SettingsBackend::readCpuGovernor() {
    const QString base = sysRootDir() + QStringLiteral(
        "/devices/system/cpu/cpu0/cpufreq/");
    m_governor = readTextFile(base
        + QStringLiteral("scaling_governor"));
    m_governorOptions = readTextFile(base
        + QStringLiteral("scaling_available_governors"))
        .split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (!m_governor.isEmpty()
        && !m_governorOptions.contains(m_governor))
        m_governorOptions.prepend(m_governor);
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
static QString trashDirPath() {
    const QString data = qEnvironmentVariable("XDG_DATA_HOME");
    return (data.isEmpty()
                ? QDir::homePath() + QStringLiteral("/.local/share")
                : data) + QStringLiteral("/Trash");
}
QString SettingsBackend::trashSize() const {
    QString p = trashDirPath();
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
// Apply tries a snapshot first, then pkexec pacman -Syu. Updates
// are never blocked (Pratik Dec 20): no snapshot tool, an
// unmounted /.snapshots (live session) or a failed snapshot still
// updates — but the status line then says plainly that it updated
// without a snapshot, never hides it.
QString SettingsBackend::snapshotStatus() const {
    if (!trustedExe(QStringLiteral("snapper")).isEmpty()) {
        // Live ISO: snapper + config ship, but /.snapshots is not a
        // mounted @snapshots subvolume, so creation cannot succeed.
        QFile mounts(gatedTestRoot("GLASS_SETTINGS_PROC_MOUNTS",
                                   QStringLiteral("/proc/mounts")));
        bool mounted = false;
        if (mounts.open(QIODevice::ReadOnly))
            for (const QByteArray& line : mounts.readAll().split('\n')) {
                const QList<QByteArray> f = line.split(' ');
                if (f.size() >= 2 && f[1] == "/.snapshots") mounted = true;
            }
        return mounted
            ? tr("Snapper found — a snapshot is taken before updating")
            : tr("No snapshot can be taken here (live session?) — updating still works, without a snapshot");
    }
    if (!trustedExe(QStringLiteral("timeshift")).isEmpty())
        return tr("Timeshift found — snapshots are not wired up yet, so updates apply without a snapshot");
    return tr("No snapshot tool found — updates still apply, without a snapshot");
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
// Restart verdict set, mirroring Store's isRestartPackage: exact
// kernel/core names only. isCorePackage above is the broader
// check-list "kernel/core" tag -- its bare "linux-" prefix also
// matches linux-firmware/-headers/-tools, so using it for the
// restart advice cried wolf on firmware/headers-only updates,
// while nvidia-lts/broadcom-wl (real restart earners) were
// missing from it and read "No restart needed".
static bool isRestartPackage(const QString& n) {
    static const QRegularExpression kernel(QStringLiteral(
        "^linux(-lts|-zen|-hardened|-rt|-rt-lts|-xanmod.*|-cachyos.*)?$"));
    return (kernel.match(n).hasMatch()
            && !n.endsWith(QStringLiteral("-headers")))
        || n == QStringLiteral("systemd") || n == QStringLiteral("glibc")
        || n == QStringLiteral("nvidia") || n == QStringLiteral("nvidia-lts")
        || n == QStringLiteral("nvidia-open")
        || n == QStringLiteral("nvidia-open-lts")
        || n == QStringLiteral("broadcom-wl")
        || n == QStringLiteral("virtualbox-host-modules-arch");
}
void SettingsBackend::checkSystemUpdates() {
    if (m_sysBusy) return;
    QString cu = trustedExe(QStringLiteral("checkupdates"));
    // checkupdates needs fakeroot; if it is absent (older live
    // image) fall back to pacman -Qu instead of surfacing
    // "Cannot find the fakeroot binary" as the update status.
    if (!cu.isEmpty()
        && trustedExe(QStringLiteral("fakeroot")).isEmpty())
        cu.clear();
    const QString pac = trustedExe(QStringLiteral("pacman"));
    if (cu.isEmpty() && pac.isEmpty()) {
        m_sysChecked = true; m_sysCheckFailed = true;
        m_sysUpdates.clear();
        m_sysStatus = tr("checkupdates/pacman was not found in a trusted system directory — system updates cannot be checked, nothing invented.")
            + restartLatchNote();
        emit systemUpdateChanged(); return;
    }
    m_sysBusy = true; m_sysChecking = true; m_sysCheckFailed = false;
    m_sysStatus = cu.isEmpty()
        ? tr("Checking with pacman -Qu (existing sync database, may be stale)…")
        : tr("Checking Arch repositories (read-only)…");
    emit systemUpdateChanged();
    // Parse + publish one check result. staleNote is set when the
    // network check (checkupdates) failed and this result came from
    // the local sync DB instead — labelled, never passed off fresh.
    auto finishCheck = [this](const CmdResult& r, bool none,
                              const QString& staleNote) {
        m_sysBusy = false; m_sysChecking = false;
        m_sysCheckFailed = false; m_sysChecked = true;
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
        m_sysStatus = (m_sysUpdates.isEmpty()
            ? tr("Vision is up to date — no Arch updates available.")
            : tr("%1 Arch update(s) available (%2 kernel/core). App updates also appear in the Store.")
                  .arg(m_sysUpdates.size()).arg(coreCount))
            + staleNote + restartLatchNote();
        emit systemUpdateChanged();
    };
    // Read-only check NEVER prompts (Pratik Dec 23: password
    // dialog at multiple areas / unprompted). /var/lib/pacman
    // perms are healed by tmpfiles + glass-store scriptlet;
    // if still unreadable, report honestly -- applying an
    // update (one explicit pkexec) repairs them.
    auto failCheck = [this](const QString& error) {
        m_sysBusy = false; m_sysChecking = false;
        m_sysChecked = true; m_sysCheckFailed = true;
        m_sysUpdates.clear();
        m_sysStatus = tr("Update check failed: %1").arg(error)
            + restartLatchNote();
        emit systemUpdateChanged();
    };
    run(cu.isEmpty() ? QStringLiteral("pacman") : QStringLiteral("checkupdates"),
        cu.isEmpty() ? QStringList{QStringLiteral("-Qu")} : QStringList{},
        120000, tr("pacman"),
        [this, cu, pac, finishCheck, failCheck](const CmdResult& r) {
            // checkupdates exits 2 = no updates, pacman -Qu exits 1
            // = no updates; run() marks both !ok. Judge by the real
            // exit code — the old code searched the error TEXT for
            // "exit 2", which run() never puts there, so every
            // up-to-date system reported "Update check failed"
            // (Pratik VM, Dec 20). Exit code alone is not enough
            // (security batch27): pacman also exits 1 on real
            // errors (missing/corrupt sync DB), printing the
            // reason to stderr — that must read as a failed
            // check, never "up to date" hiding security updates.
            // A genuine no-updates run prints nothing at all.
            const bool none = !r.ok
                && (cu.isEmpty() ? r.exitCode == 1 : r.exitCode == 2)
                && r.out.trimmed().isEmpty()
                && r.err.trimmed().isEmpty();
            if (r.ok || none) { finishCheck(r, none, QString()); return; }
            // Network check failed: fall back to the local sync DB
            // like the Store does, labelled possibly stale — a
            // failed check must not read as "up to date", but it
            // also must not hide updates already known locally.
            if (!cu.isEmpty() && !pac.isEmpty()) {
                const QString firstLine = r.error.trimmed()
                    .split(QLatin1Char('\n'), Qt::SkipEmptyParts)
                    .value(0).left(160);
                run(QStringLiteral("pacman"),
                    {QStringLiteral("-Qu")}, 30000, tr("pacman"),
                    [this, finishCheck, failCheck, firstLine](const CmdResult& r2) {
                        const bool none2 = !r2.ok && r2.exitCode == 1
                            && r2.out.trimmed().isEmpty()
                            && r2.err.trimmed().isEmpty();
                        if (r2.ok || none2) {
                            finishCheck(r2, none2,
                                tr(" (Network check failed: %1 — showing the local database, which may be stale.)")
                                    .arg(firstLine));
                            return;
                        }
                        failCheck(r2.error);
                    });
                return;
            }
            failCheck(r.error);
        });
}
// pacman apply-outcome parsing (security batch36): anchor to
// pacman's own line shapes, never a bare substring -- a hook or
// scriptlet description mentioning the phrase must not flip the
// verdict (suppress a restart claim / invent a holdback). The
// apply runs pacman with LC_ALL=C (below) so these English lines
// are what pacman actually prints under any session locale;
// without that, a non-English LANG silently broke batch35's
// honesty parsing and nothing-to-do read as "updated" again.
static bool hasExactLine(const QString& out, const QString& want) {
    for (const QString& line : out.split(QLatin1Char('\n')))
        if (line.trimmed() == want) return true;
    return false;
}
static int pacmanIgnoredCount(const QString& out) {
    int n = 0;
    for (const QString& line : out.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t.startsWith(QStringLiteral("warning: "))
                && t.contains(QStringLiteral(
                       ": ignoring package upgrade (")))
            ++n;
    }
    return n;
}

// Packages pacman actually applied, from its own anchored
// transaction lines "(n/m) upgrading <name> ...". The restart
// verdict must come from this set, not a blanket claim (Settings
// advised a kernel restart for an htop-only update) nor the
// pre-apply pending list alone (Store: a stale/empty list hid a
// kernel that really applied, and a listed kernel that was held
// back latched a restart that nothing earned). Empty or
// incomplete = output shape unknown/truncated; callers fall
// back to the conservative verdict, never "no restart".
struct PacmanApplied {
    QStringList names;
    // True only when every (n/m) phase in the output runs
    // 1..m with no gaps and ends at n==m. A partial set (Store
    // caps parse output at 4M chars; any truncation shape) can
    // hide a kernel in the unseen tail, so "no core package
    // seen" must not read as "no restart needed" (batch37).
    bool complete = false;
};
static PacmanApplied pacmanAppliedNames(const QString& out) {
    static const QRegularExpression re(QStringLiteral(
        "^\\((\\d+)/(\\d+)\\) (?:installing|upgrading|"
        "reinstalling|downgrading|removing) (\\S+)"));
    PacmanApplied applied;
    int prevN = 0, prevM = 0;
    bool gap = false;
    for (const QString& line : out.split(QLatin1Char('\n'))) {
        const auto m = re.match(line.trimmed());
        if (!m.hasMatch()) continue;
        const int n = m.captured(1).toInt();
        const int total = m.captured(2).toInt();
        // A new phase restarts at 1 only after the previous
        // phase reached its total; within a phase n steps by 1
        // under a constant total. Anything else = missing lines.
        if (n == 1) {
            if (prevM && prevN != prevM) gap = true;
        } else if (n != prevN + 1 || total != prevM) {
            gap = true;
        }
        if (n < 1 || total < n) gap = true;
        prevN = n; prevM = total;
        applied.names.append(m.captured(3));
    }
    applied.complete = !applied.names.isEmpty() && !gap
        && prevN == prevM;
    return applied;
}
void SettingsBackend::applySystemUpdates() {
    if (m_sysBusy) return;
    // Direct update: no check-first gate (Pratik Dec 20).
    const QString pk = trustedExe(QStringLiteral("pkexec"));
    const QString snapper = trustedExe(QStringLiteral("snapper"));
    if (pk.isEmpty()) {
        m_sysStatus = tr("pkexec is not installed — admin authorisation unavailable, update not applied.")
            + restartLatchNote();
        emit systemUpdateChanged(); return;
    }
    const QString pacman = trustedExe(QStringLiteral("pacman"));
    if (pacman.isEmpty()) {
        m_sysStatus = tr("pacman was not found in a trusted system directory — update not applied.")
            + restartLatchNote();
        emit systemUpdateChanged(); return;
    }
    // Updates are never blocked (Pratik Dec 20): live session or
    // missing snapshot still updates; snapshot is best-effort only.
    const bool canSnapshot = !snapper.isEmpty()
        && snapshotStatus().startsWith(tr("Snapper found —"));
    const QString sh = trustedExe(QStringLiteral("sh"));
    if (sh.isEmpty()) {
        m_sysStatus = tr("sh is not installed — snapshot and update cannot run as one authorised step, update not applied.")
            + restartLatchNote();
        emit systemUpdateChanged(); return;
    }
    m_sysBusy = true;
    m_sysStatus = canSnapshot
        ? tr("Authorise once: taking a pre-update snapshot, then updating the system (pacman -Syu)…")
        : tr("Authorise once: updating the system (pacman -Syu)…");
    emit systemUpdateChanged();
    // ONE pkexec for both steps. Two separate pkexec calls prompted
    // twice whenever polkit did not cache the first authorisation
    // (auth_admin without _keep). Fixed script, no user input
    // interpolated — tool paths arrive as positional parameters.
    // A snapshot failure does NOT stop the update (never blocked,
    // Pratik Dec 20); it leaves the vision-snapshot-failed marker
    // on stderr so the status can say the update ran without a
    // snapshot. Auth failure (e.g. live session, where pkexec
    // auth_admin has no usable password) fails before pacman
    // starts, so nothing is half-applied — VM proof still owed.
    run(QStringLiteral("pkexec"),
        {sh, QStringLiteral("-c"),
         canSnapshot
             ? QStringLiteral("\"$1\" -c root create --description 'Vision pre-update' "
                              "|| echo vision-snapshot-failed >&2; "
                              "LC_ALL=C exec \"$2\" -Syu --noconfirm")
             : QStringLiteral("LC_ALL=C exec \"$2\" -Syu --noconfirm"),
         QStringLiteral("sh"), snapper, pacman},
        3900000, tr("pkexec"),
        [this, canSnapshot](const CmdResult& r) {
            m_sysBusy = false;
            // The marker is how a failed snapshot survives into
            // the status: parsed on success AND failure, stripped
            // from anything shown (it is not user copy).
            const bool snapshotFailed = hasExactLine(
                r.err, QStringLiteral("vision-snapshot-failed"));
            const bool noSnapshot = !canSnapshot || snapshotFailed;
            if (!r.ok) {
                QString detail = r.error;
                detail.remove(QStringLiteral("vision-snapshot-failed"));
                detail = detail.trimmed();
                if (detail.isEmpty())
                    detail = tr("no message from the tool");
                // A failed transaction can still have applied
                // packages before the failure (kernel installed,
                // later scriptlet/hook failed): the restart
                // verdict must survive the failure, or the user
                // is never told the running kernel no longer
                // matches the installed one (batch38). Nothing
                // applied (auth failure) earns no claim; a
                // complete non-core set earns none either.
                const PacmanApplied applied =
                    pacmanAppliedNames(r.out);
                bool restart = !applied.names.isEmpty()
                    && !applied.complete;
                for (const QString& n : applied.names)
                    if (isRestartPackage(n)) restart = true;
                m_sysStatus = snapshotFailed
                    ? tr("System update failed: %1 No snapshot was taken either.")
                          .arg(detail)
                    : tr("System update failed: %1").arg(detail);
                if (restart) {
                    latchRestart();
                    m_sysStatus += tr(" Some packages were already applied before it failed. Restart to use the new kernel/core packages.");
                } else if (restartLatchActive()) {
                    // Failure applied nothing restart-worthy,
                    // but an earlier kernel restart is still
                    // pending: plain "failed" hid it (batch39;
                    // success paths already kept the note).
                    m_sysStatus += tr(" Restart to use the new kernel/core packages from an earlier update.");
                }
                emit systemUpdateChanged(); return;
            }
            // pacman exits 0 when there was nothing to apply
            // (direct apply has no check-first gate) and when
            // IgnorePkg holds packages back. Claiming "updated,
            // restart for the new kernel" in either shape is
            // dishonest: say what pacman actually did.
            const bool nothingToDo = hasExactLine(
                r.out, QStringLiteral("there is nothing to do"));
            const int ignored = pacmanIgnoredCount(r.out)
                + pacmanIgnoredCount(r.err);
            const QString latchNote = restartLatchNote();
            if (nothingToDo && ignored) {
                // Everything pending is IgnorePkg-held: pacman did
                // nothing, but the system is NOT up to date. Keep
                // the pending list/check state -- clearing them
                // hid held-back (possibly security) updates
                // behind an "already up to date" claim.
                m_sysStatus = tr("Nothing was updated — %1 package(s) were ignored per the pacman configuration and remain outdated.").arg(ignored)
                    + (snapshotFailed
                        ? tr(" No snapshot was taken either.")
                        : canSnapshot
                            ? tr(" A pre-update snapshot was taken.")
                            : QString())
                    + latchNote;
            } else if (nothingToDo) {
                m_sysUpdates.clear();
                m_sysChecked = true;
                m_sysStatus = tr("Already up to date — pacman found nothing to do, nothing was updated.")
                    + (snapshotFailed
                        ? tr(" No snapshot was taken either.")
                        : canSnapshot
                            ? tr(" A pre-update snapshot was taken.")
                            : QString())
                    + latchNote;
            } else {
                m_sysUpdates.clear();
                m_sysChecked = false;
                // Restart advice only when a kernel/core package
                // actually applied (or the applied set could not
                // be parsed -- conservative). A non-core-only
                // update claiming a kernel restart is the same
                // dishonesty batch35 removed for nothing-to-do.
                const PacmanApplied applied =
                    pacmanAppliedNames(r.out);
                bool restart = !applied.complete;
                for (const QString& n : applied.names)
                    if (isRestartPackage(n)) restart = true;
                // Latch like Store, and never read "No restart
                // needed" while an earlier kernel restart from
                // this boot is still pending (batch38).
                if (restart) latchRestart();
                else restart = restartLatchActive();
                m_sysStatus = (noSnapshot
                    ? tr("System updated without snapshot.")
                    : tr("System updated, with a snapshot taken first."))
                    + (restart
                        ? tr(" Restart to use the new kernel/core packages.")
                        : tr(" No restart needed."))
                    + (ignored
                        ? tr(" %1 package(s) were ignored per the pacman configuration and remain outdated.").arg(ignored)
                        : QString());
            }
            emit systemUpdateChanged();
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
                // Known-network order from the same re-read (see
                // header): equal priorities = Strongest signal,
                // priority following timestamp = Most recent,
                // anything else = Manual order. Hotspot excluded;
                // profiles whose priority could not be read do not
                // vote. Fewer than two voting profiles is equal by
                // definition, never a guessed manual order.
                {
                    QVector<QPair<qint64, int>> votes;
                    for (const QVariant& v : *rows) {
                        const QVariantMap m = v.toMap();
                        if (m[QStringLiteral("name")].toString()
                                == QStringLiteral("Hotspot")
                            || !m.contains(QStringLiteral("priority")))
                            continue;
                        votes.append({
                            m.value(QStringLiteral("timestamp"))
                                .toLongLong(),
                            m[QStringLiteral("priority")].toInt()});
                    }
                    bool allEqual = true, byRecency = votes.size() > 1;
                    for (int a = 0; a < votes.size(); ++a)
                        for (int b = 0; b < votes.size(); ++b) {
                            if (votes[a].second != votes[b].second)
                                allEqual = false;
                            if (votes[a].first > votes[b].first
                                && votes[a].second < votes[b].second)
                                byRecency = false;
                        }
                    m_knownWifiOrder = allEqual
                        ? tr("Strongest signal")
                        : byRecency ? tr("Most recent")
                                    : tr("Manual order");
                }
                m_knownWifiBusy = false;
                emit knownWifiChanged();
                if (done) done();
                return;
            }
            const QString uuid =
                rows->at(i).toMap()[QStringLiteral("uuid")].toString();
            run(QStringLiteral("nmcli"),
                {QStringLiteral("-g"),
                 QStringLiteral("802-11-wireless.ssid,"
                                "connection.autoconnect-priority,"
                                "connection.timestamp"),
                 QStringLiteral("connection"), QStringLiteral("show"),
                 QStringLiteral("uuid"), uuid},
                8000, kNmHint,
                [rows, step, i](const CmdResult& r2) {
                if (r2.ok) {
                    const QStringList vals =
                        r2.out.split(QLatin1Char('\n'));
                    QString ssid = vals.value(0);
                    if (ssid.endsWith(QLatin1Char('\r'))) ssid.chop(1);
                    QVariantMap m = rows->at(i).toMap();
                    m[QStringLiteral("ssid")] = ssid;
                    bool okPrio = false, okTs = false;
                    const int prio =
                        vals.value(1).trimmed().toInt(&okPrio);
                    const qint64 ts =
                        vals.value(2).trimmed().toLongLong(&okTs);
                    if (okPrio)
                        m[QStringLiteral("priority")] = prio;
                    if (okTs)
                        m[QStringLiteral("timestamp")] =
                            QVariant::fromValue<qint64>(ts);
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

void SettingsBackend::setKnownWifiOrder(const QString& label) {
    if (label != tr("Strongest signal") && label != tr("Most recent")
        && label != tr("Manual order")) {
        m_knownWifiError = tr("Unknown known-network order: %1")
                               .arg(label);
        emit knownWifiChanged();
        return;
    }
    if (m_knownWifiBusy) return;
    m_knownWifiBusy = true; m_knownWifiError.clear();
    emit knownWifiChanged();
    // Fresh profile list + per-profile priority/timestamp: the
    // order must apply to the profiles NetworkManager holds now.
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("NAME,UUID,TYPE"),
         QStringLiteral("connection"), QStringLiteral("show")},
        10000, kNmHint, [this, label](const CmdResult& r) {
        if (!r.ok) {
            m_knownWifiBusy = false; m_knownWifiError = r.error;
            emit knownWifiChanged(); return;
        }
        struct Prof { QString name, uuid; int prio = 0;
                      qint64 ts = 0; };
        auto profs = std::make_shared<QVector<Prof>>();
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = splitTerse(line);
            if (f.size() < 3
                || f.at(2) != QStringLiteral("802-11-wireless")
                || f.at(0) == QStringLiteral("Hotspot"))
                continue; // never prioritise the hotspot profile
            profs->append({f.at(0), f.at(1), 0, 0});
        }
        if (profs->isEmpty()) {
            m_knownWifiBusy = false;
            m_knownWifiError = tr(
                "No saved Wi-Fi networks yet — join a network "
                "first, then the known-network order applies to it.");
            emit knownWifiChanged(); return;
        }
        auto step = std::make_shared<std::function<void(int)>>();
        *step = [this, label, profs, step](int i) {
            if (i < profs->size()) {
                run(QStringLiteral("nmcli"),
                    {QStringLiteral("-g"),
                     QStringLiteral("connection.autoconnect-priority,"
                                    "connection.timestamp"),
                     QStringLiteral("connection"),
                     QStringLiteral("show"), QStringLiteral("uuid"),
                     profs->at(i).uuid},
                    8000, kNmHint,
                    [profs, step, i](const CmdResult& r2) {
                    if (r2.ok) {
                        const QStringList vals =
                            r2.out.split(QLatin1Char('\n'));
                        (*profs)[i].prio =
                            vals.value(0).trimmed().toInt();
                        (*profs)[i].ts =
                            vals.value(1).trimmed().toLongLong();
                    }
                    (*step)(i + 1);
                });
                return;
            }
            // Centre on the current median priority so Service
            // order's Ethernet/Wi-Fi separation (+10/-10) survives;
            // offsets clamp to +/-4 however many networks exist.
            QVector<int> prios;
            for (const Prof& pr : *profs) prios.append(pr.prio);
            std::sort(prios.begin(), prios.end());
            const int base = prios.at(prios.size() / 2);
            QVector<Prof> ranked = *profs;
            if (label == tr("Most recent"))
                std::sort(ranked.begin(), ranked.end(),
                          [](const Prof& a, const Prof& b) {
                              return a.ts > b.ts; });
            else if (label == tr("Manual order"))
                std::sort(ranked.begin(), ranked.end(),
                          [](const Prof& a, const Prof& b) {
                              return a.name.toLower()
                                     < b.name.toLower(); });
            const int n = ranked.size();
            auto jobs = std::make_shared<QVector<QStringList>>();
            for (int rank = 0; rank < n; ++rank) {
                const int offset = label == tr("Strongest signal")
                    ? 0
                    : qBound(-4, qRound((n - 1) / 2.0 - rank), 4);
                jobs->append({ranked.at(rank).uuid,
                              QString::number(base + offset)});
            }
            auto write = std::make_shared<std::function<void(int)>>();
            auto errors = std::make_shared<QStringList>();
            *write = [this, label, jobs, write, errors](int j) {
                if (j < jobs->size()) {
                    run(QStringLiteral("nmcli"),
                        {QStringLiteral("connection"),
                         QStringLiteral("modify"),
                         QStringLiteral("uuid"), jobs->at(j).at(0),
                         QStringLiteral("connection."
                                        "autoconnect-priority"),
                         jobs->at(j).at(1)},
                        15000, kNmHint,
                        [write, errors, j](const CmdResult& r3) {
                        if (!r3.ok) errors->append(r3.error);
                        (*write)(j + 1);
                    });
                    return;
                }
                const QString writeError = errors->join(
                    QLatin1Char('\n'));
                // Settle on the re-read list + derived order, never
                // the writes' word alone. Manual order may derive
                // as Most recent when the frozen list order happens
                // to match recency — same effective order, no error.
                listKnownWifi([this, label, writeError] {
                    if (!writeError.isEmpty())
                        m_knownWifiError = writeError;
                    else if (m_knownWifiOrder != label
                             && label != tr("Manual order"))
                        m_knownWifiError = tr(
                            "Known-network order was set to %1, but "
                            "NetworkManager's priorities still read "
                            "as %2.")
                            .arg(label, m_knownWifiOrder);
                    emit knownWifiChanged();
                });
            };
            (*write)(0);
        };
        (*step)(0);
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
    // Cached by applications-dir mtimes (Dec 23 audit): this
    // recursive .desktop parse ran synchronously on the GUI
    // thread on every cold open. Installs/removals touch the
    // dir, so mtime is a sound invalidation key here.
    static std::mutex cacheMutex;
    static QString cacheKey;
    static QMap<QString, DesktopApp> cache;
    QStringList dirs;
    const QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    dirs << (dataHome.isEmpty()
                 ? QDir::homePath() + QStringLiteral("/.local/share")
                 : dataHome) + QStringLiteral("/applications");
    for (const QString& d : xdgDirs("XDG_DATA_DIRS",
                                    QStringLiteral("/usr/local/share:/usr/share")))
        dirs << d + QStringLiteral("/applications");
    QString key;
    for (const QString& dir : dirs) {
        const QFileInfo fi(dir);
        key += dir + QLatin1Char('@')
             + QString::number(fi.exists()
                                   ? fi.lastModified().toMSecsSinceEpoch()
                                   : -1)
             + QLatin1Char(';');
    }
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        if (key == cacheKey && !cache.isEmpty()) return cache;
    }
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
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        cacheKey = key;
        cache = apps;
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
static bool writeTextFile(const QString& path, const QString& content,
                          QString& error); // defined with login items
void SettingsBackend::readDefaultApps(std::function<void()> done) {
    // Caller owns m_defaultsBusy. Collects exact tool errors; a role
    // whose read fails keeps its previous value and says why.
    auto errors = std::make_shared<QStringList>();
    auto finish = [this, errors, done] {
        // Scan off the GUI thread (Dec 23 audit); apply on GUI.
        QPointer<SettingsBackend> self(this);
        std::thread([self, errors, done] {
            const auto apps = scanApplications();
            if (!self) return;
            QMetaObject::invokeMethod(
                self.data(),
                [self, errors, done, apps] {
                    if (!self) return;
                    SettingsBackend* th = self.data();
        auto nameFor = [&apps, th](const QString& id) {
            if (id.isEmpty()) return th->tr("Not set");
            const auto it = apps.constFind(id);
            return it == apps.constEnd() ? id : it.value().name;
        };
        th->m_defaultBrowserName = nameFor(th->m_defaultBrowserId);
        th->m_defaultMailName = nameFor(th->m_defaultMailId);
        th->m_defaultFileManagerName = nameFor(th->m_defaultFileManagerId);
        th->m_defaultCalendarName = nameFor(th->m_defaultCalendarId);
        th->m_defaultMusicName = nameFor(th->m_defaultMusicId);
        th->m_defaultPhotosName = nameFor(th->m_defaultPhotosId);
        th->m_defaultTerminalName = nameFor(th->m_defaultTerminalId);
        th->m_browserApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay && (a.mimeTypes.contains(QStringLiteral("x-scheme-handler/http"))
                || a.mimeTypes.contains(QStringLiteral("x-scheme-handler/https"))
                || a.mimeTypes.contains(QStringLiteral("text/html"))
                || a.categories.contains(QStringLiteral("WebBrowser")));
        }, th->m_defaultBrowserId);
        th->m_mailApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay && (a.mimeTypes.contains(QStringLiteral("x-scheme-handler/mailto"))
                || a.categories.contains(QStringLiteral("Email")));
        }, th->m_defaultMailId);
        th->m_fileManagerApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay && (a.mimeTypes.contains(QStringLiteral("inode/directory"))
                || a.categories.contains(QStringLiteral("FileManager")));
        }, th->m_defaultFileManagerId);
        th->m_calendarApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay
                && (a.mimeTypes.contains(QStringLiteral("text/calendar"))
                    || a.categories.contains(QStringLiteral("Calendar")));
        }, th->m_defaultCalendarId);
        th->m_musicApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay
                && (a.mimeTypes.contains(QStringLiteral("audio/mpeg"))
                    || a.mimeTypes.contains(QStringLiteral("audio/flac"))
                    || a.categories.contains(QStringLiteral("AudioPlayer"))
                    || a.categories.contains(QStringLiteral("Music")));
        }, th->m_defaultMusicId);
        th->m_photosApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay
                && (a.mimeTypes.contains(QStringLiteral("image/png"))
                    || a.mimeTypes.contains(QStringLiteral("image/jpeg"))
                    || a.categories.contains(QStringLiteral("Photography")));
        }, th->m_defaultPhotosId);
        th->m_terminalApps = candidateList(apps, [](const DesktopApp& a) {
            return !a.noDisplay
                && a.categories.contains(QStringLiteral("TerminalEmulator"));
        }, th->m_defaultTerminalId);
        errors->removeDuplicates();
        th->m_defaultsError = errors->join(QLatin1Char('\n'));
        emit th->defaultsChanged();
        if (done) done();
                },
                Qt::QueuedConnection);
        }).detach();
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
    auto readTerminal = [this, finish] {
        // No xdg standard: xdg-terminals.list (xdg-terminal-exec)
        // first, then KDE's TerminalApplication in kdeglobals.
        const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
        const QString base = cfg.isEmpty()
            ? QDir::homePath() + QStringLiteral("/.config") : cfg;
        QString id;
        for (const QString& line :
             readTextFile(base + QStringLiteral("/xdg-terminals.list"))
                 .split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (!t.isEmpty() && !t.startsWith(QLatin1Char('#'))) {
                id = t; break;
            }
        }
        if (id.isEmpty()) {
            const QString cmd = QSettings(
                base + QStringLiteral("/kdeglobals"),
                QSettings::IniFormat)
                .value(QStringLiteral("General/TerminalApplication"))
                .toString().trimmed();
            if (!cmd.isEmpty())
                for (const DesktopApp& a : scanApplications())
                    if (a.exec.section(QLatin1Char(' '), 0, 0)
                            .section(QLatin1Char('/'), -1) == cmd
                        || a.id == cmd + QStringLiteral(".desktop")) {
                        id = a.id; break;
                    }
        }
        m_defaultTerminalId = id;
        finish();
    };
    auto readPhotos = [this, readMime, readTerminal] {
        readMime(QStringLiteral("image/png"), &m_defaultPhotosId,
                 readTerminal);
    };
    auto readMusic = [this, readMime, readPhotos] {
        readMime(QStringLiteral("audio/mpeg"), &m_defaultMusicId,
                 readPhotos);
    };
    auto readCalendar = [this, readMime, readMusic] {
        readMime(QStringLiteral("text/calendar"),
                 &m_defaultCalendarId, readMusic);
    };
    auto readFiles = [this, readMime, readCalendar] {
        readMime(QStringLiteral("inode/directory"),
                 &m_defaultFileManagerId, readCalendar);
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
        : role == QStringLiteral("calendar") ? &m_calendarApps
        : role == QStringLiteral("music") ? &m_musicApps
        : role == QStringLiteral("photos") ? &m_photosApps
        : role == QStringLiteral("terminal") ? &m_terminalApps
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
    if (role == QStringLiteral("terminal")) {
        // Write both stores other tools read, then re-read to confirm.
        const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
        const QString base = cfg.isEmpty()
            ? QDir::homePath() + QStringLiteral("/.config") : cfg;
        QDir().mkpath(base);
        QString writeError;
        if (!writeTextFile(base + QStringLiteral("/xdg-terminals.list"),
                           desktopId + QLatin1Char('\n'), writeError)) {
            m_defaultsBusy = false; m_defaultsError = writeError;
            emit defaultsChanged(); return;
        }
        QString exec;
        const auto apps = scanApplications();
        if (apps.contains(desktopId))
            exec = apps.value(desktopId).exec
                       .section(QLatin1Char(' '), 0, 0)
                       .section(QLatin1Char('/'), -1);
        if (!exec.isEmpty()) {
            QSettings kde(base + QStringLiteral("/kdeglobals"),
                          QSettings::IniFormat);
            kde.setValue(QStringLiteral("General/TerminalApplication"),
                         exec);
            kde.sync();
        }
        readDefaultApps([this, desktopId] {
            m_defaultsBusy = false;
            if (m_defaultTerminalId != desktopId)
                m_defaultsError = tr(
                    "The default terminal was set to %1, but "
                    "re-reading still reports %2.")
                    .arg(desktopId, m_defaultTerminalId.isEmpty()
                                        ? tr("(not set)")
                                        : m_defaultTerminalId);
            emit defaultsChanged();
        });
        return;
    }
    const QString program = role == QStringLiteral("browser")
        ? QStringLiteral("xdg-settings") : QStringLiteral("xdg-mime");
    // Music/photos set the whole family; the first mime is the one
    // re-read for confirmation.
    const QStringList mimes =
        role == QStringLiteral("mail")
            ? QStringList{QStringLiteral("x-scheme-handler/mailto")}
        : role == QStringLiteral("calendar")
            ? QStringList{QStringLiteral("text/calendar")}
        : role == QStringLiteral("music")
            ? QStringList{QStringLiteral("audio/mpeg"),
                          QStringLiteral("audio/flac"),
                          QStringLiteral("audio/ogg"),
                          QStringLiteral("audio/wav"),
                          QStringLiteral("audio/x-m4a")}
        : role == QStringLiteral("photos")
            ? QStringList{QStringLiteral("image/png"),
                          QStringLiteral("image/jpeg"),
                          QStringLiteral("image/gif"),
                          QStringLiteral("image/webp")}
            : QStringList{QStringLiteral("inode/directory")};
    QStringList args = role == QStringLiteral("browser")
        ? QStringList{QStringLiteral("set"),
                      QStringLiteral("default-web-browser"), desktopId}
        : QStringList{QStringLiteral("default"), desktopId} + mimes;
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
                    : role == QStringLiteral("calendar")
                        ? m_defaultCalendarId
                    : role == QStringLiteral("music") ? m_defaultMusicId
                    : role == QStringLiteral("photos") ? m_defaultPhotosId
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
// Security batch1165: this backs every Settings unit/script/
// ini/Screen Time write, and a bare Truncate followed a
// planted symlink at the entry (target overwritten on a mere
// toggle, dangling link created its target, FIFO blocked in
// open()). QSaveFile renames over the entry itself, so a link
// or FIFO is replaced, never written through or opened; the
// write is size-checked so a short write cannot fake success,
// and an existing regular file's permissions are carried over
// (wayvnc/Screen Time confs must not widen from 0600).
static bool writeTextFile(const QString& path, const QString& content,
                          QString& error) {
    const QFileInfo existing(path);
    const bool keepMode = existing.isFile() && !existing.isSymLink();
    const QFileDevice::Permissions mode = existing.permissions();
    // QSaveFile resolves a pre-existing symlink and writes
    // through it, so unlink a non-regular entry itself first
    // (its target is never touched); a link planted after
    // this is replaced by the commit rename, not followed.
    if ((existing.isSymLink()
            || (existing.exists() && !existing.isFile()))
            && !QFile::remove(path)) {
        error = QObject::tr("Writing %1 failed: that name is not a "
                            "regular file and could not be replaced.")
                    .arg(path);
        return false;
    }
    QSaveFile f(path);
    const QByteArray bytes = content.toUtf8();
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)
            || (keepMode && !f.setPermissions(mode))
            || f.write(bytes) != bytes.size() || !f.commit()) {
        error = QObject::tr("Writing %1 failed: %2").arg(path, f.errorString());
        f.cancelWriting();
        return false;
    }
    return true;
}
// Security batch626: a login-item entry is replaced itself,
// never written through. QFile::exists follows links, so a
// dangling autostart symlink read as absent and the old
// truncating write created its target outside the autostart
// folder; a link to an existing file was truncated in place
// when the user merely toggled the login item. Write a temp
// file in the autostart folder and rename/link it over the
// entry name: rename replaces a symlink itself, link refuses
// to replace anything that appeared after the add check, and
// either way a link target is never touched.
static bool autostartEntryExists(const QString& path) {
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}
static bool writeLoginItemFile(const QString& path,
                               const QString& content,
                               bool replaceExisting,
                               QString& error) {
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir)) {
        error = QObject::tr("Writing %1 failed: could not create %2")
                    .arg(path, dir);
        return false;
    }
    mode_t mode = 0644;
    struct stat st {};
    if (::lstat(path.toUtf8().constData(), &st) == 0
            && S_ISREG(st.st_mode))
        mode = st.st_mode & 0777;
    QByteArray tmpl = (dir + QStringLiteral(
        "/.vision-login-item-XXXXXX")).toUtf8();
    const int fd = ::mkstemp(tmpl.data());
    if (fd < 0) {
        error = QObject::tr("Writing %1 failed: %2")
                    .arg(path, QString::fromUtf8(std::strerror(errno)));
        return false;
    }
    const QByteArray bytes = content.toUtf8();
    qint64 done = 0;
    bool ok = ::fchmod(fd, mode) == 0;
    while (ok && done < bytes.size()) {
        const ssize_t n = ::write(fd, bytes.constData() + done,
                                  size_t(bytes.size() - done));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) ok = false;
        else done += n;
    }
    if (::close(fd) != 0) ok = false;
    if (ok) {
        const QByteArray dest = path.toUtf8();
        ok = replaceExisting
            ? ::rename(tmpl.constData(), dest.constData()) == 0
            : ::link(tmpl.constData(), dest.constData()) == 0;
    }
    if (!ok)
        error = QObject::tr("Writing %1 failed: %2")
                    .arg(path, QString::fromUtf8(std::strerror(errno)));
    ::unlink(tmpl.constData());
    return ok;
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
    // Security batch1005: Privacy > Automation master OFF =
    // no login item is (re-)enabled to run at login.
    // Disabling stays allowed.
    if (on && !automationprivacy::automationMasterOn()) {
        m_loginError = tr("Automation is off in Settings > "
                          "Privacy > Automation, so login items "
                          "cannot be enabled.");
        emit loginChanged(); return;
    }
    if (!validAutostartName(fileName)) {
        m_loginError = tr("Not a login item file: %1").arg(fileName);
        emit loginChanged(); return;
    }
    const QString path = userAutostartDir() + QLatin1Char('/') + fileName;
    struct stat st {};
    if (!autostartEntryExists(path)
            || ::stat(path.toUtf8().constData(), &st) != 0
            || !S_ISREG(st.st_mode)) {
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
    if (!writeLoginItemFile(path, updated, true, error)) {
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
    if (!autostartEntryExists(path)) {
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
    // Security batch1005: Privacy > Automation master OFF =
    // no new login item is added to run at login.
    if (!automationprivacy::automationMasterOn()) {
        m_loginError = tr("Automation is off in Settings > "
                          "Privacy > Automation, so login items "
                          "cannot be added.");
        emit loginChanged(); return;
    }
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
    // A dangling link is the only pre-existing entry that may
    // be replaced here (a live entry returned above); with no
    // entry at all, link() refuses to overwrite a racer.
    if (!writeLoginItemFile(dest, updated,
                            QFileInfo(dest).isSymLink(), error)) {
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

// --- Energy (powerprofilesctl + upower/sysfs + logind read) -----------------
static const QString kPowerHint = QStringLiteral(
    "Install power-profiles-daemon for power profiles; battery "
    "state below is read directly and works without it.");
// Sleep policy is read from logind's config (main file, then drop-ins
// in lexical order, last value wins — same precedence systemd uses
// closely enough for display). Writing it needs administrator
// rights, so the pane shows the real value and says so; no fake
// toggle (setSleepPolicy writes the 98-vision-energy drop-in).
// Keys not set anywhere report logind's documented default.
static QVariantMap readSleepSettings() {
    QMap<QString, QString> values{
        {QStringLiteral("IdleAction"), QStringLiteral("ignore")},
        {QStringLiteral("IdleActionSec"), QStringLiteral("30min")},
        {QStringLiteral("HandleLidSwitch"),
         QStringLiteral("suspend")},
        // logind's documented default on external power.
        {QStringLiteral("HandleLidSwitchExternalPower"),
         QStringLiteral("ignore")},
        {QStringLiteral("HandlePowerKey"),
         QStringLiteral("poweroff")}};
    QMap<QString, bool> configured;
    // systemd precedence: drop-ins override the main file and
    // /etc overrides /run overrides /usr/lib, so read weakest
    // first and let later files win.
    QStringList files{etcRootDir()
                      + QStringLiteral("/systemd/logind.conf")};
    for (const QString& dir :
         {QStringLiteral("/usr/lib/systemd/logind.conf.d"),
          QStringLiteral("/run/systemd/logind.conf.d"),
          etcRootDir()
              + QStringLiteral("/systemd/logind.conf.d")}) {
        const QStringList drops =
            QDir(dir).entryList({QStringLiteral("*.conf")},
                                QDir::Files, QDir::Name);
        for (const QString& d : drops) files.append(dir + QLatin1Char('/') + d);
    }
    for (const QString& file : files) {
        for (const QString& raw :
             readTextFile(file).split(QLatin1Char('\n'))) {
            const QString t = raw.trimmed();
            if (t.isEmpty() || t.startsWith(QLatin1Char('#')) ||
                t.startsWith(QLatin1Char(';')) ||
                t.startsWith(QLatin1Char('[')))
                continue;
            const int eq = t.indexOf(QLatin1Char('='));
            if (eq <= 0) continue;
            const QString key = t.left(eq).trimmed();
            if (!values.contains(key)) continue;
            values[key] = t.mid(eq + 1).trimmed();
            configured[key] = true;
        }
    }
    QVariantMap out;
    for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
        out[it.key()] = it.value();
        out[it.key() + QStringLiteral("Configured")] =
            configured.value(it.key(), false);
    }
    return out;
}
// Battery health from the kernel: charge_full vs design (or energy_*
// on some hardware). healthPercent/cycleCount stay -1 when the
// battery does not report them — absent is never shown as 0.
static QVariantMap readBatterySysfs() {
    QVariantMap m;
    m[QStringLiteral("present")] = false;
    m[QStringLiteral("percent")] = -1;
    m[QStringLiteral("status")] = QString();
    m[QStringLiteral("healthPercent")] = -1;
    m[QStringLiteral("cycleCount")] = -1;
    m[QStringLiteral("source")] = QStringLiteral("sysfs");
    QDir ps(QStringLiteral("/sys/class/power_supply"));
    for (const QString& e :
         ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString base = ps.filePath(e) + QLatin1Char('/');
        if (readTextFile(base + QStringLiteral("type")) !=
            QStringLiteral("Battery"))
            continue;
        m[QStringLiteral("present")] = true;
        m[QStringLiteral("name")] = e;
        bool ok = false;
        const int cap = readTextFile(base + QStringLiteral("capacity"))
                            .toInt(&ok);
        if (ok) m[QStringLiteral("percent")] = cap;
        m[QStringLiteral("status")] =
            readTextFile(base + QStringLiteral("status"));
        auto pair = [&base](const char* full, const char* design) {
            bool okF = false, okD = false;
            const double f = readTextFile(base + QLatin1String(full))
                                 .toDouble(&okF);
            const double d = readTextFile(base + QLatin1String(design))
                                 .toDouble(&okD);
            return (okF && okD && d > 0)
                ? qRound(100.0 * f / d) : -1;
        };
        int health = pair("charge_full", "charge_full_design");
        if (health < 0) health = pair("energy_full", "energy_full_design");
        m[QStringLiteral("healthPercent")] = health;
        const int cycles =
            readTextFile(base + QStringLiteral("cycle_count")).toInt(&ok);
        if (ok && cycles > 0) m[QStringLiteral("cycleCount")] = cycles;
        m[QStringLiteral("technology")] =
            readTextFile(base + QStringLiteral("technology"));
        m[QStringLiteral("model")] =
            readTextFile(base + QStringLiteral("model_name"));
        break; // first battery; multi-battery machines show battery 1
    }
    return m;
}
// UPower charge history: /var/lib/upower/history-charge-*.dat,
// one "timestamp percent state" line per reading. Summary only —
// the pane shows how much history exists and how fresh it is, not
// an invented graph. GLASS_SETTINGS_UPOWER_HISTORY_DIR is the
// fake-tool harness hook, gated by settingsfixturegate.h
// (batch526: harness + canonical temp dir only).
static QString readBatteryHistory() {
    const QString dir = GlassSettingsFixture::fixtureDirPath(
        "GLASS_SETTINGS_UPOWER_HISTORY_DIR",
        QStringLiteral("/var/lib/upower"));
    qint64 readings = 0;
    qint64 latest = 0;
    const QDir d(dir);
    for (const QString& name : d.entryList(
             {QStringLiteral("history-charge-*.dat")}, QDir::Files)) {
        // Bounded tail read: a huge/FIFO history file must not
        // hang or stream unbounded into the GUI (batch526).
        const QByteArray bytes = GlassSettingsFixture::readBounded(
            d.filePath(name), 4 * 1024 * 1024, true);
        for (const QByteArray& raw : bytes.split('\n')) {
            const QString line =
                QString::fromUtf8(raw).trimmed();
            if (line.isEmpty()) continue;
            bool ok = false;
            const qint64 ts =
                line.section(QLatin1Char(' '), 0, 0).toLongLong(&ok);
            if (!ok) continue;
            ++readings;
            if (ts > latest) latest = ts;
        }
    }
    if (readings == 0)
        return QStringLiteral("No history recorded yet");
    return QStringLiteral("%1 reading(s) · latest %2")
        .arg(readings)
        .arg(QDateTime::fromSecsSinceEpoch(latest)
                 .toString(QStringLiteral("d MMM yyyy hh:mm")));
}
void SettingsBackend::readBattery(std::function<void()> done) {
    m_batteryHistory = readBatteryHistory();
    // Kernel state first (always available), then upower refines it
    // when installed: upower's capacity is the same health figure
    // GNOME shows, and it knows the display-device aggregate.
    m_battery = readBatterySysfs();
    if (trustedExe(QStringLiteral("upower"))
            .isEmpty()) {
        if (done) done();
        return;
    }
    run(QStringLiteral("upower"), {QStringLiteral("-e")}, 8000,
        QString(), [this, done](const CmdResult& r) {
        QString device;
        if (r.ok)
            for (const QString& line :
                 r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                if (line.contains(QStringLiteral("battery"))) {
                    device = line.trimmed();
                    break;
                }
        if (device.isEmpty()) { if (done) done(); return; }
        run(QStringLiteral("upower"),
            {QStringLiteral("-i"), device}, 8000, QString(),
            [this, done](const CmdResult& r2) {
            if (r2.ok) {
                for (const QString& raw :
                     r2.out.split(QLatin1Char('\n'))) {
                    const QString t = raw.trimmed();
                    auto num = [&t](const char* key, double& v) {
                        if (!t.startsWith(QLatin1String(key)))
                            return false;
                        static const QRegularExpression re(
                            QStringLiteral("([0-9]+(?:\\.[0-9]+)?)"));
                        const auto match = re.match(
                            t.mid(QString::fromLatin1(key).size()));
                        if (!match.hasMatch()) return false;
                        v = match.captured(1).toDouble();
                        return true;
                    };
                    double v = 0;
                    if (num("percentage:", v)) {
                        m_battery[QStringLiteral("present")] = true;
                        m_battery[QStringLiteral("percent")] = qRound(v);
                        m_battery[QStringLiteral("source")] =
                            QStringLiteral("upower");
                    } else if (num("capacity:", v) && v > 0) {
                        m_battery[QStringLiteral("healthPercent")] =
                            qRound(v);
                    } else if (t.startsWith(QStringLiteral("state:"))) {
                        const QString st =
                            t.mid(6).trimmed();
                        if (!st.isEmpty())
                            m_battery[QStringLiteral("status")] =
                                st.at(0).toUpper() + st.mid(1);
                    }
                }
            }
            if (done) done();
        });
    });
}
void SettingsBackend::readPowerProfile(std::function<void()> done) {
    run(QStringLiteral("powerprofilesctl"), {QStringLiteral("list")},
        8000, kPowerHint, [this, done](const CmdResult& r) {
        if (!r.ok) {
            m_powerProfile.clear(); m_powerProfiles.clear();
            m_powerError = r.error;
            if (done) done();
            return;
        }
        // "* balanced:" marks the active profile; "  power-saver:" rest.
        QStringList profiles;
        QString active;
        static const QRegularExpression re(
            QStringLiteral("^\\s*(\\*)?\\s*([a-z][a-z0-9-]*):\\s*$"));
        for (const QString& line : r.out.split(QLatin1Char('\n'))) {
            const auto match = re.match(line);
            if (!match.hasMatch()) continue;
            profiles.append(match.captured(2));
            if (!match.captured(1).isEmpty())
                active = match.captured(2);
        }
        m_powerProfiles = profiles;
        m_powerProfile = active;
        if (profiles.isEmpty())
            m_powerError = tr("powerprofilesctl listed no profiles: %1")
                               .arg(r.out.trimmed());
        if (done) done();
    });
}
void SettingsBackend::refreshPower() {
    if (m_powerBusy) return;
    m_powerBusy = true; m_powerError.clear(); emit powerChanged();
    m_sleep = readSleepSettings();
    readCpuGovernor();
    readBattery([this] {
        readPowerProfile([this] {
            m_powerBusy = false; emit powerChanged();
        });
    });
}
void SettingsBackend::setPowerProfile(const QString& name) {
    if (m_powerBusy || !m_powerProfiles.contains(name)) return;
    m_powerBusy = true; m_powerError.clear(); emit powerChanged();
    run(QStringLiteral("powerprofilesctl"),
        {QStringLiteral("set"), name}, 10000, kPowerHint,
        [this, name](const CmdResult& r) {
        if (!r.ok) {
            m_powerBusy = false; m_powerError = r.error;
            emit powerChanged();
            return;
        }
        readPowerProfile([this, name] {
            m_powerBusy = false;
            if (m_powerError.isEmpty() && m_powerProfile != name)
                m_powerError = tr("Power profile is %1, not the %2 "
                                  "requested.")
                                   .arg(m_powerProfile, name);
            emit powerChanged();
        });
    });
}

// --- Users (getent + id, read-only) ------------------------------------------
// Human accounts only (uid 1000..59999, plus the signed-in user even
// outside that range). Administrator = wheel/sudo/admin membership,
// read from getent group. Creating accounts or changing passwords is
// privileged: the pane keeps those sheets disabled and labelled.
void SettingsBackend::refreshUsers() {
    if (m_usersBusy) return;
    m_usersBusy = true; m_usersError.clear(); emit usersChanged();
    run(QStringLiteral("getent"), {QStringLiteral("passwd")}, 8000,
        QStringLiteral("Install glibc (getent) to list accounts."),
        [this](const CmdResult& r) {
        if (!r.ok) {
            m_usersBusy = false; m_usersError = r.error;
            m_users.clear(); m_currentUser.clear();
            emit usersChanged(); return;
        }
        const QString me = userName();
        // Guest row state rides this same getent read: our
        // guest is the `guest` account with Vision Guest GECOS.
        m_guestKnown = true;
        m_guestUser = false;
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = line.split(QLatin1Char(':'));
            if (f.size() >= 5
                && f.at(0) == QStringLiteral("guest")
                && f.at(4).split(QLatin1Char(',')).first().trimmed()
                       == QStringLiteral("Vision Guest"))
                m_guestUser = true;
        }
        QVariantList rows;
        QVariantMap mine;
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = line.split(QLatin1Char(':'));
            if (f.size() < 7) continue;
            bool ok = false;
            const int uid = f.at(2).toInt(&ok);
            if (!ok) continue;
            const bool current = f.at(0) == me;
            if (!current && (uid < 1000 || uid >= 60000)) continue;
            QVariantMap m;
            m[QStringLiteral("name")] = f.at(0);
            m[QStringLiteral("uid")] = uid;
            m[QStringLiteral("gid")] = f.at(3).toInt();
            // GECOS: full name is the first comma field.
            m[QStringLiteral("fullName")] =
                f.at(4).split(QLatin1Char(',')).first().trimmed();
            m[QStringLiteral("home")] = f.at(5);
            m[QStringLiteral("shell")] = f.at(6);
            m[QStringLiteral("current")] = current;
            m[QStringLiteral("admin")] = false;
            rows.append(m);
            if (current) mine = m;
        }
        std::sort(rows.begin(), rows.end(),
                  [](const QVariant& a, const QVariant& b) {
            const QVariantMap ma = a.toMap(), mb = b.toMap();
            if (ma[QStringLiteral("current")].toBool() !=
                mb[QStringLiteral("current")].toBool())
                return ma[QStringLiteral("current")].toBool();
            return ma[QStringLiteral("uid")].toInt() <
                   mb[QStringLiteral("uid")].toInt();
        });
        run(QStringLiteral("getent"), {QStringLiteral("group")}, 8000,
            QStringLiteral("Install glibc (getent) to list accounts."),
            [this, rows, mine](const CmdResult& r2) mutable {
            QSet<QString> admins;
            if (r2.ok)
                for (const QString& line :
                     r2.out.split(QLatin1Char('\n'),
                                  Qt::SkipEmptyParts)) {
                    const QStringList f = line.split(QLatin1Char(':'));
                    if (f.size() < 4) continue;
                    if (f.at(0) != QStringLiteral("wheel") &&
                        f.at(0) != QStringLiteral("sudo") &&
                        f.at(0) != QStringLiteral("admin"))
                        continue;
                    for (const QString& member :
                         f.at(3).split(QLatin1Char(','),
                                       Qt::SkipEmptyParts))
                        admins.insert(member.trimmed());
                }
            for (QVariant& v : rows) {
                QVariantMap m = v.toMap();
                m[QStringLiteral("admin")] =
                    admins.contains(m[QStringLiteral("name")]
                                        .toString());
                v = m;
                if (m[QStringLiteral("current")].toBool()) mine = m;
            }
            // `id` is the authority for the signed-in user's groups
            // (supplementary groups getent group may not list when
            // they come from the directory service).
            run(QStringLiteral("id"), {}, 8000,
                QStringLiteral("Install coreutils (id)."),
                [this, rows, mine](const CmdResult& r3) mutable {
                if (r3.ok) {
                    mine[QStringLiteral("idLine")] = r3.out.trimmed();
                    static const QRegularExpression groupsRe(
                        QStringLiteral("groups=([^\\s]+)"));
                    const auto match = groupsRe.match(r3.out);
                    QStringList groups;
                    if (match.hasMatch())
                        for (const QString& g :
                             match.captured(1).split(QLatin1Char(','))) {
                            static const QRegularExpression nameRe(
                                QStringLiteral("\\(([^)]+)\\)"));
                            const auto nm = nameRe.match(g);
                            if (nm.hasMatch()) groups.append(nm.captured(1));
                        }
                    mine[QStringLiteral("groups")] = groups;
                    if (groups.contains(QStringLiteral("wheel")) ||
                        groups.contains(QStringLiteral("sudo")) ||
                        groups.contains(QStringLiteral("admin"))) {
                        mine[QStringLiteral("admin")] = true;
                        for (QVariant& v : rows) {
                            QVariantMap m = v.toMap();
                            if (m[QStringLiteral("current")].toBool()) {
                                m[QStringLiteral("admin")] = true;
                                v = m;
                            }
                        }
                    }
                }
                m_usersBusy = false;
                m_users = rows;
                m_currentUser = mine;
                emit usersChanged();
            });
        });
    });
}

// --- Printers (lpstat + lpoptions) -------------------------------------------
static const QString kCupsHint = QStringLiteral(
    "Install CUPS (cups) and make sure cups.service is running to "
    "list printers.");
void SettingsBackend::listPrinters(std::function<void()> done) {
    run(QStringLiteral("lpstat"), {QStringLiteral("-p")}, 10000,
        kCupsHint, [this, done](const CmdResult& r) {
        // No destinations is a real empty state, not an error banner:
        // CUPS exits 1 with exactly this line.
        const bool none = !r.ok &&
            (r.error.contains(QStringLiteral("No destinations")) ||
             r.error.contains(QStringLiteral("no destinations")));
        if (!r.ok && !none) {
            m_printers.clear(); m_defaultPrinter.clear();
            m_printersError = r.error;
            if (done) done();
            return;
        }
        QMap<QString, QVariantMap> byName;
        // "printer Office is idle.  enabled since ..."
        // "printer Office disabled since ... - reason"
        static const QRegularExpression re(QStringLiteral(
            "^printer\\s+(\\S+)\\s+(.*)$"));
        if (!none)
            for (const QString& line : r.out.split(QLatin1Char('\n'))) {
                const auto match = re.match(line.trimmed());
                if (!match.hasMatch()) continue;
                QVariantMap m;
                m[QStringLiteral("name")] = match.captured(1);
                const QString rest = match.captured(2).trimmed();
                m[QStringLiteral("state")] =
                    rest.startsWith(QStringLiteral("disabled"))
                        ? QStringLiteral("disabled")
                        : rest.startsWith(QStringLiteral("now printing"))
                            ? QStringLiteral("printing")
                            : QStringLiteral("idle");
                m[QStringLiteral("detail")] = rest;
                m[QStringLiteral("accepting")] = false;
                m[QStringLiteral("isDefault")] = false;
                byName[match.captured(1)] = m;
            }
        run(QStringLiteral("lpstat"), {QStringLiteral("-a")}, 10000,
            kCupsHint, [this, done, byName](const CmdResult& r2) mutable {
            // "Office accepting requests since ..."
            static const QRegularExpression accRe(QStringLiteral(
                "^(\\S+)\\s+(accepting|not accepting)\\b"));
            if (r2.ok)
                for (const QString& line :
                     r2.out.split(QLatin1Char('\n'))) {
                    const auto match = accRe.match(line.trimmed());
                    if (!match.hasMatch() ||
                        !byName.contains(match.captured(1)))
                        continue;
                    byName[match.captured(1)]
                          [QStringLiteral("accepting")] =
                        match.captured(2) == QStringLiteral("accepting");
                }
            run(QStringLiteral("lpstat"), {QStringLiteral("-d")}, 10000,
                kCupsHint,
                [this, done, byName](const CmdResult& r3) mutable {
                // "system default destination: Office" or
                // "no system default destination"
                QString def;
                static const QRegularExpression defRe(QStringLiteral(
                    "default destination:\\s*(\\S+)"));
                const auto match = defRe.match(r3.out);
                if (match.hasMatch()) def = match.captured(1);
                m_defaultPrinter = def;
                QVariantList rows;
                for (auto it = byName.begin(); it != byName.end();
                     ++it) {
                    it.value()[QStringLiteral("isDefault")] =
                        it.key() == def;
                    rows.append(it.value());
                }
                m_printers = rows;
                if (done) done();
            });
        });
    });
}
void SettingsBackend::refreshPrinters() {
    if (m_printersBusy) return;
    m_printersBusy = true; m_printersError.clear();
    emit printersChanged();
    listPrinters([this] {
        m_printersBusy = false; emit printersChanged();
    });
}
void SettingsBackend::setDefaultPrinter(const QString& name) {
    bool known = false;
    for (const QVariant& v : m_printers)
        if (v.toMap().value(QStringLiteral("name")).toString() == name)
            known = true;
    if (m_printersBusy || !known) return;
    m_printersBusy = true; m_printersError.clear();
    emit printersChanged();
    // lpoptions -d sets the per-user default — no administrator
    // rights, and lpstat -d reports it back for confirmation.
    run(QStringLiteral("lpoptions"),
        {QStringLiteral("-d"), name}, 10000, kCupsHint,
        [this, name](const CmdResult& r) {
        if (!r.ok) {
            m_printersBusy = false; m_printersError = r.error;
            emit printersChanged();
            return;
        }
        listPrinters([this, name] {
            m_printersBusy = false;
            if (m_printersError.isEmpty() &&
                m_defaultPrinter != name)
                m_printersError =
                    tr("Default printer is %1, not the %2 requested.")
                        .arg(m_defaultPrinter.isEmpty()
                                 ? tr("not set") : m_defaultPrinter,
                             name);
            emit printersChanged();
        });
    });
}

// --- Network detail (nmcli + systemctl) ------------------------------------
// Airplane radios, active addressing, metered/private-MAC profile
// switches, VPN profiles, hotspot, Wake-on-LAN and the SSH service.
// Every write is confirmed by re-reading nmcli/systemctl; failures
// surface the tool's exact stderr. Nothing here invents state: an
// absent connection/profile/service reads as unknown, not as off.
static QString configBaseDir() {
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    return cfg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config")
                         : cfg;
}

// Test-root gate (S2): GLASS_SETTINGS_*_ROOT hooks exist so the
// fake-tool harnesses can point system trees (/etc, /sys, /proc,
// /var, /dev, /usr/share) at fixtures. Honoured ONLY under the
// real account home (getpwuid, never $HOME) or a temp dir
// (/tmp, /var/tmp, /dev/shm) -- anywhere else the environment
// could steer privileged writes (pkexec installs, chpasswd
// targets, SDDM autologin) at an attacker-chosen tree, so the
// system path wins. Symlinks are resolved through the deepest
// existing ancestor so a link under home/temp cannot escape.
static QString gatedTestRoot(const char* envName,
                             const QString& systemPath) {
    // Security batch561: fixture roots are harness-only. A
    // leaked session env must not redirect Settings reads/
    // writes (pacman.conf, crypttab, passwd, systemd units)
    // to a user-writable tree in production; the temp/home
    // allowance below only applies under the explicit
    // GLASS_SETTINGS_TEST_HARNESS=1 opt-in, like trustedExe.
    if (qEnvironmentVariable("GLASS_SETTINGS_TEST_HARNESS")
        != QStringLiteral("1"))
        return systemPath;
    const QString env = qEnvironmentVariable(envName);
    if (env.isEmpty() || !env.startsWith(QLatin1Char('/')))
        return systemPath;
    QString resolved = QDir::cleanPath(env);
    QString tail;
    while (!QFileInfo::exists(resolved)) {
        const int slash = resolved.lastIndexOf(QLatin1Char('/'));
        if (slash <= 0) return systemPath;
        tail = resolved.mid(slash) + tail;
        resolved = resolved.left(slash);
    }
    const QString canon = QFileInfo(resolved).canonicalFilePath();
    if (canon.isEmpty()) return systemPath;
    resolved = QDir::cleanPath(canon + tail);
    QStringList allowed{QStringLiteral("/tmp"),
                        QStringLiteral("/var/tmp"),
                        QStringLiteral("/dev/shm")};
    if (const passwd* pw = getpwuid(getuid());
        pw && pw->pw_dir && pw->pw_dir[0])
        allowed.append(QDir::cleanPath(
            QString::fromUtf8(pw->pw_dir)));
    for (const QString& base : allowed)
        if (resolved == base
            || resolved.startsWith(base + QLatin1Char('/')))
            return resolved;
    return systemPath;
}

static QString sysRootDir() {
    return gatedTestRoot("GLASS_SETTINGS_SYS_ROOT",
                         QStringLiteral("/sys"));
}
// Wi-Fi administrator requirements live in one polkit rules file
// Settings owns outright. Only checked actions get a rule (they
// require AUTH_ADMIN_KEEP); unchecked actions have no rule and
// keep the system default — Settings never weakens a default to
// YES. Marker comments make the re-read parse exact.
static const QString kWifiAdminRulesPath = QStringLiteral(
    "/etc/polkit-1/rules.d/49-vision-network.rules");
static QVariantMap readWifiAdminChecks() {
    QVariantMap m{{QStringLiteral("known"), true},
                  {QStringLiteral("create"), false},
                  {QStringLiteral("change"), false},
                  {QStringLiteral("toggle"), false}};
    QFile f(kWifiAdminRulesPath);
    if (!f.exists()) return m; // no rule file = nothing checked
    if (!f.open(QIODevice::ReadOnly)) {
        m[QStringLiteral("known")] = false;
        return m;
    }
    const QString text = QString::fromUtf8(f.readAll());
    for (const QString& key : {QStringLiteral("create"),
                               QStringLiteral("change"),
                               QStringLiteral("toggle")})
        m[key] = text.contains(
            QStringLiteral("// vision-admin-check: ") + key);
    return m;
}
void SettingsBackend::networkFail(const QString& error) {
    m_networkBusy = false; m_networkError = error;
    emit networkChanged();
}
void SettingsBackend::wiredFail(const QString& error) {
    m_wiredBusy = false; m_wiredError = error;
    emit wiredChanged();
}
void SettingsBackend::refreshNetwork() {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear();
    emit networkChanged();
    readNetwork([this] {
        m_networkBusy = false; emit networkChanged();
    });
}
void SettingsBackend::readNetwork(std::function<void()> done) {
    // Caller owns m_networkBusy. Reads chain sequentially; a failed
    // step records the exact error and later steps still run, so one
    // missing tool never blanks the rest of the pane.
    struct Tmp {
        QString primaryUuid, primaryDevice, primaryType, wifiUuid, ethUuid;
        QString hotspotProfileUuid;
        QStringList vpnUuids;
        // Per-VPN count of never-default=yes answers (0, 1 or 2);
        // all-traffic needs both families at "no" on every profile.
        QMap<QString, int> vpnNeverYes;
        int vpnNeverRead = 0;
        // ipv4/ipv6.ignore-auto-dns raw answers (batch1065):
        // the toggle label settles in finish, On only when
        // BOTH families ignore the network's resolvers.
        QString ignoreDns4, ignoreDns6;
        // Hotspot Share-from: saved Ethernet/Wi-Fi profile uuids
        // and their ipv4.route-metric answers (normalised:
        // unset = NM default 100 Ethernet / 600 Wi-Fi).
        QStringList ethUuids, wifiUuids;
        QVector<int> ethMetrics, wifiMetrics;
        QStringList errors;
    };
    auto tmp = std::make_shared<Tmp>();
    auto finish = [this, tmp, done] {
        // VPN all-traffic aggregate settles here, after every
        // never-default prop read has landed (or failed: a profile
        // whose props could not be read makes the aggregate unknown,
        // never a guessed off).
        if (m_vpnAutoJoinKnown) {
            m_vpnAllTrafficKnown =
                tmp->vpnNeverRead == tmp->vpnUuids.size() * 2;
            m_vpnAllTrafficCount = 0;
            for (const QString& uuid : tmp->vpnUuids)
                if (tmp->vpnNeverYes.value(uuid, 0) == 0)
                    ++m_vpnAllTrafficCount;
            m_vpnAllTraffic = m_vpnAllTrafficKnown
                && !tmp->vpnUuids.isEmpty()
                && m_vpnAllTrafficCount == tmp->vpnUuids.size();
        }
        // Ignore-automatic-DNS aggregate (batch1065): On
        // only when both families ignore auto DNS; a legacy
        // IPv4-only profile reads Off, never On, until the
        // toggle is applied again. Known only when both
        // answers arrived as yes/no.
        {
            const bool known4 =
                tmp->ignoreDns4 == QStringLiteral("yes")
                || tmp->ignoreDns4 == QStringLiteral("no");
            const bool known6 =
                tmp->ignoreDns6 == QStringLiteral("yes")
                || tmp->ignoreDns6 == QStringLiteral("no");
            m_networkInfo[QStringLiteral("ignoreAutoDns4")] =
                tmp->ignoreDns4;
            m_networkInfo[QStringLiteral("ignoreAutoDns6")] =
                tmp->ignoreDns6;
            m_networkInfo[QStringLiteral("ignoreAutoDnsKnown")] =
                known4 && known6;
            m_networkInfo[QStringLiteral("ignoreAutoDns")] =
                tmp->ignoreDns4 == QStringLiteral("yes")
                        && tmp->ignoreDns6
                               == QStringLiteral("yes")
                    ? tr("On") : tr("Off");
        }
        m_wifiAdminChecks = readWifiAdminChecks();
        // Share-from settles only when every saved profile's
        // route metric was read; a mixed/overlapping set is
        // unknown (""), never snapped to a picker entry. A
        // single saved type is the only possible uplink.
        if (tmp->ethMetrics.size() == tmp->ethUuids.size()
            && tmp->wifiMetrics.size() == tmp->wifiUuids.size()
            && (!tmp->ethUuids.isEmpty()
                || !tmp->wifiUuids.isEmpty())) {
            if (tmp->wifiUuids.isEmpty())
                m_hotspotShareFrom = tr("Ethernet");
            else if (tmp->ethUuids.isEmpty())
                m_hotspotShareFrom = tr("Wi-Fi");
            else {
                const int ethMax = *std::max_element(
                    tmp->ethMetrics.begin(), tmp->ethMetrics.end());
                const int ethMin = *std::min_element(
                    tmp->ethMetrics.begin(), tmp->ethMetrics.end());
                const int wifiMax = *std::max_element(
                    tmp->wifiMetrics.begin(),
                    tmp->wifiMetrics.end());
                const int wifiMin = *std::min_element(
                    tmp->wifiMetrics.begin(),
                    tmp->wifiMetrics.end());
                m_hotspotShareFrom = ethMax < wifiMin
                        ? tr("Ethernet")
                    : wifiMax < ethMin ? tr("Wi-Fi") : QString();
            }
        } else {
            m_hotspotShareFrom.clear();
        }
        tmp->errors.removeDuplicates(); // e.g. nmcli absent fails
                                        // every step identically
        m_networkError = tmp->errors.join(QLatin1Char('\n'));
        emit networkChanged();
        if (done) done();
    };
    // Sharing + DNSSEC reads follow the SSH rule: a tool that
    // cannot answer marks the row unknown, it does not banner the
    // whole pane (CUPS stopped / resolved inactive are normal).
    auto readDnssec = [this, tmp, finish] {
        if (tmp->primaryDevice.isEmpty()) { finish(); return; }
        run(QStringLiteral("resolvectl"),
            {QStringLiteral("status"), tmp->primaryDevice},
            8000,
            QStringLiteral("Install systemd-resolved for DNSSEC."),
            [this, finish](const CmdResult& r) {
            // "DNSSEC setting: yes" / "MulticastDNS setting: no"
            // / "LLMNR setting: resolve" — the setting lines only,
            // never the "Current Scopes" summary above them.
            // "resolve" (answer queries, do not announce) counts
            // as on for mDNS/LLMNR; the toggle writes yes/no.
            const QVector<QPair<QString, QString>> wanted{
                {QStringLiteral("DNSSEC setting:"),
                 QStringLiteral("dnssec")},
                {QStringLiteral("MulticastDNS setting:"),
                 QStringLiteral("mdns")},
                {QStringLiteral("LLMNR setting:"),
                 QStringLiteral("llmnr")}};
            for (const auto& w : wanted) {
                bool known = false, on = false;
                if (r.ok)
                    for (const QString& line :
                         r.out.split(QLatin1Char('\n'))) {
                        const QString t = line.trimmed();
                        if (!t.startsWith(w.first)) continue;
                        const QString v =
                            t.mid(w.first.size()).trimmed();
                        known = true;
                        on = v == QStringLiteral("yes")
                            || v == QStringLiteral("resolve");
                    }
                m_networkInfo[w.second + QStringLiteral("Known")] =
                    known;
                m_networkInfo[w.second] = on;
            }
            finish();
        });
    };
    // Hotspot clients from the neighbour table of the hotspot
    // interface (iw is not in the package list; `ip` is base).
    // A device that just left can linger as STALE briefly — the
    // row detail says so instead of claiming a live station list.
    auto readHotspotClients = [this, readDnssec] {
        if (!m_hotspotActive) {
            m_hotspotClients = tr("Hotspot is off");
            readDnssec(); return;
        }
        if (m_wifiDevice.isEmpty()) {
            m_hotspotClients = tr("Unknown — no Wi-Fi interface");
            readDnssec(); return;
        }
        run(QStringLiteral("ip"),
            {QStringLiteral("neigh"), QStringLiteral("show"),
             QStringLiteral("dev"), m_wifiDevice},
            8000,
            QStringLiteral("Install iproute2 (it is in the base "
                           "system) to list hotspot devices."),
            [this, readDnssec](const CmdResult& r) {
            if (!r.ok) {
                m_hotspotClients = tr("Unknown — %1").arg(r.error);
                readDnssec(); return;
            }
            QStringList addrs;
            for (const QString& line :
                 r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList f = line.simplified()
                    .split(QLatin1Char(' '));
                // "<ip> lladdr <mac> <STATE>"; FAILED/INCOMPLETE
                // entries never completed ARP/NDP — not devices.
                if (f.size() < 4
                    || !f.contains(QStringLiteral("lladdr"))
                    || f.last() == QStringLiteral("FAILED")
                    || f.last() == QStringLiteral("INCOMPLETE"))
                    continue;
                if (!addrs.contains(f.first()))
                    addrs.append(f.first());
            }
            m_hotspotClients = addrs.isEmpty()
                ? tr("No devices connected")
                : tr("%1 device(s) · %2").arg(addrs.size())
                      .arg(addrs.join(QStringLiteral(", ")));
            readDnssec();
        });
    };
    auto readSharing = [this, readHotspotClients] {
        run(QStringLiteral("cupsctl"), {}, 8000,
            QStringLiteral("Install CUPS (cups) for printer sharing."),
            [this, readHotspotClients](const CmdResult& r) {
            m_printerSharingKnown = false;
            m_cupsRemoteAdminKnown = false;
            m_cupsRemoteAnyKnown = false;
            m_cupsDebugLoggingKnown = false;
            m_cupsUserCancelAnyKnown = false;
            if (r.ok)
                for (const QString& line :
                     r.out.split(QLatin1Char('\n'))) {
                    const QString t = line.trimmed();
                    if (t.startsWith(QStringLiteral("_share_printers="))) {
                        m_printerSharingKnown = true;
                        m_printerSharing =
                            t.mid(16).trimmed() == QStringLiteral("1");
                    } else if (t.startsWith(
                                   QStringLiteral("_remote_admin="))) {
                        m_cupsRemoteAdminKnown = true;
                        m_cupsRemoteAdmin =
                            t.mid(14).trimmed() == QStringLiteral("1");
                    } else if (t.startsWith(
                                   QStringLiteral("_remote_any="))) {
                        m_cupsRemoteAnyKnown = true;
                        m_cupsRemoteAny =
                            t.mid(12).trimmed() == QStringLiteral("1");
                    } else if (t.startsWith(
                                   QStringLiteral("_debug_logging="))) {
                        m_cupsDebugLoggingKnown = true;
                        m_cupsDebugLogging =
                            t.mid(15).trimmed() == QStringLiteral("1");
                    } else if (t.startsWith(QStringLiteral(
                                   "_user_cancel_any="))) {
                        m_cupsUserCancelAnyKnown = true;
                        m_cupsUserCancelAny =
                            t.mid(17).trimmed() == QStringLiteral("1");
                    }
                }
            run(QStringLiteral("systemctl"),
                {QStringLiteral("--user"), QStringLiteral("is-active"),
                 QStringLiteral("obex")},
                8000, QStringLiteral("Install systemd (it is in the "
                                     "base system) to read service "
                                     "state."),
                [this, readHotspotClients](const CmdResult& r2) {
                // batch1085: is-active alone hid sign-in
                // enablement -- an enabled-but-stopped obex
                // read OFF / No One yet returned at next
                // sign-in. Read is-enabled too; the toggle
                // is ON if obex is running now OR enabled
                // at sign-in.
                const QString activeWord = r2.out.trimmed();
                run(QStringLiteral("systemctl"),
                    {QStringLiteral("--user"),
                     QStringLiteral("is-enabled"),
                     QStringLiteral("obex")},
                    8000, QStringLiteral("Install systemd (it is "
                                         "in the base system) to "
                                         "read service state."),
                    [this, readHotspotClients, activeWord](
                        const CmdResult& r3) {
                const auto st = GlassBluetoothSharing::parse(
                    activeWord, r3.out.trimmed());
                m_bluetoothSharingKnown = st.known;
                m_bluetoothSharingRunning = st.running;
                m_bluetoothSharingBootEnabled = st.bootEnabled;
                m_bluetoothSharing = st.on();
                // File/media sharing: unit existence is part of
                // the read — a missing Samba/Rygel unit is
                // known=false, never a guessed off.
                readUnitState(QStringLiteral("smb"), false,
                    [this, readHotspotClients](bool known, bool active) {
                    m_fileSharingKnown = known;
                    m_fileSharing = active;
                    readUnitState(QStringLiteral("rygel"), true,
                        [this, readHotspotClients](bool known2,
                                                   bool active2) {
                        m_mediaSharingKnown = known2;
                        m_mediaSharing = active2;
                        readHotspotClients();
                    });
                });
                    });
            });
        });
    };
    auto readSsh = [this, readSharing] {
        run(QStringLiteral("systemctl"),
            {QStringLiteral("is-active"), QStringLiteral("sshd")},
            8000, QStringLiteral("Install systemd (it is in the base "
                                 "system) to read service state."),
            [this, readSharing](const CmdResult& r) {
            // batch1080: is-active alone hid boot enablement --
            // an enabled-but-stopped sshd read OFF yet returned
            // after reboot. Read is-enabled too; the toggle is
            // ON if sshd is running now OR enabled at boot.
            const QString activeWord = r.out.trimmed();
            run(QStringLiteral("systemctl"),
                {QStringLiteral("is-enabled"),
                 QStringLiteral("sshd")},
                8000, QStringLiteral("Install systemd (it is in "
                                     "the base system) to read "
                                     "service state."),
                [this, readSharing, activeWord](
                    const CmdResult& r2) {
                const auto st = GlassRemoteLogin::parse(
                    activeWord, r2.out.trimmed());
                m_sshKnown = st.known;
                m_sshRunning = st.running;
                m_sshBootEnabled = st.bootEnabled;
                m_sshActive = st.on();
                readSharing();
            });
        });
    };
    // Profile properties, one -g read each (order-safe).
    auto readProps = std::make_shared<std::function<void(int)>>();
    struct Prop { QString uuid, field, key; bool secret; };
    auto props = std::make_shared<QVector<Prop>>();
    *readProps = [this, tmp, props, readProps, readSsh](int i) {
        if (i >= props->size()) { readSsh(); return; }
        const Prop pr = props->at(i);
        QStringList args;
        if (pr.secret) args << QStringLiteral("-s");
        args << QStringLiteral("-g") << pr.field
             << QStringLiteral("connection") << QStringLiteral("show")
             << QStringLiteral("uuid") << pr.uuid;
        run(QStringLiteral("nmcli"), args, 8000, kNmHint,
            [this, tmp, props, readProps, i, pr](const CmdResult& r) {
            const QString v = r.ok
                ? r.out.split(QLatin1Char('\n')).first().trimmed()
                : QString();
            if (pr.key == QStringLiteral("metered")) {
                m_networkInfo[QStringLiteral("metered")] =
                    v == QStringLiteral("yes");
                m_networkInfo[QStringLiteral("meteredKnown")] =
                    v == QStringLiteral("yes")
                    || v == QStringLiteral("no");
            } else if (pr.key == QStringLiteral("privateAddress")) {
                m_networkInfo[QStringLiteral("privateAddress")] =
                    v == QStringLiteral("random")
                        ? tr("Rotating")
                    : v.startsWith(QStringLiteral("stable"))
                        ? tr("Fixed") : tr("Off");
            } else if (pr.key == QStringLiteral("wakeOnLan")) {
                m_networkInfo[QStringLiteral("wakeOnLan")] =
                    v.contains(QStringLiteral("magic"))
                        ? tr("Magic packet") : tr("Never");
                m_networkInfo[QStringLiteral("wakeKnown")] = r.ok;
            } else if (pr.key == QStringLiteral("ipv4Method")) {
                m_networkInfo[QStringLiteral("ipv4Method")] =
                    v == QStringLiteral("auto") ? tr("Using DHCP")
                    : v == QStringLiteral("manual") ? tr("Manually")
                    : v == QStringLiteral("disabled") ? tr("Off")
                    : v; // shared/link-local/... shown verbatim
            } else if (pr.key == QStringLiteral("ipv6Method")) {
                m_networkInfo[QStringLiteral("ipv6Method")] =
                    v == QStringLiteral("auto") ? tr("Automatically")
                    : v == QStringLiteral("manual") ? tr("Manually")
                    : v == QStringLiteral("link-local")
                        ? tr("Link-local only")
                    : v == QStringLiteral("disabled") ? tr("Off")
                    : v; // ignore/dhcp/shared shown verbatim
            } else if (pr.key == QStringLiteral("mtu")) {
                bool ok = false;
                const int mtu = v.toInt(&ok);
                m_networkInfo[QStringLiteral("mtu")] =
                    !ok || mtu <= 0 ? tr("Automatic (1500)")
                    : mtu == 9000 ? tr("9000 (Jumbo)")
                    : QString::number(mtu);
            } else if (pr.key == QStringLiteral("dnsOverTls")) {
                // nmcli prints the enum as a number on some builds
                // and as a word on others; accept both, verbatim
                // anything else.
                m_networkInfo[QStringLiteral("dnsOverTls")] =
                    v == QStringLiteral("0")
                        || v == QStringLiteral("default")
                        ? tr("Default")
                    : v == QStringLiteral("1")
                        || v == QStringLiteral("no") ? tr("Off")
                    : v == QStringLiteral("2")
                        || v == QStringLiteral("opportunistic")
                        ? tr("Opportunistic (DoT)")
                    : v == QStringLiteral("3")
                        || v == QStringLiteral("yes")
                        ? tr("Strict (DoT)") : v;
            } else if (pr.key.startsWith(
                           QStringLiteral("vpnNever:"))) {
                if (r.ok) {
                    ++tmp->vpnNeverRead;
                    if (v == QStringLiteral("yes"))
                        tmp->vpnNeverYes[pr.key.mid(9)]++;
                }
            } else if (pr.key == QStringLiteral("zone")) {
                // Empty zone = firewalld's default (public).
                m_networkInfo[QStringLiteral("zone")] =
                    v == QStringLiteral("home") ? tr("Private")
                    : v.isEmpty()
                          || v == QStringLiteral("public")
                        ? tr("Public") : v;
            } else if (pr.key == QStringLiteral("manualDns")) {
                m_networkInfo[QStringLiteral("manualDns")] = v;
            } else if (pr.key == QStringLiteral("manualDns6")) {
                m_networkInfo[QStringLiteral("manualDns6")] = v;
            } else if (pr.key == QStringLiteral("hotspotMode")) {
                if (v == QStringLiteral("ap")) {
                    m_hotspotActive = true;
                    m_hotspotUuid = pr.uuid;
                }
            } else if (pr.key == QStringLiteral("hotspotSsid")) {
                if (!v.isEmpty()) m_hotspotSsid = v;
            } else if (pr.key == QStringLiteral("hotspotPsk")) {
                m_hotspotPassword = v;
            } else if (pr.key == QStringLiteral("dot1xEap")) {
                // 802-1x.eap is a list ("peap;"); the pane shows
                // the first method, empty = not an enterprise
                // profile yet.
                const QString eap = v.section(QLatin1Char(';'), 0, 0)
                                        .trimmed().toLower();
                m_networkInfo[QStringLiteral("dot1xEap")] =
                    eap == QStringLiteral("peap") ? tr("PEAP")
                    : eap == QStringLiteral("tls")
                        ? tr("TLS (certificate)")
                    : eap == QStringLiteral("ttls") ? tr("TTLS")
                    : eap == QStringLiteral("leap") ? tr("LEAP")
                    : eap;
                m_networkInfo[QStringLiteral("dot1xKnown")] = r.ok;
            } else if (pr.key == QStringLiteral("dot1xIdentity")) {
                m_networkInfo[QStringLiteral("dot1xIdentity")] = v;
            } else if (pr.key == QStringLiteral("dot1xCaCert")) {
                m_networkInfo[QStringLiteral("dot1xCaCert")] =
                    v.startsWith(QStringLiteral("file://"))
                        ? v.mid(7) : v;
            } else if (pr.key == QStringLiteral("dot1xAuto")) {
                m_networkInfo[QStringLiteral("dot1xAutoJoin")] =
                    v == QStringLiteral("yes");
            } else if (pr.key == QStringLiteral("routeMetricEth")
                       || pr.key
                              == QStringLiteral("routeMetricWifi")) {
                if (r.ok) {
                    bool ok = false;
                    const int metric = v.toInt(&ok);
                    const bool eth = pr.key
                        == QStringLiteral("routeMetricEth");
                    // -1/empty = NetworkManager default metric.
                    (eth ? tmp->ethMetrics : tmp->wifiMetrics)
                        .append(ok && metric > 0 ? metric
                                                 : eth ? 100 : 600);
                }
            } else if (pr.key == QStringLiteral("hotspotBand")) {
                m_hotspotBand = v == QStringLiteral("a")
                        ? tr("5 GHz")
                    : v == QStringLiteral("bg") ? tr("2.4 GHz")
                                                : tr("Automatic");
            } else if (pr.key == QStringLiteral("ignoreAutoDns")) {
                // Raw answer; the settle label aggregates both
                // families in finish (batch1065).
                tmp->ignoreDns4 = v;
            } else if (pr.key
                       == QStringLiteral("ignoreAutoDns6")) {
                tmp->ignoreDns6 = v;
            } else if (pr.key == QStringLiteral("ipv6Privacy")) {
                // NMSettingIP6ConfigPrivacy; nmcli prints the
                // number, anything unrecognised stays verbatim.
                m_networkInfo[QStringLiteral("ipv6Privacy")] =
                    v.isEmpty() || v == QStringLiteral("-1")
                        ? tr("Default")
                    : v == QStringLiteral("0") ? tr("Off")
                    : v == QStringLiteral("1")
                        ? tr("Prefer public address")
                    : v == QStringLiteral("2")
                        ? tr("Prefer temporary address") : v;
            } else if (pr.key == QStringLiteral("autoPriority")) {
                bool ok = false;
                const int prio = v.toInt(&ok);
                m_networkInfo[QStringLiteral("autoPriority")] =
                    !ok || prio == 0 ? tr("Normal")
                    : prio == 10 ? tr("High")
                    : prio == -10 ? tr("Low") : v;
            } else if (pr.key
                       == QStringLiteral("reconnectRetries")) {
                // -1 = NetworkManager default; other counts the
                // picker does not offer (0 = retry forever) stay
                // verbatim rather than snapping to an entry.
                m_networkInfo[QStringLiteral("reconnectRetries")] =
                    v.isEmpty() || v == QStringLiteral("-1")
                        ? tr("Default")
                    : v == QStringLiteral("1") ? tr("1 try")
                    : v == QStringLiteral("4") ? tr("4 tries")
                    : v == QStringLiteral("10") ? tr("10 tries")
                                                : v;
            } else if (pr.key == QStringLiteral("wifiBand")) {
                m_networkInfo[QStringLiteral("wifiBand")] =
                    v.isEmpty() ? tr("Automatic")
                    : v == QStringLiteral("a") ? tr("5 GHz")
                    : v == QStringLiteral("bg") ? tr("2.4 GHz")
                                                : v;
            } else if (pr.key == QStringLiteral("wifiPowersave")) {
                // NMSettingWirelessPowersave: 0 default, 1 ignore
                // (driver decides), 2 disable, 3 enable.
                m_networkInfo[QStringLiteral("wifiPowersave")] =
                    v.isEmpty() || v == QStringLiteral("0")
                        ? tr("Default")
                    : v == QStringLiteral("3") ? tr("On")
                    : v == QStringLiteral("2") ? tr("Off")
                    : v == QStringLiteral("1")
                        ? tr("Driver default") : v;
            } else if (pr.key == QStringLiteral("wifiHidden")) {
                m_networkInfo[QStringLiteral("wifiHidden")] =
                    v == QStringLiteral("yes") ? tr("On") : tr("Off");
                m_networkInfo[QStringLiteral("wifiHiddenKnown")] =
                    v == QStringLiteral("yes")
                    || v == QStringLiteral("no");
            } else if (pr.key == QStringLiteral("wifiSecurity")) {
                // 802-11-wireless-security.key-mgmt; empty = open
                // network (no security setting on the profile).
                m_networkInfo[QStringLiteral("wifiSecurity")] =
                    v.isEmpty() ? tr("Open (no password)")
                    : v == QStringLiteral("wpa-psk")
                        ? tr("WPA2/WPA3 Personal")
                    : v == QStringLiteral("sae") ? tr("WPA3 Personal")
                    : v == QStringLiteral("wpa-eap")
                        ? tr("WPA2/WPA3 Enterprise")
                    : v == QStringLiteral("owe")
                        ? tr("OWE (enhanced open)")
                    : v == QStringLiteral("none") ? tr("WEP")
                    : v; // anything else verbatim
            } else if (pr.key == QStringLiteral("neverDefault")) {
                m_networkInfo[QStringLiteral("neverDefault")] =
                    v == QStringLiteral("yes") ? tr("On") : tr("Off");
                m_networkInfo[QStringLiteral("neverDefaultKnown")] =
                    v == QStringLiteral("yes")
                    || v == QStringLiteral("no");
            } else if (pr.key
                       == QStringLiteral("hotspotIsolation")) {
                m_networkInfo[QStringLiteral("hotspotIsolation")] =
                    v == QStringLiteral("yes") ? tr("On") : tr("Off");
                m_networkInfo[QStringLiteral(
                    "hotspotIsolationKnown")] =
                    v == QStringLiteral("yes")
                    || v == QStringLiteral("no");
            } else if (pr.key == QStringLiteral("dhcpHostname")
                       || pr.key == QStringLiteral("dhcp6Hostname")
                       || pr.key == QStringLiteral("ignoreAutoRoutes")
                       || pr.key
                              == QStringLiteral("ignoreAutoRoutes6")
                       || pr.key
                              == QStringLiteral("wifiScanRandMac")) {
                // Boolean profile fields, stored as settle labels.
                m_networkInfo[pr.key] =
                    v == QStringLiteral("yes") ? tr("On") : tr("Off");
                m_networkInfo[pr.key + QStringLiteral("Known")] =
                    v == QStringLiteral("yes")
                    || v == QStringLiteral("no");
            } else if (pr.key == QStringLiteral("ipv6AddrGen")) {
                // NMSettingIP6ConfigAddrGenMode: 0 eui64,
                // 1 stable-privacy, 2 default-or-eui64, 3 default;
                // nmcli may print the word instead of the number.
                m_networkInfo[QStringLiteral("ipv6AddrGen")] =
                    v.isEmpty() || v == QStringLiteral("3")
                        || v == QStringLiteral("default")
                        ? tr("Default")
                    : v == QStringLiteral("1")
                        || v == QStringLiteral("stable-privacy")
                        ? tr("Stable privacy")
                    : v == QStringLiteral("0")
                        || v == QStringLiteral("eui64")
                        ? tr("EUI-64 (hardware)")
                    : v == QStringLiteral("2")
                        || v == QStringLiteral("default-or-eui64")
                        ? tr("Default or EUI-64") : v;
            } else if (pr.key == QStringLiteral("dhcpTimeout")) {
                // 0 = globally configured default (usually 45s);
                // counts the picker does not offer stay verbatim.
                m_networkInfo[QStringLiteral("dhcpTimeout")] =
                    v.isEmpty() || v == QStringLiteral("0")
                        ? tr("Default")
                    : v == QStringLiteral("15") ? tr("15 seconds")
                    : v == QStringLiteral("45") ? tr("45 seconds")
                    : v == QStringLiteral("90") ? tr("90 seconds")
                                                : v;
            } else if (pr.key == QStringLiteral("authRetries")) {
                // -1 = global default; 0 = retry forever, shown
                // verbatim rather than snapped to a picker entry.
                m_networkInfo[QStringLiteral("authRetries")] =
                    v.isEmpty() || v == QStringLiteral("-1")
                        ? tr("Default")
                    : v == QStringLiteral("1") ? tr("1 try")
                    : v == QStringLiteral("3") ? tr("3 tries")
                    : v == QStringLiteral("5") ? tr("5 tries") : v;
            } else if (pr.key
                       == QStringLiteral("manualSearchDomains")) {
                m_networkInfo[QStringLiteral(
                    "manualSearchDomains")] = v;
            }
            (*readProps)(i + 1);
        });
    };
    auto queueProps = [this, tmp, props, readProps] {
        if (!tmp->primaryUuid.isEmpty()) {
            props->append({tmp->primaryUuid,
                           QStringLiteral("connection.metered"),
                           QStringLiteral("metered"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv4.method"),
                           QStringLiteral("ipv4Method"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv6.method"),
                           QStringLiteral("ipv6Method"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("connection.dns-over-tls"),
                           QStringLiteral("dnsOverTls"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("connection.zone"),
                           QStringLiteral("zone"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv4.dns"),
                           QStringLiteral("manualDns"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv4.ignore-auto-dns"),
                           QStringLiteral("ignoreAutoDns"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv6.dns"),
                           QStringLiteral("manualDns6"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv6.ignore-auto-dns"),
                           QStringLiteral("ignoreAutoDns6"),
                           false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv6.ip6-privacy"),
                           QStringLiteral("ipv6Privacy"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("connection."
                                          "autoconnect-priority"),
                           QStringLiteral("autoPriority"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("connection."
                                          "autoconnect-retries"),
                           QStringLiteral("reconnectRetries"),
                           false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv4.never-default"),
                           QStringLiteral("neverDefault"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv4.dns-search"),
                           QStringLiteral("manualSearchDomains"),
                           false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv4.dhcp-send-hostname"),
                           QStringLiteral("dhcpHostname"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv6.dhcp-send-hostname"),
                           QStringLiteral("dhcp6Hostname"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv4.ignore-auto-routes"),
                           QStringLiteral("ignoreAutoRoutes"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv6.ignore-auto-routes"),
                           QStringLiteral("ignoreAutoRoutes6"),
                           false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv6.addr-gen-mode"),
                           QStringLiteral("ipv6AddrGen"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("ipv4.dhcp-timeout"),
                           QStringLiteral("dhcpTimeout"), false});
            props->append({tmp->primaryUuid,
                           QStringLiteral("connection.auth-retries"),
                           QStringLiteral("authRetries"), false});
            // MTU lives on the device-type setting of the profile.
            const QString mtuField =
                tmp->primaryType == QStringLiteral("802-11-wireless")
                    ? QStringLiteral("802-11-wireless.mtu")
                    : QStringLiteral("802-3-ethernet.mtu");
            m_networkInfo[QStringLiteral("mtuField")] = mtuField;
            props->append({tmp->primaryUuid, mtuField,
                           QStringLiteral("mtu"), false});
        }
        for (const QString& uuid : tmp->ethUuids)
            props->append({uuid,
                           QStringLiteral("ipv4.route-metric"),
                           QStringLiteral("routeMetricEth"), false});
        for (const QString& uuid : tmp->wifiUuids)
            props->append({uuid,
                           QStringLiteral("ipv4.route-metric"),
                           QStringLiteral("routeMetricWifi"), false});
        for (const QString& uuid : tmp->vpnUuids) {
            props->append({uuid,
                           QStringLiteral("ipv4.never-default"),
                           QStringLiteral("vpnNever:") + uuid, false});
            props->append({uuid,
                           QStringLiteral("ipv6.never-default"),
                           QStringLiteral("vpnNever:") + uuid, false});
        }
        if (!tmp->wifiUuid.isEmpty()) {
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-11-wireless."
                                          "cloned-mac-address"),
                           QStringLiteral("privateAddress"), false});
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-11-wireless.mode"),
                           QStringLiteral("hotspotMode"), false});
            // 802.1X fields of the joined Wi-Fi profile.
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-1x.eap"),
                           QStringLiteral("dot1xEap"), false});
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-1x.identity"),
                           QStringLiteral("dot1xIdentity"), false});
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-1x.ca-cert"),
                           QStringLiteral("dot1xCaCert"), false});
            props->append({tmp->wifiUuid,
                           QStringLiteral("connection.autoconnect"),
                           QStringLiteral("dot1xAuto"), false});
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-11-wireless.band"),
                           QStringLiteral("wifiBand"), false});
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-11-wireless."
                                          "powersave"),
                           QStringLiteral("wifiPowersave"), false});
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-11-wireless.hidden"),
                           QStringLiteral("wifiHidden"), false});
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-11-wireless-security."
                                          "key-mgmt"),
                           QStringLiteral("wifiSecurity"), false});
            props->append({tmp->wifiUuid,
                           QStringLiteral("802-11-wireless."
                                          "scan-rand-mac-address"),
                           QStringLiteral("wifiScanRandMac"),
                           false});
        }
        if (!tmp->ethUuid.isEmpty())
            props->append({tmp->ethUuid,
                           QStringLiteral("802-3-ethernet.wake-on-lan"),
                           QStringLiteral("wakeOnLan"), false});
        // Only the Hotspot profile's secrets are read — never the
        // password of a network this computer merely joined.
        const QString hs = tmp->hotspotProfileUuid;
        if (!hs.isEmpty()) {
            props->append({hs, QStringLiteral("802-11-wireless.ssid"),
                           QStringLiteral("hotspotSsid"), false});
            props->append({hs,
                           QStringLiteral("802-11-wireless-security.psk"),
                           QStringLiteral("hotspotPsk"), true});
            props->append({hs, QStringLiteral("802-11-wireless.band"),
                           QStringLiteral("hotspotBand"), false});
            props->append({hs,
                           QStringLiteral("802-11-wireless."
                                          "ap-isolation"),
                           QStringLiteral("hotspotIsolation"),
                           false});
            m_networkInfo[QStringLiteral("hotspotUuid")] = hs;
        }
        (*readProps)(0);
    };
    auto readDevice = [this, tmp, queueProps] {
        if (tmp->primaryDevice.isEmpty()) { queueProps(); return; }
        run(QStringLiteral("nmcli"),
            {QStringLiteral("device"), QStringLiteral("show"),
             tmp->primaryDevice},
            8000, kNmHint,
            [this, tmp, queueProps](const CmdResult& r) {
            if (!r.ok) {
                tmp->errors.append(r.error);
                queueProps(); return;
            }
            QMap<QString, QString> kv;
            for (const QString& line : r.out.split(QLatin1Char('\n'))) {
                const int colon = line.indexOf(QLatin1Char(':'));
                if (colon <= 0) continue;
                kv[line.left(colon).trimmed()] =
                    line.mid(colon + 1).trimmed();
            }
            auto put = [this, &kv](const char* key, const char* field) {
                const QString v = kv.value(QLatin1String(field));
                if (!v.isEmpty() && v != QStringLiteral("--"))
                    m_networkInfo[QLatin1String(key)] = v;
            };
            const QString addr = kv.value(QStringLiteral("IP4.ADDRESS[1]"));
            if (!addr.isEmpty()) {
                m_networkInfo[QStringLiteral("ipv4")] =
                    addr.section(QLatin1Char('/'), 0, 0);
                const int prefix =
                    addr.section(QLatin1Char('/'), 1).toInt();
                if (prefix > 0 && prefix <= 32) {
                    const quint32 mask = prefix == 32
                        ? 0xffffffffu : (0xffffffffu << (32 - prefix));
                    m_networkInfo[QStringLiteral("subnet")] =
                        QStringLiteral("%1.%2.%3.%4")
                            .arg((mask >> 24) & 255).arg((mask >> 16) & 255)
                            .arg((mask >> 8) & 255).arg(mask & 255);
                }
            }
            put("state", "GENERAL.STATE");
            // Link rate from sysfs (Ethernet reports it; many
            // Wi-Fi drivers report -1/unknown, shown honestly).
            {
                const QString base = sysRootDir()
                    + QStringLiteral("/class/net/%1/")
                          .arg(tmp->primaryDevice);
                bool okSpeed = false;
                const int speed = readTextFile(
                    base + QStringLiteral("speed")).toInt(&okSpeed);
                if (okSpeed && speed > 0) {
                    const QString duplex = readTextFile(
                        base + QStringLiteral("duplex"));
                    m_networkInfo[QStringLiteral("linkSpeed")] =
                        speed >= 1000
                            ? tr("%1 Gbps").arg(speed / 1000.0, 0,
                                                'g', 3)
                            : tr("%1 Mbps").arg(speed);
                    if (duplex == QStringLiteral("full")
                        || duplex == QStringLiteral("half"))
                        m_networkInfo[QStringLiteral("linkSpeed")] =
                            m_networkInfo.value(
                                QStringLiteral("linkSpeed"))
                                .toString()
                            + tr(" \u00b7 %1 duplex").arg(duplex);
                }
            }
            put("gateway", "IP4.GATEWAY");
            put("mac", "GENERAL.HWADDR");
            put("ipv6", "IP6.ADDRESS[1]");
            put("domain", "IP4.DOMAIN[1]");
            QStringList dns;
            for (int i = 1; i <= 4; ++i) {
                const QString d = kv.value(
                    QStringLiteral("IP4.DNS[%1]").arg(i));
                if (!d.isEmpty() && d != QStringLiteral("--"))
                    dns << d;
            }
            if (!dns.isEmpty())
                m_networkInfo[QStringLiteral("dns")] =
                    dns.join(QStringLiteral(", "));
            queueProps();
        });
    };
    auto readConnections = [this, tmp, readDevice] {
        run(QStringLiteral("nmcli"),
            {QStringLiteral("-t"), QStringLiteral("-f"),
             QStringLiteral("NAME,UUID,TYPE,ACTIVE,DEVICE,"
                            "AUTOCONNECT,AUTOCONNECT-PRIORITY"),
             QStringLiteral("connection"), QStringLiteral("show")},
            10000, kNmHint,
            [this, tmp, readDevice](const CmdResult& r) {
            if (!r.ok) {
                tmp->errors.append(r.error);
                // Aggregates are unknown, not off/manual, when the
                // profile list itself could not be read.
                m_wifiAutoJoinKnown = false;
                m_wifiAutoJoinAll = false;
                m_wifiAutoJoinCount = 0;
                m_wifiAutoJoinTotal = 0;
                m_vpnAutoJoinKnown = false;
                m_vpnAutoJoinAll = false;
                m_vpnAutoJoinCount = 0;
                m_vpnAutoJoinTotal = 0;
                m_vpnAllTrafficKnown = false;
                m_vpnAllTraffic = false;
                m_vpnAllTrafficCount = 0;
                m_serviceOrder.clear();
                readDevice(); return;
            }
            QVariantList vpns;
            int wifiAutoTotal = 0, wifiAutoOn = 0;
            int vpnAutoOn = 0;
            QVector<int> ethPrio, wifiPrio;
            m_hotspotActive = false;
            m_hotspotProfile = false;
            m_hotspotUuid.clear();
            m_hotspotPassword.clear();
            m_networkInfo = QVariantMap{};
            for (const QString& line :
                 r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList f = splitTerse(line);
                if (f.size() < 5) continue;
                const QString name = f.at(0), uuid = f.at(1);
                const QString type = f.at(2);
                const bool active =
                    f.at(3).trimmed() == QStringLiteral("yes");
                const QString device = f.at(4).trimmed();
                if (type == QStringLiteral("vpn")
                    || type == QStringLiteral("wireguard")) {
                    tmp->vpnUuids.append(uuid);
                    if (f.size() >= 6
                        && f.at(5).trimmed() == QStringLiteral("yes"))
                        ++vpnAutoOn;
                    vpns.append(QVariantMap{
                        {QStringLiteral("name"), name},
                        {QStringLiteral("uuid"), uuid},
                        {QStringLiteral("type"), type},
                        {QStringLiteral("active"), active},
                        {QStringLiteral("device"), device}});
                    continue;
                }
                // Aggregates for the global auto-join switch and
                // service order. The Hotspot profile is excluded:
                // auto-joining / prioritising it would auto-start
                // sharing, which neither row promises.
                const bool isHotspot =
                    name == QStringLiteral("Hotspot")
                    && type == QStringLiteral("802-11-wireless");
                if (!isHotspot
                    && type == QStringLiteral("802-11-wireless")) {
                    ++wifiAutoTotal;
                    if (f.size() >= 6
                        && f.at(5).trimmed() == QStringLiteral("yes"))
                        ++wifiAutoOn;
                    wifiPrio.append(f.size() >= 7
                                        ? f.at(6).trimmed().toInt() : 0);
                }
                if (type == QStringLiteral("802-3-ethernet")) {
                    ethPrio.append(f.size() >= 7
                                       ? f.at(6).trimmed().toInt() : 0);
                    tmp->ethUuids.append(uuid);
                }
                if (!isHotspot
                    && type == QStringLiteral("802-11-wireless"))
                    tmp->wifiUuids.append(uuid);
                if (type == QStringLiteral("802-3-ethernet")
                    && (tmp->ethUuid.isEmpty() || active))
                    tmp->ethUuid = uuid;
                if (name == QStringLiteral("Hotspot")
                    && type == QStringLiteral("802-11-wireless")) {
                    tmp->hotspotProfileUuid = uuid;
                    m_hotspotProfile = true;
                }
                if (!active || device.isEmpty()
                    || device == QStringLiteral("lo"))
                    continue;
                if (type == QStringLiteral("802-11-wireless")) {
                    tmp->wifiUuid = uuid;
                    m_wifiDevice = device;
                }
                const bool primaryType =
                    type == QStringLiteral("802-11-wireless")
                    || type == QStringLiteral("802-3-ethernet");
                if (primaryType
                    && (tmp->primaryUuid.isEmpty()
                        || type == QStringLiteral("802-11-wireless"))) {
                    tmp->primaryUuid = uuid;
                    tmp->primaryDevice = device;
                    tmp->primaryType = type;
                    m_networkInfo[QStringLiteral("connection")] = name;
                    m_networkInfo[QStringLiteral("device")] = device;
                    m_networkInfo[QStringLiteral("type")] = type;
                }
            }
            m_wifiAutoJoinTotal = wifiAutoTotal;
            m_wifiAutoJoinCount = wifiAutoOn;
            // Known = the profile list was read (even when empty);
            // unknown only when nmcli itself failed, above.
            m_wifiAutoJoinKnown = true;
            m_wifiAutoJoinAll =
                wifiAutoTotal > 0 && wifiAutoOn == wifiAutoTotal;
            m_vpnAutoJoinTotal = tmp->vpnUuids.size();
            m_vpnAutoJoinCount = vpnAutoOn;
            m_vpnAutoJoinKnown = true;
            m_vpnAutoJoinAll = m_vpnAutoJoinTotal > 0
                && vpnAutoOn == m_vpnAutoJoinTotal;
            // A missing service type counts as priority 0 (the
            // NetworkManager default), so writing +10/-10 settles
            // on re-read even on a Wi-Fi-only or Ethernet-only
            // machine. Overlapping ranges are a manual order.
            if (ethPrio.isEmpty() && wifiPrio.isEmpty()) {
                m_serviceOrder.clear();
            } else {
                const QVector<int> ethVals =
                    ethPrio.isEmpty() ? QVector<int>{0} : ethPrio;
                const QVector<int> wifiVals =
                    wifiPrio.isEmpty() ? QVector<int>{0} : wifiPrio;
                const int ethMin = *std::min_element(ethVals.begin(),
                                                     ethVals.end());
                const int ethMax = *std::max_element(ethVals.begin(),
                                                     ethVals.end());
                const int wifiMin = *std::min_element(wifiVals.begin(),
                                                      wifiVals.end());
                const int wifiMax = *std::max_element(wifiVals.begin(),
                                                      wifiVals.end());
                m_serviceOrder = ethMin > wifiMax
                        ? tr("Ethernet first")
                    : wifiMin > ethMax ? tr("Wi-Fi first")
                                       : tr("Manual order");
            }
            m_vpns = vpns;
            {
                QStringList activeVpn;
                for (const QVariant& v : vpns) {
                    const QVariantMap m = v.toMap();
                    if (!m.value(QStringLiteral("active")).toBool())
                        continue;
                    const QString dev =
                        m.value(QStringLiteral("device")).toString();
                    activeVpn.append(
                        m.value(QStringLiteral("name")).toString()
                        + (dev.isEmpty() ? QString()
                                         : QStringLiteral(" (%1)")
                                               .arg(dev)));
                }
                m_vpnAppsStatus = !activeVpn.isEmpty()
                    ? tr("All apps via %1 · per-app selection "
                         "needs a cgroup tunnel backend")
                          .arg(activeVpn.join(QStringLiteral(", ")))
                    : vpns.isEmpty()
                    ? tr("No VPN configured · per-app selection "
                         "needs a cgroup tunnel backend")
                    : tr("%1 configured, none active · per-app "
                         "selection needs a cgroup tunnel backend")
                          .arg(vpns.size());
            }
            m_networkInfo[QStringLiteral("primaryUuid")] =
                tmp->primaryUuid;
            m_networkInfo[QStringLiteral("wifiUuid")] = tmp->wifiUuid;
            m_networkInfo[QStringLiteral("ethUuid")] = tmp->ethUuid;
            if (m_hotspotSsid.isEmpty())
                m_hotspotSsid = hostName() + QStringLiteral("-Vision");
            readDevice();
        });
    };
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("WIFI,WWAN"), QStringLiteral("radio")},
        8000, kNmHint,
        [this, tmp, readConnections](const CmdResult& r) {
        bool nmKnown = false, nmOff = false;
        if (r.ok) {
            const QStringList f =
                splitTerse(r.out.split(QLatin1Char('\n')).first());
            if (f.size() >= 2) {
                nmKnown = true;
                nmOff =
                    f.at(0).trimmed() == QStringLiteral("disabled")
                    && f.at(1).trimmed() == QStringLiteral("disabled");
            }
        } else {
            tmp->errors.append(r.error);
        }
        // Security batch1110: airplane is ALL radios off, and
        // nmcli radio covers only Wi-Fi + mobile broadband --
        // Bluetooth is a separate radio. A powered Bluetooth
        // adapter means airplane is off however nmcli reads;
        // no controller / no bluez-utils means no Bluetooth
        // radio to silence; anything else is unknown.
        run(QStringLiteral("bluetoothctl"),
            {QStringLiteral("show")}, 8000, kBtHint,
            [this, tmp, readConnections, nmKnown, nmOff](
                const CmdResult& rb) {
            const bool btKnown = btNoRadio(rb.out, rb.err, rb.error)
                || rb.out.contains(QStringLiteral("Powered: yes"))
                || rb.out.contains(QStringLiteral("Powered: no"));
            const bool btPowered =
                rb.out.contains(QStringLiteral("Powered: yes"));
            m_airplaneKnown = nmKnown && btKnown;
            m_airplane = m_airplaneKnown && nmOff && !btPowered;
        // Wi-Fi device name even when disconnected (hotspot needs it).
        run(QStringLiteral("nmcli"),
            {QStringLiteral("-t"), QStringLiteral("-f"),
             QStringLiteral("DEVICE,TYPE"),
             QStringLiteral("device"), QStringLiteral("status")},
            8000, kNmHint,
            [this, readConnections](const CmdResult& r2) {
            if (r2.ok && m_wifiDevice.isEmpty())
                for (const QString& line :
                     r2.out.split(QLatin1Char('\n'),
                                  Qt::SkipEmptyParts)) {
                    const QStringList f = splitTerse(line);
                    if (f.size() >= 2
                        && f.at(1).trimmed() == QStringLiteral("wifi"))
                        m_wifiDevice = f.at(0).trimmed();
                }
            readConnections();
        });
            });
    });
}
void SettingsBackend::setAirplaneMode(bool on) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    // Security batch1110: "all radios off" must include
    // Bluetooth -- nmcli radio all covers only Wi-Fi + mobile
    // broadband, so Bluetooth stayed powered/discoverable
    // while the toggle settled ON clean. Turning airplane off
    // re-enables Wi-Fi/mobile only; Bluetooth stays off (the
    // row detail says so), never silently re-powered.
    auto settle = [this, on](const QString& setError) {
        readNetwork([this, on, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (!m_airplaneKnown)
                m_networkError = tr(
                    "Airplane mode was turned %1, but the radio "
                    "state could not be read back.")
                    .arg(on ? tr("on") : tr("off"));
            else if (m_airplane != on)
                m_networkError = tr(
                    "Airplane mode was turned %1, but a radio "
                    "still reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_airplane ? tr("off") : tr("on"));
            emit networkChanged();
            refreshWifi(false);
            refreshBluetooth();
        });
    };
    run(QStringLiteral("nmcli"),
        {QStringLiteral("radio"), QStringLiteral("all"),
         on ? QStringLiteral("off") : QStringLiteral("on")},
        10000, kNmHint, [this, on, settle](const CmdResult& r) {
        if (!r.ok || !on) {
            settle(r.ok ? QString() : r.error);
            return;
        }
        run(QStringLiteral("bluetoothctl"),
            {QStringLiteral("power"), QStringLiteral("off")},
            10000, kBtHint, [settle](const CmdResult& rb) {
            QString fail = btFailure(rb.ok, rb.out, rb.err,
                                     rb.error);
            if (btNoRadio(rb.out, rb.err, rb.error))
                fail.clear(); // no Bluetooth radio to silence
            else if (fail.isEmpty()
                     && !rb.out.contains(
                            QStringLiteral("succeeded")))
                fail = rb.out.trimmed().isEmpty()
                    ? tr("bluetoothctl did not confirm power off.")
                    : rb.out.trimmed();
            settle(fail.isEmpty() ? QString()
                   : tr("Wi-Fi and mobile broadband are off, "
                        "but Bluetooth could not be turned "
                        "off: %1").arg(fail));
        });
    });
}
void SettingsBackend::nmModify(const QString& uuid,
                               const QString& field,
                               const QString& value,
                               std::function<void(const QString&)> done) {
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("modify"),
         QStringLiteral("uuid"), uuid, field, value},
        15000, kNmHint,
        [done](const CmdResult& r) { done(r.ok ? QString() : r.error); });
}
void SettingsBackend::nmModifyMany(
        const QVector<QStringList>& jobs,
        std::function<void(const QString&)> done) {
    auto step = std::make_shared<std::function<void(int)>>();
    auto errors = std::make_shared<QStringList>();
    *step = [this, jobs, done, step, errors](int i) {
        if (i >= jobs.size()) {
            done(errors->join(QLatin1Char('\n')));
            return;
        }
        const QStringList job = jobs.at(i); // {uuid, field, value}
        nmModify(job.at(0), job.at(1), job.at(2),
                 [step, errors, i](const QString& error) {
            if (!error.isEmpty()) errors->append(error);
            (*step)(i + 1);
        });
    };
    (*step)(0);
}
void SettingsBackend::setWifiAutoJoinKnown(bool on) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    // Fresh profile list: the aggregate must apply to the profiles
    // NetworkManager holds now, not a stale pane snapshot.
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("NAME,UUID,TYPE"),
         QStringLiteral("connection"), QStringLiteral("show")},
        10000, kNmHint, [this, on](const CmdResult& r) {
        if (!r.ok) { networkFail(r.error); return; }
        QVector<QStringList> jobs;
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = splitTerse(line);
            if (f.size() < 3
                || f.at(2) != QStringLiteral("802-11-wireless")
                || f.at(0) == QStringLiteral("Hotspot"))
                continue; // never auto-start the hotspot profile
            jobs.append({f.at(1),
                         QStringLiteral("connection.autoconnect"),
                         on ? QStringLiteral("yes")
                            : QStringLiteral("no")});
        }
        if (jobs.isEmpty()) {
            networkFail(tr("No saved Wi-Fi networks yet — join a "
                           "network first, then auto-join applies "
                           "to it."));
            return;
        }
        nmModifyMany(jobs, [this, on](const QString& writeError) {
            readNetwork([this, on, writeError] {
                m_networkBusy = false;
                const bool settled = m_wifiAutoJoinKnown
                    && (on ? m_wifiAutoJoinCount == m_wifiAutoJoinTotal
                           : m_wifiAutoJoinCount == 0);
                if (!writeError.isEmpty())
                    m_networkError = writeError;
                else if (!settled)
                    m_networkError = tr(
                        "Auto-join was turned %1 for every saved "
                        "network, but NetworkManager still reports "
                        "%2 of %3 auto-joining.")
                        .arg(on ? tr("on") : tr("off"))
                        .arg(m_wifiAutoJoinCount)
                        .arg(m_wifiAutoJoinTotal);
                emit networkChanged();
                refreshKnownWifi(); // per-network list must agree
            });
        });
    });
}
void SettingsBackend::setServiceOrder(const QString& label) {
    int ethPrio, wifiPrio;
    if (label == tr("Ethernet first")) { ethPrio = 10; wifiPrio = -10; }
    else if (label == tr("Wi-Fi first")) { ethPrio = -10; wifiPrio = 10; }
    else if (label == tr("Manual order")) { ethPrio = 0; wifiPrio = 0; }
    else {
        networkFail(tr("Unknown service order: %1").arg(label));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("NAME,UUID,TYPE"),
         QStringLiteral("connection"), QStringLiteral("show")},
        10000, kNmHint,
        [this, label, ethPrio, wifiPrio](const CmdResult& r) {
        if (!r.ok) { networkFail(r.error); return; }
        QVector<QStringList> jobs;
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = splitTerse(line);
            if (f.size() < 3) continue;
            const bool eth =
                f.at(2) == QStringLiteral("802-3-ethernet");
            const bool wifi =
                f.at(2) == QStringLiteral("802-11-wireless")
                && f.at(0) != QStringLiteral("Hotspot");
            if (!eth && !wifi) continue;
            jobs.append({f.at(1),
                         QStringLiteral("connection."
                                        "autoconnect-priority"),
                         QString::number(eth ? ethPrio : wifiPrio)});
        }
        if (jobs.isEmpty()) {
            networkFail(tr("No saved Ethernet or Wi-Fi profiles "
                           "exist, so there is no service order "
                           "to set."));
            return;
        }
        nmModifyMany(jobs, [this, label](const QString& writeError) {
            readNetwork([this, label, writeError] {
                m_networkBusy = false;
                if (!writeError.isEmpty())
                    m_networkError = writeError;
                else if (m_serviceOrder != label)
                    m_networkError = tr(
                        "Service order was set to %1, but "
                        "NetworkManager still reports %2.")
                        .arg(label, m_serviceOrder.isEmpty()
                                        ? tr("unknown")
                                        : m_serviceOrder);
                emit networkChanged();
            });
        });
    });
}
void SettingsBackend::setMetered(bool on) {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("primaryUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active connection to mark metered — "
                       "join a network first."));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    nmModify(uuid, QStringLiteral("connection.metered"),
             on ? QStringLiteral("yes") : QStringLiteral("no"),
             [this, on](const QString& setError) {
        readNetwork([this, on, setError] {
            m_networkBusy = false;
            const bool got =
                m_networkInfo.value(QStringLiteral("metered")).toBool();
            if (!setError.isEmpty()) m_networkError = setError;
            else if (got != on)
                m_networkError = tr(
                    "Metered was set %1, but NetworkManager still "
                    "reports it %2.")
                    .arg(on ? tr("on") : tr("off"),
                         got ? tr("on") : tr("off"));
            emit networkChanged();
        });
    });
}
void SettingsBackend::setPrivateWifiAddress(const QString& label) {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("wifiUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active Wi-Fi connection — the private "
                       "address is set per joined network."));
        return;
    }
    const QString value = label == tr("Rotating")
            ? QStringLiteral("random")
        : label == tr("Fixed") ? QStringLiteral("stable")
                               : QStringLiteral("preserve");
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    nmModify(uuid,
             QStringLiteral("802-11-wireless.cloned-mac-address"),
             value, [this, label](const QString& setError) {
        readNetwork([this, label, setError] {
            m_networkBusy = false;
            const QString got = m_networkInfo
                .value(QStringLiteral("privateAddress")).toString();
            if (!setError.isEmpty()) m_networkError = setError;
            else if (got != label)
                m_networkError = tr(
                    "Private Wi-Fi address was set to %1, but "
                    "NetworkManager still reports %2.")
                    .arg(label, got);
            emit networkChanged();
        });
    });
}
void SettingsBackend::setWakeOnLan(const QString& label) {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("ethUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No Ethernet connection profile exists, so "
                       "Wake-on-LAN has nothing to apply to."));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    nmModify(uuid, QStringLiteral("802-3-ethernet.wake-on-lan"),
             label == tr("Magic packet") ? QStringLiteral("magic")
                                         : QStringLiteral("ignore"),
             [this, label](const QString& setError) {
        readNetwork([this, label, setError] {
            m_networkBusy = false;
            const QString got = m_networkInfo
                .value(QStringLiteral("wakeOnLan")).toString();
            if (!setError.isEmpty()) m_networkError = setError;
            else if (got != label)
                m_networkError = tr(
                    "Wake for network access was set to %1, but "
                    "NetworkManager still reports %2.")
                    .arg(label, got);
            emit networkChanged();
        });
    });
}
void SettingsBackend::setVpnActive(const QString& uuid, bool on) {
    if (!validUuid(uuid)) {
        networkFail(tr("Not a VPN configuration id: %1").arg(uuid));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"),
         on ? QStringLiteral("up") : QStringLiteral("down"),
         QStringLiteral("uuid"), uuid},
        45000, kNmHint, [this, uuid, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, uuid, on, setError] {
            m_networkBusy = false;
            bool got = false, found = false;
            for (const QVariant& v : m_vpns)
                if (v.toMap().value(QStringLiteral("uuid")).toString()
                        == uuid) {
                    found = true;
                    got = v.toMap()
                              .value(QStringLiteral("active")).toBool();
                }
            if (!setError.isEmpty()) m_networkError = setError;
            else if (!found)
                m_networkError = tr(
                    "That VPN configuration is no longer listed.");
            else if (got != on)
                m_networkError = tr(
                    "The VPN was turned %1, but NetworkManager "
                    "still reports it %2.")
                    .arg(on ? tr("on") : tr("off"),
                         got ? tr("active") : tr("inactive"));
            emit networkChanged();
        });
    });
}
void SettingsBackend::setHotspot(bool on) {
    if (m_networkBusy) return;
    if (on && m_wifiDevice.isEmpty()) {
        networkFail(tr("No Wi-Fi adapter was found, so this computer "
                       "cannot share a hotspot."));
        return;
    }
    if (!on && m_hotspotUuid.isEmpty()) {
        networkFail(tr("The hotspot is not running."));
        return;
    }
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    QStringList args;
    QString hotspotPw;
    if (!on) {
        args = {QStringLiteral("connection"), QStringLiteral("down"),
                QStringLiteral("uuid"), m_hotspotUuid};
    } else if (m_hotspotProfile) {
        args = {QStringLiteral("connection"), QStringLiteral("up"),
                QStringLiteral("Hotspot")};
    } else {
        // First run: NetworkManager creates the Hotspot profile with
        // a generated password, read back from the profile after.
        static const char chars[] =
            "abcdefghjkmnpqrstuvwxyzABCDEFGHJKMNPQRSTUVWXYZ23456789";
        QString pw;
        for (int i = 0; i < 12; ++i)
            pw += QLatin1Char(chars[QRandomGenerator::global()
                                        ->bounded(int(sizeof(chars) - 1))]);
        // Generated password on stdin via --ask, never argv.
        hotspotPw = pw;
        args = {QStringLiteral("--ask"),
                QStringLiteral("device"), QStringLiteral("wifi"),
                QStringLiteral("hotspot"),
                QStringLiteral("ifname"), m_wifiDevice,
                QStringLiteral("ssid"),
                hostName() + QStringLiteral("-Vision")};
    }
    run(QStringLiteral("nmcli"), args, 30000, kNmHint,
        [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, on, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty()) m_networkError = setError;
            else if (m_hotspotActive != on)
                m_networkError = tr(
                    "The hotspot was turned %1, but NetworkManager "
                    "still reports it %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_hotspotActive ? tr("running") : tr("stopped"));
            emit networkChanged();
            refreshWifi(false);
        });
    }, hotspotPw.isEmpty() ? QByteArray()
                           : hotspotPw.toUtf8() + '\n');
}
void SettingsBackend::setHotspotBand(const QString& label) {
    // Band lives on the Hotspot profile; before the first hotspot
    // run there is no profile to modify — say so instead of faking.
    if (!m_hotspotProfile) {
        networkFail(tr("Turn the hotspot on once first — the band is "
                       "stored on its NetworkManager profile."));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    const QString value = label == tr("5 GHz") ? QStringLiteral("a")
        : label == tr("2.4 GHz") ? QStringLiteral("bg") : QString();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("modify"),
         QStringLiteral("Hotspot"),
         QStringLiteral("802-11-wireless.band"), value},
        15000, kNmHint, [this, label](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, label, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty()) m_networkError = setError;
            else if (m_hotspotBand != label)
                m_networkError = tr(
                    "Hotspot band was set to %1, but NetworkManager "
                    "still reports %2.").arg(label, m_hotspotBand);
            emit networkChanged();
        });
    });
}
void SettingsBackend::setSshActive(bool on) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    // batch1080: enable/disable --now via pkexec (same shape
    // as file sharing / remote management), never bare
    // start/stop -- runtime-only left boot enablement in
    // place, so OFF resurrected after reboot and ON vanished.
    run(QStringLiteral("pkexec"),
        GlassRemoteLogin::pkexecArgs(on),
        120000,
        tr("Install polkit (it is in the Vision package list) "
           "so Settings can ask for administrator approval, "
           "and openssh for remote login."),
        [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, on, setError] {
            m_networkBusy = false;
            const GlassRemoteLogin::State st{
                m_sshKnown, m_sshRunning, m_sshBootEnabled};
            if (GlassRemoteLogin::settled(st, on)) {
                if (!setError.isEmpty()) m_networkError.clear();
            } else if (!setError.isEmpty()) {
                m_networkError = setError;
            } else {
                m_networkError = tr(
                    "Remote login was turned %1, but sshd still "
                    "reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_sshKnown
                             ? tr("%1 now, %2 at boot")
                                   .arg(m_sshRunning
                                            ? tr("running")
                                            : tr("stopped"),
                                        m_sshBootEnabled
                                            ? tr("enabled")
                                            : tr("disabled"))
                             : tr("unknown"));
            }
            emit networkChanged();
        });
    });
}
void SettingsBackend::setPrimaryProfileField(const QString& field,
        const QString& value, const QString& infoKey,
        const QString& label, const QString& what,
        const QString& uuidKey) {
    const QString uuid = m_networkInfo
        .value(uuidKey.isEmpty() ? QStringLiteral("primaryUuid")
                                : uuidKey)
        .toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active connection — %1 is set on the "
                       "joined network's profile.").arg(what));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    nmModify(uuid, field, value,
             [this, infoKey, label, what](const QString& setError) {
        readNetwork([this, infoKey, label, what, setError] {
            m_networkBusy = false;
            const QString got =
                m_networkInfo.value(infoKey).toString();
            if (!setError.isEmpty()) m_networkError = setError;
            else if (got != label)
                m_networkError = tr(
                    "%1 was set to %2, but NetworkManager still "
                    "reports %3.")
                    .arg(what, label,
                         got.isEmpty() ? tr("unknown") : got);
            emit networkChanged();
        });
    });
}
void SettingsBackend::setIpv4Method(const QString& label) {
    const QString value = label == tr("Using DHCP")
            ? QStringLiteral("auto")
        : label == tr("Manually") ? QStringLiteral("manual")
        : label == tr("Off") ? QStringLiteral("disabled") : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown IPv4 configuration: %1").arg(label));
        return;
    }
    setPrimaryProfileField(QStringLiteral("ipv4.method"), value,
                           QStringLiteral("ipv4Method"), label,
                           tr("Configure IPv4"));
}
void SettingsBackend::setIpv6Method(const QString& label) {
    const QString value = label == tr("Automatically")
            ? QStringLiteral("auto")
        : label == tr("Manually") ? QStringLiteral("manual")
        : label == tr("Link-local only")
            ? QStringLiteral("link-local")
        : label == tr("Off") ? QStringLiteral("disabled") : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown IPv6 configuration: %1").arg(label));
        return;
    }
    setPrimaryProfileField(QStringLiteral("ipv6.method"), value,
                           QStringLiteral("ipv6Method"), label,
                           tr("Configure IPv6"));
}
void SettingsBackend::setMtu(const QString& label) {
    // 0 is NetworkManager's "use the device default" MTU.
    const QString value = label == tr("Automatic (1500)")
            ? QStringLiteral("0")
        : label == tr("9000 (Jumbo)") ? QStringLiteral("9000")
        : label == QStringLiteral("1492") ? label : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown MTU: %1").arg(label));
        return;
    }
    const QString field =
        m_networkInfo.value(QStringLiteral("mtuField")).toString();
    if (field.isEmpty()) {
        networkFail(tr("No active connection — MTU is set on the "
                       "joined network's profile."));
        return;
    }
    setPrimaryProfileField(field, value, QStringLiteral("mtu"),
                           label, tr("MTU"));
}
void SettingsBackend::setDnsOverTls(const QString& label) {
    const QString value = label == tr("Default")
            ? QStringLiteral("0")
        : label == tr("Off") ? QStringLiteral("1")
        : label == tr("Opportunistic (DoT)") ? QStringLiteral("2")
        : label == tr("Strict (DoT)") ? QStringLiteral("3")
                                      : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown encrypted DNS mode: %1").arg(label));
        return;
    }
    setPrimaryProfileField(QStringLiteral("connection.dns-over-tls"),
                           value, QStringLiteral("dnsOverTls"), label,
                           tr("Encrypted DNS"));
}
void SettingsBackend::setResolvedToggle(const QString& setting,
                                        bool on,
                                        const QString& what) {
    const QString device =
        m_networkInfo.value(QStringLiteral("device")).toString();
    if (device.isEmpty()) {
        networkFail(tr("No active connection — %1 is set per "
                       "interface.").arg(what));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    run(QStringLiteral("resolvectl"),
        {setting, device,
         on ? QStringLiteral("yes") : QStringLiteral("no")},
        10000,
        QStringLiteral("Install systemd-resolved for %1.")
            .arg(what),
        [this, setting, on, what](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, setting, on, what, setError] {
            m_networkBusy = false;
            const bool known = m_networkInfo
                .value(setting + QStringLiteral("Known")).toBool();
            const bool got = m_networkInfo.value(setting).toBool();
            if (!setError.isEmpty()) m_networkError = setError;
            else if (!known || got != on)
                m_networkError = tr(
                    "%1 was turned %2, but systemd-resolved "
                    "still reports %3.")
                    .arg(what, on ? tr("on") : tr("off"),
                         known ? (got ? tr("on") : tr("off"))
                               : tr("unknown"));
            emit networkChanged();
        });
    });
}
void SettingsBackend::setDnssec(bool on) {
    setResolvedToggle(QStringLiteral("dnssec"), on, tr("DNSSEC"));
}
void SettingsBackend::setMdns(bool on) {
    setResolvedToggle(QStringLiteral("mdns"), on,
                      tr("Multicast DNS"));
}
void SettingsBackend::setLlmnr(bool on) {
    setResolvedToggle(QStringLiteral("llmnr"), on, tr("LLMNR"));
}
void SettingsBackend::setIgnoreAutoDns(bool on) {
    // Both families (batch1065): IPv4-only left the
    // router-advertised IPv6 resolvers in use beside the
    // manual servers, against this row's own wording.
    const QString uuid = m_networkInfo
        .value(QStringLiteral("primaryUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active connection — %1 is set on the "
                       "joined network's profile.")
                        .arg(tr("Ignore automatic DNS")));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear();
    emit networkChanged();
    const QString value = on ? QStringLiteral("yes")
                             : QStringLiteral("no");
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"),
         QStringLiteral("modify"), QStringLiteral("uuid"), uuid,
         QStringLiteral("ipv4.ignore-auto-dns"), value,
         QStringLiteral("ipv6.ignore-auto-dns"), value},
        15000, kNmHint,
        [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, on, setError] {
            m_networkBusy = false;
            const QString label = on ? tr("On") : tr("Off");
            const QString got = m_networkInfo
                .value(QStringLiteral("ignoreAutoDns"))
                .toString();
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (got != label)
                m_networkError = tr(
                    "%1 was set to %2, but NetworkManager still "
                    "reports %3.")
                    .arg(tr("Ignore automatic DNS"), label,
                         got.isEmpty() ? tr("unknown") : got);
            emit networkChanged();
        });
    });
}
void SettingsBackend::setIpv6Privacy(const QString& label) {
    const QString value = label == tr("Default")
            ? QStringLiteral("-1")
        : label == tr("Off") ? QStringLiteral("0")
        : label == tr("Prefer public address")
            ? QStringLiteral("1")
        : label == tr("Prefer temporary address")
            ? QStringLiteral("2") : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown IPv6 privacy mode: %1").arg(label));
        return;
    }
    setPrimaryProfileField(QStringLiteral("ipv6.ip6-privacy"),
                           value, QStringLiteral("ipv6Privacy"),
                           label, tr("IPv6 privacy"));
}
void SettingsBackend::setAutoConnectPriority(const QString& label) {
    const QString value = label == tr("Low")
            ? QStringLiteral("-10")
        : label == tr("Normal") ? QStringLiteral("0")
        : label == tr("High") ? QStringLiteral("10") : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown auto-connect priority: %1")
                        .arg(label));
        return;
    }
    setPrimaryProfileField(
        QStringLiteral("connection.autoconnect-priority"), value,
        QStringLiteral("autoPriority"), label,
        tr("Auto-connect priority"));
}
void SettingsBackend::setReconnectRetries(const QString& label) {
    const QString value = label == tr("Default")
            ? QStringLiteral("-1")
        : label == tr("1 try") ? QStringLiteral("1")
        : label == tr("4 tries") ? QStringLiteral("4")
        : label == tr("10 tries") ? QStringLiteral("10")
                                  : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown reconnect retries: %1").arg(label));
        return;
    }
    setPrimaryProfileField(
        QStringLiteral("connection.autoconnect-retries"), value,
        QStringLiteral("reconnectRetries"), label,
        tr("Reconnect retries"));
}
void SettingsBackend::setWifiBand(const QString& label) {
    // Empty band = either band; applies on next reconnect.
    const QString value = label == tr("Automatic")
            ? QStringLiteral("")
        : label == tr("5 GHz") ? QStringLiteral("a")
        : label == tr("2.4 GHz") ? QStringLiteral("bg")
                                 : QStringLiteral("?");
    if (value == QStringLiteral("?")) {
        networkFail(tr("Unknown Wi-Fi band: %1").arg(label));
        return;
    }
    setPrimaryProfileField(QStringLiteral("802-11-wireless.band"),
                           value, QStringLiteral("wifiBand"),
                           label, tr("Preferred band"),
                           QStringLiteral("wifiUuid"));
}
void SettingsBackend::setWifiPowersave(const QString& label) {
    const QString value = label == tr("Default")
            ? QStringLiteral("0")
        : label == tr("On") ? QStringLiteral("3")
        : label == tr("Off") ? QStringLiteral("2")
        : label == tr("Driver default") ? QStringLiteral("1")
                                        : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown Wi-Fi power saving mode: %1")
                        .arg(label));
        return;
    }
    setPrimaryProfileField(
        QStringLiteral("802-11-wireless.powersave"), value,
        QStringLiteral("wifiPowersave"), label,
        tr("Wi-Fi power saving"), QStringLiteral("wifiUuid"));
}
void SettingsBackend::setWifiHidden(bool on) {
    setPrimaryProfileField(
        QStringLiteral("802-11-wireless.hidden"),
        on ? QStringLiteral("yes") : QStringLiteral("no"),
        QStringLiteral("wifiHidden"),
        on ? tr("On") : tr("Off"), tr("Hidden network"),
        QStringLiteral("wifiUuid"));
}
void SettingsBackend::setHotspotIsolation(bool on) {
    if (m_networkInfo.value(QStringLiteral("hotspotUuid"))
            .toString().isEmpty()) {
        networkFail(tr("No hotspot profile yet \u2014 start Personal "
                       "Hotspot once, then client isolation can "
                       "be set on its profile."));
        return;
    }
    setPrimaryProfileField(
        QStringLiteral("802-11-wireless.ap-isolation"),
        on ? QStringLiteral("yes") : QStringLiteral("no"),
        QStringLiteral("hotspotIsolation"),
        on ? tr("On") : tr("Off"), tr("Client isolation"),
        QStringLiteral("hotspotUuid"));
}
void SettingsBackend::setNeverDefault(bool on) {
    const QString uuid = m_networkInfo
        .value(QStringLiteral("primaryUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active connection \u2014 local-only routing "
                       "is set on the joined network's profile."));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear();
    emit networkChanged();
    const QString v = on ? QStringLiteral("yes")
                         : QStringLiteral("no");
    nmModifyMany({{uuid, QStringLiteral("ipv4.never-default"), v},
                  {uuid, QStringLiteral("ipv6.never-default"), v}},
        [this, on](const QString& writeError) {
        readNetwork([this, on, writeError] {
            m_networkBusy = false;
            const QString got = m_networkInfo.value(
                QStringLiteral("neverDefault")).toString();
            if (!writeError.isEmpty())
                m_networkError = writeError;
            else if (got != (on ? tr("On") : tr("Off")))
                m_networkError = tr(
                    "Local-only routing was turned %1, but "
                    "NetworkManager still reports %2. It applies "
                    "on the next reconnect.")
                    .arg(on ? tr("on") : tr("off"),
                         got.isEmpty() ? tr("unknown") : got);
            emit networkChanged();
        });
    });
}
void SettingsBackend::setDhcpHostname(bool on) {
    setPrimaryProfileField(
        QStringLiteral("ipv4.dhcp-send-hostname"),
        on ? QStringLiteral("yes") : QStringLiteral("no"),
        QStringLiteral("dhcpHostname"),
        on ? tr("On") : tr("Off"),
        tr("Send hostname with DHCP"));
}
void SettingsBackend::setDhcp6Hostname(bool on) {
    setPrimaryProfileField(
        QStringLiteral("ipv6.dhcp-send-hostname"),
        on ? QStringLiteral("yes") : QStringLiteral("no"),
        QStringLiteral("dhcp6Hostname"),
        on ? tr("On") : tr("Off"),
        tr("Send hostname with DHCPv6"));
}
void SettingsBackend::setIgnoreAutoRoutes(bool on) {
    setPrimaryProfileField(
        QStringLiteral("ipv4.ignore-auto-routes"),
        on ? QStringLiteral("yes") : QStringLiteral("no"),
        QStringLiteral("ignoreAutoRoutes"),
        on ? tr("On") : tr("Off"),
        tr("Ignore automatic IPv4 routes"));
}
void SettingsBackend::setIgnoreAutoRoutes6(bool on) {
    setPrimaryProfileField(
        QStringLiteral("ipv6.ignore-auto-routes"),
        on ? QStringLiteral("yes") : QStringLiteral("no"),
        QStringLiteral("ignoreAutoRoutes6"),
        on ? tr("On") : tr("Off"),
        tr("Ignore automatic IPv6 routes"));
}
void SettingsBackend::setIpv6AddrGen(const QString& label) {
    const QString value = label == tr("Default")
            ? QStringLiteral("3")
        : label == tr("Stable privacy") ? QStringLiteral("1")
        : label == tr("EUI-64 (hardware)") ? QStringLiteral("0")
                                           : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown IPv6 address generation: %1")
                        .arg(label));
        return;
    }
    setPrimaryProfileField(QStringLiteral("ipv6.addr-gen-mode"),
                           value, QStringLiteral("ipv6AddrGen"),
                           label, tr("IPv6 address generation"));
}
void SettingsBackend::setDhcpTimeout(const QString& label) {
    const QString value = label == tr("Default")
            ? QStringLiteral("0")
        : label == tr("15 seconds") ? QStringLiteral("15")
        : label == tr("45 seconds") ? QStringLiteral("45")
        : label == tr("90 seconds") ? QStringLiteral("90")
                                    : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown DHCP timeout: %1").arg(label));
        return;
    }
    setPrimaryProfileField(QStringLiteral("ipv4.dhcp-timeout"),
                           value, QStringLiteral("dhcpTimeout"),
                           label, tr("DHCP timeout"));
}
void SettingsBackend::setAuthRetries(const QString& label) {
    const QString value = label == tr("Default")
            ? QStringLiteral("-1")
        : label == tr("1 try") ? QStringLiteral("1")
        : label == tr("3 tries") ? QStringLiteral("3")
        : label == tr("5 tries") ? QStringLiteral("5")
                                 : QString();
    if (value.isEmpty()) {
        networkFail(tr("Unknown authentication retries: %1")
                        .arg(label));
        return;
    }
    setPrimaryProfileField(
        QStringLiteral("connection.auth-retries"), value,
        QStringLiteral("authRetries"), label,
        tr("Authentication retries"));
}
void SettingsBackend::setWifiScanRandMac(bool on) {
    setPrimaryProfileField(
        QStringLiteral("802-11-wireless.scan-rand-mac-address"),
        on ? QStringLiteral("yes") : QStringLiteral("no"),
        QStringLiteral("wifiScanRandMac"),
        on ? tr("On") : tr("Off"),
        tr("Random address while scanning"),
        QStringLiteral("wifiUuid"));
}
void SettingsBackend::vpnAggregateWrite(bool on, const QString& what,
        const std::function<QVector<QStringList>(const QString&)>&
            makeJobs,
        const std::function<bool()>& settled,
        const std::function<QString()>& report) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    // Fresh profile list, like the Wi-Fi auto-join aggregate: apply
    // to the profiles NetworkManager holds now, not a stale snapshot.
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("NAME,UUID,TYPE"),
         QStringLiteral("connection"), QStringLiteral("show")},
        10000, kNmHint,
        [this, on, what, makeJobs, settled, report](
            const CmdResult& r) {
        if (!r.ok) { networkFail(r.error); return; }
        QVector<QStringList> jobs;
        int profiles = 0;
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = splitTerse(line);
            if (f.size() < 3
                || (f.at(2) != QStringLiteral("vpn")
                    && f.at(2) != QStringLiteral("wireguard")))
                continue;
            ++profiles;
            jobs += makeJobs(f.at(1));
        }
        if (profiles == 0) {
            networkFail(tr("No VPN configurations exist yet — add "
                           "one first, then %1 applies to it.")
                            .arg(what));
            return;
        }
        nmModifyMany(jobs,
            [this, on, what, settled, report](
                const QString& writeError) {
            readNetwork([this, on, what, settled, report,
                         writeError] {
                m_networkBusy = false;
                if (!writeError.isEmpty())
                    m_networkError = writeError;
                else if (!settled())
                    m_networkError = tr(
                        "%1 was turned %2 for every VPN "
                        "configuration, but NetworkManager still "
                        "reports %3.")
                        .arg(what, on ? tr("on") : tr("off"),
                             report());
                emit networkChanged();
            });
        });
    });
}
void SettingsBackend::setVpnAutoJoin(bool on) {
    vpnAggregateWrite(on, tr("Connect on demand"),
        [on](const QString& uuid) {
            return QVector<QStringList>{{uuid,
                QStringLiteral("connection.autoconnect"),
                on ? QStringLiteral("yes") : QStringLiteral("no")}};
        },
        [this, on] {
            return m_vpnAutoJoinKnown && m_vpnAutoJoinTotal > 0
                && (on ? m_vpnAutoJoinCount == m_vpnAutoJoinTotal
                       : m_vpnAutoJoinCount == 0);
        },
        [this] {
            return tr("%1 of %2 VPN configurations auto-connect")
                .arg(m_vpnAutoJoinCount).arg(m_vpnAutoJoinTotal);
        });
}
void SettingsBackend::setVpnSendAllTraffic(bool on) {
    vpnAggregateWrite(on, tr("Send all traffic over VPN"),
        [on](const QString& uuid) {
            const QString v = on ? QStringLiteral("no")
                                 : QStringLiteral("yes");
            return QVector<QStringList>{
                {uuid, QStringLiteral("ipv4.never-default"), v},
                {uuid, QStringLiteral("ipv6.never-default"), v}};
        },
        [this, on] {
            return m_vpnAllTrafficKnown && m_vpnAutoJoinTotal > 0
                && (on ? m_vpnAllTrafficCount == m_vpnAutoJoinTotal
                       : m_vpnAllTrafficCount == 0);
        },
        [this] {
            return tr("%1 of %2 VPN configurations send all traffic")
                .arg(m_vpnAllTrafficCount).arg(m_vpnAutoJoinTotal);
        });
}
void SettingsBackend::setCupsToggle(
        const QString& onFlag, const QString& offFlag, bool on,
        const QString& what, bool SettingsBackend::*known,
        bool SettingsBackend::*value) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    run(QStringLiteral("cupsctl"), {on ? onFlag : offFlag}, 20000,
        QStringLiteral("Install CUPS (cups) and make sure "
                       "cups.service is running for %1.")
            .arg(what.toLower()),
        [this, on, what, known, value](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, on, what, known, value, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty()) m_networkError = setError;
            else if (!(this->*known) || (this->*value) != on)
                m_networkError = tr(
                    "%1 was turned %2, but CUPS still reports %3.")
                    .arg(what, on ? tr("on") : tr("off"),
                         (this->*known)
                             ? ((this->*value) ? tr("on")
                                                : tr("off"))
                             : tr("unknown"));
            emit networkChanged();
        });
    });
}
void SettingsBackend::setPrinterSharing(bool on) {
    setCupsToggle(QStringLiteral("--share-printers"),
                  QStringLiteral("--no-share-printers"), on,
                  tr("Printer sharing"),
                  &SettingsBackend::m_printerSharingKnown,
                  &SettingsBackend::m_printerSharing);
}
void SettingsBackend::setCupsRemoteAdmin(bool on) {
    setCupsToggle(QStringLiteral("--remote-admin"),
                  QStringLiteral("--no-remote-admin"), on,
                  tr("Remote administration"),
                  &SettingsBackend::m_cupsRemoteAdminKnown,
                  &SettingsBackend::m_cupsRemoteAdmin);
}
void SettingsBackend::setCupsRemoteAny(bool on) {
    setCupsToggle(QStringLiteral("--remote-any"),
                  QStringLiteral("--no-remote-any"), on,
                  tr("Printing from the internet"),
                  &SettingsBackend::m_cupsRemoteAnyKnown,
                  &SettingsBackend::m_cupsRemoteAny);
}
void SettingsBackend::setCupsDebugLogging(bool on) {
    setCupsToggle(QStringLiteral("--debug-logging"),
                  QStringLiteral("--no-debug-logging"), on,
                  tr("Printer debug logging"),
                  &SettingsBackend::m_cupsDebugLoggingKnown,
                  &SettingsBackend::m_cupsDebugLogging);
}
void SettingsBackend::setCupsUserCancelAny(bool on) {
    setCupsToggle(QStringLiteral("--user-cancel-any"),
                  QStringLiteral("--no-user-cancel-any"), on,
                  tr("Cancel other users' print jobs"),
                  &SettingsBackend::m_cupsUserCancelAnyKnown,
                  &SettingsBackend::m_cupsUserCancelAny);
}
void SettingsBackend::setBluetoothSharing(bool on) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    // batch1085: --user enable/disable --now (same shape as
    // media sharing), never bare start/stop -- runtime-only
    // left sign-in enablement in place, so OFF resurrected
    // at next sign-in and ON vanished.
    run(QStringLiteral("systemctl"),
        GlassBluetoothSharing::systemctlArgs(on),
        20000,
        QStringLiteral("Install bluez (it is in the Vision package "
                       "list) for Bluetooth file receiving."),
        [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, on, setError] {
            m_networkBusy = false;
            const GlassBluetoothSharing::State st{
                m_bluetoothSharingKnown,
                m_bluetoothSharingRunning,
                m_bluetoothSharingBootEnabled};
            if (!setError.isEmpty()) m_networkError = setError;
            else if (!GlassBluetoothSharing::settled(st, on))
                m_networkError = tr(
                    "Bluetooth sharing was turned %1, but the "
                    "obex service still reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_bluetoothSharingKnown
                             ? tr("%1 now, %2 at sign-in")
                                   .arg(m_bluetoothSharingRunning
                                            ? tr("running")
                                            : tr("stopped"),
                                        m_bluetoothSharingBootEnabled
                                            ? tr("enabled")
                                            : tr("disabled"))
                             : tr("unknown"));
            emit networkChanged();
        });
    });
}

void SettingsBackend::readUnitState(const QString& unit, bool user,
        std::function<void(bool, bool)> done) {
    QStringList args;
    if (user) args << QStringLiteral("--user");
    args << QStringLiteral("show") << QStringLiteral("-p")
         << QStringLiteral("LoadState") << QStringLiteral("-p")
         << QStringLiteral("ActiveState") << unit;
    run(QStringLiteral("systemctl"), args, 8000,
        QStringLiteral("Install systemd (it is in the base system) "
                       "to read service state."),
        [done](const CmdResult& r) {
        QString load, active;
        for (const QString& line : r.out.split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (t.startsWith(QStringLiteral("LoadState=")))
                load = t.mid(10);
            else if (t.startsWith(QStringLiteral("ActiveState=")))
                active = t.mid(12);
        }
        // not-found = package absent; masked = present but
        // administratively blocked (known, and starting it
        // surfaces systemctl's exact error).
        done(load == QStringLiteral("loaded")
                 || load == QStringLiteral("masked"),
             active == QStringLiteral("active"));
    });
}
void SettingsBackend::setFileSharing(bool on) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    // Existence first: no password prompt for a package that is
    // not installed.
    readUnitState(QStringLiteral("smb"), false,
        [this, on](bool known, bool) {
        if (!known) {
            networkFail(tr("Samba is not installed (smb.service "
                           "not found), so there is no file sharing "
                           "to turn %1. Install samba first.")
                            .arg(on ? tr("on") : tr("off")));
            return;
        }
        run(QStringLiteral("pkexec"),
            {QStringLiteral("systemctl"),
             on ? QStringLiteral("enable") : QStringLiteral("disable"),
             QStringLiteral("--now"), QStringLiteral("smb"),
             QStringLiteral("nmb")},
            120000,
            tr("Install polkit (it is in the Vision package list) "
               "so Settings can ask for administrator approval."),
            [this, on](const CmdResult& r) {
            const QString setError = r.ok ? QString() : r.error;
            readNetwork([this, on, setError] {
                m_networkBusy = false;
                if (!setError.isEmpty()) m_networkError = setError;
                else if (!m_fileSharingKnown || m_fileSharing != on)
                    m_networkError = tr(
                        "File sharing was turned %1, but smb.service "
                        "still reports %2.")
                        .arg(on ? tr("on") : tr("off"),
                             m_fileSharingKnown
                                 ? (m_fileSharing ? tr("active")
                                                  : tr("inactive"))
                                 : tr("unknown"));
                emit networkChanged();
            });
        });
    });
}
void SettingsBackend::setMediaSharing(bool on) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    readUnitState(QStringLiteral("rygel"), true,
        [this, on](bool known, bool) {
        if (!known) {
            networkFail(tr("Rygel is not installed (rygel.service "
                           "not found), so there is no media sharing "
                           "to turn %1. Install rygel first.")
                            .arg(on ? tr("on") : tr("off")));
            return;
        }
        run(QStringLiteral("systemctl"),
            {QStringLiteral("--user"),
             on ? QStringLiteral("enable") : QStringLiteral("disable"),
             QStringLiteral("--now"), QStringLiteral("rygel")},
            30000,
            QStringLiteral("Install rygel for media sharing."),
            [this, on](const CmdResult& r) {
            const QString setError = r.ok ? QString() : r.error;
            readNetwork([this, on, setError] {
                m_networkBusy = false;
                if (!setError.isEmpty()) m_networkError = setError;
                else if (!m_mediaSharingKnown || m_mediaSharing != on)
                    m_networkError = tr(
                        "Media sharing was turned %1, but "
                        "rygel.service still reports %2.")
                        .arg(on ? tr("on") : tr("off"),
                             m_mediaSharingKnown
                                 ? (m_mediaSharing ? tr("active")
                                                   : tr("inactive"))
                                 : tr("unknown"));
                emit networkChanged();
            });
        });
    });
}
void SettingsBackend::setWifiAdminCheck(const QString& key, bool on) {
    if (key != QStringLiteral("create")
            && key != QStringLiteral("change")
            && key != QStringLiteral("toggle")) {
        networkFail(tr("Unknown administrator requirement: %1")
                        .arg(key));
        return;
    }
    if (m_networkBusy) return;
    QVariantMap want = readWifiAdminChecks();
    want[key] = on;
    // One rule per checked action; unchecked actions get no rule
    // and keep the system default.
    static const QMap<QString, QStringList> actions{
        {QStringLiteral("create"),
         {QStringLiteral("org.freedesktop.NetworkManager."
                         "wifi.share.open"),
          QStringLiteral("org.freedesktop.NetworkManager."
                         "wifi.share.protected")}},
        {QStringLiteral("change"),
         {QStringLiteral("org.freedesktop.NetworkManager."
                         "network-control")}},
        {QStringLiteral("toggle"),
         {QStringLiteral("org.freedesktop.NetworkManager."
                         "enable-disable-wifi")}}};
    QString content = QStringLiteral(
        "// Managed by Vision Settings — Wi-Fi administrator\n"
        "// requirements. Checked actions require administrator\n"
        "// authentication; actions without a rule keep the\n"
        "// system default.\n"
        "polkit.addRule(function(action, subject) {\n");
    bool any = false;
    for (auto it = actions.constBegin(); it != actions.constEnd();
         ++it) {
        if (!want.value(it.key()).toBool()) continue;
        any = true;
        content += QStringLiteral("    // vision-admin-check: %1\n"
                                  "    if (")
                       .arg(it.key());
        QStringList conds;
        for (const QString& a : it.value())
            conds.append(QStringLiteral("action.id == \"%1\"").arg(a));
        content += conds.join(QStringLiteral(" ||\n        "))
            + QStringLiteral(")\n        return "
                             "polkit.Result.AUTH_ADMIN_KEEP;\n");
    }
    content += QStringLiteral("});\n");
    QStringList args;
    if (any) {
        args = rootInstallArgs(content, kWifiAdminRulesPath);
    } else {
        args = {QStringLiteral("rm"), QStringLiteral("-f"),
                kWifiAdminRulesPath};
    }
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    run(QStringLiteral("pkexec"), args, 120000,
        tr("Install polkit (it is in the Vision package list) so "
           "Settings can ask for administrator approval."),
        [this, key, on, want](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, key, on, want, setError] {
            m_networkBusy = false;
            const bool settled =
                m_wifiAdminChecks.value(QStringLiteral("known"))
                        .toBool()
                && m_wifiAdminChecks.value(key).toBool() == on;
            if (!setError.isEmpty()) m_networkError = setError;
            else if (!settled)
                m_networkError = tr(
                    "The administrator requirement was turned %1, "
                    "but %2 does not confirm it.")
                    .arg(on ? tr("on") : tr("off"),
                         kWifiAdminRulesPath);
            emit networkChanged();
        });
    });
}
void SettingsBackend::createVpn(const QString& type, const QString& name,
                                const QString& server,
                                const QString& account,
                                const QString& auth) {
    const QString nm = name.trimmed(), srv = server.trimmed(),
                  acct = account.trimmed();
    if (nm.isEmpty() || srv.isEmpty()) {
        networkFail(tr("A display name and a server address are "
                       "both needed to create a VPN configuration."));
        return;
    }
    static const QRegularExpression serverRe(QStringLiteral(
        "^[A-Za-z0-9._:\\[\\]-]+$"));
    if (!serverRe.match(srv).hasMatch()
            || acct.contains(QLatin1Char(','))
            || acct.contains(QLatin1Char('\n'))) {
        networkFail(tr("Server address or account name contains "
                       "characters NetworkManager cannot use: %1")
                        .arg(srv));
        return;
    }
    QString plugin, data;
    if (type == tr("WireGuard")) {
        networkFail(tr("WireGuard cannot be created from a server "
                       "address alone — it needs keys. Import a "
                       "WireGuard .conf file below instead."));
        return;
    } else if (type == tr("OpenVPN")) {
        if (auth == tr("Shared secret")) {
            networkFail(tr("OpenVPN shared-secret profiles need a "
                           "static key file — import an .ovpn "
                           "configuration below instead."));
            return;
        }
        plugin = QStringLiteral("openvpn");
        data = QStringLiteral("remote=%1, connection-type=%2")
                   .arg(srv, auth == tr("Certificate")
                                 ? QStringLiteral("tls")
                                 : QStringLiteral("password"));
        if (!acct.isEmpty())
            data += QStringLiteral(", username=%1").arg(acct);
    } else if (type == tr("IKEv2")) {
        plugin = QStringLiteral("strongswan");
        data = QStringLiteral("address=%1, method=%2")
                   .arg(srv, auth == tr("Certificate")
                                 ? QStringLiteral("cert")
                             : auth == tr("Shared secret")
                                 ? QStringLiteral("psk")
                                 : QStringLiteral("eap"));
        if (!acct.isEmpty())
            data += QStringLiteral(", user=%1").arg(acct);
    } else if (type.startsWith(QStringLiteral("L2TP"))) {
        if (auth != tr("Password")) {
            networkFail(tr("L2TP/IPsec here uses account password "
                           "authentication; choose Password, or "
                           "import a configuration instead."));
            return;
        }
        plugin = QStringLiteral("l2tp");
        data = QStringLiteral("gateway=%1, ipsec-enabled=yes")
                   .arg(srv);
        if (!acct.isEmpty())
            data += QStringLiteral(", user=%1").arg(acct);
    } else {
        networkFail(tr("Unknown VPN type: %1").arg(type));
        return;
    }
    if (m_networkBusy) return;
    int before = 0;
    for (const QVariant& v : m_vpns)
        if (v.toMap().value(QStringLiteral("name")).toString() == nm)
            ++before;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("add"),
         QStringLiteral("type"), QStringLiteral("vpn"),
         QStringLiteral("vpn-type"), plugin,
         QStringLiteral("con-name"), nm,
         QStringLiteral("connection.autoconnect"),
         QStringLiteral("no"),
         QStringLiteral("vpn.data"), data},
        30000, kNmHint,
        [this, nm, before](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, nm, before, setError] {
            m_networkBusy = false;
            int after = 0;
            for (const QVariant& v : m_vpns)
                if (v.toMap().value(QStringLiteral("name"))
                            .toString() == nm)
                    ++after;
            if (!setError.isEmpty()) m_networkError = setError;
            else if (after <= before)
                m_networkError = tr(
                    "NetworkManager accepted the configuration, "
                    "but “%1” does not appear in the VPN list.")
                    .arg(nm);
            emit networkChanged();
        });
    });
}
void SettingsBackend::importVpn(const QString& type,
                                const QString& path) {
    QString file = path.trimmed();
    if (file.startsWith(QStringLiteral("file://")))
        file = QUrl(file).toLocalFile();
    if (file.startsWith(QStringLiteral("~/")))
        file = QDir::homePath() + file.mid(1);
    const QString kind = type == tr("WireGuard")
            ? QStringLiteral("wireguard")
        : type == tr("OpenVPN") ? QStringLiteral("openvpn")
                                : QString();
    if (kind.isEmpty()) {
        networkFail(tr("nmcli can only import WireGuard (.conf) "
                       "and OpenVPN (.ovpn) files; %1 "
                       "configurations are created above instead.")
                        .arg(type));
        return;
    }
    if (file.isEmpty() || !QFileInfo::exists(file)) {
        networkFail(tr("No configuration file at %1.")
                        .arg(file.isEmpty() ? tr("(empty path)")
                                            : file));
        return;
    }
    if (m_networkBusy) return;
    QSet<QString> before;
    for (const QVariant& v : m_vpns)
        before.insert(v.toMap().value(QStringLiteral("uuid"))
                          .toString());
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("import"),
         QStringLiteral("type"), kind,
         QStringLiteral("file"), file},
        30000, kNmHint,
        [this, before](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, before, setError] {
            // An imported profile must not auto-connect before
            // the user has seen it: turn autoconnect off on the
            // newly appeared profile(s), then re-read to settle.
            QVector<QStringList> jobs;
            for (const QVariant& v : m_vpns) {
                const QString uuid = v.toMap()
                    .value(QStringLiteral("uuid")).toString();
                if (!before.contains(uuid))
                    jobs.append({uuid,
                        QStringLiteral("connection.autoconnect"),
                        QStringLiteral("no")});
            }
            if (!setError.isEmpty() || jobs.isEmpty()) {
                m_networkBusy = false;
                m_networkError = !setError.isEmpty()
                    ? setError
                    : tr("NetworkManager imported the file, but no "
                         "new VPN configuration appears in the "
                         "list.");
                emit networkChanged();
                return;
            }
            nmModifyMany(jobs, [this](const QString& writeError) {
                readNetwork([this, writeError] {
                    m_networkBusy = false;
                    if (!writeError.isEmpty())
                        m_networkError = writeError;
                    emit networkChanged();
                });
            });
        });
    });
}
void SettingsBackend::setDot1xAuth(const QString& label) {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("wifiUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active Wi-Fi connection — 802.1X is "
                       "set on the joined network's profile."));
        return;
    }
    const QString eap = label == tr("PEAP")
            ? QStringLiteral("peap")
        : label == tr("TLS (certificate)")
            ? QStringLiteral("tls")
        : label == tr("TTLS") ? QStringLiteral("ttls")
        : label == tr("LEAP") ? QStringLiteral("leap") : QString();
    if (eap.isEmpty()) {
        networkFail(tr("Unknown 802.1X authentication: %1")
                        .arg(label));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    nmModifyMany({{uuid,
                   QStringLiteral("802-11-wireless-security."
                                  "key-mgmt"),
                   QStringLiteral("wpa-eap")},
                  {uuid, QStringLiteral("802-1x.eap"), eap}},
        [this, label](const QString& setError) {
        readNetwork([this, label, setError] {
            m_networkBusy = false;
            const QString got = m_networkInfo
                .value(QStringLiteral("dot1xEap")).toString();
            if (!setError.isEmpty()) m_networkError = setError;
            else if (got != label)
                m_networkError = tr(
                    "802.1X authentication was set to %1, but "
                    "NetworkManager still reports %2.")
                    .arg(label, got.isEmpty() ? tr("none") : got);
            emit networkChanged();
        });
    });
}
void SettingsBackend::applyDot1xIdentity(const QString& username,
                                         const QString& caCertPath) {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("wifiUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active Wi-Fi connection — 802.1X is "
                       "set on the joined network's profile."));
        return;
    }
    QString cert = caCertPath.trimmed();
    if (cert.startsWith(QStringLiteral("file://")))
        cert = QUrl(cert).toLocalFile();
    if (cert.startsWith(QStringLiteral("~/")))
        cert = QDir::homePath() + cert.mid(1);
    if (!cert.isEmpty() && !QFileInfo::exists(cert)) {
        networkFail(tr("No CA certificate file at %1.").arg(cert));
        return;
    }
    if (m_networkBusy) return;
    const QString user = username.trimmed();
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    nmModifyMany({{uuid, QStringLiteral("802-1x.identity"), user},
                  {uuid, QStringLiteral("802-1x.ca-cert"), cert}},
        [this, user, cert](const QString& setError) {
        readNetwork([this, user, cert, setError] {
            m_networkBusy = false;
            const QString gotUser = m_networkInfo
                .value(QStringLiteral("dot1xIdentity")).toString();
            const QString gotCert = m_networkInfo
                .value(QStringLiteral("dot1xCaCert")).toString();
            if (!setError.isEmpty()) m_networkError = setError;
            else if (gotUser != user || gotCert != cert)
                m_networkError = tr(
                    "802.1X identity was saved, but NetworkManager "
                    "reports username “%1” and CA certificate "
                    "“%2”.").arg(gotUser, gotCert);
            emit networkChanged();
        });
    });
}
void SettingsBackend::setDot1xAutoJoin(bool on) {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("wifiUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active Wi-Fi connection — auto-join is "
                       "set on the joined network's profile."));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    nmModify(uuid, QStringLiteral("connection.autoconnect"),
             on ? QStringLiteral("yes") : QStringLiteral("no"),
             [this, on](const QString& setError) {
        readNetwork([this, on, setError] {
            m_networkBusy = false;
            const bool got = m_networkInfo
                .value(QStringLiteral("dot1xAutoJoin")).toBool();
            if (!setError.isEmpty()) m_networkError = setError;
            else if (got != on)
                m_networkError = tr(
                    "Connect automatically was turned %1, but "
                    "NetworkManager still reports it %2.")
                    .arg(on ? tr("on") : tr("off"),
                         got ? tr("on") : tr("off"));
            emit networkChanged();
            refreshKnownWifi(); // per-network list must agree
        });
    });
}

// Active-service actions + manual DNS + profile zone + add
// service. All nmcli, all settled on the readNetwork re-read.
void SettingsBackend::renewDhcpLease() {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("primaryUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active connection — there is no DHCP "
                       "lease to renew."));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    // Re-activating the profile renegotiates DHCP (fresh address,
    // gateway and DNS); the connection drops for a few seconds,
    // which the row detail says plainly.
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("up"),
         QStringLiteral("uuid"), uuid},
        60000, kNmHint, [this, uuid](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, uuid, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty()) m_networkError = setError;
            else if (m_networkInfo.value(
                         QStringLiteral("primaryUuid")).toString()
                         != uuid
                     || m_networkInfo.value(
                            QStringLiteral("ipv4")).toString()
                            .isEmpty())
                m_networkError = tr("The connection was "
                    "re-activated, but NetworkManager does not "
                    "report it back up with an IPv4 address yet.");
            emit networkChanged();
        });
    });
}
void SettingsBackend::deactivatePrimaryService() {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("primaryUuid")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active service to make inactive."));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("down"),
         QStringLiteral("uuid"), uuid},
        30000, kNmHint, [this, uuid](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readNetwork([this, uuid, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty()) m_networkError = setError;
            else if (m_networkInfo.value(
                         QStringLiteral("primaryUuid")).toString()
                     == uuid)
                m_networkError = tr("The service was made "
                    "inactive, but NetworkManager still reports "
                    "it as the active connection.");
            emit networkChanged();
        });
    });
}
void SettingsBackend::deletePrimaryService() {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("primaryUuid")).toString();
    const QString name =
        m_networkInfo.value(QStringLiteral("connection")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active service profile to delete. "
            "Saved Wi-Fi profiles are deleted in Wi-Fi › Known "
            "Networks."));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("delete"),
         QStringLiteral("uuid"), uuid},
        30000, kNmHint, [this, uuid, name](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        // Confirm the profile is really gone, not just inactive.
        run(QStringLiteral("nmcli"),
            {QStringLiteral("-t"), QStringLiteral("-f"),
             QStringLiteral("UUID"), QStringLiteral("connection"),
             QStringLiteral("show")},
            10000, kNmHint,
            [this, uuid, name, setError](const CmdResult& r2) {
            const bool stillThere = r2.ok
                && r2.out.split(QLatin1Char('\n')).contains(uuid);
            readNetwork([this, name, setError, stillThere] {
                m_networkBusy = false;
                if (!setError.isEmpty()) m_networkError = setError;
                else if (stillThere)
                    m_networkError = tr("Delete was requested, but "
                        "NetworkManager still lists the %1 "
                        "profile.").arg(name);
                emit networkChanged();
            });
        });
    });
}
void SettingsBackend::setDnsServers(const QString& csv) {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("primaryUuid")).toString();
    const QString device =
        m_networkInfo.value(QStringLiteral("device")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active connection — manual DNS is set "
                       "on the joined network's profile."));
        return;
    }
    QStringList servers;
    for (const QString& tok :
         csv.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString t = tok.trimmed();
        if (QHostAddress(t).isNull()) {
            networkFail(tr("Not an IP address: %1 — DNS servers "
                           "are addresses like 1.1.1.1.").arg(t));
            return;
        }
        servers << t;
    }
    if (servers.size() > 4) {
        networkFail(tr("At most 4 DNS servers; %1 were given.")
                        .arg(servers.size()));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    const bool manual = !servers.isEmpty();
    // Both families (batch1065, dnsplan.h): servers split
    // by family, auto DNS ignored on both while manual --
    // otherwise IPv6 network resolvers stay in use beside
    // the manual ones.
    const GlassDns::Plan plan = GlassDns::manualPlan(servers);
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("modify"),
         QStringLiteral("uuid"), uuid,
         QStringLiteral("ipv4.dns"), plan.ipv4,
         QStringLiteral("ipv4.ignore-auto-dns"),
         plan.ignore4 ? QStringLiteral("yes")
                      : QStringLiteral("no"),
         QStringLiteral("ipv6.dns"), plan.ipv6,
         QStringLiteral("ipv6.ignore-auto-dns"),
         plan.ignore6 ? QStringLiteral("yes")
                      : QStringLiteral("no")},
        15000, kNmHint,
        [this, device, servers, manual, plan](
            const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        auto settle = [this, servers, manual, plan, setError](
                          const QString& reapplyError) {
            readNetwork([this, servers, manual, plan, setError,
                         reapplyError] {
                m_networkBusy = false;
                const QString got = m_networkInfo.value(
                    QStringLiteral("manualDns")).toString();
                const QString got6 = m_networkInfo.value(
                    QStringLiteral("manualDns6")).toString();
                const QString first4 =
                    plan.ipv4.section(QLatin1Char(','), 0, 0);
                const QString first6 =
                    plan.ipv6.section(QLatin1Char(','), 0, 0);
                if (!setError.isEmpty())
                    m_networkError = setError;
                else if (manual
                         && ((!first4.isEmpty()
                              && !got.contains(first4))
                             || (!first6.isEmpty()
                                 && !got6.contains(first6))))
                    m_networkError = tr("Manual DNS was set to "
                        "%1, but NetworkManager still reports %2.")
                        .arg(servers.join(QStringLiteral(", ")),
                             (got + QStringLiteral(" ") + got6)
                                     .trimmed().isEmpty()
                                 ? tr("automatic")
                                 : (got + QStringLiteral(" ")
                                    + got6).trimmed());
                else if (!manual
                         && (!got.isEmpty() || !got6.isEmpty()))
                    m_networkError = tr("Manual DNS was cleared, "
                        "but NetworkManager still reports %1.")
                        .arg((got + QStringLiteral(" ") + got6)
                                 .trimmed());
                else if (!reapplyError.isEmpty())
                    m_networkError = tr("Saved on the profile; "
                        "applying it now failed (%1) — it takes "
                        "effect on the next reconnect.")
                        .arg(reapplyError);
                emit networkChanged();
            });
        };
        if (!setError.isEmpty() || device.isEmpty()) {
            settle(QString()); return;
        }
        // Reapply pushes the new DNS to the live device without a
        // full reconnect where NetworkManager allows it.
        run(QStringLiteral("nmcli"),
            {QStringLiteral("device"), QStringLiteral("reapply"),
             device},
            20000, kNmHint,
            [settle](const CmdResult& r2) {
                settle(r2.ok ? QString() : r2.error); });
    });
}
void SettingsBackend::setDnsSearchDomains(const QString& csv) {
    const QString uuid =
        m_networkInfo.value(QStringLiteral("primaryUuid")).toString();
    const QString device =
        m_networkInfo.value(QStringLiteral("device")).toString();
    if (uuid.isEmpty()) {
        networkFail(tr("No active connection \u2014 search domains "
                       "are set on the joined network's profile."));
        return;
    }
    static const QRegularExpression domainRe(QStringLiteral(
        "^[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?"
        "(\\.[A-Za-z0-9]([A-Za-z0-9-]*[A-Za-z0-9])?)*$"));
    QStringList domains;
    for (const QString& tok :
         csv.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString t = tok.trimmed();
        if (!domainRe.match(t).hasMatch()) {
            networkFail(tr("Not a domain: %1 \u2014 search domains "
                           "look like example.com.").arg(t));
            return;
        }
        domains << t;
    }
    if (domains.size() > 6) {
        networkFail(tr("At most 6 search domains; %1 were given.")
                        .arg(domains.size()));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear();
    emit networkChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("modify"),
         QStringLiteral("uuid"), uuid,
         QStringLiteral("ipv4.dns-search"),
         domains.join(QLatin1Char(','))},
        15000, kNmHint,
        [this, device, domains](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        auto settle = [this, domains, setError](
                          const QString& reapplyError) {
            readNetwork([this, domains, setError, reapplyError] {
                m_networkBusy = false;
                const QString got = m_networkInfo.value(
                    QStringLiteral("manualSearchDomains"))
                    .toString();
                if (!setError.isEmpty())
                    m_networkError = setError;
                else if (!domains.isEmpty()
                         && !got.contains(domains.first()))
                    m_networkError = tr("Search domains were set "
                        "to %1, but NetworkManager still reports "
                        "%2.").arg(domains.join(QStringLiteral(", ")),
                                   got.isEmpty() ? tr("none") : got);
                else if (domains.isEmpty() && !got.isEmpty())
                    m_networkError = tr("Search domains were "
                        "cleared, but NetworkManager still "
                        "reports %1.").arg(got);
                else if (!reapplyError.isEmpty())
                    m_networkError = tr("Saved on the profile; "
                        "applying it now failed (%1) \u2014 it "
                        "takes effect on the next reconnect.")
                        .arg(reapplyError);
                emit networkChanged();
            });
        };
        if (!setError.isEmpty() || device.isEmpty()) {
            settle(QString()); return;
        }
        run(QStringLiteral("nmcli"),
            {QStringLiteral("device"), QStringLiteral("reapply"),
             device},
            20000, kNmHint,
            [settle](const CmdResult& r2) {
                settle(r2.ok ? QString() : r2.error); });
    });
}
void SettingsBackend::setNetworkProfile(const QString& label) {
    const QString zone = label == tr("Private")
            ? QStringLiteral("home")
        : label == tr("Public") ? QStringLiteral("public")
                                : QString();
    if (zone.isEmpty()) {
        networkFail(tr("Unknown network profile: %1").arg(label));
        return;
    }
    setPrimaryProfileField(QStringLiteral("connection.zone"), zone,
                           QStringLiteral("zone"), label,
                           tr("Network profile"));
}
void SettingsBackend::addNetworkService(const QString& label) {
    if (label == tr("VPN")) {
        networkFail(tr("A VPN service needs a server and keys — "
            "add it on the VPN page (or import a WireGuard/OpenVPN "
            "file with nmcli connection import)."));
        return;
    }
    QString type, name, ifname;
    if (label == tr("Ethernet")) {
        type = QStringLiteral("ethernet");
        name = tr("Ethernet (Vision)");
    } else if (label == tr("Wi-Fi")) {
        type = QStringLiteral("wifi");
        name = tr("Wi-Fi (Vision)");
    } else if (label == tr("Bridge")) {
        type = QStringLiteral("bridge");
        name = tr("Bridge (Vision)");
        ifname = QStringLiteral("br-vision");
    } else if (label == tr("Bond")) {
        type = QStringLiteral("bond");
        name = tr("Bond (Vision)");
        ifname = QStringLiteral("bond-vision");
    } else if (label == tr("VLAN")) {
        type = QStringLiteral("vlan");
        name = tr("VLAN (Vision)");
    } else {
        networkFail(tr("Unknown service type: %1").arg(label));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear(); emit networkChanged();
    QStringList args{QStringLiteral("connection"),
                     QStringLiteral("add"),
                     QStringLiteral("type"), type,
                     QStringLiteral("con-name"), name};
    if (!ifname.isEmpty()) args << QStringLiteral("ifname") << ifname;
    if (type == QStringLiteral("wifi"))
        args << QStringLiteral("ssid") << QStringLiteral("Vision");
    if (type == QStringLiteral("vlan")) {
        const QString dev = m_networkInfo.value(
            QStringLiteral("device")).toString();
        if (dev.isEmpty()) {
            networkFail(tr("A VLAN service needs a parent "
                "interface — connect Ethernet or Wi-Fi first."));
            return;
        }
        args << QStringLiteral("dev") << dev
             << QStringLiteral("id") << QStringLiteral("1");
    }
    run(QStringLiteral("nmcli"), args, 20000, kNmHint,
        [this, name](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        run(QStringLiteral("nmcli"),
            {QStringLiteral("-t"), QStringLiteral("-f"),
             QStringLiteral("NAME"), QStringLiteral("connection"),
             QStringLiteral("show")},
            10000, kNmHint,
            [this, name, setError](const CmdResult& r2) {
            const bool exists = r2.ok
                && r2.out.split(QLatin1Char('\n')).contains(name);
            readNetwork([this, name, setError, exists] {
                m_networkBusy = false;
                if (!setError.isEmpty()) m_networkError = setError;
                else if (!exists)
                    m_networkError = tr("Create was requested, "
                        "but NetworkManager does not list a %1 "
                        "profile.").arg(name);
                emit networkChanged();
            });
        });
    });
}

// --- Wired rows (timedatectl / pactl / units / config files) ---------------
// Config-file backends (kcminputrc, kwinrc, kdeglobals) are the real
// stores KWin/KDE read; writes are confirmed by re-reading the file
// and KWin is asked to reconfigure over D-Bus (busctl). If KWin is
// not running the stored value applies at next sign-in — the row
// detail says so. systemd user units are real enable/disable state.
static QString iniGet(const QString& path, const QString& section,
                      const QString& key, const QString& fallback) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return fallback;
    const QString header = QLatin1Char('[') + section + QLatin1Char(']');
    // Security batch1160: KConfig uses the LAST entry when a
    // key/group is defined multiple times in one file, so the
    // read must too -- returning the first match showed proxy
    // Off while a second [Proxy Settings] section kept KIO on
    // a manual proxy.
    bool in = false;
    QString found = fallback;
    for (const QString& raw :
         QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            in = line == header;
            continue;
        }
        if (!in) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0 && line.left(eq).trimmed() == key)
            found = line.mid(eq + 1).trimmed();
    }
    return found;
}

// Security batch741: iniSet/iniRemove treated "exists but
// unreadable" exactly like "absent" -- they started from an
// empty line list and QSaveFile-renamed a one-key file over
// kdeglobals/kwinrc/kcminputrc, destroying every other key
// (a read-only config was likewise rename-replaced, defeating
// its mode). A FIFO planted at the config path blocked
// QFile::open on the GUI thread forever. Read-for-write now
// refuses anything that is not a readable+writable regular
// file (symlink to one is followed to its canonical target,
// so dotfiles links survive), caps the read, and never
// opens a non-regular file. Absent stays absent.
static bool iniReadForWrite(const QString& path, QStringList& lines,
                            QString& writePath, QString& error) {
    lines.clear();
    writePath = path;
    struct stat lst {};
    if (::lstat(QFile::encodeName(path).constData(), &lst) != 0) {
        if (errno == ENOENT) return true; // genuinely absent
        error = QObject::tr("Could not read %1, so it was left "
                            "unchanged.").arg(path);
        return false;
    }
    struct stat st = lst;
    if (S_ISLNK(lst.st_mode)) {
        const QString canon = QFileInfo(path).canonicalFilePath();
        if (canon.isEmpty()
            || ::stat(QFile::encodeName(canon).constData(), &st) != 0) {
            error = QObject::tr("%1 is a dangling link, so it was "
                                "left unchanged.").arg(path);
            return false;
        }
        writePath = canon;
    }
    if (!S_ISREG(st.st_mode)) {
        error = QObject::tr("%1 is not a regular file, so it was "
                            "left unchanged.").arg(path);
        return false;
    }
    if (st.st_size > 4 * 1024 * 1024) {
        error = QObject::tr("%1 is too large to edit safely, so "
                            "it was left unchanged.").arg(path);
        return false;
    }
    if (st.st_uid == ::geteuid()
        && (st.st_mode & 0600) != 0600) {
        error = QObject::tr("%1 is not readable and writable, "
                            "so it was left unchanged.").arg(path);
        return false;
    }
    const int fd = ::open(QFile::encodeName(writePath).constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        error = QObject::tr("Could not read %1, so it was left "
                            "unchanged.").arg(path);
        return false;
    }
    QByteArray data;
    char buf[65536];
    bool ok = true;
    for (;;) {
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n < 0) { if (errno == EINTR) continue; ok = false; break; }
        if (n == 0) break;
        data.append(buf, qsizetype(n));
        if (data.size() > 4 * 1024 * 1024) { ok = false; break; }
    }
    ::close(fd);
    if (!ok) {
        error = QObject::tr("Could not read %1, so it was left "
                            "unchanged.").arg(path);
        return false;
    }
    lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
    return true;
}
static bool iniSet(const QString& path, const QString& section,
                   const QString& key, const QString& value,
                   QString& error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QStringList lines;
    QString writePath;
    if (!iniReadForWrite(path, lines, writePath, error))
        return false;
    const QString header = QLatin1Char('[') + section + QLatin1Char(']');
    // Security batch1160: scan EVERY matching section, not just
    // the first -- KConfig last-entry-wins meant a duplicate
    // section/key later in the file silently overrode the value
    // written here (proxy Off settled while KIO stayed manual).
    // Converge: keep the entry at the last occurrence, drop
    // earlier duplicates; a fresh key lands at the end of the
    // last matching section.
    int lastHeaderAt = -1, lastSectionEnd = lines.size();
    QVector<int> keyAts;
    bool inSection = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            if (inSection) lastSectionEnd = i;
            inSection = line == header;
            if (inSection) {
                lastHeaderAt = i;
                lastSectionEnd = lines.size();
            }
            continue;
        }
        if (inSection) {
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq > 0 && line.left(eq).trimmed() == key)
                keyAts.append(i);
        }
    }
    const QString entry = key + QLatin1Char('=') + value;
    if (!keyAts.isEmpty()) {
        lines[keyAts.last()] = entry;
        for (int i = keyAts.size() - 2; i >= 0; --i)
            lines.removeAt(keyAts.at(i));
    } else if (lastHeaderAt >= 0)
        lines.insert(lastSectionEnd, entry);
    else {
        if (!lines.isEmpty() && !lines.last().isEmpty())
            lines << QString();
        lines << header << entry;
    }
    QString content = lines.join(QLatin1Char('\n'));
    if (!content.endsWith(QLatin1Char('\n'))) content += QLatin1Char('\n');
    return writeTextFile(writePath, content, error);
}
static QString kcmPath() {
    return configBaseDir() + QStringLiteral("/kcminputrc");
}
using InputDevice =
    GlassSettingsProcInput::SettingsInputDevice;
static QVector<InputDevice> inputDevices() {
    return GlassSettingsProcInput::settingsInputDevices();
}
// Automatic login, as SDDM resolves it (security batch1100):
// sddm.conf first, then sddm.conf.d/*.conf in name order,
// later files winning; an explicit empty User= clears an
// earlier one. Settings used to read only its own
// 99-vision-autologin.conf and sddm.conf, so the shipped
// live glass.conf (User=glass, lexically after 99-*) was
// invisible -- the row read Off while SDDM autologinned
// glass, Off settled clean after removing only the absent
// 99-* file, and Current user wrote a 99-* file glass.conf
// still overrode. Settings' drop-in is therefore
// zz-vision-autologin.conf (sorts after glass.conf; the
// legacy 99-* name is migrated away on write), the read is
// the effective user across every file, and the winning
// file is reported so a refusal can name it instead of
// claiming Off over a file Settings does not own.
struct AutoLoginState {
    QString user;
    QString source; // file that set user, "" when off
};
static QString autoLoginDropInPath() {
    return etcRootDir() + QStringLiteral(
        "/sddm.conf.d/zz-vision-autologin.conf");
}
static QString autoLoginLegacyPath() {
    return etcRootDir() + QStringLiteral(
        "/sddm.conf.d/99-vision-autologin.conf");
}
static AutoLoginState effectiveAutoLogin() {
    AutoLoginState state;
    QStringList files{etcRootDir()
                      + QStringLiteral("/sddm.conf")};
    QDir dropins(etcRootDir()
                 + QStringLiteral("/sddm.conf.d"));
    for (const QString& name : dropins.entryList(
             {QStringLiteral("*.conf")},
             QDir::Files, QDir::Name))
        files.append(dropins.filePath(name));
    for (const QString& path : files) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) continue;
        QString section;
        for (const QString& raw :
             QString::fromUtf8(f.readAll())
                 .split(QLatin1Char('\n'))) {
            const QString line = raw.trimmed();
            if (line.isEmpty()
                || line.startsWith(QLatin1Char('#'))
                || line.startsWith(QLatin1Char(';')))
                continue;
            if (line.startsWith(QLatin1Char('['))
                && line.endsWith(QLatin1Char(']'))) {
                section = line.mid(1, line.size() - 2)
                              .trimmed();
                continue;
            }
            if (section != QStringLiteral("Autologin"))
                continue;
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0
                || line.left(eq).trimmed()
                       != QStringLiteral("User"))
                continue;
            const QString value =
                line.mid(eq + 1).trimmed();
            state.user = value;
            state.source = value.isEmpty() ? QString()
                                           : path;
        }
    }
    return state;
}
void SettingsBackend::refreshWired() {
    if (m_wiredBusy) return;
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    readWired([this] {
        m_wiredBusy = false; emit wiredChanged();
    });
}
void SettingsBackend::readWired(std::function<void()> done) {
    // Synchronous config-file state first (always available).
    const QString kcm = kcmPath();
    const int rate = iniGet(kcm, QStringLiteral("Keyboard"),
                            QStringLiteral("RepeatRate"),
                            QStringLiteral("25")).toInt();
    m_keyRate = qBound(0.0, (rate - 2) / 48.0, 1.0);
    const int delay = iniGet(kcm, QStringLiteral("Keyboard"),
                             QStringLiteral("RepeatDelay"),
                             QStringLiteral("600")).toInt();
    m_keyDelay = qBound(0.0, (1000 - delay) / 800.0, 1.0);
    const QStringList options =
        iniGet(kcm, QStringLiteral("Keyboard"),
               QStringLiteral("Options"), QString())
            .split(QLatin1Char(','), Qt::SkipEmptyParts);
    m_capsAction = tr("Caps Lock");
    for (const QString& o : options) {
        if (o == QStringLiteral("caps:ctrl_modifier"))
            m_capsAction = tr("Control");
        else if (o == QStringLiteral("caps:escape"))
            m_capsAction = tr("Escape");
        else if (o == QStringLiteral("caps:none"))
            m_capsAction = tr("No Action");
    }
    auto deviceValue = [&kcm](bool touchpad, const QString& key,
                              const QString& fallback) {
        for (const InputDevice& d : inputDevices()) {
            if (d.touchpad != touchpad) continue;
            const QString v = iniGet(kcm, d.section, key, QString());
            if (!v.isEmpty()) return v;
        }
        return fallback;
    };
    auto asBool = [](const QString& v, bool fallback) {
        return v.isEmpty() ? fallback
                           : v.toLower() == QStringLiteral("true");
    };
    m_tpTap = asBool(deviceValue(true, QStringLiteral("TapToClick"),
                                 QString()), false);
    m_tpNatural = asBool(deviceValue(true,
                                     QStringLiteral("NaturalScroll"),
                                     QString()), false);
    m_tpSpeed = qBound(0.0,
        (deviceValue(true, QStringLiteral("PointerAcceleration"),
                     QStringLiteral("0")).toDouble() + 1) / 2, 1.0);
    m_mouseNatural = asBool(deviceValue(false,
                                        QStringLiteral("NaturalScroll"),
                                        QString()), false);
    m_mouseSpeed = qBound(0.0,
        (deviceValue(false, QStringLiteral("PointerAcceleration"),
                     QStringLiteral("0")).toDouble() + 1) / 2, 1.0);
    const double scroll = deviceValue(false,
                                      QStringLiteral("ScrollFactor"),
                                      QStringLiteral("1")).toDouble();
    m_mouseScroll = qBound(0.0, (scroll - 0.2) / 2.8, 1.0);
    m_precision = deviceValue(false,
                              QStringLiteral("PointerAccelerationProfile"),
                              QStringLiteral("1"))
                      .toInt() != 2;
    const int dbl = iniGet(configBaseDir() + QStringLiteral("/kdeglobals"),
                           QStringLiteral("KDE"),
                           QStringLiteral("DoubleClickInterval"),
                           QStringLiteral("400")).toInt();
    m_dblClick = qBound(0.0, (1000 - dbl) / 800.0, 1.0);
    const QString kwin = configBaseDir() + QStringLiteral("/kwinrc");
    const bool nightActive =
        iniGet(kwin, QStringLiteral("NightColor"),
               QStringLiteral("Active"), QStringLiteral("false"))
            .toLower() == QStringLiteral("true");
    const QString nightMode =
        iniGet(kwin, QStringLiteral("NightColor"),
               QStringLiteral("Mode"), QStringLiteral("Automatic"));
    m_nightUntil = nightActive
        && nightMode == QStringLiteral("Constant");
    m_nightSchedule = !nightActive ? tr("Off")
        : nightMode == QStringLiteral("Automatic")
            ? tr("Sunset to Sunrise")
        : nightMode == QStringLiteral("Constant") ? tr("Always on")
                                                  : tr("Custom times");
    const int cursor = iniGet(kcm, QStringLiteral("Mouse"),
                              QStringLiteral("cursorSize"),
                              QStringLiteral("24")).toInt();
    m_pointerSize = qBound(0.0, (cursor - 16) / 48.0, 1.0);
    const int temp = iniGet(kwin, QStringLiteral("NightColor"),
                            QStringLiteral("NightTemperature"),
                            QStringLiteral("4500")).toInt();
    m_nightTemp = qBound(0.0, (6500 - temp) / 4000.0, 1.0);
    // Lock/display idle: kscreenlockerrc [Daemon] (Autolock +
    // Timeout minutes; LockGrace seconds + LockOnResume) and
    // powerdevilrc [Battery|AC][Display]
    // TurnOffDisplayIdleTimeoutSec (-1 = never). Absent keys read
    // as the locker/PowerDevil defaults, never invented state.
    {
        // Security batch1135: cascade PER KEY (user, then the
        // shipped /etc/xdg file with Autolock=false /
        // LockOnResume=false, then the compiled default).
        // Picking one whole file meant a partial user file --
        // exactly what setting only Require password or only
        // Screen saver writes -- dropped the shipped false
        // and flipped the OTHER row to 5 minutes / Immediately
        // the user never chose (and the shell autolocked /
        // demanded a password on resume to match).
        const QString userLocker = configBaseDir()
            + QStringLiteral("/kscreenlockerrc");
        const QString etcLocker =
            etcRootDir() + QStringLiteral("/xdg/kscreenlockerrc");
        const QString absent = QStringLiteral("\x01absent");
        auto lockerGet = [&](const QString& key,
                             const QString& fallback) {
            const QString user = iniGet(
                userLocker, QStringLiteral("Daemon"), key, absent);
            return user != absent
                ? user
                : iniGet(etcLocker, QStringLiteral("Daemon"), key,
                         fallback);
        };
        const bool autolock = lockerGet(QStringLiteral("Autolock"),
                                        QStringLiteral("true"))
                                  .toLower()
                              == QStringLiteral("true");
        const int timeout = lockerGet(QStringLiteral("Timeout"),
                                      QStringLiteral("5")).toInt();
        m_screenSaverIdle = !autolock || timeout <= 0
            ? tr("Never")
            : tr("%1 minutes").arg(timeout);
        const bool onResume = lockerGet(
                                  QStringLiteral("LockOnResume"),
                                  QStringLiteral("true"))
                                  .toLower()
                              == QStringLiteral("true");
        const int grace = lockerGet(QStringLiteral("LockGrace"),
                                    QStringLiteral("0")).toInt();
        m_requirePassword = !onResume ? tr("Never")
            : grace <= 0 ? tr("Immediately")
            : grace < 60 ? tr("%1 seconds").arg(grace)
            : grace == 60 ? tr("1 minute")
                          : tr("%1 minutes").arg(grace / 60);
        const QString power = configBaseDir()
            + QStringLiteral("/powerdevilrc");
        auto displayOff = [this, &power](const QString& profile) {
            const int sec = iniGet(
                power, profile + QStringLiteral("][Display"),
                QStringLiteral("TurnOffDisplayIdleTimeoutSec"),
                QStringLiteral("-1")).toInt();
            return sec <= 0 ? tr("Never")
                            : tr("%1 minutes").arg(sec / 60);
        };
        m_displayOffBattery = displayOff(QStringLiteral("Battery"));
        m_displayOffAc = displayOff(QStringLiteral("AC"));
        // Dim on battery: PowerDevil dims after this many idle
        // seconds on the Battery profile (-1/absent = never).
        m_dimOnBattery = iniGet(
            power, QStringLiteral("Battery][Display"),
            QStringLiteral("DimDisplayIdleTimeoutSec"),
            QStringLiteral("-1")).toInt() > 0;
    }
    // Auto-login (effective SDDM [Autologin] User across
    // sddm.conf + every drop-in, batch1100 above) and idle
    // logout (logind IdleAction/IdleActionSec; drop-ins
    // override logind.conf, later names win).
    {
        const QString user = effectiveAutoLogin().user;
        m_autoLogin = user.isEmpty() ? tr("Off")
            : user == userName() ? tr("Current user") : user;
        QString action = iniGet(
            etcRootDir() + QStringLiteral("/systemd/logind.conf"),
            QStringLiteral("Login"), QStringLiteral("IdleAction"),
            QString());
        QString sec = iniGet(
            etcRootDir() + QStringLiteral("/systemd/logind.conf"),
            QStringLiteral("Login"),
            QStringLiteral("IdleActionSec"), QString());
        QDir dropins(etcRootDir()
                     + QStringLiteral("/systemd/logind.conf.d"));
        for (const QString& f :
             dropins.entryList({QStringLiteral("*.conf")},
                               QDir::Files, QDir::Name)) {
            const QString path = dropins.filePath(f);
            const QString a = iniGet(path, QStringLiteral("Login"),
                QStringLiteral("IdleAction"), QString());
            const QString t = iniGet(path, QStringLiteral("Login"),
                QStringLiteral("IdleActionSec"), QString());
            if (!a.isEmpty()) action = a;
            if (!t.isEmpty()) sec = t;
        }
        // IdleActionSec accepts "30min", "1h", plain seconds.
        int seconds = -1;
        if (sec.endsWith(QStringLiteral("min")))
            seconds = sec.chopped(3).toInt() * 60;
        else if (sec.endsWith(QLatin1Char('h')))
            seconds = sec.chopped(1).toInt() * 3600;
        else if (!sec.isEmpty())
            seconds = sec.toInt();
        m_idleLogout = action != QStringLiteral("logout")
                ? tr("Never")
            : seconds == 1800 ? tr("30 minutes")
            : seconds == 3600 ? tr("1 hour")
            : seconds > 0
                ? tr("%1 minutes").arg(seconds / 60)
                : tr("Never");
    }
    // Charge limit (sysfs; absent on desktops/VMs).
    m_chargeKnown = false;
    QDir ps(sysRootDir() + QStringLiteral("/class/power_supply"));
    for (const QString& e :
         ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString f = ps.filePath(e)
            + QStringLiteral("/charge_control_end_threshold");
        QFile file(f);
        if (file.open(QIODevice::ReadOnly)) {
            bool ok = false;
            const int v =
                QString::fromUtf8(file.readAll()).trimmed().toInt(&ok);
            if (ok && v > 0 && v <= 100) {
                m_chargeKnown = true;
                m_chargeLimit = v / 100.0;
            }
            break;
        }
    }
    // Beta updates from pacman.conf testing sections (above).
    {
        QFile conf(pacmanConfPath());
        m_betaUpdates = conf.open(QIODevice::ReadOnly)
            ? betaUpdatesFromText(
                  QString::fromUtf8(conf.readAll()))
            : tr("pacman.conf not readable");
    }
    // Update history from the pacman log (test hook gated by
    // settingsfixturegate.h, batch526): last date with [ALPM]
    // upgraded lines + how many packages that date upgraded.
    // No log / no upgrades is stated, never guessed.
    {
        const QString logPath =
            GlassSettingsFixture::fixtureFilePath(
                "GLASS_SETTINGS_PACMAN_LOG",
                QStringLiteral("/var/log/pacman.log"));
        // Bounded tail read: recent history is what is shown;
        // a huge/FIFO log must not hang the GUI (batch526).
        const QByteArray logBytes =
            GlassSettingsFixture::readBounded(
                logPath, 16 * 1024 * 1024, true);
        if (logBytes.isEmpty() && !QFileInfo::exists(logPath)) {
            m_updateHistory = tr("No pacman log readable");
        } else {
            static const QRegularExpression upRe(
                QStringLiteral(
                    "^\\[(\\d{4}-\\d{2}-\\d{2})[^]]*\\] "
                    "\\[ALPM\\] upgraded "));
            QString lastDate;
            int lastCount = 0;
            for (const QString& line :
                 QString::fromUtf8(logBytes)
                     .split(QLatin1Char('\n'))) {
                const auto m = upRe.match(line);
                if (!m.hasMatch()) continue;
                if (m.captured(1) != lastDate) {
                    lastDate = m.captured(1);
                    lastCount = 0;
                }
                ++lastCount;
            }
            m_updateHistory = lastDate.isEmpty()
                ? tr("No upgrades recorded yet")
                : tr("%1 · %2 package(s) upgraded")
                      .arg(lastDate).arg(lastCount);
        }
    }
    // Automatic-update status (Lane A Dec 22): glass-auto-update
    // writes state/time/detail to /var/lib/glassos/
    // auto-update-status on every run. Surface a failure
    // honestly instead of the daily install dying silently;
    // absent file = no run recorded yet, stated as such.
    {
        QString statusPath = qEnvironmentVariable(
            "GLASS_AUTO_UPDATE_STATUS");
        if (statusPath.isEmpty())
            statusPath = QStringLiteral(
                "/var/lib/glassos/auto-update-status");
        QFile statusFile(statusPath);
        QString state, when, detail;
        if (statusFile.open(QIODevice::ReadOnly)) {
            const QString text = QString::fromUtf8(
                statusFile.read(8192));
            for (const QString& line :
                 text.split(QLatin1Char('\n'))) {
                if (line.startsWith(QStringLiteral("state=")))
                    state = line.mid(6).trimmed();
                else if (line.startsWith(QStringLiteral("time=")))
                    when = line.mid(5).trimmed();
                else if (line.startsWith(QStringLiteral("detail=")))
                    detail = line.mid(7).trimmed();
            }
        }
        // The file is root-written but still untrusted text in
        // the UI: strip controls, cap length.
        auto clean = [](QString s) {
            for (QChar& c : s)
                if (c.unicode() < 0x20 || c.unicode() == 0x7f)
                    c = QLatin1Char(' ');
            return s.left(200).trimmed();
        };
        state = clean(state); when = clean(when);
        detail = clean(detail);
        m_autoUpdateFailed = state == QStringLiteral("failed");
        if (state.isEmpty()) {
            m_autoUpdateStatus =
                tr("No automatic update run recorded yet");
        } else if (m_autoUpdateFailed) {
            m_autoUpdateStatus = tr(
                "Automatic update failed%1: %2. "
                "Use Retry to run it now.")
                .arg(when.isEmpty()
                         ? QString()
                         : tr(" at %1").arg(when),
                     detail.isEmpty()
                         ? tr("no detail recorded") : detail);
        } else if (state == QStringLiteral("success")) {
            m_autoUpdateStatus = tr("Last automatic update %1%2")
                .arg(detail.isEmpty() ? tr("finished") : detail,
                     when.isEmpty()
                         ? QString()
                         : tr(" at %1").arg(when));
        } else {
            m_autoUpdateStatus = tr("Automatic update %1%2%3")
                .arg(state,
                     detail.isEmpty()
                         ? QString()
                         : tr(": %1").arg(detail),
                     when.isEmpty()
                         ? QString()
                         : tr(" (%1)").arg(when));
        }
    }
    emit wiredChanged();
    // Async tool state: timedatectl, pactl, lpoptions, user units.
    auto errors = std::make_shared<QStringList>();
    auto finish = [this, errors, done] {
        if (!errors->isEmpty())
            m_wiredError = errors->join(QLatin1Char('\n'));
        emit wiredChanged();
        if (done) done();
    };
    auto readUnits = std::make_shared<std::function<void(int)>>();
    const QStringList units = {
        QStringLiteral("glass-inhibit-sleep.service"),
        QStringLiteral("glass-empty-trash.timer"),
        QStringLiteral("glass-update-check.timer"),
        QStringLiteral("glass-update-apps.timer")};
    // System update timers (download / install) read after the
    // user units, without --user.
    auto readSysUnits =
        std::make_shared<std::function<void(int)>>();
    const QStringList sysUnits = {
        QStringLiteral("glass-update-download.timer"),
        QStringLiteral("glass-update-install.timer"),
        QStringLiteral("glass-security-responses.timer")};
    *readSysUnits = [this, sysUnits, readSysUnits, finish](int i) {
        if (i >= sysUnits.size()) { finish(); return; }
        run(QStringLiteral("systemctl"),
            {QStringLiteral("is-enabled"), sysUnits.at(i)},
            8000, QStringLiteral("Install systemd (base system)."),
            [this, sysUnits, readSysUnits, i](const CmdResult& r) {
            const bool on =
                r.out.trimmed() == QStringLiteral("enabled");
            if (i == 0) m_updateDownload = on;
            else if (i == 1) m_updateInstallSystem = on;
            else m_updateSecurityResponses = on;
            (*readSysUnits)(i + 1);
        });
    };
    *readUnits = [this, units, readUnits, readSysUnits](int i) {
        if (i >= units.size()) { (*readSysUnits)(0); return; }
        run(QStringLiteral("systemctl"),
            {QStringLiteral("--user"), QStringLiteral("is-enabled"),
             units.at(i)},
            8000, QStringLiteral("Install systemd (base system)."),
            [this, units, readUnits, i](const CmdResult& r) {
            const bool on =
                r.out.trimmed() == QStringLiteral("enabled");
            if (i == 0) m_preventSleep = on;
            else if (i == 1) m_autoTrash = on;
            else if (i == 2) m_autoUpdate = on;
            else m_updateInstallApps = on;
            (*readUnits)(i + 1);
        });
    };
    auto readPaper = [this, readUnits] {
        run(QStringLiteral("lpoptions"), {}, 8000, kCupsHint,
            [this, readUnits](const CmdResult& r) {
            m_paperSize.clear();
            if (r.ok)
                for (const QString& tok :
                     r.out.split(QRegularExpression(
                         QStringLiteral("\\s+")),
                         Qt::SkipEmptyParts))
                    if (tok.startsWith(QStringLiteral("media=")))
                        m_paperSize = tok.mid(6);
                    else if (m_paperSize.isEmpty()
                             && tok.startsWith(
                                    QStringLiteral("PageSize=")))
                        m_paperSize = tok.mid(9);
            (*readUnits)(0);
        });
    };
    auto readMono = [this, errors, readPaper] {
        run(QStringLiteral("pactl"),
            {QStringLiteral("get-default-sink")}, 8000,
            QStringLiteral("Install libpulse (pactl) for mono audio."),
            [this, errors, readPaper](const CmdResult& r) {
            m_monoKnown = r.ok;
            m_mono = r.ok && r.out.trimmed()
                                 == QStringLiteral("glass-mono");
            // A missing pactl only marks mono unknown; it must not
            // banner unrelated wired panes (keyboard, Night Shift).
            readPaper();
        });
    };
    run(QStringLiteral("timedatectl"),
        {QStringLiteral("show"), QStringLiteral("-p"),
         QStringLiteral("NTP"), QStringLiteral("-p"),
         QStringLiteral("NTPSynchronized"), QStringLiteral("-p"),
         QStringLiteral("Timezone")},
        8000, QStringLiteral("Install systemd (base system)."),
        [this, errors, readMono](const CmdResult& r) {
        if (r.ok) {
            m_ntpKnown = true;
            for (const QString& line : r.out.split(QLatin1Char('\n'))) {
                if (line.startsWith(QStringLiteral("NTP=")))
                    m_ntp = line.mid(4).trimmed()
                            == QStringLiteral("yes");
                else if (line.startsWith(QStringLiteral("Timezone=")))
                    m_tzName = line.mid(9).trimmed();
            }
        } else {
            m_ntpKnown = false;
            errors->append(r.error);
        }
        run(QStringLiteral("timedatectl"),
            {QStringLiteral("timesync-status")}, 8000,
            QStringLiteral("Install systemd (base system)."),
            [this, readMono](const CmdResult& r2) {
            m_timeSource.clear();
            if (r2.ok)
                for (const QString& line :
                     r2.out.split(QLatin1Char('\n'))) {
                    const QString t = line.trimmed();
                    if (t.startsWith(QStringLiteral("Server:")))
                        m_timeSource = t.mid(7).trimmed();
                }
            if (m_timeSource.isEmpty())
                m_timeSource = m_ntp ? tr("Network time (no server "
                                          "reported yet)")
                                     : tr("Manual");
            readMono();
        });
    });
}
static const QString kSystemdHint = QStringLiteral(
    "Install systemd (it is in the base system).");
void SettingsBackend::setNtpEnabled(bool on) {
    if (m_wiredBusy) return;
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    run(QStringLiteral("timedatectl"),
        {QStringLiteral("set-ntp"),
         on ? QStringLiteral("true") : QStringLiteral("false")},
        20000, kSystemdHint, [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readWired([this, on, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty()) m_wiredError = setError;
            else if (m_ntpKnown && m_ntp != on)
                m_wiredError = tr(
                    "Automatic date and time was turned %1, but "
                    "timedatectl still reports NTP %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_ntp ? tr("on") : tr("off"));
            emit wiredChanged();
        });
    });
}
void SettingsBackend::setTimeZone(const QString& zone) {
    static const QRegularExpression re(
        QStringLiteral("^[A-Za-z_]+(/[A-Za-z_+-]+)+$"));
    if (!re.match(zone).hasMatch()) {
        wiredFail(tr("Not a time zone name: %1").arg(zone));
        return;
    }
    if (m_wiredBusy) return;
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    run(QStringLiteral("timedatectl"),
        {QStringLiteral("set-timezone"), zone}, 20000, kSystemdHint,
        [this, zone](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readWired([this, zone, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty()) m_wiredError = setError;
            else if (!m_tzName.isEmpty() && m_tzName != zone)
                m_wiredError = tr(
                    "Time zone was set to %1, but timedatectl still "
                    "reports %2.").arg(zone, m_tzName);
            emit wiredChanged();
        });
    });
}
void SettingsBackend::setMonoAudio(bool on) {
    if (m_wiredBusy) return;
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    const QString hint = QStringLiteral(
        "Install libpulse (pactl) with PipeWire running for mono "
        "audio.");
    auto confirm = [this, on](const QString& setError) {
        readWired([this, on, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty()) m_wiredError = setError;
            else if (m_monoKnown && m_mono != on)
                m_wiredError = tr(
                    "Mono audio was turned %1, but the default sink "
                    "still reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_mono ? tr("mono") : tr("stereo"));
            emit wiredChanged();
            refreshSound();
        });
    };
    if (on) {
        run(QStringLiteral("pactl"),
            {QStringLiteral("get-default-sink")}, 8000, hint,
            [this, hint, confirm](const CmdResult& r) {
            if (!r.ok) { confirm(r.error); return; }
            const QString master = r.out.trimmed();
            if (master == QStringLiteral("glass-mono")) {
                confirm(QString()); return;
            }
            prefSet(QStringLiteral("glass-settings-team1"),
                    QStringLiteral("mono-previous-sink"), master);
            run(QStringLiteral("pactl"),
                {QStringLiteral("list"), QStringLiteral("short"),
                 QStringLiteral("modules")},
                8000, hint,
                [this, hint, confirm, master](const CmdResult& r2) {
                const bool loaded = r2.ok && r2.out.contains(
                    QStringLiteral("module-remap-sink"));
                auto setDefault = [this, hint, confirm] {
                    run(QStringLiteral("pactl"),
                        {QStringLiteral("set-default-sink"),
                         QStringLiteral("glass-mono")},
                        8000, hint,
                        [confirm](const CmdResult& r3) {
                        confirm(r3.ok ? QString() : r3.error);
                    });
                };
                if (loaded) { setDefault(); return; }
                run(QStringLiteral("pactl"),
                    {QStringLiteral("load-module"),
                     QStringLiteral("module-remap-sink"),
                     QStringLiteral("sink_name=glass-mono master=%1 "
                                    "channels=1 channel_map=mono")
                         .arg(master)},
                    10000, hint,
                    [setDefault, confirm](const CmdResult& r3) {
                    if (!r3.ok) { confirm(r3.error); return; }
                    setDefault();
                });
            });
        });
        return;
    }
    // Off: restore the remembered sink (or the first real one),
    // then unload the remap module so it cannot linger.
    run(QStringLiteral("pactl"),
        {QStringLiteral("list"), QStringLiteral("short"),
         QStringLiteral("sinks")},
        8000, hint, [this, hint, confirm](const CmdResult& r) {
        QString restore = prefGet(
            QStringLiteral("glass-settings-team1"),
            QStringLiteral("mono-previous-sink"), QString())
            .toString();
        QStringList sinks;
        if (r.ok)
            for (const QString& line :
                 r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList f = line.split(QLatin1Char('\t'));
                if (f.size() >= 2) sinks << f.at(1).trimmed();
            }
        if (!sinks.contains(restore)) {
            restore.clear();
            for (const QString& sName : sinks)
                if (sName != QStringLiteral("glass-mono")) {
                    restore = sName; break;
                }
        }
        auto unload = [this, hint, confirm] {
            run(QStringLiteral("pactl"),
                {QStringLiteral("unload-module"),
                 QStringLiteral("module-remap-sink")},
                8000, hint,
                [confirm](const CmdResult& r2) {
                // No module loaded is fine; confirm() re-reads.
                confirm(r2.ok || r2.error.contains(
                                     QStringLiteral("No such"))
                            ? QString() : r2.error);
            });
        };
        if (restore.isEmpty()) { unload(); return; }
        run(QStringLiteral("pactl"),
            {QStringLiteral("set-default-sink"), restore}, 8000, hint,
            [unload, confirm](const CmdResult& r2) {
            if (!r2.ok) { confirm(r2.error); return; }
            unload();
        });
    });
}
void SettingsBackend::setPaperSize(const QString& size) {
    static const QStringList allowed = {
        QStringLiteral("A4"), QStringLiteral("Letter"),
        QStringLiteral("Legal"), QStringLiteral("A5")};
    if (!allowed.contains(size)) {
        wiredFail(tr("Not a paper size this pane offers: %1").arg(size));
        return;
    }
    if (m_wiredBusy) return;
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    run(QStringLiteral("lpoptions"),
        {QStringLiteral("-o"), QStringLiteral("media=") + size},
        10000, kCupsHint, [this, size](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readWired([this, size, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty()) m_wiredError = setError;
            else if (m_paperSize != size)
                m_wiredError = tr(
                    "Paper size was set to %1, but lpoptions still "
                    "reports %2.")
                    .arg(size, m_paperSize.isEmpty()
                                   ? tr("no default") : m_paperSize);
            emit wiredChanged();
        });
    });
}
void SettingsBackend::setChargeLimit(double v) {
    const int percent = qBound(50, qRound(v * 100), 100);
    QDir ps(sysRootDir() + QStringLiteral("/class/power_supply"));
    QString path;
    for (const QString& e :
         ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString f = ps.filePath(e)
            + QStringLiteral("/charge_control_end_threshold");
        if (QFile::exists(f)) { path = f; break; }
    }
    if (path.isEmpty()) {
        wiredFail(tr("This battery does not expose a charge limit "
                     "(no charge_control_end_threshold in sysfs)."));
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)
        || file.write(QByteArray::number(percent)) < 0) {
        wiredFail(tr("Writing %1 failed: %2. Charge limits usually "
                     "need an administrator or a udev rule granting "
                     "your user write access.")
                      .arg(path, file.errorString()));
        return;
    }
    file.close();
    m_wiredError.clear();
    readWired([this, percent] {
        if (m_chargeKnown
            && qAbs(m_chargeLimit * 100 - percent) > 1)
            m_wiredError = tr(
                "Charge limit was set to %1%, but the battery still "
                "reports %2%.")
                .arg(percent).arg(qRound(m_chargeLimit * 100));
        emit wiredChanged();
    });
}
static QString shellQuote(const QString& s) {
    QString out = s;
    out.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + out + QLatin1Char('\'');
}
static QString exeOr(const QString& name) {
    // Trusted directories only: exeOr results land in pkexec
    // argv (chpasswd/passwd) and in generated user-unit scripts,
    // so a PATH shadow must never be baked into either.
    const QString exe = trustedExe(name);
    return exe.isEmpty() ? QStringLiteral("/usr/bin/") + name : exe;
}
void SettingsBackend::switchWiredUnitVerified(
        bool on, const QString& unit,
        bool SettingsBackend::*state, const QString& label,
        const QString& noun, const QString& onFail,
        const QString& offFail) {
    if (m_wiredBusy) return;
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    run(QStringLiteral("systemctl"),
        {QStringLiteral("--user"), QStringLiteral("daemon-reload")},
        15000, kSystemdHint,
        [this, on, unit, state, label, noun, onFail, offFail](
            const CmdResult& r) {
        if (!r.ok) {
            readWired([this, r] {
                m_wiredBusy = false; m_wiredError = r.error;
                emit wiredChanged();
            });
            return;
        }
        run(QStringLiteral("systemctl"),
            {QStringLiteral("--user"),
             on ? QStringLiteral("enable")
                : QStringLiteral("disable"),
             QStringLiteral("--now"), unit},
            20000, kSystemdHint,
            [this, on, unit, state, label, noun, onFail, offFail](
                const CmdResult& r2) {
            const QString setError = r2.ok ? QString() : r2.error;
            // is-active exits non-zero for inactive: the word on
            // stdout is the state either way. On is clean only
            // when actually active; off only when inactive or
            // failed -- activating/deactivating is neither.
            run(QStringLiteral("systemctl"),
                {QStringLiteral("--user"),
                 QStringLiteral("is-active"), unit},
                8000, kSystemdHint,
                [this, on, state, label, noun, onFail, offFail,
                 setError](const CmdResult& r3) {
                const QString word = r3.out.trimmed();
                const bool known =
                    word == QStringLiteral("active")
                    || word == QStringLiteral("inactive")
                    || word == QStringLiteral("failed")
                    || word == QStringLiteral("activating")
                    || word == QStringLiteral("deactivating");
                QString activeError;
                if (setError.isEmpty()) {
                    if (!known)
                        activeError = tr(
                            "%1 was turned %2, but whether its "
                            "unit is running could not be "
                            "confirmed.")
                            .arg(label,
                                 on ? tr("on") : tr("off"));
                    else if (on
                             && word != QStringLiteral("active"))
                        activeError = onFail;
                    else if (!on
                             && word != QStringLiteral("inactive")
                             && word != QStringLiteral("failed"))
                        activeError = offFail;
                }
                readWired([this, on, state, label, noun,
                           setError, activeError] {
                    m_wiredBusy = false;
                    if (!setError.isEmpty())
                        m_wiredError = setError;
                    else if (!activeError.isEmpty())
                        m_wiredError = activeError;
                    else if (this->*state != on)
                        m_wiredError = tr(
                            "%1 was turned %2, but the %3 still "
                            "reports %4.")
                            .arg(label, on ? tr("on") : tr("off"),
                                 noun,
                                 this->*state ? tr("enabled")
                                              : tr("disabled"));
                    emit wiredChanged();
                });
            });
        });
    });
}
// kind: preventSleep | autoTrash | autoUpdate
void SettingsBackend::setPreventSleep(bool on) {
    const QString unitDir =
        configBaseDir() + QStringLiteral("/systemd/user");
    QDir().mkpath(unitDir);
    QString error;
    const QString service =
        QStringLiteral("[Unit]\nDescription=Vision: prevent "
                       "automatic sleeping\n\n[Service]\nExecStart=%1 "
                       "--what=sleep:idle --who=Vision "
                       "--why=\"Prevent automatic sleeping is on in "
                       "Settings\" %2 infinity\nRestart=on-failure\n\n"
                       "[Install]\nWantedBy=default.target\n")
            .arg(exeOr(QStringLiteral("systemd-inhibit")),
                 exeOr(QStringLiteral("sleep")));
    if (!writeTextFile(unitDir
                           + QStringLiteral("/glass-inhibit-sleep.service"),
                       service, error)) {
        wiredFail(error); return;
    }
    switchWiredUnitVerified(
        on, QStringLiteral("glass-inhibit-sleep.service"),
        &SettingsBackend::m_preventSleep,
        tr("Prevent automatic sleeping"), tr("user unit"),
        tr("Prevent automatic sleeping was turned on, but the "
           "inhibitor did not stay running, so this computer "
           "may still sleep automatically."),
        tr("Prevent automatic sleeping was turned off, but the "
           "inhibitor is still running and may keep preventing "
           "sleep until you sign out."));
}
void SettingsBackend::setAutoEmptyTrash(bool on) {
    const QString unitDir =
        configBaseDir() + QStringLiteral("/systemd/user");
    QDir().mkpath(unitDir);
    QString error;
    const QString trash = trashDirPath();
    // Batch85: find/rm embedded as trusted absolute paths --
    // bare names resolved under the unit PATH (/usr/local
    // first), so a shadow find/rm owned the daily rm -rf.
    // "; true" masked every failure; a missing Trash dir is
    // the only legit nothing-to-do, anything else surfaces.
    const QString service =
        QStringLiteral("[Unit]\nDescription=Vision: erase Trash "
                       "items older than 30 days\n\n[Service]\n"
                       "Type=oneshot\nEnvironment=PATH=/usr/local/sbin:"
                       "/usr/local/bin:/usr/sbin:/usr/bin:"
                       "/sbin:/bin\n"
                       "ExecStart=/bin/sh -c \"{ [ ! -d %1 ] || "
                       "%3 %1 -mindepth 1 -mtime +30 -exec %4 "
                       "-rf {} +; } && { [ ! -d %2 ] || %3 %2 "
                       "-mindepth 1 -mtime +30 -exec %4 -rf "
                       "{} +; }\"\n")
            .arg(shellQuote(trash + QStringLiteral("/files")),
                 shellQuote(trash + QStringLiteral("/info")),
                 shellQuote(exeOr(QStringLiteral("find"))),
                 shellQuote(exeOr(QStringLiteral("rm"))));
    const QString timer =
        QStringLiteral("[Unit]\nDescription=Vision: daily Trash "
                       "cleanup\n\n[Timer]\nOnCalendar=daily\n"
                       "Persistent=true\n\n[Install]\n"
                       "WantedBy=timers.target\n");
    if (!writeTextFile(unitDir
                           + QStringLiteral("/glass-empty-trash.service"),
                       service, error)
        || !writeTextFile(unitDir
                              + QStringLiteral("/glass-empty-trash.timer"),
                          timer, error)) {
        wiredFail(error); return;
    }
    switchWiredUnitVerified(
        on, QStringLiteral("glass-empty-trash.timer"),
        &SettingsBackend::m_autoTrash,
        tr("Automatic Trash emptying"), tr("timer"),
        tr("Automatic Trash emptying was turned on, but its "
           "timer did not stay running, so old Trash items may "
           "not be erased automatically."),
        tr("Automatic Trash emptying was turned off, but its "
           "timer is still running and may still erase Trash "
           "items older than 30 days until you sign out."));
}
void SettingsBackend::setAutoUpdateCheck(bool on) {
    const QString unitDir =
        configBaseDir() + QStringLiteral("/systemd/user");
    QDir().mkpath(unitDir);
    QString cache = qEnvironmentVariable("XDG_CACHE_HOME");
    if (cache.isEmpty())
        cache = QDir::homePath() + QStringLiteral("/.cache");
    // Batch88: checkupdates exits 0 (updates), 2 (none), other
    // (network/tool failure). The old unit redirected straight
    // over glass-updates.txt with `; true`, so a failed daily
    // check truncated the previous good list to empty and the
    // service succeeded -- empty read as up-to-date. Write a
    // temp file, replace only on rc 0/2, exit rc otherwise so
    // the failure is visible in the journal. $$ is systemd's
    // literal-$ escape; %% likewise for a % in the cache path.
    // ON with no trusted checkupdates/fakeroot is refused
    // honestly instead of baking a unit that can only fail;
    // OFF always works.
    const QString checkupdates =
        trustedExe(QStringLiteral("checkupdates"));
    if (on && (checkupdates.isEmpty()
               || trustedExe(QStringLiteral("fakeroot"))
                      .isEmpty())) {
        wiredFail(tr("checkupdates/fakeroot was not found in a "
                     "trusted system directory, so automatic "
                     "update checks cannot be turned on."));
        return;
    }
    auto unitQuote = [](const QString& path) {
        return shellQuote(path).replace(QLatin1Char('%'),
                                        QStringLiteral("%%"));
    };
    const QString list = cache
        + QStringLiteral("/glass-updates.txt");
    const QString script = QStringLiteral(
        "%1 > %2; rc=$$?; "
        "if [ $$rc -eq 0 ] || [ $$rc -eq 2 ]; then "
        "%3 %2 %4; else %5 -f %2; exit $$rc; fi")
        .arg(shellQuote(checkupdates.isEmpty()
                            ? exeOr(QStringLiteral("checkupdates"))
                            : checkupdates),
             unitQuote(list + QStringLiteral(".tmp")),
             shellQuote(exeOr(QStringLiteral("mv"))),
             unitQuote(list),
             shellQuote(exeOr(QStringLiteral("rm"))));
    QString error;
    const QString service =
        QStringLiteral("[Unit]\nDescription=Vision: check for "
                       "system updates\n\n[Service]\nType=oneshot\n"
                       "Environment=PATH=%3\n"
                       "ExecStartPre=/bin/mkdir -p %1\n"
                       "ExecStart=/bin/sh -c \"%2\"\n")
            .arg(unitQuote(cache), script, kTrustedPath);
    const QString timer =
        QStringLiteral("[Unit]\nDescription=Vision: daily update "
                       "check\n\n[Timer]\nOnCalendar=daily\n"
                       "Persistent=true\n\n[Install]\n"
                       "WantedBy=timers.target\n");
    if (!writeTextFile(unitDir
                           + QStringLiteral("/glass-update-check.service"),
                       service, error)
        || !writeTextFile(unitDir
                              + QStringLiteral("/glass-update-check.timer"),
                          timer, error)) {
        wiredFail(error); return;
    }
    switchWiredUnitVerified(
        on, QStringLiteral("glass-update-check.timer"),
        &SettingsBackend::m_autoUpdate,
        tr("Automatic update checks"), tr("timer"),
        tr("Automatic update checks were turned on, but its "
           "timer did not stay running, so updates may not be "
           "checked automatically."),
        tr("Automatic update checks were turned off, but its "
           "timer is still running and may still check for "
           "updates until you sign out."));
}
void SettingsBackend::emptyTrash() {
    const QString trash = trashDirPath();
    int removed = 0, failed = 0;
    for (const QString& sub :
         {QStringLiteral("files"), QStringLiteral("info")}) {
        QDir dir(trash + QLatin1Char('/') + sub);
        for (const QFileInfo& e : dir.entryInfoList(
                 QDir::AllEntries | QDir::NoDotAndDotDot)) {
            const bool ok = e.isDir() && !e.isSymLink()
                ? QDir(e.absoluteFilePath()).removeRecursively()
                : QFile::remove(e.absoluteFilePath());
            if (ok) ++removed; else ++failed;
        }
    }
    if (failed > 0)
        m_wiredError = tr("Emptied %1 Trash item(s); %2 could not "
                          "be removed.").arg(removed).arg(failed);
    else
        m_wiredError.clear();
    emit wiredChanged(); // trashSize/storage re-read on notify
}
void SettingsBackend::exportSettings() {
    QString docs = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    if (docs.isEmpty()) docs = QDir::homePath();
    QDir().mkpath(docs);
    const QString path =
        docs + QStringLiteral("/vision-settings-export.txt");
    QString out = tr("Vision OS settings export\n"
                     "Secrets are never stored in Settings, so none "
                     "are included.\n\n");
    auto dump = [&out](const QString& title, QSettings& s) {
        out += title + QLatin1Char('\n');
        QStringList keys = s.allKeys();
        keys.sort();
        if (keys.isEmpty()) out += QStringLiteral("  (nothing saved)\n");
        for (const QString& k : keys)
            out += QStringLiteral("  %1 = %2\n")
                       .arg(k, s.value(k).toString());
        out += QLatin1Char('\n');
    };
    QSettings local(QStringLiteral("GlassOS"),
                    QStringLiteral("glass-settings"));
    dump(tr("Settings preferences"), local);
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    dump(tr("Shared personalisation (shell + lock screen)"), shared);
    // Security batch341: the export name is fixed and
    // predictable in Documents, where shared/downloaded files
    // land. A planted symlink there was written through
    // (Truncate follows the link, overwriting its target with
    // the settings dump; a dangling link created its target),
    // and a FIFO blocked the export in open() forever. Refuse
    // anything that is not a regular file, link itself left in
    // place, and write a regular export atomically via
    // QSaveFile (size-checked; its rename also cannot follow a
    // link swapped in after the check).
    const QFileInfo existing(path);
    if (existing.isSymLink()
        || (existing.exists() && !existing.isFile())) {
        m_exportStatus.clear();
        wiredFail(tr("Writing %1 failed: that name is not a "
                     "regular file, so no settings were "
                     "exported. Move it aside and try again.")
                      .arg(path));
        return;
    }
    const QByteArray bytes = out.toUtf8();
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)
        || f.write(bytes) != bytes.size() || !f.commit()) {
        f.cancelWriting();
        m_exportStatus.clear();
        wiredFail(tr("Writing %1 failed: %2")
                      .arg(path, f.errorString()));
        return;
    }
    m_exportStatus = path;
    m_wiredError.clear();
    emit wiredChanged();
}
QString SettingsBackend::serialNumber() const {
    const QString v = readTextFile(
        sysRootDir() + QStringLiteral("/class/dmi/id/product_serial"));
    if (v.isEmpty())
        return tr("Not readable (firmware restricts it)");
    const QString lower = v.toLower();
    if (lower.contains(QStringLiteral("to be filled"))
        || lower == QStringLiteral("none")
        || lower == QStringLiteral("not specified")
        || lower.contains(QStringLiteral("default string")))
        return tr("Not reported by firmware");
    return v;
}
QString SettingsBackend::inputLayout() const {
    const QString layouts = iniGet(
        kcmPath(), QStringLiteral("Keyboard"),
        QStringLiteral("LayoutList"), QString());
    if (!layouts.isEmpty()) return layouts;
    const QString one = iniGet(kcmPath(), QStringLiteral("Keyboard"),
                               QStringLiteral("Layout"), QString());
    return one.isEmpty() ? tr("System default") : one;
}
// Input + Night Shift config writes. Each write re-reads the file to
// confirm, then asks KWin to reconfigure (ignored if KWin is absent:
// the stored value then applies at next sign-in, as rows state).
void SettingsBackend::setKeyRepeatRate(double v) {
    const int rate = qBound(2, qRound(2 + qBound(0.0, v, 1.0) * 48), 50);
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Keyboard"),
                QStringLiteral("RepeatRate"), QString::number(rate),
                error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, rate] {
        if (qAbs(m_keyRate - (rate - 2) / 48.0) > 0.03)
            m_wiredError = tr("Key repeat rate did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setKeyRepeatDelay(double v) {
    const int delay =
        qBound(200, qRound(1000 - qBound(0.0, v, 1.0) * 800), 1000);
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Keyboard"),
                QStringLiteral("RepeatDelay"), QString::number(delay),
                error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, delay] {
        if (qAbs(m_keyDelay - (1000 - delay) / 800.0) > 0.03)
            m_wiredError = tr("Key repeat delay did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setCapsLockAction(const QString& label) {
    QStringList options =
        iniGet(kcmPath(), QStringLiteral("Keyboard"),
               QStringLiteral("Options"), QString())
            .split(QLatin1Char(','), Qt::SkipEmptyParts);
    options.removeIf([](const QString& o) {
        return o.startsWith(QStringLiteral("caps:"));
    });
    if (label == tr("Control"))
        options << QStringLiteral("caps:ctrl_modifier");
    else if (label == tr("Escape"))
        options << QStringLiteral("caps:escape");
    else if (label == tr("No Action"))
        options << QStringLiteral("caps:none");
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Keyboard"),
                QStringLiteral("Options"),
                options.join(QLatin1Char(',')), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, label] {
        if (m_capsAction != label)
            m_wiredError = tr(
                "Caps Lock was set to %1, but kcminputrc still "
                "reports %2.").arg(label, m_capsAction);
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
static bool writeDeviceValue(bool touchpad, const QString& key,
                             const QString& value, QString& error) {
    bool any = false;
    for (const InputDevice& d : inputDevices()) {
        if (d.touchpad != touchpad) continue;
        any = true;
        if (!iniSet(kcmPath(), d.section, key, value, error))
            return false;
    }
    if (!any) {
        error = touchpad
            ? QObject::tr("No trackpad was found on this computer, "
                          "so there is nothing to apply this to.")
            : QObject::tr("No mouse was found on this computer, so "
                          "there is nothing to apply this to.");
        return false;
    }
    return true;
}
void SettingsBackend::setTrackpadTap(bool on) {
    QString error;
    if (!writeDeviceValue(true, QStringLiteral("TapToClick"),
                          on ? QStringLiteral("true")
                             : QStringLiteral("false"), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, on] {
        if (m_tpTap != on)
            m_wiredError = tr("Tap to click did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setTrackpadNatural(bool on) {
    QString error;
    if (!writeDeviceValue(true, QStringLiteral("NaturalScroll"),
                          on ? QStringLiteral("true")
                             : QStringLiteral("false"), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, on] {
        if (m_tpNatural != on)
            m_wiredError = tr("Natural scrolling did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setTrackpadSpeed(double v) {
    const double accel = qBound(0.0, v, 1.0) * 2 - 1;
    QString error;
    if (!writeDeviceValue(true, QStringLiteral("PointerAcceleration"),
                          QString::number(accel, 'f', 3), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, v] {
        if (qAbs(m_tpSpeed - v) > 0.03)
            m_wiredError = tr("Tracking speed did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setMouseNatural(bool on) {
    QString error;
    if (!writeDeviceValue(false, QStringLiteral("NaturalScroll"),
                          on ? QStringLiteral("true")
                             : QStringLiteral("false"), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, on] {
        if (m_mouseNatural != on)
            m_wiredError = tr("Natural scrolling did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setScrollDirection(const QString& label) {
    setMouseNatural(label == tr("Natural"));
}
void SettingsBackend::setMouseSpeed(double v) {
    const double accel = qBound(0.0, v, 1.0) * 2 - 1;
    QString error;
    if (!writeDeviceValue(false, QStringLiteral("PointerAcceleration"),
                          QString::number(accel, 'f', 3), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, v] {
        if (qAbs(m_mouseSpeed - v) > 0.03)
            m_wiredError = tr("Tracking speed did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setMouseScrollSpeed(double v) {
    const double factor = 0.2 + qBound(0.0, v, 1.0) * 2.8;
    QString error;
    if (!writeDeviceValue(false, QStringLiteral("ScrollFactor"),
                          QString::number(factor, 'f', 3), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, v] {
        if (qAbs(m_mouseScroll - v) > 0.03)
            m_wiredError = tr("Scrolling speed did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setPointerPrecision(bool on) {
    // PointerAccelerationProfile: 1 = adaptive, 2 = flat (libinput).
    QString error;
    if (!writeDeviceValue(false,
                          QStringLiteral("PointerAccelerationProfile"),
                          on ? QStringLiteral("1")
                             : QStringLiteral("2"), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, on] {
        if (m_precision != on)
            m_wiredError = tr("Pointer precision did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setDoubleClickSpeed(double v) {
    const int interval =
        qBound(200, qRound(1000 - qBound(0.0, v, 1.0) * 800), 1000);
    QString error;
    if (!iniSet(configBaseDir() + QStringLiteral("/kdeglobals"),
                QStringLiteral("KDE"),
                QStringLiteral("DoubleClickInterval"),
                QString::number(interval), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, v] {
        if (qAbs(m_dblClick - v) > 0.03)
            m_wiredError = tr("Double-click speed did not re-read as "
                              "written in kdeglobals.");
        emit wiredChanged();
    });
}
static QString kwinPath() {
    return configBaseDir() + QStringLiteral("/kwinrc");
}
void SettingsBackend::setNightShiftSchedule(const QString& label) {
    QString error;
    const bool active = label != tr("Off");
    const QString mode = label == tr("Sunset to Sunrise")
            ? QStringLiteral("Automatic")
        : label == tr("Always on") ? QStringLiteral("Constant")
                                   : QStringLiteral("Times");
    if (!iniSet(kwinPath(), QStringLiteral("NightColor"),
                QStringLiteral("Active"),
                active ? QStringLiteral("true")
                       : QStringLiteral("false"), error)
        || (active
            && !iniSet(kwinPath(), QStringLiteral("NightColor"),
                       QStringLiteral("Mode"), mode, error))) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, label] {
        if (m_nightSchedule != label)
            m_wiredError = tr(
                "Night Shift schedule was set to %1, but kwinrc "
                "still reports %2.").arg(label, m_nightSchedule);
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}
void SettingsBackend::setNightShiftUntilTomorrow(bool on) {
    // One-night override = Constant mode now; turning it off returns
    // Night Shift to off (choose a schedule to resume one).
    setNightShiftSchedule(on ? tr("Always on") : tr("Off"));
}
void SettingsBackend::setNightShiftTemp(double v) {
    const int temp =
        qBound(2500, qRound(6500 - qBound(0.0, v, 1.0) * 4000), 6500);
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("NightColor"),
                QStringLiteral("NightTemperature"),
                QString::number(temp), error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, v] {
        if (qAbs(m_nightTemp - v) > 0.03)
            m_wiredError = tr("Colour temperature did not re-read as "
                              "written in kwinrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}

void SettingsBackend::setPointerSize(double v) {
    const int size =
        qBound(16, qRound(16 + qBound(0.0, v, 1.0) * 48), 64);
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Mouse"),
                QStringLiteral("cursorSize"), QString::number(size),
                error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, v] {
        if (qAbs(m_pointerSize - v) > 0.03)
            m_wiredError = tr("Pointer size did not re-read as "
                              "written in kcminputrc.");
        emit wiredChanged();
    });
    run(QStringLiteral("busctl"),
        {QStringLiteral("--user"), QStringLiteral("call"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
         QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")},
        5000, kSystemdHint, [](const CmdResult&) {});
}

// Lock/display idle setters: one config store each, confirmed by
// re-reading through readWired() like the other wired rows. The
// locker/PowerDevil pick the files up on their own watchers; no
// daemon is poked and no result is claimed before the re-read.
static int idleLabelMinutes(const QString& label, bool& ok) {
    ok = true;
    if (label == QStringLiteral("Never")) return -1;
    const QStringList parts = label.split(QLatin1Char(' '));
    if (parts.size() == 2
        && (parts.at(1) == QStringLiteral("minutes")
            || parts.at(1) == QStringLiteral("minute"))) {
        const int n = parts.at(0).toInt(&ok);
        if (ok && n > 0) return n;
    }
    ok = false;
    return -1;
}
void SettingsBackend::setScreenSaverIdle(const QString& label) {
    bool ok = false;
    const int minutes = idleLabelMinutes(label, ok);
    if (!ok) {
        wiredFail(tr("Not a screen-saver idle time this pane "
                     "offers: %1").arg(label));
        return;
    }
    const QString locker = configBaseDir()
        + QStringLiteral("/kscreenlockerrc");
    QString error;
    if (!iniSet(locker, QStringLiteral("Daemon"),
                QStringLiteral("Autolock"),
                minutes < 0 ? QStringLiteral("false")
                            : QStringLiteral("true"), error)
        || (minutes > 0
            && !iniSet(locker, QStringLiteral("Daemon"),
                       QStringLiteral("Timeout"),
                       QString::number(minutes), error))) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, label] {
        if (m_screenSaverIdle != label)
            m_wiredError = tr("Screen saver idle was set to %1, "
                              "but kscreenlockerrc still reports %2.")
                               .arg(label, m_screenSaverIdle);
        emit wiredChanged();
    });
}
static bool setDisplayOff(const QString& profile, const QString& label,
                          QString& error, int& minutes) {
    bool ok = false;
    minutes = idleLabelMinutes(label, ok);
    if (!ok) return false;
    return iniSet(configBaseDir() + QStringLiteral("/powerdevilrc"),
                  profile + QStringLiteral("][Display"),
                  QStringLiteral("TurnOffDisplayIdleTimeoutSec"),
                  QString::number(minutes < 0 ? -1 : minutes * 60),
                  error);
}
void SettingsBackend::setDisplayOffBattery(const QString& label) {
    QString error; int minutes = -1;
    if (!setDisplayOff(QStringLiteral("Battery"), label, error,
                       minutes)) {
        wiredFail(error.isEmpty()
            ? tr("Not a display-off time this pane offers: %1")
                  .arg(label)
            : error);
        return;
    }
    m_wiredError.clear();
    readWired([this, label] {
        if (m_displayOffBattery != label)
            m_wiredError = tr("Display off on battery was set to "
                              "%1, but powerdevilrc still reports %2.")
                               .arg(label, m_displayOffBattery);
        emit wiredChanged();
    });
}
void SettingsBackend::setDisplayOffAc(const QString& label) {
    QString error; int minutes = -1;
    if (!setDisplayOff(QStringLiteral("AC"), label, error, minutes)) {
        wiredFail(error.isEmpty()
            ? tr("Not a display-off time this pane offers: %1")
                  .arg(label)
            : error);
        return;
    }
    m_wiredError.clear();
    readWired([this, label] {
        if (m_displayOffAc != label)
            m_wiredError = tr("Display off on power adapter was "
                              "set to %1, but powerdevilrc still "
                              "reports %2.")
                               .arg(label, m_displayOffAc);
        emit wiredChanged();
    });
}
void SettingsBackend::setRequirePasswordAfter(const QString& label) {
    // Never = do not lock on resume at all; the rest are the
    // LockGrace window after the saver/display-off starts.
    int grace = -1;
    if (label == tr("Immediately")) grace = 0;
    else if (label == tr("5 seconds")) grace = 5;
    else if (label == tr("1 minute")) grace = 60;
    else if (label == tr("5 minutes")) grace = 300;
    else if (label != tr("Never")) {
        wiredFail(tr("Not a password delay this pane offers: %1")
                      .arg(label));
        return;
    }
    const QString locker = configBaseDir()
        + QStringLiteral("/kscreenlockerrc");
    QString error;
    if (!iniSet(locker, QStringLiteral("Daemon"),
                QStringLiteral("LockOnResume"),
                grace < 0 ? QStringLiteral("false")
                          : QStringLiteral("true"), error)
        || (grace >= 0
            && !iniSet(locker, QStringLiteral("Daemon"),
                       QStringLiteral("LockGrace"),
                       QString::number(grace), error))) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, label] {
        if (m_requirePassword != label)
            m_wiredError = tr("Password delay was set to %1, but "
                              "kscreenlockerrc still reports %2.")
                               .arg(label, m_requirePassword);
        emit wiredChanged();
    });
}

void SettingsBackend::setDimOnBattery(bool on) {
    QString error;
    if (!iniSet(configBaseDir() + QStringLiteral("/powerdevilrc"),
                QStringLiteral("Battery][Display"),
                QStringLiteral("DimDisplayIdleTimeoutSec"),
                on ? QStringLiteral("120") : QStringLiteral("-1"),
                error)) {
        wiredFail(error); return;
    }
    m_wiredError.clear();
    readWired([this, on] {
        if (m_dimOnBattery != on)
            m_wiredError = tr("Dim on battery was turned %1, but "
                "powerdevilrc still reports %2.")
                .arg(on ? tr("on") : tr("off"),
                     m_dimOnBattery ? tr("on") : tr("off"));
        emit wiredChanged();
    });
}
void SettingsBackend::setAutoLogin(const QString& label) {
    if (label != tr("Off") && label != tr("Current user")) {
        wiredFail(tr("Automatic login can only be Off or the "
                     "current user here: %1").arg(label));
        return;
    }
    if (m_wiredBusy) return;
    // Batch1100: Settings owns zz-vision-autologin.conf
    // (sorts after the shipped glass.conf) plus the legacy
    // 99-* name it used to write; both are removed on Off
    // and the legacy name is migrated away on On. Files
    // Settings does not own (glass.conf, sddm.conf, admin
    // drop-ins) are never edited or deleted here -- if one
    // still wins after the write, the settle below names
    // it instead of claiming the requested state.
    const QString path = autoLoginDropInPath();
    const QString legacy = autoLoginLegacyPath();
    QStringList args;
    if (label == tr("Off")) {
        args = {QStringLiteral("rm"), QStringLiteral("-f"),
                path, legacy};
    } else {
        // Session = first installed glass/vision/plasma Wayland
        // session; no session file is an honest error, not a guess.
        QString session;
        QDir sessions(gatedTestRoot(
            "GLASS_SETTINGS_SHARE_ROOT",
            QStringLiteral("/usr/share"))
            + QStringLiteral("/wayland-sessions"));
        const QStringList files = sessions.entryList(
            {QStringLiteral("*.desktop")}, QDir::Files, QDir::Name);
        for (const QString& want :
             {QStringLiteral("glass"), QStringLiteral("vision"),
              QStringLiteral("plasma")}) {
            for (const QString& f : files)
                if (f.toLower().contains(want)) {
                    session = f.chopped(8); break;
                }
            if (!session.isEmpty()) break;
        }
        if (session.isEmpty() && !files.isEmpty())
            session = files.first().chopped(8);
        static const QRegularExpression safe(
            QStringLiteral("^[A-Za-z0-9._-]+$"));
        if (session.isEmpty() || !safe.match(session).hasMatch()
            || !safe.match(userName()).hasMatch()) {
            wiredFail(tr("No Wayland session was found in "
                "/usr/share/wayland-sessions, so automatic login "
                "cannot be configured."));
            return;
        }
        const QString content =
            // Relogin=false pinned: automatic login is a
            // boot behaviour; logout still lands on the
            // greeter instead of bouncing to the desktop.
            QStringLiteral("[Autologin]\nUser=%1\nSession=%2\n"
                           "Relogin=false\n")
                .arg(userName(), session);
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            kRootInstallFn
                + QStringLiteral("vi \"$2\" 0644 \"$1\" "
                                 "&& rm -f \"$3\""),
            QStringLiteral("sh"), content, path, legacy};
    }
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    run(QStringLiteral("pkexec"), args, 120000,
        tr("Install polkit (it is in the Vision package list) so "
           "Settings can ask for administrator approval."),
        [this, label](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readWired([this, label, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty()) m_wiredError = setError;
            else if (m_autoLogin != label) {
                const AutoLoginState now = effectiveAutoLogin();
                m_wiredError = now.source.isEmpty()
                    ? tr("Automatic login was set to %1, but "
                         "SDDM still reports %2.")
                          .arg(label, m_autoLogin)
                    : tr("Automatic login was set to %1, but "
                         "%2 still signs in %3 automatically. "
                         "Settings does not edit that file; "
                         "remove or edit its [Autologin] "
                         "User= line to change that.")
                          .arg(label,
                               QFileInfo(now.source).fileName(),
                               now.user);
            }
            emit wiredChanged();
        });
    });
}
void SettingsBackend::setIdleLogout(const QString& label) {
    QString sec;
    if (label == tr("30 minutes")) sec = QStringLiteral("30min");
    else if (label == tr("1 hour")) sec = QStringLiteral("1h");
    else if (label != tr("Never")) {
        wiredFail(tr("Not an idle-logout time this pane offers: %1")
                      .arg(label));
        return;
    }
    if (m_wiredBusy) return;
    // Batch78: trusted absolute systemctl into the root shell
    // (absent = honest refusal before pkexec, never a bare
    // name), and logind must still be running after the HUP
    // reload -- config re-read alone read clean when logind
    // died on reload and never applied the policy.
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        wiredFail(tr("systemctl is not installed, so idle "
                     "logout cannot be applied."));
        return;
    }
    const QString dropinDir = etcRootDir()
        + QStringLiteral("/systemd/logind.conf.d");
    const QString path = dropinDir
        + QStringLiteral("/99-vision-idle-logout.conf");
    QStringList args;
    if (sec.isEmpty()) {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            QStringLiteral("rm -f \"$1\" && \"$2\" kill "
                           "-s HUP systemd-logind"),
            QStringLiteral("sh"), path, systemctl};
    } else {
        const QString content = QStringLiteral(
            "[Login]\nIdleAction=logout\nIdleActionSec=%1\n")
            .arg(sec);
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            QStringLiteral("mkdir -p \"$3\" "
                           "&& printf %s \"$1\" > \"$2\" && "
                           "\"$4\" kill -s HUP systemd-logind"),
            QStringLiteral("sh"), content, path, dropinDir,
            systemctl};
    }
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    run(QStringLiteral("pkexec"), args, 120000,
        tr("Install polkit (it is in the Vision package list) so "
           "Settings can ask for administrator approval."),
        [this, label](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readWired([this, label, setError] {
            if (!setError.isEmpty()) {
                m_wiredBusy = false;
                m_wiredError = setError;
                emit wiredChanged();
            } else if (m_idleLogout != label) {
                m_wiredBusy = false;
                m_wiredError = tr("Idle logout was set to %1, "
                    "but logind config still reports %2 (another "
                    "drop-in may override it).")
                    .arg(label, m_idleLogout);
                emit wiredChanged();
            } else {
                verifySystemUnitRunning(
                    QStringLiteral("systemd-logind"),
                    tr("Idle logout"),
                    [this](const QString& error) {
                    m_wiredBusy = false;
                    m_wiredError = error;
                    emit wiredChanged();
                });
            }
        });
    });
}
QString SettingsBackend::diskEncryption() const {
    // Root on a device-mapper node = LUKS (or LVM-on-LUKS) in this
    // stack; a plain partition root is not encrypted. crypttab is
    // the second signal for encrypted non-root volumes.
    QString rootSource;
    const QString mountsPath = gatedTestRoot(
        "GLASS_SETTINGS_PROC_MOUNTS",
        QStringLiteral("/proc/mounts"));
    for (const QString& line :
         readTextFile(mountsPath).split(QLatin1Char('\n'))) {
        const QStringList f = line.split(QLatin1Char(' '));
        if (f.size() >= 2 && f.at(1) == QStringLiteral("/"))
            rootSource = f.at(0);
    }
    if (rootSource.startsWith(QStringLiteral("/dev/mapper/"))
        || rootSource.startsWith(QStringLiteral("/dev/dm-")))
        return tr("On (root volume is on device-mapper/LUKS)");
    const QString crypttab = readTextFile(
        gatedTestRoot("GLASS_SETTINGS_ETC_ROOT",
                      QStringLiteral("/etc"))
        + QStringLiteral("/crypttab"));
    for (const QString& line : crypttab.split(QLatin1Char('\n')))
        if (!line.trimmed().isEmpty()
            && !line.trimmed().startsWith(QLatin1Char('#')))
            return tr("Encrypted volumes exist, root is not one");
    return rootSource.isEmpty()
        ? tr("Unknown (root device not readable)")
        : tr("Off (root volume is not encrypted)");
}
QString SettingsBackend::secureBoot() const {
    QDir efi(sysRootDir() + QStringLiteral("/firmware/efi/efivars"));
    for (const QString& name : efi.entryList(
             {QStringLiteral("SecureBoot-*")}, QDir::Files)) {
        QFile f(efi.filePath(name));
        if (!f.open(QIODevice::ReadOnly)) break;
        const QByteArray data = f.readAll();
        // EFI variable: 4 attribute bytes, then the value byte.
        if (data.size() >= 5)
            return data.at(4) != 0 ? tr("On") : tr("Off");
    }
    return tr("Not available (legacy boot or EFI variables hidden)");
}

// --- Focus (shared focus/* store, shell-enforced) -------------------------
// The shell notification server watches glass-ui.conf and enforces:
// active mode (manual or scheduled) holds non-critical banners except
// allowed apps / time-sensitive categories; hideBadges hides the menu
// bar count; dimLockScreen dims the lock backdrop. Settings only
// writes the store and re-reads it — no parallel private state.
static const QVector<QPair<QString, QString>>& builtinFocusModes() {
    static const QVector<QPair<QString, QString>> modes = {
        {QStringLiteral("dnd"), QStringLiteral("Do Not Disturb")},
        {QStringLiteral("work"), QStringLiteral("Work")},
        {QStringLiteral("personal"), QStringLiteral("Personal")},
        {QStringLiteral("sleep"), QStringLiteral("Sleep")}};
    return modes;
}
static bool validFocusMode(const QString& mode) {
    static const QRegularExpression slug(QStringLiteral("^[a-z0-9][a-z0-9-]{0,40}$"));
    return slug.match(mode).hasMatch();
}
QString SettingsBackend::focusActiveMode() const {
    return GlassWallpaper::sharedGet(QStringLiteral("focus/activeMode"),
                                     QString()).toString();
}
QVariantList SettingsBackend::focusModes() const {
    const QString active = focusActiveMode();
    QVariantList out;
    for (const auto& m : builtinFocusModes())
        out.append(QVariantMap{{QStringLiteral("id"), m.first},
                               {QStringLiteral("name"), m.second},
                               {QStringLiteral("active"), m.first == active},
                               {QStringLiteral("custom"), false}});
    const QStringList custom = GlassWallpaper::sharedGet(
        QStringLiteral("focus/customModes"), QStringList()).toStringList();
    for (const QString& entry : custom) {
        const int sep = entry.indexOf(QLatin1Char('|'));
        if (sep <= 0) continue;
        const QString id = entry.left(sep);
        out.append(QVariantMap{{QStringLiteral("id"), id},
                               {QStringLiteral("name"), entry.mid(sep + 1)},
                               {QStringLiteral("active"), id == active},
                               {QStringLiteral("custom"), true}});
    }
    return out;
}
void SettingsBackend::refreshFocus() { emit focusChanged(); }
void SettingsBackend::setFocusActive(const QString& mode, bool on) {
    m_focusError.clear();
    if (on && !validFocusMode(mode)) {
        m_focusError = tr("Invalid Focus mode: %1").arg(mode);
        emit focusChanged(); return;
    }
    // One sync for both keys: two sharedSets were two full
    // shell watcher fan-outs per Focus toggle. Manual choice
    // wins over a running schedule until it ends; the shell
    // records the override expiry itself. Clear stale override.
    GlassWallpaper::sharedSetMany({
        {QStringLiteral("focus/activeMode"),
         on ? mode : QString()},
        {QStringLiteral("focus/manualOverrideUntil"), QString()},
    });
    if (focusActiveMode() != (on ? mode : QString()))
        m_focusError = tr("Focus change did not save — check ~/.config/GlassOS.");
    emit focusChanged();
}
bool SettingsBackend::addFocusMode(const QString& name) {
    const QString trimmed = name.trimmed().left(40);
    QString slug = trimmed.toLower();
    slug.replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")),
                 QStringLiteral("-"));
    slug.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    m_focusError.clear();
    if (trimmed.isEmpty() || !validFocusMode(slug)) {
        m_focusError = tr("Give the Focus mode a name with letters or numbers.");
        emit focusChanged(); return false;
    }
    for (const QVariant& m : focusModes())
        if (m.toMap().value(QStringLiteral("id")).toString() == slug) {
            m_focusError = tr("A Focus mode named %1 already exists.").arg(trimmed);
            emit focusChanged(); return false;
        }
    QStringList custom = GlassWallpaper::sharedGet(
        QStringLiteral("focus/customModes"), QStringList()).toStringList();
    custom.append(slug + QLatin1Char('|') + trimmed);
    GlassWallpaper::sharedSet(QStringLiteral("focus/customModes"), custom);
    emit focusChanged();
    return true;
}
void SettingsBackend::removeFocusMode(const QString& mode) {
    QStringList custom = GlassWallpaper::sharedGet(
        QStringLiteral("focus/customModes"), QStringList()).toStringList();
    custom.removeIf([&](const QString& e) {
        return e.startsWith(mode + QLatin1Char('|')); });
    GlassWallpaper::sharedSet(QStringLiteral("focus/customModes"), custom);
    if (focusActiveMode() == mode) setFocusActive(mode, false);
    emit focusChanged();
}
QVariant SettingsBackend::focusOption(const QString& mode, const QString& key,
                                      const QVariant& fallback) const {
    if (!validFocusMode(mode)) return fallback;
    return GlassWallpaper::sharedGet(
        QStringLiteral("focus/") + mode + QLatin1Char('/') + key, fallback);
}
void SettingsBackend::setFocusOption(const QString& mode, const QString& key,
                                     const QVariant& value) {
    static const QStringList allowed = {
        QStringLiteral("scheduleEnabled"), QStringLiteral("scheduleStart"),
        QStringLiteral("scheduleEnd"), QStringLiteral("scheduleDays"),
        QStringLiteral("timeSensitive"), QStringLiteral("hideBadges"),
        QStringLiteral("dimLockScreen"), QStringLiteral("shareStatus")};
    m_focusError.clear();
    if (!validFocusMode(mode) || !allowed.contains(key)) {
        m_focusError = tr("Invalid Focus option %1 for %2.").arg(key, mode);
        emit focusChanged(); return;
    }
    if ((key == QLatin1String("scheduleStart")
         || key == QLatin1String("scheduleEnd"))
        && !QTime::fromString(value.toString(), QStringLiteral("HH:mm")).isValid()) {
        m_focusError = tr("Schedule times must look like 22:00.");
        emit focusChanged(); return;
    }
    GlassWallpaper::sharedSet(
        QStringLiteral("focus/") + mode + QLatin1Char('/') + key, value);
    emit focusChanged();
}
QStringList SettingsBackend::focusAllowedApps(const QString& mode) const {
    if (!validFocusMode(mode)) return {};
    return GlassWallpaper::sharedGet(
        QStringLiteral("focus/") + mode + QStringLiteral("/allowedApps"),
        QStringList()).toStringList();
}
void SettingsBackend::setFocusAllowedApps(const QString& mode,
                                          const QStringList& apps) {
    if (!validFocusMode(mode)) return;
    QStringList clean;
    for (const QString& a : apps) {
        const QString t = a.trimmed().left(80);
        if (!t.isEmpty() && !clean.contains(t, Qt::CaseInsensitive))
            clean.append(t);
    }
    GlassWallpaper::sharedSet(
        QStringLiteral("focus/") + mode + QStringLiteral("/allowedApps"), clean);
    emit focusChanged();
}

// --- Privacy (portal permission ledger via flatpak) -----------------------
// flatpak permission-list prints TSV: Table Object App Permissions Data.
// This is the same store xdg-desktop-portal consults for camera,
// microphone, location, notifications, background and screencast.
//
// Master switch ("Allow apps to request <capability>"): the portal
// store has no wildcard/all-apps entry, so OFF is enforced on the
// ledger itself — every recorded per-app choice is snapshotted to
// the shared store (privacy/cap-backup/<slug>, JSON app->yes|no|ask)
// and each recorded app's ledger entry is written "no". ON restores
// the snapshot verbatim and clears it. While OFF, Settings ledger
// writes update the snapshot only and force the entry back to "no",
// and refreshPrivacy re-denies any "yes" that appeared meanwhile
// (e.g. granted at a portal prompt), preserving it in the snapshot.
// Honest limit: an app with NO ledger entry yet can still be
// prompted by the portal while the master is off — there is no
// store entry to deny until it asks; the first refresh after a
// grant re-denies it. Capabilities with no portal table below are
// not mediated at all: their master is a saved choice only.
namespace {
struct PrivacyCap { const char* title; const char* table; const char* object; };
// Every capability the Privacy pane serves, in pane order.
// table/object empty = not portal-mediated on Vision.
const PrivacyCap kPrivacyCaps[] = {
    {"Location Services", "location", "location"},
    {"Contacts", "", ""},
    {"Calendars", "", ""},
    {"Reminders", "", ""},
    {"Photos", "", ""},
    {"Bluetooth", "devices", "bluetooth"},
    {"Microphone", "devices", "microphone"},
    {"Camera", "devices", "camera"},
    {"Home", "", ""},
    {"Media & Music", "", ""},
    {"Files and Folders", "documents", "documents"},
    {"Full Disk Access", "", ""},
    {"Screen & System Audio Recording", "screencast", "screencast"},
    {"Accessibility (control)", "", ""},
    {"Input Monitoring", "", ""},
    {"Automation", "", ""},
    {"App Management", "", ""},
    {"Developer Tools", "", ""},
    {"Focus", "", ""},
    {"Passkeys", "", ""},
    {"Local Network", "", ""},
    {"Clipboard", "", ""},
};
const PrivacyCap* privacyCapForTitle(const QString& title) {
    for (const PrivacyCap& c : kPrivacyCaps)
        if (title == QLatin1String(c.title)) return &c;
    return nullptr;
}
const PrivacyCap* privacyCapForLedger(const QString& table,
                                      const QString& object) {
    for (const PrivacyCap& c : kPrivacyCaps)
        if (c.table[0] && table == QLatin1String(c.table)
            && object == QLatin1String(c.object)) return &c;
    return nullptr;
}
bool privacyMediated(const PrivacyCap& c) { return c.table[0] != '\0'; }
// Must match the QML row key templating exactly:
// ctx.toLowerCase().replace(/[^a-z0-9]+/g, "-") — no trimming, so
// "Accessibility (control)" keeps its trailing hyphen.
QString privacySlug(const QString& title) {
    QString slug;
    bool dash = false;
    for (const QChar ch : title.toLower()) {
        if ((ch >= QLatin1Char('a') && ch <= QLatin1Char('z'))
            || (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))) {
            if (dash) slug += QLatin1Char('-');
            dash = false;
            slug += ch;
        } else {
            dash = true;
        }
    }
    if (dash) slug += QLatin1Char('-');
    return slug;
}
QString privacyMasterKey(const PrivacyCap& c) {
    return QStringLiteral("customize/privacy-cap-allow-apps-to-request-app-")
        + privacySlug(QLatin1String(c.title));
}
QString privacyBackupKey(const PrivacyCap& c) {
    return QStringLiteral("privacy/cap-backup/")
        + privacySlug(QLatin1String(c.title));
}
bool privacyMasterOn(const PrivacyCap& c) {
    const QVariant v = GlassWallpaper::sharedGet(privacyMasterKey(c),
                                                 QVariant());
    if (v.isValid()) return v.toBool();
    // Legacy Settings-local copy from before the shared store.
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-settings"));
    return s.value(QStringLiteral("glass-settings-team1/")
                   + privacyMasterKey(c).mid(10), true).toBool();
}
// Snapshot of saved per-app choices: app -> "yes" | "no" | "ask".
QMap<QString, QString> privacyBackup(const PrivacyCap& c) {
    QMap<QString, QString> out;
    const QString json = GlassWallpaper::sharedGet(privacyBackupKey(c),
                                                   QString()).toString();
    const QJsonObject obj = QJsonDocument::fromJson(json.toUtf8()).object();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        const QString v = it.value().toString();
        if (v == QLatin1String("yes") || v == QLatin1String("no")
            || v == QLatin1String("ask"))
            out.insert(it.key(), v);
    }
    return out;
}
void privacyWriteBackup(const PrivacyCap& c,
                        const QMap<QString, QString>& backup) {
    QJsonObject obj;
    for (auto it = backup.begin(); it != backup.end(); ++it)
        obj.insert(it.key(), it.value());
    GlassWallpaper::sharedSet(privacyBackupKey(c),
        QString::fromUtf8(QJsonDocument(obj)
                              .toJson(QJsonDocument::Compact)));
}
QString privacyLabelFor(const QString& value) {
    return value == QLatin1String("yes") ? QStringLiteral("Allow")
         : value == QLatin1String("ask") ? QStringLiteral("Ask")
                                         : QStringLiteral("Deny");
}
// Parse permission-list TSV into raw {table,object,app,permissions}.
QVariantList privacyParseLedger(const QString& out) {
    QVariantList rows;
    for (const QString& line : out.split(QLatin1Char('\n'))) {
        const QStringList f = line.split(QLatin1Char('\t'));
        if (f.size() < 4 || f[0] == QLatin1String("Table")) continue;
        rows.append(QVariantMap{
            {QStringLiteral("table"), f[0].trimmed()},
            {QStringLiteral("object"), f[1].trimmed()},
            {QStringLiteral("app"), f[2].trimmed()},
            {QStringLiteral("permissions"), f[3].trimmed()}});
    }
    return rows;
}
// Current ledger choices for one capability: app -> yes|no.
// (Ask is absence from the ledger, so it never appears here.)
QMap<QString, QString> privacyLedgerChoices(const QVariantList& rows,
                                            const PrivacyCap& c) {
    QMap<QString, QString> out;
    for (const QVariant& v : rows) {
        const QVariantMap e = v.toMap();
        if (e.value(QStringLiteral("table")).toString()
                == QLatin1String(c.table)
            && e.value(QStringLiteral("object")).toString()
                == QLatin1String(c.object))
            out.insert(e.value(QStringLiteral("app")).toString(),
                       e.value(QStringLiteral("permissions")).toString()
                               .contains(QLatin1String("yes"))
                           ? QStringLiteral("yes")
                           : QStringLiteral("no"));
    }
    return out;
}
// Merge choices seen while the master is already OFF into the
// snapshot without letting enforced "no" entries overwrite a saved
// "yes"/"ask": while OFF every saved choice is represented in the
// ledger as "no", so that "no" is the enforcement itself, not a
// new choice. Anything else (a new app, a fresh grant, a fresh
// denial of an app with no saved choice) is real and wins.
void privacyMergeWhileOff(QMap<QString, QString>& backup,
                          const QMap<QString, QString>& ledger) {
    for (auto it = ledger.begin(); it != ledger.end(); ++it) {
        if (it.value() == QLatin1String("no")
            && backup.contains(it.key())
            && backup.value(it.key()) != QLatin1String("no"))
            continue;
        backup.insert(it.key(), it.value());
    }
}
} // namespace

QVariantMap SettingsBackend::privacyMasters() const {
    QVariantMap out;
    for (const PrivacyCap& c : kPrivacyCaps)
        out.insert(QLatin1String(c.title), QVariantMap{
            {QStringLiteral("on"), privacyMasterOn(c)},
            {QStringLiteral("mediated"), privacyMediated(c)},
            {QStringLiteral("table"), QLatin1String(c.table)},
            {QStringLiteral("object"), QLatin1String(c.object)}});
    return out;
}
QStringList SettingsBackend::privacyTableFor(const QString& title) const {
    const PrivacyCap* c = privacyCapForTitle(title);
    if (!c || !privacyMediated(*c)) return {};
    return {QLatin1String(c->table), QLatin1String(c->object)};
}

void SettingsBackend::refreshPrivacy() {
    if (m_privacyBusy) return;
    m_privacyBusy = true; m_privacyError.clear(); emit privacyChanged();
    readPrivacySystemServices();
    run(QStringLiteral("flatpak"),
        {QStringLiteral("permission-list")}, 10000,
        tr("Install flatpak (it is in the Vision ISO package list)."),
        [this](const CmdResult& r) {
        if (!r.ok) {
            m_privacyBusy = false; m_privacyHealing = false;
            m_privacyError = r.error; emit privacyChanged(); return;
        }
        const QVariantList rows = privacyParseLedger(r.out);
        // Self-heal: a capability whose master is OFF must have no
        // "yes" in the ledger and no saved-choice app missing from
        // it (absence = portal asks). Re-deny, preserving choices
        // in the snapshot, then re-read once.
        if (!m_privacyHealing) {
            QList<QStringList> writes;
            for (const PrivacyCap& c : kPrivacyCaps) {
                if (!privacyMediated(c) || privacyMasterOn(c)) continue;
                QMap<QString, QString> backup = privacyBackup(c);
                const QMap<QString, QString> ledger =
                    privacyLedgerChoices(rows, c);
                const QMap<QString, QString> before = backup;
                privacyMergeWhileOff(backup, ledger);
                if (backup != before) privacyWriteBackup(c, backup);
                QSet<QString> deny;
                for (auto it = ledger.begin(); it != ledger.end(); ++it)
                    if (it.value() == QLatin1String("yes"))
                        deny.insert(it.key());
                for (auto it = backup.begin(); it != backup.end(); ++it)
                    if (!ledger.contains(it.key()))
                        deny.insert(it.key());
                for (const QString& app : deny)
                    writes.append({QStringLiteral("permission-set"),
                                   QLatin1String(c.table),
                                   QLatin1String(c.object), app,
                                   QStringLiteral("no")});
            }
            if (!writes.isEmpty()) {
                m_privacyHealing = true;
                // Sequential writes, then one re-read (busy stays up).
                auto step = std::make_shared<std::function<void(int)>>();
                *step = [this, writes, step](int i) {
                    if (i >= writes.size()) {
                        m_privacyBusy = false;
                        const QString err = m_privacyError;
                        refreshPrivacy(); // settles on healed truth
                        if (!err.isEmpty()) {
                            m_privacyError = err; emit privacyChanged();
                        }
                        return;
                    }
                    run(QStringLiteral("flatpak"), writes[i], 10000,
                        tr("Install flatpak."),
                        [this, step, i](const CmdResult& wr) {
                        if (!wr.ok && m_privacyError.isEmpty())
                            m_privacyError = wr.error;
                        (*step)(i + 1);
                    });
                };
                (*step)(0);
                return;
            }
        }
        m_privacyHealing = false;
        // Enrich each entry with master state so QML (and any other
        // consumer of this list) shows effective vs saved choice.
        QVariantList out;
        for (const QVariant& v : rows) {
            QVariantMap e = v.toMap();
            const PrivacyCap* c = privacyCapForLedger(
                e.value(QStringLiteral("table")).toString(),
                e.value(QStringLiteral("object")).toString());
            const bool on = !c || privacyMasterOn(*c);
            const QString ledgerValue =
                e.value(QStringLiteral("permissions")).toString()
                        .contains(QLatin1String("yes"))
                    ? QStringLiteral("yes") : QStringLiteral("no");
            QString saved = ledgerValue;
            if (c && !on)
                saved = privacyBackup(*c).value(
                    e.value(QStringLiteral("app")).toString(), ledgerValue);
            e.insert(QStringLiteral("masterOn"), on);
            e.insert(QStringLiteral("effective"),
                     on ? privacyLabelFor(ledgerValue)
                        : QStringLiteral("Deny"));
            e.insert(QStringLiteral("saved"), privacyLabelFor(saved));
            out.append(e);
        }
        m_privacyPerms = out;
        m_privacyBusy = false;
        emit privacyChanged();
    });
}

void SettingsBackend::setPrivacyMaster(const QString& title, bool on) {
    const PrivacyCap* found = privacyCapForTitle(title);
    if (!found || m_privacyBusy) return;
    const PrivacyCap cap = *found;
    if (!privacyMediated(cap)) {
        // No portal ledger exists for this capability: record the
        // choice in the shared store and nothing more. The pane
        // labels it saved-only; no effect is faked.
        sharedSet(privacyMasterKey(cap), on);
        emit privacyChanged();
        return;
    }
    const bool wasOn = privacyMasterOn(cap);
    m_privacyBusy = true; m_privacyError.clear(); emit privacyChanged();
    // Fresh ledger first: the snapshot/merge must reflect the store
    // as it is now, not as the last refresh left it.
    run(QStringLiteral("flatpak"),
        {QStringLiteral("permission-list")}, 10000,
        tr("Install flatpak (it is in the Vision ISO package list)."),
        [this, cap, on, wasOn](const CmdResult& r) {
        if (!r.ok) {
            // Master state untouched: never claim OFF/ON we could
            // not enforce against the real ledger.
            m_privacyBusy = false; m_privacyError = r.error;
            emit privacyChanged(); return;
        }
        const QMap<QString, QString> ledger =
            privacyLedgerChoices(privacyParseLedger(r.out), cap);
        QMap<QString, QString> backup = privacyBackup(cap);
        QList<QStringList> writes;
        if (!on) {
            // OFF: snapshot choices, flip the master, then deny
            // every recorded app in the ledger. Snapshot+master
            // land first so an interrupted sweep still self-heals
            // on the next refresh.
            if (wasOn) backup = ledger; // exact pre-off choices
            else privacyMergeWhileOff(backup, ledger);
            privacyWriteBackup(cap, backup);
            sharedSet(privacyMasterKey(cap), false);
            QSet<QString> deny;
            for (auto it = ledger.begin(); it != ledger.end(); ++it)
                if (it.value() != QLatin1String("no"))
                    deny.insert(it.key());
            for (auto it = backup.begin(); it != backup.end(); ++it)
                if (!ledger.contains(it.key()))
                    deny.insert(it.key()); // absence would let portal ask
            for (const QString& app : deny)
                writes.append({QStringLiteral("permission-set"),
                               QLatin1String(cap.table),
                               QLatin1String(cap.object), app,
                               QStringLiteral("no")});
        } else {
            // ON: fold in anything granted/denied while OFF, flip
            // the master, then restore every saved choice verbatim
            // (ask = remove the entry, back to portal-prompt).
            if (!wasOn) privacyMergeWhileOff(backup, ledger);
            privacyWriteBackup(cap, backup);
            sharedSet(privacyMasterKey(cap), true);
            for (auto it = backup.begin(); it != backup.end(); ++it) {
                if (it.value() == QLatin1String("ask"))
                    writes.append({QStringLiteral("permission-remove"),
                                   QLatin1String(cap.table),
                                   QLatin1String(cap.object), it.key()});
                else if (ledger.value(it.key()) != it.value())
                    writes.append({QStringLiteral("permission-set"),
                                   QLatin1String(cap.table),
                                   QLatin1String(cap.object), it.key(),
                                   it.value()});
            }
        }
        auto step = std::make_shared<std::function<void(int)>>();
        *step = [this, cap, on, writes, step](int i) {
            if (i >= writes.size()) {
                if (on && m_privacyError.isEmpty())
                    privacyWriteBackup(cap, {}); // restore landed
                // On partial failure the snapshot stays: toggling
                // OFF then ON (or a refresh while OFF) re-applies it.
                m_privacyBusy = false;
                const QString err = m_privacyError;
                refreshPrivacy();
                if (!err.isEmpty()) m_privacyError = err;
                emit privacyChanged();
                return;
            }
            run(QStringLiteral("flatpak"), writes[i], 10000,
                tr("Install flatpak."),
                [this, step, i](const CmdResult& wr) {
                // Removing an absent entry errors in flatpak; that
                // state is already "Ask", so only surface others.
                if (!wr.ok && m_privacyError.isEmpty()
                    && !wr.error.contains(QStringLiteral("No permission"),
                                          Qt::CaseInsensitive))
                    m_privacyError = wr.error;
                (*step)(i + 1);
            });
        };
        (*step)(0);
    });
}

void SettingsBackend::setPrivacyPermission(const QString& table,
        const QString& object, const QString& app, const QString& label) {
    if (m_privacyBusy || app.isEmpty()) return;
    const QString value = label == QLatin1String("Allow")
        ? QStringLiteral("yes")
        : label == QLatin1String("Ask") ? QStringLiteral("ask")
                                        : QStringLiteral("no");
    const PrivacyCap* found = privacyCapForLedger(table, object);
    if (found && !privacyMasterOn(*found)) {
        // Master OFF gate: save the choice for when the master
        // returns, but the ledger entry stays "no" — this write
        // path can never re-allow a blocked capability.
        const PrivacyCap cap = *found;
        QMap<QString, QString> backup = privacyBackup(cap);
        backup.insert(app, value);
        privacyWriteBackup(cap, backup);
        m_privacyBusy = true; m_privacyError.clear(); emit privacyChanged();
        run(QStringLiteral("flatpak"),
            {QStringLiteral("permission-set"), table, object, app,
             QStringLiteral("no")},
            10000, tr("Install flatpak."),
            [this](const CmdResult& r) {
            m_privacyBusy = false;
            if (!r.ok) { m_privacyError = r.error; emit privacyChanged(); return; }
            refreshPrivacy();
        });
        return;
    }
    if (found) {
        // Keep a pending restore snapshot (interrupted ON) in step
        // with explicit per-app edits so it cannot undo them later.
        QMap<QString, QString> backup = privacyBackup(*found);
        if (!backup.isEmpty()) {
            backup.insert(app, value);
            privacyWriteBackup(*found, backup);
        }
    }
    if (label == QLatin1String("Ask")) {
        removePrivacyPermission(table, object, app); return;
    }
    m_privacyBusy = true; m_privacyError.clear(); emit privacyChanged();
    run(QStringLiteral("flatpak"),
        {QStringLiteral("permission-set"), table, object, app, value},
        10000, tr("Install flatpak."),
        [this](const CmdResult& r) {
        m_privacyBusy = false;
        if (!r.ok) { m_privacyError = r.error; emit privacyChanged(); return; }
        refreshPrivacy(); // re-read; QML settles on ledger truth
    });
}
void SettingsBackend::removePrivacyPermission(const QString& table,
        const QString& object, const QString& app) {
    if (m_privacyBusy || app.isEmpty()) return;
    const PrivacyCap* found = privacyCapForLedger(table, object);
    if (found && !privacyMasterOn(*found)) {
        // Removing while OFF would restore portal-prompt (Ask);
        // route through the gate: saved choice becomes Ask, the
        // ledger entry stays "no".
        setPrivacyPermission(table, object, app, QStringLiteral("Ask"));
        return;
    }
    if (found) {
        QMap<QString, QString> backup = privacyBackup(*found);
        if (!backup.isEmpty()) {
            backup.insert(app, QStringLiteral("ask"));
            privacyWriteBackup(*found, backup);
        }
    }
    m_privacyBusy = true; m_privacyError.clear(); emit privacyChanged();
    run(QStringLiteral("flatpak"),
        {QStringLiteral("permission-remove"), table, object, app},
        10000, tr("Install flatpak."),
        [this](const CmdResult& r) {
        m_privacyBusy = false;
        // Removing an absent entry errors in flatpak; that state is
        // already "Ask", so only surface other failures.
        if (!r.ok && !r.error.contains(QStringLiteral("No permission"),
                                       Qt::CaseInsensitive))
            m_privacyError = r.error;
        emit privacyChanged();
        if (m_privacyError.isEmpty()) refreshPrivacy();
    });
}

// --- Display via KScreen (kscreen-doctor) ---------------------------------
void SettingsBackend::refreshKScreen() {
    if (m_displayBusy) return;
    m_displayBusy = true; emit displayChanged();
    run(QStringLiteral("kscreen-doctor"), {QStringLiteral("-j")}, 10000,
        tr("Install kscreen — display modes need the KScreen backend."),
        [this](const CmdResult& r) {
        m_displayBusy = false;
        if (!r.ok) { m_displayError = r.error; emit displayChanged(); return; }
        QJsonParseError perr;
        const QJsonDocument doc = QJsonDocument::fromJson(r.out.toUtf8(), &perr);
        if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
            m_displayError = tr("kscreen-doctor returned unreadable output: %1")
                                 .arg(perr.errorString());
            emit displayChanged(); return;
        }
        QVariantList out;
        for (const QJsonValue& v : doc.object()
                 .value(QStringLiteral("outputs")).toArray()) {
            const QJsonObject o = v.toObject();
            QVariantList modes;
            QString currentMode;
            for (const QJsonValue& mv : o.value(QStringLiteral("modes")).toArray()) {
                const QJsonObject m = mv.toObject();
                const QJsonObject size = m.value(QStringLiteral("size")).toObject();
                const QString id = m.value(QStringLiteral("id")).toString();
                if (id == o.value(QStringLiteral("currentModeId")).toString())
                    currentMode = id;
                modes.append(QVariantMap{
                    {QStringLiteral("id"), id},
                    {QStringLiteral("width"), size.value(QStringLiteral("width")).toInt()},
                    {QStringLiteral("height"), size.value(QStringLiteral("height")).toInt()},
                    {QStringLiteral("refresh"),
                     qRound(m.value(QStringLiteral("refreshRate")).toDouble())},
                    {QStringLiteral("current"), id == currentMode}});
            }
            const QJsonObject pos = o.value(QStringLiteral("pos")).toObject();
            out.append(QVariantMap{
                {QStringLiteral("name"), o.value(QStringLiteral("name")).toString()},
                {QStringLiteral("connected"), o.value(QStringLiteral("connected")).toBool()},
                {QStringLiteral("enabled"), o.value(QStringLiteral("enabled")).toBool()},
                {QStringLiteral("primary"), o.value(QStringLiteral("priority")).toInt() == 1},
                {QStringLiteral("scale"), o.value(QStringLiteral("scale")).toDouble(1.0)},
                {QStringLiteral("rotation"), o.value(QStringLiteral("rotation")).toInt(1)},
                {QStringLiteral("hdr"), o.value(QStringLiteral("hdr")).toBool()},
                {QStringLiteral("posX"), pos.value(QStringLiteral("x")).toInt()},
                {QStringLiteral("posY"), pos.value(QStringLiteral("y")).toInt()},
                {QStringLiteral("currentMode"), currentMode},
                {QStringLiteral("modes"), modes}});
        }
        m_kscreen = out;
        m_displayError.clear();
        emit displayChanged();
    });
}
void SettingsBackend::setKScreen(const QString& output, const QString& verb,
                                 const QString& value) {
    if (m_displayBusy) return;
    static const QRegularExpression nameRe(
        QStringLiteral("^[A-Za-z0-9._-]{1,40}$"));
    QString arg;
    if (!nameRe.match(output).hasMatch()) {
        m_displayError = tr("Invalid display name: %1").arg(output);
        emit displayChanged(); return;
    }
    const QString base = QStringLiteral("output.") + output;
    if (verb == QLatin1String("mode")) {
        static const QRegularExpression modeRe(
            QStringLiteral("^[A-Za-z0-9._@-]{1,40}$"));
        if (!modeRe.match(value).hasMatch()) return;
        arg = base + QStringLiteral(".mode.") + value;
    } else if (verb == QLatin1String("scale")) {
        bool ok = false; const double s = value.toDouble(&ok);
        if (!ok || s < 0.5 || s > 3.0) return;
        arg = base + QStringLiteral(".scale.")
              + QString::number(s, 'f', 2);
    } else if (verb == QLatin1String("rotation")) {
        if (!QStringList{QStringLiteral("normal"), QStringLiteral("left"),
                         QStringLiteral("right"), QStringLiteral("inverted")}
                 .contains(value)) return;
        arg = base + QStringLiteral(".rotation.") + value;
    } else if (verb == QLatin1String("enable")) {
        if (value != QLatin1String("on") && value != QLatin1String("off")) return;
        if (value == QLatin1String("off")) {
            bool other = false;
            for (const auto& entry : m_kscreen) {
                const auto screen = entry.toMap();
                if (screen.value("name").toString() != output &&
                    screen.value("connected").toBool() && screen.value("enabled").toBool())
                    other = true;
            }
            if (!other) {
                m_displayError = tr("Keep at least one connected display enabled.");
                emit displayChanged();
                return;
            }
        }
        arg = base + (value == QLatin1String("on")
                          ? QStringLiteral(".enable")
                          : QStringLiteral(".disable"));
    } else if (verb == QLatin1String("primary")) {
        arg = base + QStringLiteral(".primary");
    } else if (verb == QLatin1String("hdr")) {
        arg = base + QStringLiteral(".hdr.")
              + (value == QLatin1String("on") ? QStringLiteral("enable")
                                              : QStringLiteral("disable"));
    } else if (verb == QLatin1String("mirror")) {
        // KScreen positions use logical pixels. Extend to the right of
        // the active layout, including rotated and fractional-scale outputs.
        int x = 0, y = 0;
        bool found = false;
        for (const auto& entry : m_kscreen) {
            const auto screen = entry.toMap();
            const auto name = screen.value("name").toString();
            if (name == output || !screen.value("connected").toBool()
                    || !screen.value("enabled").toBool()) continue;
            if (!value.isEmpty()) {
                if (name != value) continue;
                x = screen.value("posX").toInt();
                y = screen.value("posY").toInt();
                found = true;
                break;
            }
            const int rotation = screen.value("rotation").toInt();
            const double scale = screen.value("scale").toDouble();
            for (const auto& mv : screen.value("modes").toList()) {
                const auto mode = mv.toMap();
                if (mode.value("id") != screen.value("currentMode")) continue;
                const int width = mode.value(rotation == 2 || rotation == 8
                    ? "height" : "width").toInt();
                if (width <= 0 || scale < 0.5) continue;
                const int right = screen.value("posX").toInt() + qRound(width / scale);
                if (!found || right > x) {
                    x = right;
                    y = screen.value("posY").toInt();
                    found = true;
                }
            }
        }
        if (!found) {
            m_displayError = tr("Reconnect the other display and refresh the display list.");
            emit displayChanged();
            return;
        }
        arg = base + QStringLiteral(".position.%1,%2").arg(x).arg(y);
    } else return;
    m_displayBusy = true; m_displayError.clear(); emit displayChanged();
    run(QStringLiteral("kscreen-doctor"), {arg}, 15000,
        tr("Install kscreen — display modes need the KScreen backend."),
        [this](const CmdResult& r) {
        m_displayBusy = false;
        if (!r.ok) {
            m_displayError = r.error;
            emit displayChanged();
            return;
        }
        emit displayChanged();
        refreshKScreen(); // settle on compositor truth
    });
}

// --- Firewall (firewalld / ufw / nftables) --------------------------------
// Detection prefers a tool that is actually running: firewalld via
// `firewall-cmd --state` (unprivileged, exact), then the systemd
// units firewalld/ufw/nftables. With nothing running, the first
// installed CLI (firewall-cmd, ufw, nft) is the one the toggle
// would start. No CLI at all = known=false + exact status text;
// the ISO package list ships no firewall yet, so that is the
// expected state until one is installed.
// Stealth = do not answer ping probes, on BOTH families
// (security batch1105): the IPv4 sysctl alone left ICMPv6
// echo answered on every IPv6 address while the row settled
// clean ON, and Lockdown's stealth half shared the gap. On
// only when every present family ignores echo; a missing
// IPv6 node means IPv6 is disabled, so IPv4 alone decides
// and the state stays known. Persisted for both families in
// the one drop-in Settings owns; systemd-sysctl skips the
// IPv6 line on a v6-disabled boot.
static QString stealthV4Path() {
    return procRootDir()
        + QStringLiteral("/sys/net/ipv4/icmp_echo_ignore_all");
}
static QString stealthV6Path() {
    return procRootDir()
        + QStringLiteral("/sys/net/ipv6/icmp/echo_ignore_all");
}
static QString stealthConfPath() {
    return etcRootDir()
        + QStringLiteral("/sysctl.d/99-vision-stealth.conf");
}
static QString stealthPersist(bool on) {
    const QString v = on ? QStringLiteral("1")
                         : QStringLiteral("0");
    return QStringLiteral(
               "net.ipv4.icmp_echo_ignore_all = %1\n"
               "net.ipv6.icmp.echo_ignore_all = %1\n")
        .arg(v);
}
static void readStealthState(bool& known, bool& on) {
    QFile v4(stealthV4Path());
    known = v4.open(QIODevice::ReadOnly);
    on = known && QString::fromUtf8(v4.readAll()).trimmed()
                      == QStringLiteral("1");
    if (!known || !QFile::exists(stealthV6Path())) return;
    QFile v6(stealthV6Path());
    if (!v6.open(QIODevice::ReadOnly)) {
        known = false; on = false; return;
    }
    on = on && QString::fromUtf8(v6.readAll()).trimmed()
                   == QStringLiteral("1");
}
void SettingsBackend::refreshFirewall() {
    if (m_firewallBusy) return;
    m_firewallBusy = true; emit connectChanged();
    readFirewall([this] {
        m_firewallBusy = false; emit connectChanged();
    });
}
void SettingsBackend::readFirewall(std::function<void()> done) {
    // Caller owns m_firewallBusy.
    struct Tmp { QString activeTool; QStringList errors; };
    auto tmp = std::make_shared<Tmp>();
    auto finish = [this, tmp, done] {
        QString installed;
        if (!trustedExe(QStringLiteral("firewall-cmd")).isEmpty())
            installed = QStringLiteral("firewalld");
        else if (!trustedExe(QStringLiteral("ufw")).isEmpty())
            installed = QStringLiteral("ufw");
        else if (!trustedExe(QStringLiteral("nft")).isEmpty())
            installed = QStringLiteral("nftables");
        m_firewallTool = !tmp->activeTool.isEmpty() ? tmp->activeTool
                                                    : installed;
        m_firewallKnown = !m_firewallTool.isEmpty();
        m_firewallEnabled = !tmp->activeTool.isEmpty();
        // Stealth state is the live sysctls, whoever set them.
        readStealthState(m_stealthKnown, m_stealth);
        m_firewallStatus = !m_firewallKnown
            ? tr("No firewall tool found (ufw / firewalld / nftables)")
            : m_firewallEnabled
                ? tr("%1 is on").arg(m_firewallTool)
                : tr("%1 is off").arg(m_firewallTool);
        emit connectChanged();
        if (done) done();
    };
    // Block-all state, read after the tool is known: firewalld
    // default-zone target (needs the daemon answering), or the
    // ufw default incoming policy from /etc/default/ufw (ufw
    // status itself needs root). Anything else stays unknown.
    auto readBlockAll = [this, tmp, finish] {
        QString installed;
        if (!trustedExe(QStringLiteral("firewall-cmd")).isEmpty())
            installed = QStringLiteral("firewalld");
        else if (!trustedExe(QStringLiteral("ufw")).isEmpty())
            installed = QStringLiteral("ufw");
        else if (!trustedExe(QStringLiteral("nft")).isEmpty())
            installed = QStringLiteral("nftables");
        const QString tool = !tmp->activeTool.isEmpty()
            ? tmp->activeTool : installed;
        m_blockAllKnown = false;
        m_blockAll = false;
        m_firewallZone.clear();
        if (tool == QStringLiteral("ufw")) {
            // Batch1075: a DROP policy with ufw inactive
            // blocks nothing; only an active ufw enforces
            // it, so the toggle must not read ON from the
            // config file alone.
            QFile f(QStringLiteral("/etc/default/ufw"));
            if (f.open(QIODevice::ReadOnly)) {
                bool known = false;
                const bool policyBlocks =
                    GlassBlockAll::ufwPolicyBlocks(
                        QString::fromUtf8(f.readAll()), &known);
                m_blockAllKnown = known;
                m_blockAll = GlassBlockAll::ufwBlockAllEffective(
                    policyBlocks,
                    tmp->activeTool == QStringLiteral("ufw"));
            }
            finish(); return;
        }
        if (tool != QStringLiteral("firewalld")
                || tmp->activeTool != QStringLiteral("firewalld")) {
            finish(); return;
        }
        run(QStringLiteral("firewall-cmd"),
            {QStringLiteral("--get-default-zone")}, 8000,
            tr("Install firewalld for the firewall backend."),
            [this, finish](const CmdResult& r) {
            const QString zone = r.out.trimmed();
            if (!r.ok || zone.isEmpty()) { finish(); return; }
            m_firewallZone = zone;
            run(QStringLiteral("firewall-cmd"),
                {QStringLiteral("--zone=%1").arg(zone),
                 QStringLiteral("--get-target")}, 8000,
                tr("Install firewalld for the firewall backend."),
                [this, finish](const CmdResult& r2) {
                if (r2.ok) {
                    m_blockAllKnown = true;
                    m_blockAll = r2.out.trimmed().toUpper()
                        == QStringLiteral("DROP");
                }
                finish();
            });
        });
    };
    // systemd units, in preference order; is-active exits non-zero
    // for inactive, the word on stdout is the state either way.
    auto checkUnits = std::make_shared<std::function<void(int)>>();
    static const QStringList units = {QStringLiteral("firewalld"),
                                      QStringLiteral("ufw"),
                                      QStringLiteral("nftables")};
    *checkUnits = [this, tmp, readBlockAll, checkUnits](int i) {
        if (i >= units.size() || !tmp->activeTool.isEmpty()) {
            readBlockAll(); return;
        }
        run(QStringLiteral("systemctl"),
            {QStringLiteral("is-active"), units.at(i)}, 8000,
            tr("Install systemd (it is in the base system) to read "
               "service state."),
            [tmp, checkUnits, i](const CmdResult& r) {
            if (r.out.trimmed() == QStringLiteral("active"))
                tmp->activeTool = units.at(i);
            (*checkUnits)(i + 1);
        });
    };
    if (trustedExe(QStringLiteral("firewall-cmd")).isEmpty()) {
        (*checkUnits)(0);
        return;
    }
    run(QStringLiteral("firewall-cmd"), {QStringLiteral("--state")},
        8000, tr("Install firewalld for the firewall backend."),
        [this, tmp, checkUnits](const CmdResult& r) {
        // --state exits 0 printing "running", 252 "not running";
        // anything else (D-Bus down etc.) falls through to units.
        if (r.out.trimmed() == QStringLiteral("running")) {
            tmp->activeTool = QStringLiteral("firewalld");
            (*checkUnits)(units.size());
            return;
        }
        (*checkUnits)(0);
    });
}
void SettingsBackend::setFirewallEnabled(bool on) {
    if (m_firewallBusy) return;
    if (m_firewallTool.isEmpty()) {
        m_firewallError = tr("No firewall tool is installed, so there "
            "is nothing to turn %1. Install firewalld, ufw or "
            "nftables first.").arg(on ? tr("on") : tr("off"));
        emit connectChanged();
        return;
    }
    QStringList args;
    if (m_firewallTool == QStringLiteral("ufw"))
        args = {QStringLiteral("ufw"), QStringLiteral("--force"),
                on ? QStringLiteral("enable")
                   : QStringLiteral("disable")};
    else
        args = {QStringLiteral("systemctl"),
                on ? QStringLiteral("enable")
                   : QStringLiteral("disable"),
                QStringLiteral("--now"), m_firewallTool};
    m_firewallBusy = true; m_firewallError.clear();
    emit connectChanged();
    // pkexec asks for administrator approval; 120s leaves room to
    // type a password. A dismissed prompt (exit 126) surfaces its
    // exact stderr, then the re-read settles the toggle.
    run(QStringLiteral("pkexec"), args, 120000,
        tr("Install polkit (it is in the Vision package list) so "
           "Settings can ask for administrator approval."),
        [this, on](const CmdResult& r) {
        const QString writeError = r.ok ? QString() : r.error;
        readFirewall([this, on, writeError] {
            m_firewallBusy = false;
            if (!writeError.isEmpty())
                m_firewallError = writeError;
            else if (m_firewallEnabled != on)
                m_firewallError = tr("The firewall did not turn %1 "
                    "(%2).").arg(on ? tr("on") : tr("off"),
                                 m_firewallStatus);
            emit connectChanged();
        });
    });
}

void SettingsBackend::setStealthMode(bool on) {
    if (m_firewallBusy) return;
    m_firewallBusy = true; m_firewallError.clear();
    emit connectChanged();
    // Live sysctl now + sysctl.d drop-in so it survives reboot,
    // one pkexec prompt for both.
    const QString value = on ? QStringLiteral("1")
                             : QStringLiteral("0");
    run(QStringLiteral("pkexec"),
        {QStringLiteral("sh"), QStringLiteral("-c"),
         QStringLiteral(
             "printf %s \"$1\" > \"$2\" && "
             "{ [ ! -e \"$3\" ] || "
             "printf %s \"$1\" > \"$3\"; } && "
             "mkdir -p \"$(dirname \"$5\")\" && "
             "printf %s \"$4\" > \"$5\""),
         QStringLiteral("sh"), value, stealthV4Path(),
         stealthV6Path(), stealthPersist(on),
         stealthConfPath()},
        120000,
        tr("Install polkit (it is in the Vision package list) so "
           "Settings can ask for administrator approval."),
        [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readFirewall([this, on, setError] {
            m_firewallBusy = false;
            if (!setError.isEmpty()) m_firewallError = setError;
            else if (!m_stealthKnown || m_stealth != on)
                m_firewallError = tr("Stealth mode was turned "
                    "%1, but the IPv4/IPv6 echo-ignore "
                    "sysctls still report %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_stealthKnown
                             ? (m_stealth ? tr("on") : tr("off"))
                             : tr("unknown"));
            emit connectChanged();
        });
    });
}

void SettingsBackend::setBlockAllIncoming(bool on) {
    if (m_firewallBusy) return;
    if (m_firewallTool.isEmpty()) {
        m_firewallError = tr("No firewall tool is installed, so "
            "incoming connections cannot be blocked. Install "
            "firewalld or ufw first.");
        emit connectChanged();
        return;
    }
    if (m_firewallTool == QStringLiteral("nftables")) {
        m_firewallError = tr("nftables rules are hand-managed on "
            "this computer, so Settings will not rewrite them. "
            "Block-all needs firewalld or ufw.");
        emit connectChanged();
        return;
    }
    if (m_firewallTool == QStringLiteral("firewalld")
            && !m_firewallEnabled) {
        m_firewallError = tr("firewalld is off — turn Firewall on "
            "first, then block-all applies to its default zone.");
        emit connectChanged();
        return;
    }
    m_firewallBusy = true; m_firewallError.clear();
    emit connectChanged();
    auto settle = [this, on](const QString& writeError) {
        readFirewall([this, on, writeError] {
            m_firewallBusy = false;
            if (!writeError.isEmpty())
                m_firewallError = writeError;
            else if (!m_blockAllKnown || m_blockAll != on)
                m_firewallError = tr(
                    "Block all incoming was turned %1, but %2 "
                    "still reports it %3.")
                    .arg(on ? tr("on") : tr("off"), m_firewallTool,
                         m_blockAllKnown
                             ? (m_blockAll ? tr("on") : tr("off"))
                             : tr("unknown"));
            emit connectChanged();
        });
    };
    if (m_firewallTool == QStringLiteral("ufw")) {
        // Batch1075: turning block-all on must also enable
        // ufw and verify it is active (mirrors
        // PersonalInputBackend::setFirewallBlockAll), or
        // the deny policy sits in /etc/default/ufw while
        // nothing enforces it and the toggle still settles
        // ON. One pkexec; ufw travels as trusted argv.
        const QString ufwExe = trustedExe(QStringLiteral("ufw"));
        if (ufwExe.isEmpty()) {
            m_firewallBusy = false;
            m_firewallError = tr(
                "ufw was not found in a trusted system "
                "directory, so incoming connections cannot "
                "be blocked.");
            emit connectChanged();
            return;
        }
        run(QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             GlassBlockAll::ufwBlockAllScript(on),
             QStringLiteral("sh"), ufwExe},
            120000,
            tr("Install polkit (it is in the Vision package list) "
               "so Settings can ask for administrator approval."),
            [this, settle](const CmdResult& r) {
            if (!r.ok && r.out.contains(
                    QStringLiteral("vision-ufw-inactive")))
                settle(tr("Block-all was turned on, but ufw "
                          "did not stay active, so incoming "
                          "connections are not blocked."));
            else
                settle(r.ok ? QString() : r.error);
        });
        return;
    }
    // firewalld: runtime target now, permanent target so it
    // survives reload/reboot. firewall-cmd asks polkit itself
    // (administrator approval may be asked); each failure
    // surfaces its exact stderr and the re-read settles.
    const QString zone = m_firewallZone.isEmpty()
        ? QStringLiteral("public") : m_firewallZone;
    const QString target = on ? QStringLiteral("DROP")
                              : QStringLiteral("default");
    // One pkexec for runtime+permanent: one prompt per
    // explicit toggle, never two auth checks in a row.
    run(QStringLiteral("pkexec"),
        {QStringLiteral("sh"), QStringLiteral("-c"),
         QStringLiteral("firewall-cmd --zone=\"$1\" "
                        "--set-target=\"$2\" && "
                        "firewall-cmd --permanent --zone=\"$1\" "
                        "--set-target=\"$2\""),
         QStringLiteral("sh"), zone, target},
        120000, tr("Install firewalld for the firewall backend."),
        [settle](const CmdResult& r) {
        settle(r.ok ? QString() : r.error);
    });
}

// --- Proxies (kioslaverc + environment.d) ---------------------------------
// KDE apps read ~/.config/kioslaverc [Proxy Settings] live; other
// apps read http_proxy-style variables, which a running session
// cannot change for already-running processes — so manual values
// are also mirrored to ~/.config/environment.d/50-vision-proxy.conf
// and honestly labelled "next sign-in" for those apps. GNOME
// gsettings is not written: no GNOME stack ships in the ISO.
static QString kioProxyPath() {
    return configBaseDir() + QStringLiteral("/kioslaverc");
}
// NOTE: kioslaverc is read/written with iniGet/iniSet, never
// QSettings — QSettings IniFormat escapes the space in
// [Proxy Settings] / "Proxy Config Script" to %20 and quotes
// comma values, which KConfig does not read back.
static QString proxyEnvPath() {
    return QStandardPaths::writableLocation(
               QStandardPaths::ConfigLocation)
           + QStringLiteral("/environment.d/50-vision-proxy.conf");
}
// KIO stores "scheme://host port"; the pane shows host:port.
static QString kioToHostPort(const QString& v) {
    QString t = v.trimmed();
    const int scheme = t.indexOf(QStringLiteral("://"));
    if (scheme >= 0) t = t.mid(scheme + 3);
    const int space = t.lastIndexOf(QLatin1Char(' '));
    if (space > 0) t = t.left(space) + QLatin1Char(':') + t.mid(space + 1);
    return t;
}
static QString hostPortToKio(const QString& scheme, const QString& hp) {
    if (hp.isEmpty()) return QString();
    const int colon = hp.lastIndexOf(QLatin1Char(':'));
    return scheme + QStringLiteral("://") + hp.left(colon)
           + QLatin1Char(' ') + hp.mid(colon + 1);
}
static QString proxyModeLabel(int type) {
    switch (type) {
    case 1: return QStringLiteral("Manual");
    case 2: return QStringLiteral("Automatic (PAC)");
    case 3: return QStringLiteral("Auto-discovery (WPAD)");
    case 4: return QStringLiteral("Environment variables");
    default: return QStringLiteral("Off");
    }
}
QVariantMap SettingsBackend::proxySettings() const {
    const QString path = kioProxyPath();
    const QString sec = QStringLiteral("Proxy Settings");
    QVariantMap m;
    m[QStringLiteral("mode")] = proxyModeLabel(
        iniGet(path, sec, QStringLiteral("ProxyType"),
               QStringLiteral("0")).toInt());
    m[QStringLiteral("http")] = kioToHostPort(
        iniGet(path, sec, QStringLiteral("httpProxy"), QString()));
    m[QStringLiteral("https")] = kioToHostPort(
        iniGet(path, sec, QStringLiteral("httpsProxy"), QString()));
    m[QStringLiteral("socks")] = kioToHostPort(
        iniGet(path, sec, QStringLiteral("socksProxy"), QString()));
    m[QStringLiteral("pacUrl")] = iniGet(
        path, sec, QStringLiteral("Proxy Config Script"), QString());
    m[QStringLiteral("noProxy")] =
        iniGet(path, sec, QStringLiteral("NoProxyFor"), QString());
    return m;
}
void SettingsBackend::refreshProxy() { emit connectChanged(); }
// Rewrite/remove the environment.d mirror to match the kioslaverc
// state. Returns "" or the exact failure.
static QString syncProxyEnv(const QVariantMap& p) {
    const QString path = proxyEnvPath();
    const bool manual = p.value(QStringLiteral("mode")).toString()
                        == QStringLiteral("Manual");
    if (!manual) {
        if (QFile::exists(path) && !QFile::remove(path))
            return QObject::tr("Could not remove %1, so apps at next "
                               "sign-in may still use the old proxy.")
                       .arg(path);
        return QString();
    }
    auto envUrl = [](const QString& scheme, const QString& hp) {
        return hp.isEmpty() ? QString()
                            : scheme + QStringLiteral("://") + hp;
    };
    const QString http = envUrl(QStringLiteral("http"),
        p.value(QStringLiteral("http")).toString());
    const QString https = envUrl(QStringLiteral("http"),
        p.value(QStringLiteral("https")).toString());
    const QString socks = envUrl(QStringLiteral("socks5"),
        p.value(QStringLiteral("socks")).toString());
    const QString noProxy =
        p.value(QStringLiteral("noProxy")).toString();
    QStringList lines = {QStringLiteral(
        "# Written by Vision Settings (Network > Proxies).")};
    auto add = [&lines](const QString& key, const QString& value) {
        if (!value.isEmpty())
            lines << key + QLatin1Char('=') + value;
    };
    add(QStringLiteral("http_proxy"), http);
    add(QStringLiteral("HTTP_PROXY"), http);
    add(QStringLiteral("https_proxy"), https);
    add(QStringLiteral("HTTPS_PROXY"), https);
    add(QStringLiteral("all_proxy"), socks);
    add(QStringLiteral("ALL_PROXY"), socks);
    add(QStringLiteral("no_proxy"), noProxy);
    add(QStringLiteral("NO_PROXY"), noProxy);
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return QObject::tr("Could not create %1.")
                   .arg(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)
        || f.write((lines.join(QLatin1Char('\n'))
                    + QLatin1Char('\n')).toUtf8()) < 0
        || !f.commit())
        return QObject::tr("Could not write %1 (%2).")
                   .arg(path, f.errorString());
    return QString();
}
void SettingsBackend::setProxyMode(const QString& label) {
    static const QMap<QString, int> types = {
        {QStringLiteral("Off"), 0}, {QStringLiteral("Manual"), 1},
        {QStringLiteral("Automatic (PAC)"), 2},
        {QStringLiteral("Auto-discovery (WPAD)"), 3},
        {QStringLiteral("Environment variables"), 4}};
    if (!types.contains(label)) {
        m_proxyError = tr("Unknown proxy mode \"%1\".").arg(label);
        emit connectChanged();
        return;
    }
    QString writeError;
    if (!iniSet(kioProxyPath(), QStringLiteral("Proxy Settings"),
                QStringLiteral("ProxyType"),
                QString::number(types.value(label)), writeError)) {
        m_proxyError = writeError;
        emit connectChanged();
        return;
    }
    const QVariantMap now = proxySettings();
    m_proxyError = now.value(QStringLiteral("mode")).toString() == label
        ? syncProxyEnv(now)
        : tr("Proxy mode did not change (still %1).")
              .arg(now.value(QStringLiteral("mode")).toString());
    emit connectChanged();
}
void SettingsBackend::applyProxy(const QString& http, const QString& https,
                                 const QString& socks,
                                 const QString& pacUrl,
                                 const QString& noProxy) {
    static const QRegularExpression hostPort(QStringLiteral(
        "^[A-Za-z0-9._-]+:([0-9]{1,5})$"));
    auto badServer = [](const QString& name, const QString& v) {
        if (v.isEmpty()) return QString();
        const auto match = hostPort.match(v);
        const int port = match.hasMatch() ? match.captured(1).toInt() : 0;
        return match.hasMatch() && port >= 1 && port <= 65535
            ? QString()
            : QObject::tr("%1 must be host:port, for example "
                          "proxy.example.com:8080 (got \"%2\").")
                  .arg(name, v);
    };
    QString error = badServer(tr("HTTP proxy"), http.trimmed());
    if (error.isEmpty()) error = badServer(tr("HTTPS proxy"), https.trimmed());
    if (error.isEmpty()) error = badServer(tr("SOCKS proxy"), socks.trimmed());
    const QString pac = pacUrl.trimmed();
    if (error.isEmpty() && !pac.isEmpty()
        && (!(pac.startsWith(QStringLiteral("http://"))
              || pac.startsWith(QStringLiteral("https://")))
            || pac.contains(QLatin1Char(' '))
            || pac.contains(QLatin1Char('"'))))
        error = tr("Configuration URL must be an http(s) address "
                   "with no spaces (got \"%1\").").arg(pac);
    const QString bypass = noProxy.trimmed();
    if (error.isEmpty()
        && (bypass.contains(QLatin1Char(' '))
            || bypass.contains(QLatin1Char('"'))
            || bypass.contains(QLatin1Char('\n'))))
        error = tr("Bypass list must be comma-separated hosts with "
                   "no spaces (got \"%1\").").arg(bypass);
    if (!error.isEmpty()) {
        m_proxyError = error; emit connectChanged(); return;
    }
    const QString sec = QStringLiteral("Proxy Settings");
    const bool manual = !http.trimmed().isEmpty()
                        || !https.trimmed().isEmpty()
                        || !socks.trimmed().isEmpty();
    // Sequential iniSet writes; first failure stops and surfaces,
    // and the re-read below shows whatever actually landed.
    const QVector<QPair<QString, QString>> writes = {
        {QStringLiteral("httpProxy"),
         hostPortToKio(QStringLiteral("http"), http.trimmed())},
        {QStringLiteral("httpsProxy"),
         hostPortToKio(QStringLiteral("http"), https.trimmed())},
        {QStringLiteral("socksProxy"),
         hostPortToKio(QStringLiteral("socks"), socks.trimmed())},
        {QStringLiteral("Proxy Config Script"), pac},
        {QStringLiteral("NoProxyFor"), bypass}};
    QString writeError;
    for (const auto& w : writes)
        if (!iniSet(kioProxyPath(), sec, w.first, w.second,
                    writeError))
            break;
    if (writeError.isEmpty() && (manual || !pac.isEmpty()))
        iniSet(kioProxyPath(), sec, QStringLiteral("ProxyType"),
               manual ? QStringLiteral("1") : QStringLiteral("2"),
               writeError);
    if (!writeError.isEmpty()) {
        m_proxyError = writeError;
        emit connectChanged();
        return;
    }
    const QVariantMap now = proxySettings();
    if (now.value(QStringLiteral("http")).toString() != http.trimmed()
        || now.value(QStringLiteral("https")).toString() != https.trimmed()
        || now.value(QStringLiteral("socks")).toString() != socks.trimmed()
        || now.value(QStringLiteral("pacUrl")).toString() != pac
        || now.value(QStringLiteral("noProxy")).toString() != bypass)
        m_proxyError = tr("Proxy settings did not save as entered; "
                          "the values shown are what is on disk.");
    else
        m_proxyError = syncProxyEnv(now);
    emit connectChanged();
}

// --- Help -----------------------------------------------------------------
void SettingsBackend::openDeviceTool(const QString& tool) {
    static const QStringList allowed = {
        QStringLiteral("qpwgraph"), QStringLiteral("pavucontrol"),
        QStringLiteral("nm-connection-editor"), QStringLiteral("system-config-printer"),
        QStringLiteral("bluedevil-wizard")
    };
    if (!allowed.contains(tool)) return;
    m_helpError = startTrustedDetached(trustedExe(tool), {})
        ? QString() : tr("Could not open %1. Check that it is installed.").arg(tool);
    emit connectChanged();
}

void SettingsBackend::openHelp() {
    const QString exe = trustedExe(
        QStringLiteral("glass-help"));
    if (exe.isEmpty()) {
        m_helpError = tr("Vision Help (glass-help) is not installed, "
                         "so help cannot open yet.");
        emit connectChanged();
        return;
    }
    if (!startTrustedDetached(exe, {})) {
        m_helpError = tr("Vision Help could not be started (%1).")
                          .arg(exe);
        emit connectChanged();
        return;
    }
    m_helpError.clear();
    emit connectChanged();
}

// --- Connect/System extras -------------------------------------------------
// Known-Wi-Fi password copy, Samba share list, hotspot idle-off,
// VPN kill switch, disk runtime sleep, energy schedule, per-app
// firewall ports, background updates, admin polkit rules, USB
// accessory default and local accounts. Same honesty rules as the
// rest of the backend: writes settle on a re-read, failures surface
// the tool's exact stderr, unknowns are never shown as off.
static QString etcRootDir() {
    return gatedTestRoot("GLASS_SETTINGS_ETC_ROOT",
                         QStringLiteral("/etc"));
}
static QString procRootDir() {
    return gatedTestRoot("GLASS_SETTINGS_PROC_ROOT",
                         QStringLiteral("/proc"));
}
static const QString kPkexecHint = QStringLiteral(
    "Install polkit (it is in the Vision package list) so Settings "
    "can ask for administrator approval.");
static const QString kSystemdHint2 = QStringLiteral(
    "Install systemd (it is in the base system).");
void SettingsBackend::readUnitEnabled(
        const QString& unit, bool user,
        std::function<void(bool, bool)> done) {
    QStringList args;
    if (user) args << QStringLiteral("--user");
    args << QStringLiteral("is-enabled") << unit;
    run(QStringLiteral("systemctl"), args, 8000, kSystemdHint2,
        [done](const CmdResult& r) {
        const QString state = r.out.trimmed();
        if (state == QStringLiteral("enabled")
            || state == QStringLiteral("enabled-runtime"))
            done(true, true);
        else if (state == QStringLiteral("disabled")
                 || state == QStringLiteral("static")
                 || state == QStringLiteral("masked")
                 || r.error.contains(QStringLiteral("No such file"))
                 || r.error.contains(
                        QStringLiteral("does not exist")))
            done(true, false);
        else
            done(false, false);
    });
}
void SettingsBackend::verifyUserUnitSwitch(
        const QString& unit, bool on, const QString& label,
        std::function<void(const QString&)> done) {
    verifyUnitSwitch(unit, on, label, true, done);
}
void SettingsBackend::verifySystemUnitSwitch(
        const QString& unit, bool on, const QString& label,
        std::function<void(const QString&)> done) {
    verifyUnitSwitch(unit, on, label, false, done);
}
void SettingsBackend::verifyUnitSwitch(
        const QString& unit, bool on, const QString& label,
        bool user, std::function<void(const QString&)> done) {
    // is-active exits non-zero for inactive: the word on stdout
    // is the state either way. On is clean only when actually
    // active; off only when inactive or failed --
    // activating/deactivating is neither (batch74 pattern;
    // batch76 extends it to system timers after pkexec).
    QStringList args;
    if (user) args << QStringLiteral("--user");
    args << QStringLiteral("is-active") << unit;
    run(QStringLiteral("systemctl"), args, 8000, kSystemdHint2,
        [this, unit, on, label, user, done](
            const CmdResult& r) {
        const QString word = r.out.trimmed();
        const bool known =
            word == QStringLiteral("active")
            || word == QStringLiteral("inactive")
            || word == QStringLiteral("failed")
            || word == QStringLiteral("activating")
            || word == QStringLiteral("deactivating");
        const QString name = label.isEmpty() ? unit : label;
        if (!known)
            done(tr("%1 was turned %2, but whether it is "
                    "running could not be confirmed.")
                     .arg(name, on ? tr("on") : tr("off")));
        else if (on && word != QStringLiteral("active"))
            done(user
                ? tr("%1 was turned on, but it did not stay "
                     "running, so it may not take effect until "
                     "you sign in again.").arg(name)
                : tr("%1 was turned on, but it did not stay "
                     "running, so it may not take effect until "
                     "you restart.").arg(name));
        else if (!on && word != QStringLiteral("inactive")
                 && word != QStringLiteral("failed"))
            done(user
                ? tr("%1 was turned off, but it is still "
                     "running and may keep working until you "
                     "sign out.").arg(name)
                : tr("%1 was turned off, but it is still "
                     "running and may keep working until you "
                     "restart.").arg(name));
        else
            done(QString());
    });
}
void SettingsBackend::verifySystemUnitRunning(
        const QString& unit, const QString& subject,
        std::function<void(const QString&)> done) {
    run(QStringLiteral("systemctl"),
        {QStringLiteral("is-active"), unit},
        8000, kSystemdHint2,
        [unit, subject, done](const CmdResult& r) {
        const QString word = r.out.trimmed();
        const bool known =
            word == QStringLiteral("active")
            || word == QStringLiteral("inactive")
            || word == QStringLiteral("failed")
            || word == QStringLiteral("activating")
            || word == QStringLiteral("deactivating");
        if (!known)
            done(tr("%1 was saved, but whether %2 is running "
                    "could not be confirmed, so it may not "
                    "take effect until you restart.")
                     .arg(subject, unit));
        else if (word != QStringLiteral("active"))
            done(tr("%1 was saved, but %2 did not stay "
                    "running, so it may not take effect "
                    "until you restart.")
                     .arg(subject, unit));
        else
            done(QString());
    });
}
void SettingsBackend::setUserUnitTimer(
        const QString& timerUnit, const QString& service,
        const QString& timer, bool on,
        std::function<void(const QString&)> done,
        const QString& label) {
    const QString unitDir =
        configBaseDir() + QStringLiteral("/systemd/user");
    QDir().mkpath(unitDir);
    QString base = timerUnit;
    base.chop(QStringLiteral(".timer").size());
    QString error;
    if (!writeTextFile(unitDir + QLatin1Char('/') + base
                           + QStringLiteral(".service"),
                       service, error)
        || !writeTextFile(unitDir + QLatin1Char('/') + timerUnit,
                          timer, error)) {
        done(error);
        return;
    }
    run(QStringLiteral("systemctl"),
        {QStringLiteral("--user"), QStringLiteral("daemon-reload")},
        15000, kSystemdHint2, [this, timerUnit, on, done, label](
                                  const CmdResult& r) {
        if (!r.ok) { done(r.error); return; }
        run(QStringLiteral("systemctl"),
            {QStringLiteral("--user"),
             on ? QStringLiteral("enable") : QStringLiteral("disable"),
             QStringLiteral("--now"), timerUnit},
            20000, kSystemdHint2,
            [this, timerUnit, on, done, label](
                const CmdResult& r2) {
                if (!r2.ok) { done(r2.error); return; }
                verifyUserUnitSwitch(timerUnit, on, label, done);
            });
    });
}

void SettingsBackend::copyKnownWifiPassword(const QString& uuid,
                                            const QString& name) {
    if (m_knownWifiBusy) return;
    if (!validUuid(uuid)) {
        m_knownWifiError = tr("Not a saved-network id: %1").arg(uuid);
        emit knownWifiChanged();
        return;
    }
    m_knownWifiBusy = true;
    m_knownWifiError.clear();
    m_knownWifiPwStatus.clear();
    emit knownWifiChanged();
    // -s asks NetworkManager for the secret; it may prompt through
    // the polkit/agent path, and a refusal surfaces verbatim. The
    // secret goes only to the clipboard, never to a property.
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-s"), QStringLiteral("-g"),
         QStringLiteral("802-11-wireless-security.psk,"
                        "802-11-wireless-security.wep-key0"),
         QStringLiteral("connection"), QStringLiteral("show"),
         QStringLiteral("uuid"), uuid},
        30000, kNmHint, [this, name](const CmdResult& r) {
        m_knownWifiBusy = false;
        if (!r.ok) {
            m_knownWifiError = r.error;
            emit knownWifiChanged();
            return;
        }
        QString secret;
        for (const QString& line : r.out.split(QLatin1Char('\n'))) {
            QString v = line;
            if (v.endsWith(QLatin1Char('\r'))) v.chop(1);
            if (!v.isEmpty()) { secret = v; break; }
        }
        if (secret.isEmpty()) {
            m_knownWifiError = tr(
                "No saved password for %1 — it is an open network "
                "or uses enterprise sign-in, so there is nothing "
                "to copy.").arg(name);
            emit knownWifiChanged();
            return;
        }
        QClipboard* clip = QGuiApplication::clipboard();
        if (!clip) {
            m_knownWifiError = tr(
                "No clipboard is available in this session, so "
                "the password was not copied.");
            emit knownWifiChanged();
            return;
        }
        // Security batch716: plain setText left the PSK
        // unmarked, so the shell clipboard history (default
        // on) archived it verbatim into persistent Search
        // history -- batch616 taught the shell to honour
        // concealed markers, this producer never attached
        // them. Same marker set password managers use; the
        // plain text stays for the paste target.
        auto* mime = new QMimeData;
        mime->setText(secret);
        mime->setData(QStringLiteral(
                          "application/x-kde-passwordManagerHint"),
                      QByteArrayLiteral("secret"));
        mime->setData(QStringLiteral(
                          "org.nspasteboard.ConcealedType"),
                      QByteArray());
        mime->setData(QStringLiteral(
                          "application/x-vision-concealed"),
                      QByteArrayLiteral("1"));
        clip->setMimeData(mime);
        const bool confirmed = clip->text() == secret;
        secret.fill(QLatin1Char('\0'));
        secret.clear();
        if (confirmed)
            m_knownWifiPwStatus = tr(
                "Password for %1 copied to the clipboard.").arg(name);
        else
            m_knownWifiError = tr(
                "The clipboard did not hold the password for %1 "
                "after copying — nothing was copied.").arg(name);
        emit knownWifiChanged();
    });
}

void SettingsBackend::refreshSharingExtras() {
    readSharingExtras({});
}
void SettingsBackend::readSharingExtras(std::function<void()> done) {
    // Batch621: surface the existing wayvnc password (if Screen
    // Sharing ran before) so the Sharing row can show it
    // without a toggle first. Regular file only, bounded read.
    {
        const QString confPath = configBaseDir()
            + QStringLiteral("/glass-screen-sharing/wayvnc.conf");
        const QFileInfo confInfo(confPath);
        if (confInfo.isFile() && !confInfo.isSymLink()
                && confInfo.size() <= 4096) {
            QFile f(confPath);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QStringList lines = QString::fromUtf8(
                    f.readAll()).split(QLatin1Char('\n'));
                for (const QString& line : lines)
                    if (line.startsWith(
                            QStringLiteral("password=")))
                        m_screenSharingPassword =
                            line.mid(9).trimmed();
            }
        }
    }
    auto finish = [this, done] {
        emit networkChanged();
        if (done) done();
    };
    readEnergyByApp();
    readTrackerBlock();
    readFirmwarePower();
    auto readRemote = [this, finish] {
        // Security batch1115: cockpit.service is part of
        // the state, not just cockpit.socket -- a
        // socket-activated (or directly started) service
        // keeps the inherited listen socket and keeps
        // serving the web console after the socket unit
        // stops, so socket-only read OFF while remote
        // administration was still reachable. On = either
        // unit active; known = both reads conclusive, or
        // an active unit (on regardless of the other).
        readUnitState(QStringLiteral("cockpit.socket"), false,
            [this, finish](bool sockKnown, bool sockActive) {
            readUnitState(QStringLiteral("cockpit.service"),
                false,
                [this, finish, sockKnown, sockActive](
                    bool svcKnown, bool svcActive) {
                m_remoteMgmt = sockActive || svcActive;
                m_remoteMgmtKnown = m_remoteMgmt
                    || (sockKnown && svcKnown);
                finish();
            });
        });
    };
    // batch1090: BOTH servers are always read. The fallback
    // used to be consulted only when the gnome unit was
    // absent, so a wayvnc fallback left running/enabled
    // after gnome-remote-desktop appeared read OFF while
    // the screen stayed exposed. ON = either server runs
    // now or returns at sign-in (screensharing.h); neither
    // present = known stays false, never a guessed state.
    auto readScreen = [this, readRemote] {
        readUnitState(QStringLiteral("gnome-remote-desktop"),
                      true,
            [this, readRemote](bool gKnown, bool gActive) {
            readUnitEnabled(
                QStringLiteral("gnome-remote-desktop"), true,
                [this, readRemote, gKnown, gActive](
                    bool, bool gEnabled) {
                readUnitState(
                    QStringLiteral("glass-screen-sharing"), true,
                    [this, readRemote, gKnown, gActive, gEnabled](
                        bool fKnown, bool fActive) {
                    readUnitEnabled(
                        QStringLiteral("glass-screen-sharing"),
                        true,
                        [this, readRemote, gKnown, gActive,
                         gEnabled, fKnown, fActive](
                            bool, bool fEnabled) {
                        const auto state =
                            GlassScreenSharing::combine(
                                {gKnown || gEnabled, gActive,
                                 gEnabled},
                                {fKnown || fEnabled, fActive,
                                 fEnabled});
                        m_screenSharingKnown = state.known;
                        m_screenSharing = state.on;
                        m_screenSharingGnomeOn = state.gnomeOn;
                        m_screenSharingFallbackOn =
                            state.fallbackOn;
                        readRemote();
                    });
                });
            });
        });
    };
    auto readBtAutoSwitch = [this, readScreen] {
        run(QStringLiteral("pactl"),
            {QStringLiteral("list"), QStringLiteral("short"),
             QStringLiteral("modules")},
            8000,
            QStringLiteral("Install PipeWire/PulseAudio (pactl) "
                           "for audio device switching."),
            [this, readScreen](const CmdResult& r) {
                m_btAutoSwitchKnown = r.ok;
                m_btAutoSwitch = r.ok && r.out.contains(
                    QStringLiteral("module-switch-on-connect"));
                readScreen();
            });
    };
    auto readBtShare = [this, readBtAutoSwitch] {
        run(QStringLiteral("nmcli"),
            {QStringLiteral("-t"), QStringLiteral("-f"),
             QStringLiteral("NAME,TYPE"),
             QStringLiteral("connection"),
             QStringLiteral("show"), QStringLiteral("--active")},
            10000, kNmHint,
            [this, readBtAutoSwitch](const CmdResult& r) {
                m_btShareKnown = r.ok;
                m_btShare = false;
                if (r.ok)
                    for (const QString& line : r.out.split(
                             QLatin1Char('\n'),
                             Qt::SkipEmptyParts)) {
                        const QStringList f = splitTerse(line);
                        if (f.size() >= 1 && f.at(0) == QStringLiteral(
                                "Vision Bluetooth Sharing"))
                            m_btShare = true;
                    }
                readBtAutoSwitch();
            });
    };
    auto readVideoBattery = [this, readBtShare] {
        readUnitEnabled(QStringLiteral("glass-video-battery.timer"),
                        true,
            [this, readBtShare](bool known, bool on) {
                m_videoBatteryKnown = known;
                m_videoBattery = on;
                readBtShare();
            });
    };
    auto readVpnMetered = [this, readVideoBattery] {
        readUnitEnabled(QStringLiteral("glass-vpn-metered.timer"),
                        true,
            [this, readVideoBattery](bool known, bool on) {
                m_vpnMeteredKnown = known;
                // Timer on = VPNs are kept off metered links,
                // so "allow over metered" reads off.
                m_vpnMetered = known && !on;
                readVideoBattery();
            });
    };
    auto readAskHotspots = [this, readVpnMetered] {
        readUnitEnabled(
            QStringLiteral("glass-ask-hotspots.timer"), true,
            [this, readVpnMetered](bool known, bool on) {
                if (!known)
                    m_askHotspots.clear();
                else if (!on)
                    m_askHotspots = QStringLiteral("Never");
                else {
                    QFile f(configBaseDir()
                            + QStringLiteral(
                                "/systemd/user/"
                                "glass-ask-hotspots.service"));
                    QString text;
                    if (f.open(QIODevice::ReadOnly))
                        text = QString::fromUtf8(f.readAll());
                    m_askHotspots =
                        text.contains(QStringLiteral(
                            "# vision-ask-hotspots: Automatic"))
                            ? QStringLiteral("Automatic")
                        : text.contains(QStringLiteral(
                              "# vision-ask-hotspots: Ask"))
                            ? QStringLiteral("Ask")
                            : QString();
                }
                readVpnMetered();
            });
    };
    auto readAskJoin = [this, readAskHotspots] {
        readUnitEnabled(QStringLiteral("glass-ask-join.timer"),
                        true,
            [this, readAskHotspots](bool known, bool on) {
                if (!known)
                    m_askToJoin.clear();
                else if (!on)
                    m_askToJoin = QStringLiteral("Off");
                else {
                    // Mode lives in the unit file marker the
                    // setter wrote; no marker = unknown, not a
                    // guessed Notify.
                    QFile f(configBaseDir()
                            + QStringLiteral(
                                "/systemd/user/"
                                "glass-ask-join.service"));
                    QString text;
                    if (f.open(QIODevice::ReadOnly))
                        text = QString::fromUtf8(f.readAll());
                    m_askToJoin =
                        text.contains(QStringLiteral(
                            "# vision-ask-join: Ask"))
                            ? QStringLiteral("Ask")
                        : text.contains(QStringLiteral(
                              "# vision-ask-join: Notify"))
                            ? QStringLiteral("Notify")
                            : QString();
                }
                readAskHotspots();
            });
    };
    auto readVpnDisc = [this, readAskJoin] {
        readUnitEnabled(
            QStringLiteral("glass-vpn-disconnect-on-lock.service"),
            true,
            [this, readAskJoin](bool known, bool on) {
                m_vpnDiscSwitchKnown = known;
                m_vpnDiscSwitch = on;
                readAskJoin();
            });
    };
    auto readKill = [this, readVpnDisc] {
        // Security batch1125: enablement is not enforcement.
        // The unit is Type=oneshot RemainAfterExit=yes, so it
        // is active exactly while its nftables table is loaded;
        // enabled-but-inactive (stopped, or ExecStart nft -f
        // failed at boot) enforces nothing yet read ON, and
        // disabled-but-active still drops non-tunnel traffic
        // yet read OFF. The row reads live activity; known
        // when either probe knows the unit (absent unit =
        // known OFF from is-enabled alone).
        readUnitEnabled(
            QStringLiteral("glass-vpn-killswitch.service"), false,
            [this, readVpnDisc](bool known, bool) {
                readUnitState(
                    QStringLiteral("glass-vpn-killswitch.service"),
                    false,
                    [this, readVpnDisc, known](bool known2,
                                               bool active) {
                        m_vpnKillSwitchKnown = known || known2;
                        m_vpnKillSwitch = active;
                        readVpnDisc();
                    });
            });
    };
    auto readHotspotTimer = [this, readKill] {
        readUnitEnabled(
            QStringLiteral("glass-hotspot-idle.timer"), true,
            [this, readKill](bool known, bool on) {
                m_hotspotPowerSavingKnown = known;
                m_hotspotPowerSaving = on;
                readKill();
            });
    };
    // Samba shares: testparm dumps smb.conf sections; usershares
    // (net usershare) live outside smb.conf, so merge both lists.
    run(QStringLiteral("testparm"),
        {QStringLiteral("-s"), QStringLiteral("--suppress-prompt")},
        10000, QStringLiteral("Install Samba (samba) for file sharing."),
        [this, readHotspotTimer](const CmdResult& r) {
        QStringList shares;
        if (r.ok) {
            static const QRegularExpression secRe(
                QStringLiteral("^\\[([^\\]]+)\\]\\s*$"));
            for (const QString& line : r.out.split(QLatin1Char('\n'))) {
                const auto m = secRe.match(line.trimmed());
                if (!m.hasMatch()) continue;
                const QString name = m.captured(1).trimmed();
                if (name == QStringLiteral("global")
                    || name == QStringLiteral("homes")
                    || name == QStringLiteral("printers")
                    || name == QStringLiteral("print$"))
                    continue;
                if (!shares.contains(name)) shares.append(name);
            }
        }
        const bool testparmMissing =
            r.error.contains(QStringLiteral("is not installed"));
        run(QStringLiteral("net"),
            {QStringLiteral("usershare"), QStringLiteral("list")},
            10000,
            QStringLiteral("Install Samba (samba) for file sharing."),
            [this, readHotspotTimer, shares, testparmMissing](
                const CmdResult& r2) mutable {
            if (r2.ok)
                for (const QString& line :
                     r2.out.split(QLatin1Char('\n'),
                                  Qt::SkipEmptyParts)) {
                    const QString name = line.trimmed();
                    if (!name.isEmpty() && !shares.contains(name))
                        shares.append(name);
                }
            shares.sort(Qt::CaseInsensitive);
            m_sharedFolders = !shares.isEmpty()
                ? shares.join(QStringLiteral(", "))
                : testparmMissing && !r2.ok
                    ? tr("Samba not installed")
                    : tr("No folders shared");
            readHotspotTimer();
        });
    });
}

void SettingsBackend::setHotspotPowerSaving(bool on) {
    if (m_networkBusy) return;
    // Every 5 minutes: if the Hotspot profile is active and its
    // neighbour table has no device with a link-layer address,
    // bring the hotspot down. FAILED/INCOMPLETE neighbours carry
    // no lladdr, so they never count as a connected device.
    // $$ is systemd's escape for a literal $ in unit files; a
    // bare $dev would be substituted by systemd before sh runs.
    // No double quotes inside: the whole script is one quoted
    // ExecStart argument.
    // Batch87: awk/grep embedded as trusted absolute paths
    // like nmcli/ip already were -- bare names resolved under
    // the systemd user PATH (/usr/local/bin first), so a
    // shadow owned the idle check. A trailing true masked the
    // nmcli-down failure, and an ip failure counted as 0
    // clients and brought the hotspot down. Capture first:
    // any tool failure exits nonzero, only a real 0-client
    // neighbour table downs the hotspot, and that failure is
    // the unit exit. grep -c exits 1 on 0 matches -- that is
    // the count, not an error; non-numeric is. set -f + empty
    // IFS keep the unquoted captures (no double quotes may
    // appear inside the quoted ExecStart) unsplit/unexpanded.
    // case, not a -n test on dev: unquoted-empty made that a
    // one-arg test (always true), so no-hotspot fell through
    // to ip/down and the trailing true hid it every 5 min.
    const QString script =
        QStringLiteral(
            "set -f; IFS=; "
            "active=$$(%1 -t -f NAME,DEVICE connection show "
            "--active) || exit 1; "
            "dev=$$(printf %s $$active "
            "| %3 -F: -v h=Hotspot '$$1==h{print $$2; exit}') "
            "|| exit 1; "
            "case $$dev in '') exit 0;; esac; "
            "neigh=$$(%2 neigh show dev $$dev) || exit 1; "
            "clients=$$(printf %s $$neigh | %4 -c lladdr); "
            "case $$clients in ''|*[!0-9]*) exit 1;; esac; "
            "[ $$clients -gt 0 ] || %1 connection down Hotspot")
            .arg(shellQuote(exeOr(QStringLiteral("nmcli"))),
                 shellQuote(exeOr(QStringLiteral("ip"))),
                 shellQuote(exeOr(QStringLiteral("awk"))),
                 shellQuote(exeOr(QStringLiteral("grep"))));
    const QString service =
        QStringLiteral("[Unit]\nDescription=Vision: turn the "
                       "hotspot off when no device is connected\n\n"
                       "[Service]\nType=oneshot\n"
                       "ExecStart=/bin/sh -c \"%1\"\n")
            .arg(script);
    const QString timer =
        QStringLiteral("[Unit]\nDescription=Vision: hotspot "
                       "idle check\n\n[Timer]\nOnBootSec=5min\n"
                       "OnUnitActiveSec=5min\n\n[Install]\n"
                       "WantedBy=timers.target\n");
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    setUserUnitTimer(QStringLiteral("glass-hotspot-idle.timer"),
                     service, timer, on,
                     [this, on](const QString& setError) {
        readSharingExtras([this, on, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (!m_hotspotPowerSavingKnown
                     || m_hotspotPowerSaving != on)
                m_networkError = tr(
                    "Hotspot power saving was turned %1, but its "
                    "timer still reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_hotspotPowerSavingKnown
                             ? (m_hotspotPowerSaving
                                    ? tr("enabled") : tr("disabled"))
                             : tr("unknown"));
            emit networkChanged();
        });
    });
}

void SettingsBackend::setUserService(
        const QString& unit, const QString& content, bool on,
        std::function<void(const QString&)> done,
        const QString& label) {
    const QString unitDir =
        configBaseDir() + QStringLiteral("/systemd/user");
    QDir().mkpath(unitDir);
    QString error;
    if (!writeTextFile(unitDir + QLatin1Char('/') + unit,
                       content, error)) {
        done(error);
        return;
    }
    run(QStringLiteral("systemctl"),
        {QStringLiteral("--user"), QStringLiteral("daemon-reload")},
        15000, kSystemdHint2, [this, unit, on, done, label](
                                  const CmdResult& r) {
        if (!r.ok) { done(r.error); return; }
        run(QStringLiteral("systemctl"),
            {QStringLiteral("--user"),
             on ? QStringLiteral("enable")
                : QStringLiteral("disable"),
             QStringLiteral("--now"), unit},
            20000, kSystemdHint2,
            [this, unit, on, done, label](
                const CmdResult& r2) {
                if (!r2.ok) { done(r2.error); return; }
                verifyUserUnitSwitch(unit, on, label, done);
            });
    });
}

// Helper scripts for the timer/service rows below live in the
// user's data dir; the unit ExecStart points at the file.
// Batch112: that path comes from XDG_DATA_HOME/home and may
// contain spaces, %, $, quotes or backslashes. Quoting alone
// is not enough: systemd still expands %specifiers and
// $variables inside quotes, and a raw quote/backslash breaks
// the quoted string, so the service can never run (or runs a
// different path) while the pane claims the row is on. Same
// helper as personalinputbackend (batch109): quote it and
// escape \\ \" %% $$ for systemd.
static QString systemdQuotedPath(QString path) {
    path.replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
        .replace(QLatin1Char('"'), QStringLiteral("\\\""))
        .replace(QLatin1Char('%'), QStringLiteral("%%"))
        .replace(QLatin1Char('$'), QStringLiteral("$$"));
    return QLatin1Char('"') + path + QLatin1Char('"');
}
static QString visionScriptPath(const QString& name) {
    const QString data = qEnvironmentVariable("XDG_DATA_HOME");
    const QString base = data.isEmpty()
        ? QDir::homePath() + QStringLiteral("/.local/share")
        : data;
    const QString dir = base + QStringLiteral("/vision-os");
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}

void SettingsBackend::setAskToJoinNetworks(const QString& mode) {
    if (mode != QStringLiteral("Notify")
            && mode != QStringLiteral("Ask")
            && mode != QStringLiteral("Off")) {
        networkFail(tr("Not an ask-to-join mode: %1").arg(mode));
        return;
    }
    if (m_networkBusy) return;
    // Every 5 minutes, only while Wi-Fi is on and not joined:
    // unknown = in the scan with no saved 802-11-wireless
    // profile. Failures surface (batch94): nmcli/notify
    // errors exit nonzero and the throttle state is recorded
    // only after the user was actually notified/asked, so a
    // failed notification retries instead of reading as shown
    // for an hour. One notification per changed unknown set (or
    // hourly); Ask offers Join for the strongest open unknown
    // network, Wi-Fi settings for a secured one (joining that
    // needs a password this script must not invent).
    const QString scriptPath =
        visionScriptPath(QStringLiteral("glass-ask-join.sh"));
    const QString script = QStringLiteral(
        "#!/bin/sh\n"
        "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
        "/usr/bin:/sbin:/bin; export PATH\n"
        "# Managed by Vision Settings: ask-to-join watcher.\n"
        "mode=$1\n"
        "nm=%1\n"
        "ns=%2\n"
        "grep=%3\n"
        "mktemp=%4\n"
        "rm=%5\n"
        "awk=%6\n"
        "sort=%7\n"
        "mkdir=%8\n"
        "cksum=%9\n"
        "cut=%10\n"
        "date=%11\n"
        "gs=%12\n"
        "radio=$($nm -t -f WIFI radio) || exit 1\n"
        "[ \"$radio\" = enabled ] || exit 0\n"
        "status=$($nm -t -f TYPE,STATE device status)"
        " || exit 1\n"
        "printf %s \"$status\""
        " | \"$grep\" -q '^wifi:connected' && exit 0\n"
        "known=$(\"$mktemp\") || exit 1\n"
        "scan=$(\"$mktemp\") || exit 1\n"
        "raw=$(\"$mktemp\") || exit 1\n"
        "trap '\"$rm\" -f \"$known\" \"$scan\" \"$raw\"' EXIT\n"
        "$nm -t -f NAME,TYPE connection show > \"$raw\""
        " || exit 1\n"
        "\"$awk\" -F: '$2==\"802-11-wireless\"{print $1}'"
        " \"$raw\" > \"$known\" || exit 1\n"
        "$nm -t -f SSID,SIGNAL,SECURITY device wifi list"
        " --rescan no > \"$raw\" || exit 1\n"
        "\"$sort\" -t: -k2 -nr \"$raw\" > \"$scan\" || exit 1\n"
        "best=''; bestsec=''; names=''\n"
        "while IFS=: read -r ssid sig sec; do\n"
        "  [ -n \"$ssid\" ] || continue\n"
        "  \"$grep\" -qxF \"$ssid\" \"$known\" && continue\n"
        "  case \" $names \" in *\" $ssid \"*) continue;; esac\n"
        "  names=\"$names $ssid\"\n"
        "  if [ -z \"$best\" ]; then best=$ssid;"
        " bestsec=$sec; fi\n"
        "done < \"$scan\"\n"
        "[ -n \"$best\" ] || exit 0\n"
        "dir=${XDG_CACHE_HOME:-$HOME/.cache}/vision-ask-join\n"
        "\"$mkdir\" -p \"$dir\" || exit 1\n"
        "key=$(printf %s \"$names\" | \"$cksum\" | \"$cut\""
        " -d' ' -f1) || exit 1\n"
        "now=$(\"$date\" +%s) || exit 1; prev=''; last=0\n"
        "[ -f \"$dir/state\" ]"
        " && read -r prev last < \"$dir/state\"\n"
        "if [ \"$key\" = \"$prev\" ]"
        " && [ $((now - last)) -lt 3600 ]; then exit 0; fi\n"
        "# Record throttle state only after notify/ask\n"
        "# (batch94): failed notify retries next run.\n"
        "if [ \"$mode\" = notify ]; then\n"
        "  $ns -a Vision 'Wi-Fi networks available'"
        " \"Not joined. In range:$names\" || exit 1\n"
        "elif [ -z \"$bestsec\" ] || [ \"$bestsec\" = -- ];"
        " then\n"
        "  act=$($ns -a Vision -t 55000 --action=join=Join"
        " 'Join Wi-Fi network?'"
        " \"$best is open and in range.\") || exit 1\n"
        "  if [ \"$act\" = join ]; then\n"
        "    $nm device wifi connect \"$best\" || exit 1\n"
        "  fi\n"
        "else\n"
        "  act=$($ns -a Vision -t 55000"
        " --action=open='Wi-Fi settings'"
        " 'Join Wi-Fi network?' \"$best is in range.\")"
        " || exit 1\n"
        "  if [ \"$act\" = open ]; then\n"
        "    (\"$gs\" >/dev/null 2>&1 &)\n"
        "  fi\n"
        "fi\n"
        "printf '%s %s\\n' \"$key\" \"$now\""
        " > \"$dir/state\" || exit 1\n")
        .arg(exeOr(QStringLiteral("nmcli")),
             exeOr(QStringLiteral("notify-send")),
             shellQuote(exeOr(QStringLiteral("grep"))),
             shellQuote(exeOr(QStringLiteral("mktemp"))),
             shellQuote(exeOr(QStringLiteral("rm"))),
             shellQuote(exeOr(QStringLiteral("awk"))),
             shellQuote(exeOr(QStringLiteral("sort"))),
             shellQuote(exeOr(QStringLiteral("mkdir"))),
             shellQuote(exeOr(QStringLiteral("cksum"))))
        .arg(shellQuote(exeOr(QStringLiteral("cut"))),
             shellQuote(exeOr(QStringLiteral("date"))),
             shellQuote(
                 exeOr(QStringLiteral("glass-settings"))));
    QString error;
    if (!writeTextFile(scriptPath, script, error)) {
        networkFail(error);
        return;
    }
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision: ask to join Wi-Fi networks\n"
        "# vision-ask-join: %1\n\n"
        "[Service]\nType=oneshot\nTimeoutStartSec=70\n"
        "ExecStart=/bin/sh %2 %3\n")
        .arg(mode, systemdQuotedPath(scriptPath),
             mode == QStringLiteral("Ask")
                 ? QStringLiteral("ask")
                 : QStringLiteral("notify"));
    const QString timer = QStringLiteral(
        "[Unit]\nDescription=Vision: ask-to-join check\n\n"
        "[Timer]\nOnBootSec=2min\nOnUnitActiveSec=5min\n\n"
        "[Install]\nWantedBy=timers.target\n");
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    setUserUnitTimer(QStringLiteral("glass-ask-join.timer"),
                     service, timer,
                     mode != QStringLiteral("Off"),
                     [this, mode](const QString& setError) {
        readSharingExtras([this, mode, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (m_askToJoin != mode)
                m_networkError = tr(
                    "Ask to join networks was set to %1, but "
                    "its timer still reports %2.")
                    .arg(mode, m_askToJoin.isEmpty()
                                   ? tr("unknown")
                                   : m_askToJoin);
            emit networkChanged();
        });
    });
}

void SettingsBackend::setVpnDisconnectOnSwitch(bool on) {
    if (m_networkBusy) return;
    // logind emits Session Lock when the session locks, which
    // user switching does. The match is narrowed to this
    // session's object path when XDG_SESSION_ID is known, so
    // another user locking theirs does not drop our VPN.
    // Failures surface (batch96): this is a long-running
    // Restart=on-failure watcher, but a pipeline's exit status
    // is its last command's, so dbus-monitor dying read as
    // clean success and never restarted, and inside a Lock
    // event the nmcli list failure was masked by the awk/while
    // pipeline while down failures were ignored silently --
    // the VPN stayed up through user switching. Now list/down
    // failures notify could-not and exit nonzero (systemd
    // restarts the watcher for the next lock), and the script
    // exits nonzero whenever the monitor stream ends, since a
    // watcher that stopped watching must not report success.
    // Success stays silent, as before.
    const QString scriptPath = visionScriptPath(
        QStringLiteral("glass-vpn-disconnect-on-lock.sh"));
    const QString sid = qEnvironmentVariable("XDG_SESSION_ID");
    QString match = QStringLiteral(
        "type='signal',interface='org.freedesktop.login1."
        "Session',member='Lock'");
    if (!sid.isEmpty()) {
        QString escaped = sid;
        escaped.replace(QLatin1Char('-'),
                        QStringLiteral("_2d"));
        match += QStringLiteral(
                     ",path='/org/freedesktop/login1/session/%1'")
                     .arg(escaped);
    }
    const QString script = QStringLiteral(
        "#!/bin/sh\n"
        "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
        "/usr/bin:/sbin:/bin; export PATH\n"
        "# Managed by Vision Settings: disconnect VPN on lock.\n"
        "nm=%1\n"
        "ns=%4\n"
        "%2 --system \"%3\" | while read -r line; do\n"
        "  case \"$line\" in\n"
        "    *\"member=Lock\"*)\n"
        "      failed=0\n"
        "      active=$($nm -t -f NAME,TYPE connection"
        " show --active) || failed=1\n"
        "      if [ $failed -eq 0 ]; then\n"
        "        while IFS=: read -r name type; do\n"
        "          case \"$type\" in\n"
        "            vpn|wireguard)\n"
        "              $nm connection down \"$name\""
        " </dev/null || failed=1\n"
        "              ;;\n"
        "          esac\n"
        "        done <<EOF\n"
        "$active\n"
        "EOF\n"
        "      fi\n"
        "      if [ $failed -eq 1 ]; then\n"
        "        $ns -a Vision"
        " 'VPN could not be disconnected'"
        " 'This session locked, but the VPN could not"
        " be disconnected and is still up.' </dev/null\n"
        "        exit 1\n"
        "      fi\n"
        "      ;;\n"
        "  esac\n"
        "done\n"
        "# Monitor stream ended: fail so Restart=on-failure\n"
        "# re-arms the watcher (batch96).\n"
        "echo 'glass-vpn-disconnect-on-lock: monitor stream ended' >&2\n"
        "exit 1\n")
        .arg(shellQuote(exeOr(QStringLiteral("nmcli"))),
             shellQuote(exeOr(QStringLiteral("dbus-monitor"))),
             match,
             shellQuote(exeOr(QStringLiteral("notify-send"))));
    QString error;
    if (!writeTextFile(scriptPath, script, error)) {
        networkFail(error);
        return;
    }
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision: disconnect VPN when the "
        "session locks (user switching)\n"
        "After=graphical-session.target\n\n"
        "[Service]\nExecStart=/bin/sh %1\n"
        "Restart=on-failure\nRestartSec=5\n\n"
        "[Install]\nWantedBy=default.target\n")
        .arg(systemdQuotedPath(scriptPath));
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    setUserService(
        QStringLiteral("glass-vpn-disconnect-on-lock.service"),
        service, on, [this, on](const QString& setError) {
        readSharingExtras([this, on, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (!m_vpnDiscSwitchKnown
                     || m_vpnDiscSwitch != on)
                m_networkError = tr(
                    "Disconnect when switching users was turned "
                    "%1, but its watcher still reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_vpnDiscSwitchKnown
                             ? (m_vpnDiscSwitch
                                    ? tr("enabled")
                                    : tr("disabled"))
                             : tr("unknown"));
            emit networkChanged();
        });
    });
}

void SettingsBackend::setAskToJoinHotspots(const QString& mode) {
    if (mode != QStringLiteral("Never")
            && mode != QStringLiteral("Ask")
            && mode != QStringLiteral("Automatic")) {
        networkFail(tr("Not an ask-to-join-hotspots mode: %1")
                        .arg(mode));
        return;
    }
    if (m_networkBusy) return;
    // Like ask-to-join, but only SSIDs that look like a phone's
    // personal hotspot: Wi-Fi beacons carry no hotspot flag, so
    // the name match is the whole detection and the pane says
    // so. Automatic joins open ones only — a secured hotspot
    // still needs its password, which this script must not
    // invent, so it notifies with a settings action instead.
    const QString scriptPath = visionScriptPath(
        QStringLiteral("glass-ask-hotspots.sh"));
    const QString script = QStringLiteral(
        "#!/bin/sh\n"
        "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
        "/usr/bin:/sbin:/bin; export PATH\n"
        "# Managed by Vision Settings: ask-to-join-hotspots.\n"
        "mode=$1\n"
        "nm=%1\n"
        "ns=%2\n"
        "grep=%3\n"
        "mktemp=%4\n"
        "rm=%5\n"
        "awk=%6\n"
        "sort=%7\n"
        "mkdir=%8\n"
        "cksum=%9\n"
        "cut=%10\n"
        "date=%11\n"
        "gs=%12\n"
        "tr=%13\n"
        "radio=$($nm -t -f WIFI radio) || exit 1\n"
        "[ \"$radio\" = enabled ] || exit 0\n"
        "status=$($nm -t -f TYPE,STATE device status)"
        " || exit 1\n"
        "printf %s \"$status\""
        " | \"$grep\" -q '^wifi:connected' && exit 0\n"
        "known=$(\"$mktemp\") || exit 1\n"
        "scan=$(\"$mktemp\") || exit 1\n"
        "raw=$(\"$mktemp\") || exit 1\n"
        "trap '\"$rm\" -f \"$known\" \"$scan\" \"$raw\"' EXIT\n"
        "$nm -t -f NAME,TYPE connection show > \"$raw\""
        " || exit 1\n"
        "\"$awk\" -F: '$2==\"802-11-wireless\"{print $1}'"
        " \"$raw\" > \"$known\" || exit 1\n"
        "$nm -t -f SSID,SIGNAL,SECURITY device wifi list"
        " --rescan no > \"$raw\" || exit 1\n"
        "\"$sort\" -t: -k2 -nr \"$raw\" > \"$scan\" || exit 1\n"
        "best=''; bestsec=''; names=''\n"
        "while IFS=: read -r ssid sig sec; do\n"
        "  [ -n \"$ssid\" ] || continue\n"
        "  low=$(printf %s \"$ssid\" | \"$tr\" 'A-Z' 'a-z')\n"
        "  case \"$low\" in\n"
        "    *iphone*|*androidap*|*galaxy*|*pixel*|*redmi*"
        "|*hotspot*|*\"s phone\"*|*oneplus*|*oppo*|*vivo*"
        "|*realme*|*xiaomi*|*moto*|*\"nothing phone\"*) ;;\n"
        "    *) continue;;\n"
        "  esac\n"
        "  \"$grep\" -qxF \"$ssid\" \"$known\" && continue\n"
        "  case \" $names \" in *\" $ssid \"*) continue;; esac\n"
        "  names=\"$names $ssid\"\n"
        "  if [ -z \"$best\" ]; then best=$ssid;"
        " bestsec=$sec; fi\n"
        "done < \"$scan\"\n"
        "[ -n \"$best\" ] || exit 0\n"
        "dir=${XDG_CACHE_HOME:-$HOME/.cache}/vision-ask-hotspots\n"
        "\"$mkdir\" -p \"$dir\" || exit 1\n"
        "key=$(printf %s \"$names\" | \"$cksum\" | \"$cut\""
        " -d' ' -f1) || exit 1\n"
        "now=$(\"$date\" +%s) || exit 1; prev=''; last=0\n"
        "[ -f \"$dir/state\" ]"
        " && read -r prev last < \"$dir/state\"\n"
        "if [ \"$key\" = \"$prev\" ]"
        " && [ $((now - last)) -lt 3600 ]; then exit 0; fi\n"
        "open=0\n"
        "if [ -z \"$bestsec\" ] || [ \"$bestsec\" = -- ];"
        " then open=1; fi\n"
        "rc=0\n"
        "if [ \"$mode\" = automatic ] && [ $open -eq 1 ]; then\n"
        "  if $nm device wifi connect \"$best\"; then\n"
        "    $ns -a Vision 'Joined hotspot' \"$best\""
        " || rc=1\n"
        "  else\n"
        "    $ns -a Vision 'Could not join hotspot'"
        " \"$best is open and in range, but joining failed.\""
        " || rc=1\n"
        "    rc=1\n"
        "  fi\n"
        "elif [ $open -eq 1 ]; then\n"
        "  act=$($ns -a Vision -t 55000 --action=join=Join"
        " 'Join hotspot?' \"$best is open and in range.\")"
        " || exit 1\n"
        "  if [ \"$act\" = join ]; then\n"
        "    $nm device wifi connect \"$best\" || exit 1\n"
        "  fi\n"
        "else\n"
        "  act=$($ns -a Vision -t 55000"
        " --action=open='Wi-Fi settings'"
        " 'Join hotspot?' \"$best is in range.\")"
        " || exit 1\n"
        "  if [ \"$act\" = open ]; then\n"
        "    (\"$gs\" >/dev/null 2>&1 &)\n"
        "  fi\n"
        "fi\n"
        "printf '%s %s\\n' \"$key\" \"$now\""
        " > \"$dir/state\" || exit 1\n"
        "exit $rc\n")
        .arg(exeOr(QStringLiteral("nmcli")),
             exeOr(QStringLiteral("notify-send")),
             shellQuote(exeOr(QStringLiteral("grep"))),
             shellQuote(exeOr(QStringLiteral("mktemp"))),
             shellQuote(exeOr(QStringLiteral("rm"))),
             shellQuote(exeOr(QStringLiteral("awk"))),
             shellQuote(exeOr(QStringLiteral("sort"))),
             shellQuote(exeOr(QStringLiteral("mkdir"))),
             shellQuote(exeOr(QStringLiteral("cksum"))))
        .arg(shellQuote(exeOr(QStringLiteral("cut"))),
             shellQuote(exeOr(QStringLiteral("date"))),
             shellQuote(
                 exeOr(QStringLiteral("glass-settings"))),
             shellQuote(exeOr(QStringLiteral("tr"))));
    QString error;
    if (!writeTextFile(scriptPath, script, error)) {
        networkFail(error);
        return;
    }
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision: ask to join hotspots\n"
        "# vision-ask-hotspots: %1\n\n"
        "[Service]\nType=oneshot\nTimeoutStartSec=70\n"
        "ExecStart=/bin/sh %2 %3\n")
        .arg(mode, systemdQuotedPath(scriptPath),
             mode == QStringLiteral("Automatic")
                 ? QStringLiteral("automatic")
                 : QStringLiteral("ask"));
    const QString timer = QStringLiteral(
        "[Unit]\nDescription=Vision: ask-to-join-hotspots check\n\n"
        "[Timer]\nOnBootSec=2min\nOnActiveSec=20s\n"
        "OnUnitActiveSec=5min\n\n"
        "[Install]\nWantedBy=timers.target\n");
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    setUserUnitTimer(QStringLiteral("glass-ask-hotspots.timer"),
                     service, timer,
                     mode != QStringLiteral("Never"),
                     [this, mode](const QString& setError) {
        readSharingExtras([this, mode, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (m_askHotspots != mode)
                m_networkError = tr(
                    "Ask to join hotspots was set to %1, but "
                    "its timer still reports %2.")
                    .arg(mode, m_askHotspots.isEmpty()
                                   ? tr("unknown")
                                   : m_askHotspots);
            emit networkChanged();
        });
    });
}

void SettingsBackend::setVpnOverMetered(bool allow) {
    if (m_networkBusy) return;
    // The watcher exists only while metered VPN traffic is not
    // allowed: every minute, if an underlying (non-VPN,
    // non-sharing) connection is metered — marked metered on
    // the profile or reported metered by its device — every
    // active VPN/WireGuard profile is brought down and the
    // user is told. It never reconnects anything. Failures
    // surface (batch95): nmcli/notify errors exit nonzero so a
    // dead watcher fails its unit instead of reporting success
    // while the VPN stays up, and "disconnected" is only claimed
    // when every connection-down actually succeeded.
    const QString scriptPath = visionScriptPath(
        QStringLiteral("glass-vpn-metered.sh"));
    const QString script = QStringLiteral(
        "#!/bin/sh\n"
        "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
        "/usr/bin:/sbin:/bin; export PATH\n"
        "# Managed by Vision Settings: VPN over metered guard.\n"
        "nm=%1\n"
        "ns=%2\n"
        "mktemp=%3\n"
        "rm=%4\n"
        "active=$(\"$mktemp\") || exit 1\n"
        "vpns=$(\"$mktemp\") || exit 1\n"
        "trap '\"$rm\" -f \"$active\" \"$vpns\"' EXIT\n"
        "$nm -t -f NAME,UUID,TYPE,DEVICE connection show"
        " --active > \"$active\" || exit 1\n"
        "metered=0; unknown=0\n"
        "while IFS=: read -r name uuid type dev; do\n"
        "  case \"$type\" in\n"
        "    vpn|wireguard) printf '%s\\n' \"$name\""
        " >> \"$vpns\" || exit 1;;\n"
        "    bridge|bluetooth) ;;\n"
        "    *)\n"
        "      [ \"$name\" = Hotspot ] && continue\n"
        "      cm=$($nm -g connection.metered connection"
        " show uuid \"$uuid\") || unknown=1\n"
        "      [ \"$cm\" = yes ] && metered=1\n"
        "      dm=$($nm -g GENERAL.METERED device show"
        " \"$dev\") || unknown=1\n"
        "      case \"$dm\" in\n"
        "        yes|guess-yes) metered=1;;\n"
        "      esac\n"
        "      ;;\n"
        "  esac\n"
        "done < \"$active\"\n"
        "if [ $metered -eq 0 ]; then\n"
        "  [ $unknown -eq 0 ] && exit 0\n"
        "  exit 1\n"
        "fi\n"
        "[ -s \"$vpns\" ] || exit 0\n"
        "failed=0\n"
        "while read -r name; do\n"
        "  $nm connection down \"$name\" || failed=1\n"
        "done < \"$vpns\"\n"
        "if [ $failed -eq 1 ]; then\n"
        "  $ns -a Vision 'VPN could not be disconnected'"
        " 'This connection is metered, but the VPN could not"
        " be disconnected and is still up.'\n"
        "  exit 1\n"
        "fi\n"
        "$ns -a Vision 'VPN disconnected'"
        " 'This connection is metered, so the VPN was"
        " disconnected. Allow VPN over metered connections"
        " in Settings to keep it up.' || exit 1\n")
        .arg(shellQuote(exeOr(QStringLiteral("nmcli"))),
             shellQuote(exeOr(QStringLiteral("notify-send"))),
             shellQuote(exeOr(QStringLiteral("mktemp"))),
             shellQuote(exeOr(QStringLiteral("rm"))));
    QString error;
    if (!writeTextFile(scriptPath, script, error)) {
        networkFail(error);
        return;
    }
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision: keep VPN off metered "
        "connections\n\n"
        "[Service]\nType=oneshot\nTimeoutStartSec=60\n"
        "ExecStart=/bin/sh %1\n")
        .arg(systemdQuotedPath(scriptPath));
    const QString timer = QStringLiteral(
        "[Unit]\nDescription=Vision: VPN metered check\n\n"
        "[Timer]\nOnBootSec=1min\nOnActiveSec=15s\n"
        "OnUnitActiveSec=1min\n\n"
        "[Install]\nWantedBy=timers.target\n");
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    setUserUnitTimer(QStringLiteral("glass-vpn-metered.timer"),
                     service, timer, !allow,
                     [this, allow](const QString& setError) {
        readSharingExtras([this, allow, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (!m_vpnMeteredKnown
                     || m_vpnMetered != allow)
                m_networkError = tr(
                    "Allow VPN over metered connections was "
                    "turned %1, but its watcher still reports "
                    "%2.")
                    .arg(allow ? tr("on") : tr("off"),
                         m_vpnMeteredKnown
                             ? (m_vpnMetered
                                    ? tr("allowed")
                                    : tr("blocked"))
                             : tr("unknown"));
            emit networkChanged();
        });
    });
}

void SettingsBackend::setBluetoothInternetSharing(bool on) {
    if (m_networkBusy) return;
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    const QString profile =
        QStringLiteral("Vision Bluetooth Sharing");
    auto settle = [this, on](const QString& setError) {
        readSharingExtras([this, on, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (!m_btShareKnown || m_btShare != on)
                m_networkError = tr(
                    "Bluetooth internet sharing was turned %1, "
                    "but NetworkManager still reports it %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_btShareKnown
                             ? (m_btShare ? tr("active")
                                          : tr("inactive"))
                             : tr("unknown"));
            emit networkChanged();
        });
    };
    // Existence first: turning off with no profile is already
    // off, and turning on creates the documented NAP profile
    // once (btnap0 bridge, shared addressing — dnsmasq must be
    // installed for clients to get addresses; if it is not,
    // NetworkManager's activation error surfaces verbatim).
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("NAME"), QStringLiteral("connection"),
         QStringLiteral("show")},
        10000, kNmHint,
        [this, on, profile, settle](const CmdResult& r) {
        if (!r.ok) { settle(r.error); return; }
        bool exists = false;
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
            if (splitTerse(line).value(0) == profile)
                exists = true;
        auto activate = [this, profile, settle] {
            run(QStringLiteral("nmcli"),
                {QStringLiteral("connection"),
                 QStringLiteral("up"), profile},
                45000, kNmHint,
                [settle](const CmdResult& r2) {
                    settle(r2.ok ? QString() : r2.error);
                });
        };
        if (on && !exists) {
            run(QStringLiteral("nmcli"),
                {QStringLiteral("connection"),
                 QStringLiteral("add"),
                 QStringLiteral("type"),
                 QStringLiteral("bluetooth"),
                 QStringLiteral("con-name"), profile,
                 QStringLiteral("autoconnect"),
                 QStringLiteral("no"),
                 QStringLiteral("ifname"),
                 QStringLiteral("btnap0"),
                 QStringLiteral("bluetooth.type"),
                 QStringLiteral("nap"),
                 QStringLiteral("ipv4.method"),
                 QStringLiteral("shared"),
                 QStringLiteral("ipv6.method"),
                 QStringLiteral("shared")},
                20000, kNmHint,
                [activate, settle](const CmdResult& r2) {
                    if (!r2.ok) settle(r2.error);
                    else activate();
                });
        } else if (on) {
            activate();
        } else if (exists) {
            run(QStringLiteral("nmcli"),
                {QStringLiteral("connection"),
                 QStringLiteral("down"), profile},
                30000, kNmHint,
                [settle](const CmdResult& r2) {
                    // Already inactive is the requested state.
                    settle(r2.ok || r2.error.contains(
                               QStringLiteral("not an active"))
                               ? QString() : r2.error);
                });
        } else {
            settle(QString());
        }
    });
}
void SettingsBackend::setBtAudioAutoSwitch(bool on) {
    if (m_networkBusy) return;
    const QString pactl =
        trustedExe(QStringLiteral("pactl"));
    if (pactl.isEmpty()) {
        networkFail(tr("pactl is not installed, so audio device "
                       "switching cannot be set. Install "
                       "PipeWire/PulseAudio (pactl) first."));
        return;
    }
    // The login service runs the same idempotent script, so
    // enabling it now (which also loads the module) never
    // double-loads. A server without module-switch-on-connect
    // fails the load and that error surfaces; the service is
    // disabled again so a broken unit is not left enabled.
    const QString scriptPath = visionScriptPath(
        QStringLiteral("glass-bt-autoswitch.sh"));
    const QString script = QStringLiteral(
        "#!/bin/sh\n"
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
            "/usr/bin:/sbin:/bin; export PATH\n"
        "# Managed by Vision Settings: audio auto-switch.\n"
        "pactl=%1\n"
        "grep=%2\n"
        "if [ \"$1\" = off ]; then\n"
        "  while \"$pactl\" list short modules"
        " | \"$grep\" -q module-switch-on-connect; do\n"
        "    \"$pactl\" unload-module module-switch-on-connect"
        " || break\n"
        "  done\n"
        "else\n"
        "  \"$pactl\" list short modules"
        " | \"$grep\" -q module-switch-on-connect"
        " || \"$pactl\" load-module module-switch-on-connect"
        " >/dev/null\n"
        "fi\n").arg(shellQuote(pactl),
                     shellQuote(exeOr(QStringLiteral("grep"))));
    QString error;
    if (!writeTextFile(scriptPath, script, error)) {
        networkFail(error);
        return;
    }
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision: switch audio to newly "
        "connected devices\nAfter=pipewire-pulse.service "
        "pulseaudio.service\n\n"
        "[Service]\nType=oneshot\nRemainAfterExit=yes\n"
        "ExecStart=/bin/sh %1 on\n\n"
        "[Install]\nWantedBy=default.target\n")
        .arg(systemdQuotedPath(scriptPath));
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    auto settle = [this, on](const QString& setError) {
        readSharingExtras([this, on, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (!m_btAutoSwitchKnown
                     || m_btAutoSwitch != on)
                m_networkError = tr(
                    "Automatic audio switching was turned %1, "
                    "but the audio server still reports it %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_btAutoSwitchKnown
                             ? (m_btAutoSwitch ? tr("loaded")
                                               : tr("not loaded"))
                             : tr("unknown"));
            emit networkChanged();
        });
    };
    setUserService(
        QStringLiteral("glass-bt-audio-autoswitch.service"),
        service, on,
        [this, on, scriptPath, settle](const QString& setError) {
            if (on) {
                if (!setError.isEmpty()) {
                    run(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("disable"),
                         QStringLiteral(
                             "glass-bt-audio-autoswitch.service")},
                        15000, kSystemdHint2,
                        [settle, setError](const CmdResult&) {
                            settle(setError);
                        });
                } else {
                    settle(QString());
                }
                return;
            }
            // Off: service disabled above; now unload the
            // module itself so switching stops immediately.
            run(QStringLiteral("/bin/sh"),
                {scriptPath, QStringLiteral("off")},
                20000,
                QStringLiteral("Install PipeWire/PulseAudio "
                               "(pactl) for audio device "
                               "switching."),
                [settle, setError](const CmdResult& r) {
                    settle(!setError.isEmpty() ? setError
                           : r.ok ? QString() : r.error);
                });
        });
}

void SettingsBackend::setVideoStreamingOnBattery(bool on) {
    if (m_networkBusy) return;
    const QString pp = trustedExe(QStringLiteral("powerprofilesctl"));
    if (on && pp.isEmpty()) {
        networkFail(tr("powerprofilesctl is not installed, so "
                       "the power profile cannot be lowered on "
                       "battery. Install power-profiles-daemon "
                       "first."));
        return;
    }
    // Every 2 minutes: on battery, remember the current power
    // profile and switch to power-saver; back on AC, restore
    // the remembered profile only if power-saver is still the
    // active one (a manual change in between wins). Turning
    // the row off restores immediately via the same script.
    // Failures surface (batch97): pp get failure used to exit
    // 0 and pp set failures were masked by a trailing true,
    // while both restore paths deleted the remembered profile
    // even when restoring it failed -- the machine stayed on
    // power-saver, the memory of the old profile was gone,
    // and Settings reported clean (its readback only checks
    // the timer). Now mkdir/get/set/remember failures exit
    // nonzero (timer unit fails, journal shows the pp error,
    // next run retries; the off-path restore error reaches
    // Settings), previous-profile is deleted only after the
    // restore set lands, and a Mains supply whose online
    // state cannot be read is unknown, not "no AC supply"
    // (a machine with no Mains supply still exits clean).
    const QString scriptPath = visionScriptPath(
        QStringLiteral("glass-video-battery.sh"));
    const QString script = QStringLiteral(
        "#!/bin/sh\n"
        "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
        "/usr/bin:/sbin:/bin; export PATH\n"
        "# Managed by Vision Settings: video streaming on "
        "battery.\n"
        "pp=%1\n"
        "mkdir=%2\n"
        "cat=%3\n"
        "rm=%4\n"
        "dir=${XDG_CACHE_HOME:-$HOME/.cache}"
        "/vision-video-battery\n"
        "\"$mkdir\" -p \"$dir\" || exit 1\n"
        "prev=\"$dir/previous-profile\"\n"
        "rc=0\n"
        "if [ \"$1\" = restore ]; then\n"
        "  if [ -f \"$prev\" ]; then\n"
        "    saved=$(\"$cat\" \"$prev\") || exit 1\n"
        "    if $pp set \"$saved\"; then\n"
        "      \"$rm\" -f \"$prev\" || rc=1\n"
        "    else\n"
        "      rc=1\n"
        "    fi\n"
        "  fi\n"
        "  exit $rc\n"
        "fi\n"
        "ac=''; mains=0\n"
        "for t in /sys/class/power_supply/*/type; do\n"
        "  [ -f \"$t\" ] || continue\n"
        "  if [ \"$(\"$cat\" \"$t\")\" = Mains ]; then\n"
        "    mains=1\n"
        "    ac=$(\"$cat\" \"${t%/type}/online\")\n"
        "  fi\n"
        "done\n"
        "# No Mains supply: clean no-op. Mains present but\n"
        "# online unreadable: unknown, fail (batch93/97).\n"
        "if [ $mains -eq 0 ]; then exit 0; fi\n"
        "[ -n \"$ac\" ] || exit 1\n"
        "cur=$($pp get) || exit 1\n"
        "[ -n \"$cur\" ] || exit 1\n"
        "if [ \"$ac\" = 0 ]; then\n"
        "  if [ \"$cur\" != power-saver ]; then\n"
        "    printf %s \"$cur\" > \"$prev\" || exit 1\n"
        "    $pp set power-saver || exit 1\n"
        "  fi\n"
        "else\n"
        "  if [ -f \"$prev\" ]; then\n"
        "    if [ \"$cur\" = power-saver ]; then\n"
        "      saved=$(\"$cat\" \"$prev\") || exit 1\n"
        "      if $pp set \"$saved\"; then\n"
        "        \"$rm\" -f \"$prev\" || rc=1\n"
        "      else\n"
        "        rc=1\n"
        "      fi\n"
        "    else\n"
        "      \"$rm\" -f \"$prev\" || rc=1\n"
        "    fi\n"
        "  fi\n"
        "fi\n"
        "exit $rc\n")
        .arg(pp.isEmpty()
                 ? exeOr(QStringLiteral("powerprofilesctl"))
                 : pp,
             shellQuote(exeOr(QStringLiteral("mkdir"))),
             shellQuote(exeOr(QStringLiteral("cat"))),
             shellQuote(exeOr(QStringLiteral("rm"))));
    QString error;
    if (!writeTextFile(scriptPath, script, error)) {
        networkFail(error);
        return;
    }
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision: optimise video streaming "
        "on battery\n\n"
        "[Service]\nType=oneshot\nTimeoutStartSec=60\n"
        "ExecStart=/bin/sh %1\n")
        .arg(systemdQuotedPath(scriptPath));
    const QString timer = QStringLiteral(
        "[Unit]\nDescription=Vision: video-on-battery check\n\n"
        "[Timer]\nOnBootSec=2min\nOnActiveSec=20s\n"
        "OnUnitActiveSec=2min\n\n"
        "[Install]\nWantedBy=timers.target\n");
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    auto settle = [this, on](const QString& setError) {
        readSharingExtras([this, on, setError] {
            m_networkBusy = false;
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (!m_videoBatteryKnown
                     || m_videoBattery != on)
                m_networkError = tr(
                    "Optimise video streaming on battery was "
                    "turned %1, but its watcher still reports "
                    "%2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_videoBatteryKnown
                             ? (m_videoBattery
                                    ? tr("enabled")
                                    : tr("disabled"))
                             : tr("unknown"));
            emit networkChanged();
        });
    };
    setUserUnitTimer(QStringLiteral("glass-video-battery.timer"),
                     service, timer, on,
                     [this, on, scriptPath, settle](
                         const QString& setError) {
        if (on || !setError.isEmpty()) {
            settle(setError);
            return;
        }
        run(QStringLiteral("/bin/sh"),
            {scriptPath, QStringLiteral("restore")},
            20000,
            QStringLiteral("Install power-profiles-daemon "
                           "(powerprofilesctl)."),
            [settle](const CmdResult& r) {
                settle(r.ok ? QString() : r.error);
            });
    });
}

// Firmware power settings (restart after power failure / start
// up on lid open). Attribute names are vendor-specific, so the
// scan matches normalised attribute + display names against the
// known spellings; no match = unknown, and the setter refuses
// honestly instead of faking a state.
static QString fwNorm(const QString& s) {
    QString out;
    for (const QChar c : s.toLower())
        if (c.isLetterOrNumber()) out += c;
    return out;
}
static bool fwClassify(const QString& current, bool& on) {
    const QString n = fwNorm(current);
    static const QStringList onVals = {
        QStringLiteral("enable"), QStringLiteral("enabled"),
        QStringLiteral("on"), QStringLiteral("poweron"),
        QStringLiteral("true"), QStringLiteral("1"),
        QStringLiteral("yes"), QStringLiteral("laststate"),
        QStringLiteral("previousstate")};
    static const QStringList offVals = {
        QStringLiteral("disable"), QStringLiteral("disabled"),
        QStringLiteral("off"), QStringLiteral("poweroff"),
        QStringLiteral("false"), QStringLiteral("0"),
        QStringLiteral("no"), QStringLiteral("stayoff")};
    if (onVals.contains(n)) { on = true; return true; }
    if (offVals.contains(n)) { on = false; return true; }
    return false;
}
struct FwAttr {
    QString dir; // attribute dir; current_value lives inside
    QString current;
    QStringList possible;
};
static FwAttr findFirmwareAttr(bool lid) {
    QDir base(sysRootDir()
              + QStringLiteral("/class/firmware-attributes"));
    for (const QString& dev : base.entryList(
             QDir::Dirs | QDir::NoDotAndDotDot)) {
        QDir attrs(base.filePath(dev)
                   + QStringLiteral("/attributes"));
        for (const QString& name : attrs.entryList(
                 QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString dir = attrs.filePath(name);
            auto readFile = [&dir](const QString& file) {
                QFile f(dir + QLatin1Char('/') + file);
                return f.open(QIODevice::ReadOnly)
                    ? QString::fromUtf8(f.readAll()).trimmed()
                    : QString();
            };
            const QString current =
                readFile(QStringLiteral("current_value"));
            if (current.isEmpty()) continue;
            const QString norm = fwNorm(
                name + readFile(QStringLiteral("display_name")));
            const bool match = lid
                ? norm.contains(QStringLiteral("fliptoboot"))
                      || (norm.contains(QStringLiteral("lid"))
                          && (norm.contains(
                                  QStringLiteral("boot"))
                              || norm.contains(
                                     QStringLiteral("poweron"))
                              || norm.contains(
                                     QStringLiteral("wake"))
                              || norm.contains(
                                     QStringLiteral("open"))))
                : norm.contains(QStringLiteral("wakeonac"))
                      || norm.contains(
                             QStringLiteral("acpowerrecovery"))
                      || norm.contains(
                             QStringLiteral("acrecovery"))
                      || norm.contains(
                             QStringLiteral("afterpowerloss"))
                      || norm.contains(
                             QStringLiteral("afterpowerfailure"))
                      || norm.contains(
                             QStringLiteral("restoreonac"))
                      || norm.contains(
                             QStringLiteral("poweronac"))
                      || norm.contains(QStringLiteral("acback"));
            if (!match) continue;
            FwAttr a;
            a.dir = dir;
            a.current = current;
            const QString possible =
                readFile(QStringLiteral("possible_values"));
            if (!possible.isEmpty())
                a.possible = possible.split(
                    QLatin1Char(';'), Qt::SkipEmptyParts);
            for (QString& v : a.possible) v = v.trimmed();
            return a;
        }
    }
    return {};
}
void SettingsBackend::readFirmwarePower() {
    const FwAttr ac = findFirmwareAttr(false);
    m_fwAcKnown = !ac.dir.isEmpty()
                  && fwClassify(ac.current, m_fwAc);
    if (!m_fwAcKnown) m_fwAc = false;
    const FwAttr lid = findFirmwareAttr(true);
    m_fwLidKnown = !lid.dir.isEmpty()
                   && fwClassify(lid.current, m_fwLid);
    if (!m_fwLidKnown) m_fwLid = false;
}
void SettingsBackend::setFirmwarePower(bool lid, bool on) {
    if (m_networkBusy) return;
    const FwAttr a = findFirmwareAttr(lid);
    const QString what = lid
        ? tr("Start up automatically after the lid is opened")
        : tr("Restart automatically after a power failure");
    if (a.dir.isEmpty()) {
        m_networkError = tr(
            "%1 is a firmware setting, and this computer's "
            "firmware does not expose it to the operating "
            "system (no matching setting under "
            "/sys/class/firmware-attributes). It can only be "
            "changed in firmware setup, if the firmware "
            "offers it at all — nothing was changed.")
            .arg(what);
        emit networkChanged();
        return;
    }
    static const QStringList onCandidates = {
        QStringLiteral("Power On"), QStringLiteral("Enabled"),
        QStringLiteral("Enable"), QStringLiteral("On"),
        QStringLiteral("Yes"), QStringLiteral("True"),
        QStringLiteral("1")};
    static const QStringList offCandidates = {
        QStringLiteral("Power Off"),
        QStringLiteral("Disabled"), QStringLiteral("Disable"),
        QStringLiteral("Off"), QStringLiteral("No"),
        QStringLiteral("False"), QStringLiteral("0")};
    QString target;
    if (a.possible.isEmpty()) {
        target = on ? QStringLiteral("Enabled")
                    : QStringLiteral("Disabled");
    } else {
        for (const QString& cand :
             on ? onCandidates : offCandidates) {
            for (const QString& v : a.possible)
                if (v.compare(cand, Qt::CaseInsensitive) == 0)
                    target = v;
            if (!target.isEmpty()) break;
        }
        if (target.isEmpty()) {
            m_networkError = tr(
                "The firmware setting for %1 only accepts: %2 "
                "— none of those is a plain %3 value Settings "
                "can write safely, so nothing was changed.")
                .arg(what, a.possible.join(QStringLiteral(", ")),
                     on ? tr("on") : tr("off"));
            emit networkChanged();
            return;
        }
    }
    auto settle = [this, lid, on, what](
                      const QString& setError) {
        readFirmwarePower();
        m_networkBusy = false;
        const bool known = lid ? m_fwLidKnown : m_fwAcKnown;
        const bool got = lid ? m_fwLid : m_fwAc;
        if (!setError.isEmpty())
            m_networkError = setError;
        else if (!known || got != on)
            m_networkError = tr(
                "%1 was set %2, but the firmware still "
                "reports %3. Some firmware applies such "
                "settings only after a restart.")
                .arg(what, on ? tr("on") : tr("off"),
                     known ? (got ? tr("on") : tr("off"))
                           : tr("unknown"));
        emit networkChanged();
    };
    if (a.current.compare(target, Qt::CaseInsensitive) == 0) {
        settle(QString());
        return;
    }
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    // Path and value are arguments, never interpolated.
    run(QStringLiteral("pkexec"),
        {QStringLiteral("sh"), QStringLiteral("-c"),
         QStringLiteral("printf %s \"$1\" > \"$2\""),
         QStringLiteral("sh"), target,
         a.dir + QStringLiteral("/current_value")},
        120000, kPkexecHint,
        [settle](const CmdResult& r) {
            settle(r.ok ? QString() : r.error);
        });
}
void SettingsBackend::setRestartAfterPowerFailure(bool on) {
    setFirmwarePower(false, on);
}
void SettingsBackend::setStartUpOnLidOpen(bool on) {
    setFirmwarePower(true, on);
}

void SettingsBackend::setScreenSharing(bool on) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear();
    emit networkChanged();
    // batch1090: settle against BOTH servers (screensharing.h).
    // OFF is clean only when neither runs or returns at
    // sign-in; ON is clean only with exactly the chosen
    // server on, never both exposed behind one toggle.
    auto settle = [this, on](const QString& setError,
                             bool viaGnome) {
        readSharingExtras([this, on, setError, viaGnome] {
            m_networkBusy = false;
            const GlassScreenSharing::State state{
                m_screenSharingKnown, m_screenSharing,
                m_screenSharingGnomeOn,
                m_screenSharingFallbackOn};
            if (!setError.isEmpty())
                m_networkError = setError;
            else if (!GlassScreenSharing::settleOk(
                         state, on, viaGnome))
                m_networkError = tr(
                    "Screen sharing was turned %1, but the "
                    "sharing services still report %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_screenSharingKnown
                             ? (m_screenSharing ? tr("active")
                                                : tr("inactive"))
                             : tr("unknown"));
            emit networkChanged();
        });
    };
    // Existence first: no unit writes for a server that is not
    // installed. Both units are probed: OFF disables every
    // server present, ON via gnome first disables a leftover
    // fallback, ON via fallback always uses the batch621
    // authenticated wayvnc config (never a bare ExecStart).
    readUnitState(QStringLiteral("gnome-remote-desktop"), true,
        [this, on, settle](bool gnomeKnown, bool) {
        readUnitState(QStringLiteral("glass-screen-sharing"),
                      true,
            [this, on, settle, gnomeKnown](
                bool fallbackKnown, bool) {
            if (!on) {
                if (!gnomeKnown && !fallbackKnown) {
                    m_networkBusy = false;
                    m_networkError = tr(
                        "No screen-sharing server is installed "
                        "(gnome-remote-desktop.service and "
                        "glass-screen-sharing.service not "
                        "found), so there is nothing to turn "
                        "off. Install gnome-remote-desktop or "
                        "wayvnc first.");
                    emit networkChanged();
                    return;
                }
                QStringList args{QStringLiteral("--user"),
                                 QStringLiteral("disable"),
                                 QStringLiteral("--now")};
                if (gnomeKnown)
                    args << QStringLiteral(
                        "gnome-remote-desktop");
                if (fallbackKnown)
                    args << QStringLiteral(
                        "glass-screen-sharing");
                run(QStringLiteral("systemctl"), args, 30000,
                    kSystemdHint2,
                    [settle](const CmdResult& r) {
                        settle(r.ok ? QString() : r.error,
                               true);
                    });
                return;
            }
            if (gnomeKnown) {
                auto enableGnome = [this, settle] {
                    run(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral(
                             "gnome-remote-desktop")},
                        30000, kSystemdHint2,
                        [settle](const CmdResult& r) {
                            settle(r.ok ? QString() : r.error,
                                   true);
                        });
                };
                if (!fallbackKnown) { enableGnome(); return; }
                run(QStringLiteral("systemctl"),
                    {QStringLiteral("--user"),
                     QStringLiteral("disable"),
                     QStringLiteral("--now"),
                     QStringLiteral("glass-screen-sharing")},
                    30000, kSystemdHint2,
                    [settle, enableGnome](const CmdResult& r) {
                        if (!r.ok) { settle(r.error, true); return; }
                        enableGnome();
                    });
                return;
            }
            const QString wayvnc =
                trustedExe(QStringLiteral("wayvnc"));
            if (wayvnc.isEmpty()) {
                m_networkBusy = false;
                m_networkError = tr(
                    "No screen-sharing server is installed "
                    "(gnome-remote-desktop.service not found "
                    "and no wayvnc binary), so there is "
                    "nothing to turn on. Install "
                    "gnome-remote-desktop or wayvnc first.");
                emit networkChanged();
                return;
            }
            // Security batch621: bare wayvnc listens on all
            // interfaces with NO authentication. The fallback
            // always runs with an explicit config requiring
            // auth: a generated password kept in an owner-only
            // file, never a bare ExecStart. A planted symlink
            // at the config path is refused.
            const QString confDir = configBaseDir()
                + QStringLiteral("/glass-screen-sharing");
            const QString confPath = confDir
                + QStringLiteral("/wayvnc.conf");
            QString password;
            const QFileInfo confInfo(confPath);
            if (confInfo.isSymLink()
                    || (confInfo.exists() && !confInfo.isFile())) {
                m_networkBusy = false;
                m_networkError = tr(
                    "Screen sharing was not turned %1: %2 is not a "
                    "regular file, so no authenticated wayvnc "
                    "config can be kept there.")
                    .arg(on ? tr("on") : tr("off"), confPath);
                emit networkChanged();
                return;
            }
            if (confInfo.exists()) {
                QFile existing(confPath);
                if (existing.open(QIODevice::ReadOnly
                                  | QIODevice::Text)) {
                    const QStringList lines = QString::fromUtf8(
                        existing.readAll()).split(QLatin1Char('\n'));
                    for (const QString& line : lines)
                        if (line.startsWith(
                                QStringLiteral("password=")))
                            password = line.mid(9).trimmed();
                }
            }
            if (password.size() < 12) {
                static const char chars[] =
                    "abcdefghjkmnpqrstuvwxyzABCDEFGHJKMNPQRSTUVWXYZ"
                    "23456789";
                password.clear();
                for (int i = 0; i < 16; ++i)
                    password += QLatin1Char(
                        chars[QRandomGenerator::system()->bounded(
                            int(sizeof(chars) - 1))]);
            }
            QDir().mkpath(confDir);
            QFile::setPermissions(confDir,
                QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ExeOwner);
            const QString conf = QStringLiteral(
                "# Managed by Vision Settings: screen sharing.\n"
                "enable_auth=true\nusername=vision\n"
                "password=%1\n").arg(password);
            QString confError;
            if (!writeTextFile(confPath, conf, confError)
                    || !QFile::setPermissions(confPath,
                        QFileDevice::ReadOwner
                        | QFileDevice::WriteOwner)) {
                m_networkBusy = false;
                m_networkError = confError.isEmpty()
                    ? tr("Screen sharing was not turned %1: the "
                         "wayvnc password config could not be made "
                         "owner-only.").arg(on ? tr("on")
                                               : tr("off"))
                    : confError;
                emit networkChanged();
                return;
            }
            m_screenSharingPassword = password;
            const QString service = QStringLiteral(
                "[Unit]\nDescription=Vision: screen sharing "
                "(wayvnc)\nAfter=graphical-session.target\n\n"
                "[Service]\nExecStart=%1 --config=%2\n"
                "Restart=on-failure\n"
                "RestartSec=5\n\n"
                "[Install]\nWantedBy=default.target\n")
                .arg(wayvnc, systemdQuotedPath(confPath));
            setUserService(QStringLiteral("glass-screen-sharing"
                                          ".service"),
                           service, on,
                               [settle](const QString& e) {
                                   settle(e, false);
                               });
        });
    });
}

void SettingsBackend::setRemoteManagement(bool on) {
    if (m_networkBusy) return;
    m_networkBusy = true; m_networkError.clear();
    emit networkChanged();
    // Security batch1115: gate on either unit existing,
    // and OFF stops cockpit.service as well as disabling
    // the socket -- disabling the socket alone left a
    // running service serving the console while the
    // toggle settled OFF clean. One pkexec for both.
    readUnitState(QStringLiteral("cockpit.socket"), false,
        [this, on](bool sockKnown, bool) {
        readUnitState(QStringLiteral("cockpit.service"), false,
            [this, on, sockKnown](bool svcKnown, bool) {
        if (!sockKnown && !svcKnown) {
            networkFail(tr(
                "Cockpit is not installed (cockpit.socket and "
                "cockpit.service not found), so there is no "
                "remote management to turn %1. Install "
                "cockpit first.")
                .arg(on ? tr("on") : tr("off")));
            return;
        }
        const QStringList args = on
            ? QStringList{QStringLiteral("systemctl"),
                  QStringLiteral("enable"),
                  QStringLiteral("--now"),
                  QStringLiteral("cockpit.socket")}
            : QStringList{QStringLiteral("sh"),
                  QStringLiteral("-c"),
                  QStringLiteral(
                      "\"$1\" disable --now cockpit.socket; "
                      "a=$?; \"$1\" stop cockpit.service; "
                      "b=$?; [ \"$a\" -eq 0 ] && "
                      "[ \"$b\" -eq 0 ]"),
                  QStringLiteral("sh"),
                  exeOr(QStringLiteral("systemctl"))};
        run(QStringLiteral("pkexec"), args,
            120000, kPkexecHint,
            [this, on](const CmdResult& r) {
            const QString setError = r.ok ? QString() : r.error;
            readSharingExtras([this, on, setError] {
                m_networkBusy = false;
                if (!setError.isEmpty())
                    m_networkError = setError;
                else if (!m_remoteMgmtKnown
                         || m_remoteMgmt != on)
                    m_networkError = tr(
                        "Remote management was turned %1, but "
                        "cockpit.socket/cockpit.service still "
                        "reports %2.")
                        .arg(on ? tr("on") : tr("off"),
                             m_remoteMgmtKnown
                                 ? (m_remoteMgmt
                                        ? tr("active")
                                        : tr("inactive"))
                                 : tr("unknown"));
                emit networkChanged();
            });
        });
            });
    });
}

void SettingsBackend::setOptimisedCharging(bool on) {
    if (m_wiredBusy) return;
    QDir ps(sysRootDir() + QStringLiteral("/class/power_supply"));
    QString path, name;
    for (const QString& e :
         ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString f = ps.filePath(e)
            + QStringLiteral("/charge_control_end_threshold");
        if (QFile::exists(f)) { path = f; name = e; break; }
    }
    if (path.isEmpty()) {
        wiredFail(tr("This battery does not expose a charge "
                     "limit (no charge_control_end_threshold "
                     "in sysfs), so optimised charging cannot "
                     "be enforced."));
        return;
    }
    // sysfs resets at boot, so persistence is a udev rule that
    // reapplies the cap when the battery appears; off removes
    // the rule and restores 100 now. One pkexec for both.
    const int percent = on ? 80 : 100;
    const QString rulePath = etcRootDir()
        + QStringLiteral("/udev/rules.d/"
                         "99-vision-charge-limit.rules");
    const QString rule = QStringLiteral(
        "# Managed by Vision Settings: optimised charging cap.\n"
        "SUBSYSTEM==\"power_supply\", ATTR{type}==\"Battery\", "
        "RUN+=\"/bin/sh -c 'echo 80 > %1'\"\n").arg(path);
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    QStringList args{QStringLiteral("sh"), QStringLiteral("-c")};
    if (on)
        args << QStringLiteral(
                    "mkdir -p \"$(dirname \"$2\")\" && "
                    "printf %s \"$3\" > \"$2\" && "
                    "echo \"$4\" > \"$1\"")
             << QStringLiteral("sh") << path << rulePath << rule
             << QString::number(percent);
    else
        args << QStringLiteral(
                    "rm -f \"$2\"; echo \"$3\" > \"$1\"")
             << QStringLiteral("sh") << path << rulePath
             << QString::number(percent);
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, on, percent](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readWired([this, on, percent, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (!m_chargeKnown
                     || qAbs(m_chargeLimit * 100 - percent) > 1)
                m_wiredError = tr(
                    "Optimised charging was turned %1, but the "
                    "battery still reports a %2% limit.")
                    .arg(on ? tr("on") : tr("off"),
                         m_chargeKnown
                             ? QString::number(
                                   qRound(m_chargeLimit * 100))
                             : tr("unknown"));
            emit wiredChanged();
        });
    });
}

void SettingsBackend::setVpnKillSwitch(bool on) {
    if (m_networkBusy) return;
    const QString rulesPath = etcRootDir()
        + QStringLiteral("/nftables/vision-killswitch.nft");
    const QString unitPath = etcRootDir()
        + QStringLiteral("/systemd/system/"
                         "glass-vpn-killswitch.service");
    // Batch77: systemctl travels as a trusted absolute path
    // into the root shell (never a bare name it resolves),
    // the off path requires rm + daemon-reload success
    // (disable exit alone is not required: disabling an
    // already-absent unit fails, but the verified end state
    // below is what counts), and system is-active is
    // verified after pkexec -- pkexec exit + is-enabled
    // alone read a dead unit clean on and a still-running
    // unit clean off (batch74-76 class).
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        m_networkError = tr(
            "systemctl is not installed, so the VPN kill "
            "switch cannot be changed.");
        emit networkChanged();
        return;
    }
    auto settle = [this, on](const QString& setError) {
        auto reRead = [this, on](const QString& error) {
        readSharingExtras([this, on, error] {
            m_networkBusy = false;
            if (!error.isEmpty())
                m_networkError = error;
            else if (!m_vpnKillSwitchKnown || m_vpnKillSwitch != on)
                m_networkError = tr(
                    "The VPN kill switch was turned %1, but its "
                    "boot unit still reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_vpnKillSwitchKnown
                             ? (m_vpnKillSwitch ? tr("enabled")
                                                : tr("disabled"))
                             : tr("unknown"));
            emit networkChanged();
        });
        };
        if (!setError.isEmpty()) { reRead(setError); return; }
        verifySystemUnitSwitch(
            QStringLiteral("glass-vpn-killswitch.service"), on,
            tr("The VPN kill switch"), reRead);
    };
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    if (!on) {
        // Remove the live table first so traffic flows again
        // even if a later step fails; rm + daemon-reload
        // must succeed and is-active must agree after
        // (batch77), never clean on a swallowed failure.
        run(QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             QStringLiteral(
                 "\"$1\" delete table inet vision_killswitch "
                 "2>/dev/null; \"$4\" disable --now "
                 "glass-vpn-killswitch.service; "
                 "rm -f \"$2\" \"$3\"; r=$?; "
                 "\"$4\" daemon-reload; l=$?; "
                 "[ \"$r\" -eq 0 ] && [ \"$l\" -eq 0 ]"),
             QStringLiteral("sh"),
             exeOr(QStringLiteral("nft")), unitPath, rulesPath,
             systemctl},
            120000, kPkexecHint,
            [settle](const CmdResult& r) {
                settle(r.ok ? QString() : r.error);
            });
        return;
    }
    if (trustedExe(QStringLiteral("nft"))
            .isEmpty()) {
        m_networkBusy = false;
        m_networkError = tr(
            "nftables (nft) is not installed, so the kill switch "
            "cannot be enforced. Install nftables first.");
        emit networkChanged();
        return;
    }
    // Endpoints come from the saved profiles themselves. Without
    // one, enabling would block the VPN handshake too — refuse
    // honestly instead of locking the user out.
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("NAME,UUID,TYPE"),
         QStringLiteral("connection"), QStringLiteral("show")},
        10000, kNmHint,
        [this, settle, rulesPath, unitPath, systemctl](
                            const CmdResult& r) {
        if (!r.ok) {
            m_networkBusy = false;
            m_networkError = r.error;
            emit networkChanged();
            return;
        }
        QStringList uuids;
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = splitTerse(line);
            if (f.size() >= 3
                && (f.at(2) == QStringLiteral("vpn")
                    || f.at(2) == QStringLiteral("wireguard")))
                uuids.append(f.at(1));
        }
        if (uuids.isEmpty()) {
            m_networkBusy = false;
            m_networkError = tr(
                "No VPN configurations yet — add one first, then "
                "the kill switch can allow its server through.");
            emit networkChanged();
            return;
        }
        auto hosts = std::make_shared<QStringList>();
        auto step = std::make_shared<std::function<void(int)>>();
        *step = [this, settle, rulesPath, unitPath, systemctl,
                 uuids, hosts, step](int i) {
            if (i >= uuids.size()) {
                if (hosts->isEmpty()) {
                    m_networkBusy = false;
                    m_networkError = tr(
                        "No VPN server endpoint could be read from "
                        "the saved configurations, so the kill "
                        "switch was not enabled — it would block "
                        "the VPN itself.");
                    emit networkChanged();
                    return;
                }
                // Resolve every endpoint now and bake the addresses
                // into the rules; a server that moves needs the
                // toggle cycled, which the pane detail states.
                auto ips4 = std::make_shared<QStringList>();
                auto ips6 = std::make_shared<QStringList>();
                auto pending = std::make_shared<int>(hosts->size());
                auto resolved = [this, settle, rulesPath,
                                 unitPath, systemctl,
                                 ips4, ips6] {
                    if (ips4->isEmpty() && ips6->isEmpty()) {
                        m_networkBusy = false;
                        m_networkError = tr(
                            "The VPN server name could not be "
                            "resolved, so the kill switch was not "
                            "enabled.");
                        emit networkChanged();
                        return;
                    }
                    QString rules = QStringLiteral(
                        "table inet vision_killswitch {\n"
                        "    chain output {\n"
                        "        type filter hook output "
                        "priority 0; policy drop;\n"
                        "        oifname \"lo\" accept\n"
                        "        oifname { \"tun*\", \"wg*\", "
                        "\"ppp*\", \"tailscale*\" } accept\n"
                        "        udp sport 68 udp dport 67 accept\n"
                        "        udp sport 546 udp dport 547 "
                        "accept\n");
                    if (!ips4->isEmpty())
                        rules += QStringLiteral(
                            "        ip daddr { %1 } accept\n")
                            .arg(ips4->join(QStringLiteral(", ")));
                    if (!ips6->isEmpty())
                        rules += QStringLiteral(
                            "        ip6 daddr { %1 } accept\n")
                            .arg(ips6->join(QStringLiteral(", ")));
                    // Security batch746: an output chain alone
                    // never sees forwarded packets, so hotspot
                    // clients and NAT/container/VM bridge
                    // traffic left outside the tunnel while the
                    // pane promised non-tunnel traffic drops.
                    // Forward only through a tunnel interface,
                    // in either direction; everything else
                    // forwarded drops.
                    rules += QStringLiteral(
                        "    }\n"
                        "    chain forward {\n"
                        "        type filter hook forward "
                        "priority 0; policy drop;\n"
                        "        iifname { \"tun*\", \"wg*\", "
                        "\"ppp*\", \"tailscale*\" } accept\n"
                        "        oifname { \"tun*\", \"wg*\", "
                        "\"ppp*\", \"tailscale*\" } accept\n"
                        "    }\n}\n");
                    const QString unit = QStringLiteral(
                        "[Unit]\nDescription=Vision VPN kill "
                        "switch (nftables)\n"
                        "DefaultDependencies=no\n"
                        "Before=network-pre.target\n"
                        "Wants=network-pre.target\n\n"
                        "[Service]\nType=oneshot\n"
                        "RemainAfterExit=yes\n"
                        "ExecStart=%1 -f %2\n"
                        "ExecStop=-%1 delete table inet "
                        "vision_killswitch\n\n"
                        "[Install]\nWantedBy=multi-user.target\n")
                        .arg(exeOr(QStringLiteral("nft")), rulesPath);
                    run(QStringLiteral("pkexec"),
                        {QStringLiteral("sh"), QStringLiteral("-c"),
                         kRootInstallFn + QStringLiteral(
                             "vi \"$3\" 0644 \"$1\" && "
                             "vi \"$4\" 0644 \"$2\" && "
                             "\"$5\" -c -f \"$3\" && "
                             "(\"$5\" delete table inet "
                             "vision_killswitch 2>/dev/null; true) && "
                             "\"$6\" daemon-reload && "
                             "\"$6\" enable "
                             "glass-vpn-killswitch.service && "
                             "\"$6\" restart "
                             "glass-vpn-killswitch.service"),
                         QStringLiteral("sh"), rules, unit,
                         rulesPath, unitPath,
                         exeOr(QStringLiteral("nft")),
                         systemctl},
                        120000, kPkexecHint,
                        [settle](const CmdResult& r2) {
                            settle(r2.ok ? QString() : r2.error);
                        });
                };
                for (const QString& host : *hosts) {
                    const QHostAddress literal(host);
                    if (!literal.isNull()) {
                        QStringList& dst =
                            literal.protocol()
                                    == QAbstractSocket::IPv6Protocol
                                ? *ips6 : *ips4;
                        if (!dst.contains(host)) dst.append(host);
                        if (--*pending == 0) resolved();
                        continue;
                    }
                    QHostInfo::lookupHost(host, this,
                        [ips4, ips6, pending, resolved](
                            const QHostInfo& info) {
                        for (const QHostAddress& a :
                             info.addresses()) {
                            QStringList& dst =
                                a.protocol()
                                        == QAbstractSocket::IPv6Protocol
                                    ? *ips6 : *ips4;
                            const QString s = a.toString();
                            if (!dst.contains(s)) dst.append(s);
                        }
                        if (--*pending == 0) resolved();
                    });
                }
                return;
            }
            run(QStringLiteral("nmcli"),
                {QStringLiteral("connection"), QStringLiteral("show"),
                 QStringLiteral("uuid"), uuids.at(i)},
                10000, kNmHint,
                [hosts, step, i](const CmdResult& r2) {
                if (r2.ok) {
                    // WireGuard peers dump endpoint=host:port;
                    // OpenVPN/strongSwan/L2TP vpn.data carries
                    // remote=/address=/gateway= host[,port].
                    static const QRegularExpression re(
                        QStringLiteral(
                            "(?:endpoint|remote|gateway|address)"
                            "\\s*=\\s*([^,}\\s]+)"));
                    auto it = re.globalMatch(r2.out);
                    while (it.hasNext()) {
                        QString host = it.next().captured(1).trimmed();
                        if (host.startsWith(QLatin1Char('['))) {
                            const int close =
                                host.indexOf(QLatin1Char(']'));
                            if (close > 0)
                                host = host.mid(1, close - 1);
                        } else if (host.count(QLatin1Char(':')) == 1) {
                            bool portOk = false;
                            host.section(QLatin1Char(':'), 1)
                                .toInt(&portOk);
                            if (portOk)
                                host = host.section(
                                    QLatin1Char(':'), 0, 0);
                        }
                        if (!host.isEmpty()
                            && !hosts->contains(host))
                            hosts->append(host);
                    }
                }
                (*step)(i + 1);
            });
        };
        (*step)(0);
    });
}

void SettingsBackend::readDiskSleepState() {
    QDir block(sysRootDir() + QStringLiteral("/block"));
    int rotational = 0, autosuspend = 0;
    for (const QString& e :
         block.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile rot(block.filePath(e)
                  + QStringLiteral("/queue/rotational"));
        if (!rot.open(QIODevice::ReadOnly)
            || QString::fromUtf8(rot.readAll()).trimmed()
                   != QStringLiteral("1"))
            continue;
        QFile control(block.filePath(e)
                      + QStringLiteral("/device/power/control"));
        if (!control.open(QIODevice::ReadOnly)) continue;
        ++rotational;
        if (QString::fromUtf8(control.readAll()).trimmed()
                == QStringLiteral("auto"))
            ++autosuspend;
    }
    m_diskSleepKnown = rotational > 0;
    m_diskSleep = rotational > 0 && autosuspend == rotational;
}
void SettingsBackend::setDiskSleep(bool on) {
    if (m_wiredBusy) return;
    QDir block(sysRootDir() + QStringLiteral("/block"));
    QStringList powerDirs;
    for (const QString& e :
         block.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile rot(block.filePath(e)
                  + QStringLiteral("/queue/rotational"));
        if (!rot.open(QIODevice::ReadOnly)
            || QString::fromUtf8(rot.readAll()).trimmed()
                   != QStringLiteral("1"))
            continue;
        const QString dir = block.filePath(e)
            + QStringLiteral("/device/power");
        if (QFile::exists(dir + QStringLiteral("/control")))
            powerDirs.append(dir);
    }
    if (powerDirs.isEmpty()) {
        wiredFail(tr("No rotational hard disk was found, so there "
                     "is nothing to put to sleep. SSDs manage "
                     "their own power states."));
        return;
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    // Runtime power management: control=auto lets the disk spin
    // down after the autosuspend delay; control=on keeps it
    // spinning. Paths are enumerated from sysfs, never typed.
    QStringList args = {QStringLiteral("sh"), QStringLiteral("-c"),
        on ? QStringLiteral(
                 "for d in \"$@\"; do echo auto > \"$d/control\" || "
                 "exit 1; echo 30000 > "
                 "\"$d/autosuspend_delay_ms\" 2>/dev/null || true; "
                 "done")
           : QStringLiteral(
                 "for d in \"$@\"; do echo on > \"$d/control\" || "
                 "exit 1; done"),
        QStringLiteral("sh")};
    args += powerDirs;
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, on](const CmdResult& r) {
        m_wiredBusy = false;
        readDiskSleepState();
        if (!r.ok)
            m_wiredError = r.error;
        else if (!m_diskSleepKnown || m_diskSleep != on)
            m_wiredError = tr(
                "Hard-disk sleep was turned %1, but sysfs still "
                "reports runtime power management %2.")
                .arg(on ? tr("on") : tr("off"),
                     m_diskSleepKnown
                         ? (m_diskSleep ? tr("on") : tr("off"))
                         : tr("unknown"));
        emit wiredChanged();
    });
}

void SettingsBackend::refreshEnergySchedule() {
    readEnergySchedule();
    readDiskSleepState();
    emit wiredChanged();
    // The power-schedule action must match its timer: if the
    // timer was disabled outside Settings, the row settles to Off
    // instead of claiming a schedule that will not fire.
    readUnitEnabled(QStringLiteral("glass-power-schedule.timer"),
                    true, [this](bool known, bool on) {
        if (known && !on
            && m_powerAction != QStringLiteral("Off")) {
            m_powerAction = QStringLiteral("Off");
            prefSet(QStringLiteral("glass-settings-team1"),
                    QStringLiteral("energy-schedule-then"),
                    m_powerAction);
            emit wiredChanged();
        }
    });
}
void SettingsBackend::readEnergySchedule() {
    auto pref = [this](const QString& key, const QString& fallback,
                       const QStringList& allowed) {
        const QString v = prefGet(
            QStringLiteral("glass-settings-team1"), key, fallback)
            .toString();
        return allowed.contains(v) ? v : fallback;
    };
    m_wakeDays = pref(QStringLiteral("energy-schedule-wake-on"),
                      QStringLiteral("Weekdays"),
                      {QStringLiteral("Weekdays"),
                       QStringLiteral("Every day"),
                       QStringLiteral("Weekends")});
    m_wakeTime = pref(QStringLiteral("energy-schedule-wake-time"),
                      QStringLiteral("07:00"),
                      {QStringLiteral("06:00"),
                       QStringLiteral("07:00"),
                       QStringLiteral("08:00"),
                       QStringLiteral("09:00"),
                       QStringLiteral("12:00"),
                       QStringLiteral("18:00"),
                       QStringLiteral("20:00"),
                       QStringLiteral("22:00")});
    m_powerAction = pref(QStringLiteral("energy-schedule-then"),
                         QStringLiteral("Off"),
                         {QStringLiteral("Off"),
                          QStringLiteral("Sleep"),
                          QStringLiteral("Restart"),
                          QStringLiteral("Shut Down")});
    m_powerTime = pref(QStringLiteral("energy-schedule-time"),
                       QStringLiteral("23:00"),
                       {QStringLiteral("22:00"),
                        QStringLiteral("23:00"),
                        QStringLiteral("00:00"),
                        QStringLiteral("01:00"),
                        QStringLiteral("06:00"),
                        QStringLiteral("07:00"),
                        QStringLiteral("08:00")});
    QFile alarm(sysRootDir()
                + QStringLiteral("/class/rtc/rtc0/wakealarm"));
    m_wakeOn = false;
    if (!alarm.exists()) {
        m_wakeSchedule = tr("No RTC wake alarm on this computer");
        return;
    }
    qint64 epoch = 0;
    if (alarm.open(QIODevice::ReadOnly))
        epoch = QString::fromUtf8(alarm.readAll()).trimmed()
                    .toLongLong();
    if (epoch > QDateTime::currentSecsSinceEpoch()) {
        m_wakeOn = true;
        m_wakeSchedule = tr("Next wake %1").arg(
            QDateTime::fromSecsSinceEpoch(epoch)
                .toString(QStringLiteral("ddd d MMM HH:mm")));
    } else {
        m_wakeSchedule = tr("No wake alarm set");
    }
}
static QDateTime nextWakeSlot(const QString& days,
                              const QString& time) {
    const QTime t = QTime::fromString(time, QStringLiteral("HH:mm"));
    QDateTime slot(QDate::currentDate(), t);
    for (int add = 0; add < 8; ++add) {
        const QDateTime cand = slot.addDays(add);
        const int dow = cand.date().dayOfWeek(); // Mon=1..Sun=7
        const bool match =
            days == QStringLiteral("Every day")
            || (days == QStringLiteral("Weekdays") && dow <= 5)
            || (days == QStringLiteral("Weekends") && dow >= 6);
        if (match && cand > QDateTime::currentDateTime())
            return cand;
    }
    return slot.addDays(1);
}
void SettingsBackend::armWakeSchedule() {
    readEnergySchedule();
    const QDateTime slot = nextWakeSlot(m_wakeDays, m_wakeTime);
    const qint64 epoch = slot.toSecsSinceEpoch();
    if (m_wiredBusy) return;
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    run(QStringLiteral("pkexec"),
        {exeOr(QStringLiteral("rtcwake")), QStringLiteral("-m"),
         QStringLiteral("no"), QStringLiteral("-t"),
         QString::number(epoch)},
        120000, kPkexecHint,
        [this, epoch](const CmdResult& r) {
        m_wiredBusy = false;
        readEnergySchedule();
        QFile alarm(sysRootDir()
                    + QStringLiteral("/class/rtc/rtc0/wakealarm"));
        qint64 got = 0;
        if (alarm.open(QIODevice::ReadOnly))
            got = QString::fromUtf8(alarm.readAll()).trimmed()
                      .toLongLong();
        if (!r.ok)
            m_wiredError = r.error;
        else if (got != epoch)
            m_wiredError = tr(
                "The wake alarm was set for %1, but the RTC "
                "reports %2.")
                .arg(QDateTime::fromSecsSinceEpoch(epoch)
                         .toString(QStringLiteral("ddd d MMM HH:mm")),
                     got > 0
                         ? QDateTime::fromSecsSinceEpoch(got)
                               .toString(
                                   QStringLiteral("ddd d MMM HH:mm"))
                         : tr("no alarm"));
        emit wiredChanged();
    });
}
void SettingsBackend::setWakeSchedule(bool on) {
    if (!on) {
        const QString path = sysRootDir()
            + QStringLiteral("/class/rtc/rtc0/wakealarm");
        if (!QFile::exists(path)) {
            wiredFail(tr("No RTC wake alarm on this computer, so "
                         "there is nothing to clear."));
            return;
        }
        if (m_wiredBusy) return;
        m_wiredBusy = true;
        m_wiredError.clear();
        emit wiredChanged();
        run(QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             QStringLiteral("echo 0 > \"$1\""), QStringLiteral("sh"),
             path},
            120000, kPkexecHint, [this](const CmdResult& r) {
            m_wiredBusy = false;
            readEnergySchedule();
            if (!r.ok)
                m_wiredError = r.error;
            else if (m_wakeOn)
                m_wiredError = tr(
                    "The wake alarm was cleared, but the RTC "
                    "still reports %1.").arg(m_wakeSchedule);
            emit wiredChanged();
        });
        return;
    }
    armWakeSchedule();
}
void SettingsBackend::setWakeScheduleDays(const QString& label) {
    static const QStringList allowed = {
        QStringLiteral("Weekdays"), QStringLiteral("Every day"),
        QStringLiteral("Weekends")};
    if (!allowed.contains(label)) {
        wiredFail(tr("Not a wake schedule this pane offers: %1")
                      .arg(label));
        return;
    }
    prefSet(QStringLiteral("glass-settings-team1"),
            QStringLiteral("energy-schedule-wake-on"), label);
    readEnergySchedule();
    emit wiredChanged();
    if (m_wakeOn) armWakeSchedule(); // re-arm to the new slot
}
void SettingsBackend::setWakeScheduleTime(const QString& label) {
    static const QStringList allowed = {
        QStringLiteral("06:00"), QStringLiteral("07:00"),
        QStringLiteral("08:00"), QStringLiteral("09:00"),
        QStringLiteral("12:00"), QStringLiteral("18:00"),
        QStringLiteral("20:00"), QStringLiteral("22:00")};
    if (!allowed.contains(label)) {
        wiredFail(tr("Not a wake time this pane offers: %1")
                      .arg(label));
        return;
    }
    prefSet(QStringLiteral("glass-settings-team1"),
            QStringLiteral("energy-schedule-wake-time"), label);
    readEnergySchedule();
    emit wiredChanged();
    if (m_wakeOn) armWakeSchedule();
}
void SettingsBackend::setPowerScheduleAction(const QString& label) {
    static const QStringList allowed = {
        QStringLiteral("Off"), QStringLiteral("Sleep"),
        QStringLiteral("Restart"), QStringLiteral("Shut Down")};
    if (!allowed.contains(label)) {
        wiredFail(tr("Not a power schedule this pane offers: %1")
                      .arg(label));
        return;
    }
    readEnergySchedule();
    applyPowerSchedule(label, m_powerTime);
}
void SettingsBackend::setPowerScheduleTime(const QString& label) {
    static const QStringList allowed = {
        QStringLiteral("22:00"), QStringLiteral("23:00"),
        QStringLiteral("00:00"), QStringLiteral("01:00"),
        QStringLiteral("06:00"), QStringLiteral("07:00"),
        QStringLiteral("08:00")};
    if (!allowed.contains(label)) {
        wiredFail(tr("Not a power-schedule time this pane offers: "
                     "%1").arg(label));
        return;
    }
    readEnergySchedule();
    applyPowerSchedule(m_powerAction, label);
}
void SettingsBackend::applyPowerSchedule(const QString& action,
                                         const QString& time) {
    if (m_wiredBusy) return;
    const QString verb =
        action == QStringLiteral("Sleep")
            ? QStringLiteral("suspend")
        : action == QStringLiteral("Restart")
            ? QStringLiteral("reboot")
        : action == QStringLiteral("Shut Down")
            ? QStringLiteral("poweroff")
            : QString();
    const QString service =
        QStringLiteral("[Unit]\nDescription=Vision: scheduled "
                       "%1\n\n[Service]\nType=oneshot\n"
                       "ExecStart=%2 %3\n")
            .arg(action.toLower(),
                 exeOr(QStringLiteral("systemctl")),
                 verb.isEmpty() ? QStringLiteral("true") : verb);
    const QString timer =
        QStringLiteral("[Unit]\nDescription=Vision: daily power "
                       "schedule\n\n[Timer]\n"
                       "OnCalendar=*-*-* %1:00\n\n[Install]\n"
                       "WantedBy=timers.target\n").arg(time);
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    setUserUnitTimer(QStringLiteral("glass-power-schedule.timer"),
                     service, timer, !verb.isEmpty(),
                     [this, action, time](const QString& setError) {
        readUnitEnabled(
            QStringLiteral("glass-power-schedule.timer"), true,
            [this, action, time, setError](bool known, bool on) {
            m_wiredBusy = false;
            const bool wantOn = action != QStringLiteral("Off");
            if (!setError.isEmpty()) {
                m_wiredError = setError;
            } else if (!known || on != wantOn) {
                m_wiredError = tr(
                    "The power schedule was set to %1, but its "
                    "timer still reports %2.")
                    .arg(action,
                         known ? (on ? tr("enabled")
                                     : tr("disabled"))
                               : tr("unknown"));
            } else {
                // Only a confirmed timer earns the stored spec.
                prefSet(QStringLiteral("glass-settings-team1"),
                        QStringLiteral("energy-schedule-then"),
                        action);
                prefSet(QStringLiteral("glass-settings-team1"),
                        QStringLiteral("energy-schedule-time"), time);
            }
            readEnergySchedule();
            emit wiredChanged();
        });
    });
}

void SettingsBackend::refreshFirewallApps() {
    if (m_firewallBusy) return;
    m_firewallBusy = true;
    emit connectChanged();
    readFirewallApps([this] {
        m_firewallBusy = false;
        emit connectChanged();
    });
}
void SettingsBackend::readFirewallApps(std::function<void()> done) {
    // Caller owns m_firewallBusy. Listening sockets from ss (own
    // processes always; other users' need privileges ss does not
    // have here, so those rows show the port without an app name
    // rather than a guessed one) crossed with the firewalld
    // default zone's open ports.
    run(QStringLiteral("firewall-cmd"),
        {QStringLiteral("--get-default-zone")}, 8000,
        QStringLiteral("Install firewalld for per-app firewall "
                       "rules."),
        [this, done](const CmdResult& r) {
        const QString zone = r.out.trimmed();
        if (!r.ok || zone.isEmpty()) {
            m_fwAppRules.clear();
            m_firewallError = r.ok
                ? tr("firewalld did not report a default zone, so "
                     "per-app rules cannot be read. Is firewalld "
                     "running?")
                : r.error;
            if (done) done();
            return;
        }
        m_firewallZone = zone;
        run(QStringLiteral("firewall-cmd"),
            {QStringLiteral("--zone=%1").arg(zone),
             QStringLiteral("--list-ports")},
            8000,
            QStringLiteral("Install firewalld for per-app "
                           "firewall rules."),
            [this, done](const CmdResult& r2) {
            if (!r2.ok) {
                m_fwAppRules.clear();
                m_firewallError = r2.error;
                if (done) done();
                return;
            }
            QSet<QString> open;
            for (const QString& tok :
                 r2.out.simplified().split(QLatin1Char(' '),
                                           Qt::SkipEmptyParts))
                open.insert(tok);
            run(QStringLiteral("ss"),
                {QStringLiteral("-tulnp")}, 8000,
                QStringLiteral("Install iproute2 (it is in the "
                               "base system) to list listening "
                               "apps."),
                [this, done, open](const CmdResult& r3) {
                if (!r3.ok) {
                    m_fwAppRules.clear();
                    m_firewallError = r3.error;
                    if (done) done();
                    return;
                }
                QMap<QString, QVariantMap> byKey;
                static const QRegularExpression procRe(
                    QStringLiteral(
                        "users:\\(\\(\\\"([^\\\"]+)\\\""));
                for (const QString& line :
                     r3.out.split(QLatin1Char('\n'),
                                  Qt::SkipEmptyParts)) {
                    const QStringList f =
                        line.simplified().split(QLatin1Char(' '));
                    if (f.size() < 5) continue;
                    const QString proto = f.at(0).toLower();
                    if (proto != QStringLiteral("tcp")
                        && proto != QStringLiteral("udp"))
                        continue;
                    if (proto == QStringLiteral("tcp")
                        && f.at(1) != QStringLiteral("LISTEN"))
                        continue;
                    const QString local = f.at(4);
                    const int colon = local.lastIndexOf(
                        QLatin1Char(':'));
                    if (colon < 0) continue;
                    const QString addr = local.left(colon);
                    bool portOk = false;
                    const int port =
                        local.mid(colon + 1).toInt(&portOk);
                    if (!portOk || port <= 0 || port > 65535)
                        continue;
                    // Loopback-only listeners are not reachable
                    // from the network; a firewall toggle for
                    // them would claim an effect it cannot have.
                    if (addr.startsWith(QStringLiteral("127."))
                        || addr == QStringLiteral("[::1]")
                        || addr == QStringLiteral("::1"))
                        continue;
                    const QString key =
                        QString::number(port) + QLatin1Char('/')
                        + proto;
                    if (byKey.contains(key)) continue;
                    const auto pm = procRe.match(line);
                    QVariantMap m;
                    m[QStringLiteral("app")] = pm.hasMatch()
                        ? pm.captured(1)
                        : tr("Unknown app");
                    m[QStringLiteral("port")] = port;
                    m[QStringLiteral("proto")] = proto;
                    m[QStringLiteral("allowed")] =
                        open.contains(key);
                    byKey[key] = m;
                }
                QVariantList rows;
                for (auto it = byKey.begin(); it != byKey.end();
                     ++it)
                    rows.append(it.value());
                std::sort(rows.begin(), rows.end(),
                          [](const QVariant& a, const QVariant& b) {
                    const QVariantMap ma = a.toMap(), mb = b.toMap();
                    const int cmp = ma[QStringLiteral("app")]
                        .toString().compare(
                            mb[QStringLiteral("app")].toString(),
                            Qt::CaseInsensitive);
                    if (cmp != 0) return cmp < 0;
                    return ma[QStringLiteral("port")].toInt()
                        < mb[QStringLiteral("port")].toInt();
                });
                m_fwAppRules = rows;
                m_firewallError.clear();
                if (done) done();
            });
        });
    });
}
void SettingsBackend::setFirewallAppAllowed(int port,
                                            const QString& proto,
                                            bool on) {
    if (m_firewallBusy) return;
    if (port <= 0 || port > 65535
        || (proto != QStringLiteral("tcp")
            && proto != QStringLiteral("udp"))) {
        m_firewallError = tr("Not a listening port this pane "
                             "offers: %1/%2").arg(port).arg(proto);
        emit connectChanged();
        return;
    }
    m_firewallBusy = true;
    m_firewallError.clear();
    emit connectChanged();
    const QString spec = QString::number(port) + QLatin1Char('/')
        + proto;
    auto settle = [this, spec, on](const QString& setError) {
        readFirewallApps([this, spec, on, setError] {
            m_firewallBusy = false;
            if (!setError.isEmpty()) {
                m_firewallError = setError;
            } else {
                bool found = false, allowed = false;
                for (const QVariant& v : m_fwAppRules) {
                    const QVariantMap m = v.toMap();
                    if (QString::number(
                            m[QStringLiteral("port")].toInt())
                            + QLatin1Char('/')
                            + m[QStringLiteral("proto")].toString()
                        == spec) {
                        found = true;
                        allowed =
                            m[QStringLiteral("allowed")].toBool();
                    }
                }
                if (found && allowed != on)
                    m_firewallError = tr(
                        "Port %1 was %2, but firewalld still "
                        "reports it %3.")
                        .arg(spec,
                             on ? tr("allowed") : tr("blocked"),
                             allowed ? tr("allowed")
                                     : tr("blocked"));
            }
            emit connectChanged();
        });
    };
    run(QStringLiteral("firewall-cmd"),
        {QStringLiteral("--get-default-zone")}, 8000,
        QStringLiteral("Install firewalld for per-app firewall "
                       "rules."),
        [this, spec, on, settle](const CmdResult& r) {
        const QString zone = r.out.trimmed();
        if (!r.ok || zone.isEmpty()) {
            settle(r.ok ? tr("firewalld did not report a default "
                             "zone. Is firewalld running?")
                        : r.error);
            return;
        }
        run(QStringLiteral("firewall-cmd"),
            {QStringLiteral("--zone=%1").arg(zone),
             QStringLiteral("--list-ports")},
            8000,
            QStringLiteral("Install firewalld for per-app "
                           "firewall rules."),
            [this, zone, spec, on, settle](const CmdResult& r2) {
            if (!r2.ok) { settle(r2.error); return; }
            const bool already =
                r2.out.simplified()
                    .split(QLatin1Char(' '), Qt::SkipEmptyParts)
                    .contains(spec);
            if (already == on) { settle(QString()); return; }
            const QString verb = on
                ? QStringLiteral("--add-port=%1").arg(spec)
                : QStringLiteral("--remove-port=%1").arg(spec);
            // Runtime+permanent in ONE pkexec: one prompt.
            run(QStringLiteral("pkexec"),
                {QStringLiteral("sh"), QStringLiteral("-c"),
                 QStringLiteral("firewall-cmd --zone=\"$1\" \"$2\" && "
                                "firewall-cmd --permanent "
                                "--zone=\"$1\" \"$2\""),
                 QStringLiteral("sh"), zone, verb},
                120000,
                QStringLiteral("Install firewalld for per-app "
                               "firewall rules."),
                [settle](const CmdResult& r3) {
                    settle(r3.ok ? QString() : r3.error);
                });
        });
    });
}

void SettingsBackend::refreshSecurityExtras() {
    readSecurityExtras({});
}
void SettingsBackend::readSecurityExtras(std::function<void()> done) {
    // Admin polkit markers + USB default are sync file reads.
    {
        QVariantMap m{{QStringLiteral("known"), true},
                      {QStringLiteral("prefs"), false},
                      {QStringLiteral("updates"), false}};
        QFile f(etcRootDir() + QStringLiteral(
                    "/polkit-1/rules.d/49-vision-admin.rules"));
        if (f.exists()) {
            if (f.open(QIODevice::ReadOnly)) {
                const QString text =
                    QString::fromUtf8(f.readAll());
                m[QStringLiteral("prefs")] = text.contains(
                    QStringLiteral("// vision-admin-check: prefs"));
                m[QStringLiteral("updates")] = text.contains(
                    QStringLiteral(
                        "// vision-admin-check: updates"));
            } else {
                m[QStringLiteral("known")] = false;
            }
        }
        m_adminChecks = m;
    }
    {
        QDir usb(sysRootDir() + QStringLiteral("/bus/usb/devices"));
        int buses = 0, allow = 0;
        for (const QString& e :
             usb.entryList({QStringLiteral("usb*")},
                           QDir::Dirs | QDir::NoDotAndDotDot)) {
            QFile f(usb.filePath(e)
                    + QStringLiteral("/authorized_default"));
            if (!f.open(QIODevice::ReadOnly)) continue;
            ++buses;
            if (QString::fromUtf8(f.readAll()).trimmed()
                    == QStringLiteral("1"))
                ++allow;
        }
        m_usbBusCount = buses;
        m_usbAccessories = buses == 0 ? tr("Unknown")
            : allow == buses ? tr("Allow")
            : allow == 0 ? tr("Deny")
                         : tr("Mixed");
    }
    readRestrictions();
    readAskToBuy();
    readCrashReports();
    readJournalStorage();
    readDowntimeSpec();
    readAppSource();
    readStoreContent();
    readAppLimitSpec();
    readCommLimitsSpec();
    readLoginAccessibility();
    readDeviceProfiles();
    readLockdownState();
    readTrackerBlock();
    readScreenTimeLock();
    readEnergyByApp();
    readUnitEnabled(QStringLiteral("glass-downtime.timer"), true,
                    [this, done](bool known, bool on) {
        m_downtime[QStringLiteral("known")] = known;
        m_downtime[QStringLiteral("on")] = on;
        readUnitEnabled(QStringLiteral("glass-app-limit.timer"),
                        true,
                        [this, done](bool knownA, bool onA) {
            m_appLimit[QStringLiteral("known")] = knownA;
            m_appLimit[QStringLiteral("on")] = onA;
        readUnitEnabled(QStringLiteral("glass-comm-limits.timer"),
                        true,
                        [this, done](bool knownC, bool onC) {
            m_commLimits[QStringLiteral("known")] = knownC;
            m_commLimits[QStringLiteral("on")] = onC;
        readGuestSharedFolders([this, done] {
            readUnitEnabled(
                QStringLiteral("glass-background-updates.timer"),
                false, [this, done](bool known2, bool on2) {
                m_bgUpdatesKnown = known2;
                m_bgUpdates = on2;
                readUnitEnabled(
                    QStringLiteral(
                        "glass-signed-auto-allow.timer"),
                    false, [this, done](bool known3, bool on3) {
                    m_signedAutoAllowKnown = known3;
                    m_signedAutoAllow = on3;
                    readLuksRecovery([this, done] {
                        emit wiredChanged();
                        emit usersChanged();
                        emit networkChanged();
                        emit connectChanged();
                        if (done) done();
                    });
                });
            });
        });
        });
        });
    });
}
void SettingsBackend::setBackgroundUpdates(bool on) {
    if (m_wiredBusy) return;
    // No snapper requirement (Pratik Dec 20: useless safety
    // checks hata do; updates are never blocked). The snapshot
    // in the service is best-effort only.
    if (on && trustedExe(QStringLiteral("pacman")).isEmpty()) {
        wiredFail(tr("pacman is not installed, so background "
                     "updates cannot run."));
        return;
    }
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision background system update\n"
        "After=network-online.target\n"
        "Wants=network-online.target\n\n"
        "[Service]\nType=oneshot\n"
        "ExecStart=/bin/sh -c \"%1 -c root create --description "
        "'Vision background update' || true; %2 -Syu --noconfirm\"\n")
        .arg(exeOr(QStringLiteral("snapper")),
             exeOr(QStringLiteral("pacman")));
    const QString timer = QStringLiteral(
        "[Unit]\nDescription=Vision weekly background update\n\n"
        "[Timer]\nOnCalendar=weekly\nPersistent=true\n"
        "RandomizedDelaySec=1h\n\n"
        "[Install]\nWantedBy=timers.target\n");
    const QString destDir = etcRootDir()
        + QStringLiteral("/systemd/system");
    // Batch76: systemctl travels as a trusted absolute path
    // into the root shell (never a bare name it resolves),
    // the off path requires rm + daemon-reload success
    // (disable exit alone is not required: disabling an
    // already-absent timer fails, but the verified end state
    // below is what counts), and system is-active is verified
    // after pkexec -- pkexec exit + is-enabled alone read a
    // dead timer clean on and a still-running timer clean off.
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        wiredFail(tr("systemctl is not installed, so "
                     "background updates cannot be changed."));
        return;
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    QStringList args;
    if (on) {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            kRootInstallFn + QStringLiteral(
                "vi \"$3/glass-background-updates.service\" "
                "0644 \"$1\" && "
                "vi \"$3/glass-background-updates.timer\" "
                "0644 \"$2\" && "
                "\"$4\" daemon-reload && "
                "\"$4\" enable --now "
                "glass-background-updates.timer"),
            QStringLiteral("sh"), service, timer, destDir,
            systemctl};
    } else {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            QStringLiteral(
                "\"$2\" disable --now "
                "glass-background-updates.timer; "
                "rm -f \"$1/glass-background-updates.service\" "
                "\"$1/glass-background-updates.timer\"; "
                "r=$?; \"$2\" daemon-reload; l=$?; "
                "[ \"$r\" -eq 0 ] && [ \"$l\" -eq 0 ]"),
            QStringLiteral("sh"), destDir, systemctl};
    }
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, on](const CmdResult& r) {
        if (!r.ok) {
            const QString setError = r.error;
            readSecurityExtras([this, setError] {
                m_wiredBusy = false;
                m_wiredError = setError;
                emit wiredChanged();
            });
            return;
        }
        verifySystemUnitSwitch(
            QStringLiteral("glass-background-updates.timer"),
            on, tr("Background updates"),
            [this, on](const QString& verifyError) {
        const QString setError = verifyError;
        readSecurityExtras([this, on, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (!m_bgUpdatesKnown || m_bgUpdates != on)
                m_wiredError = tr(
                    "Background updates were turned %1, but "
                    "their timer still reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_bgUpdatesKnown
                             ? (m_bgUpdates ? tr("enabled")
                                            : tr("disabled"))
                             : tr("unknown"));
            emit wiredChanged();
        });
            });
    });
}
void SettingsBackend::setSystemTimer(
        const QString& base, const QString& service,
        const QString& timer, bool on,
        std::function<void(const QString&)> done,
        const QString& label) {
    const QString destDir = etcRootDir()
        + QStringLiteral("/systemd/system");
    // Batch76: same as setBackgroundUpdates -- trusted
    // absolute systemctl into the root shell, off requires
    // rm + daemon-reload success, and system is-active is
    // verified after pkexec (never clean on pkexec exit +
    // is-enabled alone).
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        done(tr("systemctl is not installed, so this "
                "automatic-update timer cannot be changed."));
        return;
    }
    QStringList args;
    if (on) {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            kRootInstallFn + QStringLiteral(
                "vi \"$3/$4.service\" 0644 \"$1\" "
                "&& vi \"$3/$4.timer\" 0644 \"$2\" "
                "&& \"$5\" daemon-reload "
                "&& \"$5\" enable --now \"$4.timer\""),
            QStringLiteral("sh"), service, timer, destDir,
            base, systemctl};
    } else {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            QStringLiteral(
                "\"$3\" disable --now \"$2.timer\"; "
                "rm -f \"$1/$2.service\" "
                "\"$1/$2.timer\"; r=$?; "
                "\"$3\" daemon-reload; l=$?; "
                "[ \"$r\" -eq 0 ] && [ \"$l\" -eq 0 ]"),
            QStringLiteral("sh"), destDir, base, systemctl};
    }
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, base, on, label, done](const CmdResult& r) {
        if (!r.ok) { done(r.error); return; }
        verifySystemUnitSwitch(base + QStringLiteral(".timer"),
                               on, label, done);
    });
}

void SettingsBackend::setUpdateAutomation(const QString& kind,
                                          bool on) {
    if (kind != QStringLiteral("download")
        && kind != QStringLiteral("installSystem")
        && kind != QStringLiteral("installApps")
        && kind != QStringLiteral("securityResponses")) {
        wiredFail(tr("Not an automatic-update kind: %1")
                      .arg(kind));
        return;
    }
    if (m_wiredBusy) return;
    const QString dailyTimer = QStringLiteral(
        "[Timer]\nOnCalendar=daily\nPersistent=true\n"
        "RandomizedDelaySec=1h\n\n[Install]\n"
        "WantedBy=timers.target\n");
    auto settle = [this, kind, on](const QString& setError) {
        readWired([this, kind, on, setError] {
            m_wiredBusy = false;
            const bool now = kind == QStringLiteral("download")
                    ? m_updateDownload
                : kind == QStringLiteral("installSystem")
                    ? m_updateInstallSystem
                : kind == QStringLiteral("securityResponses")
                    ? m_updateSecurityResponses
                    : m_updateInstallApps;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (now != on)
                m_wiredError = tr(
                    "Automatic updates (%1) were turned %2, "
                    "but their timer still reports %3.")
                    .arg(kind, on ? tr("on") : tr("off"),
                         now ? tr("enabled") : tr("disabled"));
            emit wiredChanged();
        });
    };
    if (kind == QStringLiteral("installApps")) {
        if (on && trustedExe(QStringLiteral("flatpak")).isEmpty()) {
            wiredFail(tr("Flatpak is not installed, so app "
                         "updates cannot run automatically."));
            return;
        }
        const QString service = QStringLiteral(
            "[Unit]\nDescription=Vision: update Flatpak "
            "apps\nAfter=network-online.target\n\n"
            "[Service]\nType=oneshot\n"
            "UnsetEnvironment=FLATPAK_USER_DIR FLATPAK_SYSTEM_DIR FLATPAK_CONFIG_DIR FLATPAK_RUN_DIR FLATPAK_SYSTEM_CACHE_DIR XDG_DATA_HOME\n"
            "Environment=HOME=%h\n"
            "ExecStart=%1 update --user -y\n")
            .arg(exeOr(QStringLiteral("flatpak")));
        const QString timer = QStringLiteral(
            "[Unit]\nDescription=Vision: daily app "
            "updates\n\n") + dailyTimer;
        m_wiredBusy = true;
        m_wiredError.clear();
        emit wiredChanged();
        setUserUnitTimer(
            QStringLiteral("glass-update-apps.timer"),
            service, timer, on, settle,
            tr("Automatic app updates"));
        return;
    }
    if (kind == QStringLiteral("securityResponses")) {
        // Firmware security updates via fwupd. Arch packages
        // have no security-only channel (install system covers
        // them); this timer only refreshes LVFS metadata and
        // installs firmware updates fwupd offers.
        if (on && trustedExe(QStringLiteral("fwupdmgr")).isEmpty()) {
            wiredFail(tr("fwupd is not installed, so firmware "
                         "security updates cannot run "
                         "automatically."));
            return;
        }
        const QString service = QStringLiteral(
            "[Unit]\nDescription=Vision: firmware security "
            "updates\nAfter=network-online.target\n"
            "Wants=network-online.target\n\n"
            "[Service]\nType=oneshot\n"
            "ExecStart=/bin/sh -c \"%1 refresh --force; "
            "%1 update -y\"\n")
            .arg(exeOr(QStringLiteral("fwupdmgr")));
        const QString timer = QStringLiteral(
            "[Unit]\nDescription=Vision: daily firmware "
            "security updates\n\n") + dailyTimer;
        m_wiredBusy = true;
        m_wiredError.clear();
        emit wiredChanged();
        setSystemTimer(
            QStringLiteral("glass-security-responses"),
            service, timer, on, settle,
            tr("Firmware security updates"));
        return;
    }
    if (on && trustedExe(QStringLiteral("pacman")).isEmpty()) {
        wiredFail(tr("pacman is not installed, so system "
                     "updates cannot run automatically."));
        return;
    }
    const bool download = kind == QStringLiteral("download");
    // No snapper requirement (Pratik Dec 20): automatic updates
    // are never blocked by a missing/failed snapshot; the
    // snapshot in the service is best-effort only.
    // Download-only never installs (-w); install tries a
    // snapshot first, exactly like Background security updates
    // but daily. Both are full pacman runs -- Arch has no
    // partial/security-only channel, the rows say so.
    // TimeoutStartSec=11400 matches the packaged units:
    // wait-retry 7200 + snapshot 120 + pacman 3600 + margin
    // (backend batch110; a waited run must not be killed
    // mid-transaction). Script-backed, never raw pacman
    // (Pratik VM Dec 21
    // 23:10 IST): glass-auto-update yields to a manual
    // pacman, cleans stale db.lck, hard-times-out, and
    // writes visible status. Raw -Syu here held the lock
    // invisibly and blocked his own update.
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision: %1 system "
        "updates\nAfter=network-online.target\n"
        "Wants=network-online.target\n\n"
        "[Service]\nType=oneshot\n"
        "ExecStart=/usr/lib/glassos/glass-auto-update %2\n"
        "TimeoutStartSec=11400\nNice=10\n"
        "IOSchedulingClass=idle\n")
        .arg(download ? QStringLiteral("download")
                      : QStringLiteral("install"),
             download ? QStringLiteral("download")
                      : QStringLiteral("install"));
    // No Persistent calendar catch-up at boot (that fired
    // pacman immediately on first boot); daily from boot+20m.
    const QString timer = QStringLiteral(
        "[Unit]\nDescription=Vision: daily %1 system "
        "updates\n\n[Timer]\nOnBootSec=20min\n"
        "OnUnitInactiveSec=24h\nRandomizedDelaySec=30min\n"
        "AccuracySec=1h\n\n[Install]\n"
        "WantedBy=timers.target\n")
        .arg(download ? QStringLiteral("download")
                      : QStringLiteral("install"));
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    setSystemTimer(download
                       ? QStringLiteral("glass-update-download")
                       : QStringLiteral("glass-update-install"),
                   service, timer, on, settle,
                   download
                       ? tr("Automatic download of system "
                            "updates")
                       : tr("Automatic install of system "
                            "updates"));
}

void SettingsBackend::retryAutoUpdate() {
    if (m_wiredBusy) return;
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        wiredFail(tr("systemctl is not installed, so the "
                     "automatic update cannot be retried."));
        return;
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    // --no-block: the oneshot install can run for an hour;
    // Settings only queues it and re-reads the status file.
    run(QStringLiteral("pkexec"),
        {systemctl, QStringLiteral("start"),
         QStringLiteral("--no-block"),
         QStringLiteral("glass-update-install.service")},
        120000, kPkexecHint,
        [this](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readWired([this, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty())
                m_wiredError = setError;
            emit wiredChanged();
        });
    });
}

void SettingsBackend::setBetaUpdates(const QString& label) {
    const bool on =
        label == QStringLiteral("Arch testing repositories");
    if (!on && label != QStringLiteral("Off")) {
        wiredFail(tr("Not a beta-updates choice this pane "
                     "offers: %1").arg(label));
        return;
    }
    if (m_wiredBusy) return;
    const QString path = pacmanConfPath();
    QFile conf(path);
    if (!conf.open(QIODevice::ReadOnly)) {
        wiredFail(tr("pacman.conf is not readable at %1, so "
                     "testing repositories cannot be changed "
                     "from here.").arg(path));
        return;
    }
    const QString edited = betaUpdatesEdited(
        QString::fromUtf8(conf.readAll()), on);
    const QString want = on
        ? QStringLiteral("Arch testing repositories")
        : QStringLiteral("Off");
    if (betaUpdatesFromText(edited) != want) {
        wiredFail(tr("pacman.conf could not be edited into the "
                     "%1 state.").arg(label));
        return;
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    run(QStringLiteral("pkexec"), rootInstallArgs(edited, path),
        120000, kPkexecHint,
        [this, label, want](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readWired([this, label, want, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (m_betaUpdates != want)
                m_wiredError = tr(
                    "Beta updates were set to %1, but "
                    "pacman.conf still reports %2.")
                    .arg(label, m_betaUpdates);
            emit wiredChanged();
        });
    });
}

void SettingsBackend::setAdminCheck(const QString& key, bool on) {
    if (key != QStringLiteral("prefs")
        && key != QStringLiteral("updates")) {
        wiredFail(tr("Unknown administrator requirement: %1")
                      .arg(key));
        return;
    }
    if (m_wiredBusy) return;
    readSecurityExtras({});
    QVariantMap want = m_adminChecks;
    want[key] = on;
    // Only checked requirements get a rule; unchecked ones keep
    // the system default. Settings never weakens a default to YES.
    QString content = QStringLiteral(
        "// Managed by Vision Settings — administrator\n"
        "// requirements. Checked requirements demand\n"
        "// administrator authentication; without a rule the\n"
        "// system default applies.\n"
        "polkit.addRule(function(action, subject) {\n");
    bool any = false;
    if (want.value(QStringLiteral("prefs")).toBool()) {
        any = true;
        content += QStringLiteral(
            "    // vision-admin-check: prefs\n"
            // Narrow (Pratik Dec 23 unprompted dialogs): only
            // system-wide preference changes, only for a local
            // active session. Everyday actions -- NM connect/
            // autoconnect/own-settings, logind suspend/power,
            // udisks user mount -- must never prompt because
            // of this rule.
            "    if (!subject.local || !subject.active)\n"
            "        return;\n"
            "    var everyday = [\n"
            "        \"org.freedesktop.NetworkManager.enable-disable-network\",\n"
            "        \"org.freedesktop.NetworkManager.enable-disable-wifi\",\n"
            "        \"org.freedesktop.NetworkManager.enable-disable-wwan\",\n"
            "        \"org.freedesktop.NetworkManager.network-control\",\n"
            "        \"org.freedesktop.NetworkManager.settings.modify.own\",\n"
            "        \"org.freedesktop.login1.suspend\",\n"
            "        \"org.freedesktop.login1.hibernate\",\n"
            "        \"org.freedesktop.login1.power-off\",\n"
            "        \"org.freedesktop.login1.reboot\",\n"
            "        \"org.freedesktop.login1.lock-sessions\",\n"
            "        \"org.freedesktop.udisks2.filesystem-mount\",\n"
            "        \"org.freedesktop.udisks2.filesystem-mount-system\"];\n"
            "    if (everyday.indexOf(action.id) >= 0) return;\n"
            "    if (action.id.indexOf("
            "\"org.freedesktop.NetworkManager.settings.\") == 0 ||\n"
            "        action.id.indexOf("
            "\"org.freedesktop.timedate1.\") == 0 ||\n"
            "        action.id.indexOf("
            "\"org.freedesktop.hostname1.\") == 0 ||\n"
            "        action.id.indexOf("
            "\"org.freedesktop.locale1.\") == 0 ||\n"
            "        action.id.indexOf("
            "\"org.freedesktop.udisks2.\") == 0)\n"
            "        return polkit.Result.AUTH_ADMIN_KEEP;\n");
    }
    if (want.value(QStringLiteral("updates")).toBool()) {
        any = true;
        content += QStringLiteral(
            "    // vision-admin-check: updates\n"
            "    if (action.id == "
            "\"org.freedesktop.policykit.exec\" &&\n"
            "        action.lookup(\"program\") == "
            "\"/usr/bin/pacman\")\n"
            "        return polkit.Result.AUTH_ADMIN_KEEP;\n");
    }
    content += QStringLiteral("});\n");
    const QString dest = etcRootDir() + QStringLiteral(
        "/polkit-1/rules.d/49-vision-admin.rules");
    QStringList args;
    if (any) {
        args = rootInstallArgs(content, dest);
    } else {
        args = {QStringLiteral("rm"), QStringLiteral("-f"), dest};
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, key, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readSecurityExtras([this, key, on, setError] {
            m_wiredBusy = false;
            const bool settled =
                m_adminChecks.value(QStringLiteral("known"))
                        .toBool()
                && m_adminChecks.value(key).toBool() == on;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (!settled)
                m_wiredError = tr(
                    "The administrator requirement was turned "
                    "%1, but the polkit rules file does not "
                    "confirm it.").arg(on ? tr("on") : tr("off"));
            emit wiredChanged();
        });
    });
}
void SettingsBackend::setUsbAccessories(const QString& label) {
    if (label != QStringLiteral("Allow")
        && label != QStringLiteral("Deny")) {
        wiredFail(tr("Not an accessory policy this pane offers: "
                     "%1").arg(label));
        return;
    }
    if (m_wiredBusy) return;
    QDir usb(sysRootDir() + QStringLiteral("/bus/usb/devices"));
    QStringList paths;
    for (const QString& e :
         usb.entryList({QStringLiteral("usb*")},
                       QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString path = usb.filePath(e)
            + QStringLiteral("/authorized_default");
        if (QFile::exists(path)) paths.append(path);
    }
    if (paths.isEmpty()) {
        wiredFail(tr("No USB bus exposes authorized_default on "
                     "this computer, so the accessory policy "
                     "cannot be changed here."));
        return;
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    // One pkexec: Deny installs the persistence rule before
    // writing 0, Allow removes it before writing 1, so a
    // restart can neither resurrect Deny nor lose it.
    const bool deny = label == QStringLiteral("Deny");
    QStringList args = {QStringLiteral("sh"), QStringLiteral("-c"),
        deny ? QStringLiteral(
                   "mkdir -p \"$(dirname \"$2\")\" && "
                   "printf %s \"$3\" > \"$2\" && "
                   "v=\"$1\"; shift 3; for p in \"$@\"; do "
                   "echo \"$v\" > \"$p\" || exit 1; done")
             : QStringLiteral(
                   "rm -f \"$2\" && "
                   "v=\"$1\"; shift 3; for p in \"$@\"; do "
                   "echo \"$v\" > \"$p\" || exit 1; done"),
        QStringLiteral("sh"),
        deny ? QStringLiteral("0") : QStringLiteral("1"),
        usbDenyRulePath(), usbDenyRuleContent()};
    args += paths;
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, label, deny](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readSecurityExtras([this, label, deny, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (m_usbAccessories != label)
                m_wiredError = tr(
                    "Accessories were set to %1, but the USB "
                    "buses still report %2.")
                    .arg(label, m_usbAccessories);
            else if (deny && !usbDenyRuleInstalled())
                m_wiredError = tr(
                    "Accessories were set to Deny, but the "
                    "persistence rule %1 is missing, so Deny "
                    "would not survive a restart.")
                    .arg(usbDenyRulePath());
            else if (!deny && usbDenyRuleInstalled())
                m_wiredError = tr(
                    "Accessories were set to Allow, but the "
                    "Deny persistence rule %1 is still "
                    "installed, so a restart would hold new "
                    "accessories unauthorised again.")
                    .arg(usbDenyRulePath());
            emit wiredChanged();
        });
    });
}

void SettingsBackend::addUser(const QString& fullName,
                              const QString& account,
                              const QString& password) {
    static const QRegularExpression acctRe(
        QStringLiteral("^[a-z_][a-z0-9_-]{0,31}$"));
    if (!acctRe.match(account).hasMatch()) {
        m_usersError = tr(
            "Account names use lowercase letters, digits, - and "
            "_, starting with a letter or _.");
        emit usersChanged();
        return;
    }
    if (fullName.contains(QLatin1Char(':'))
        || fullName.contains(QLatin1Char('\n'))) {
        m_usersError = tr("The full name cannot contain : or a "
                          "line break.");
        emit usersChanged();
        return;
    }
    if (password.isEmpty() || password.contains(QLatin1Char('\n'))) {
        m_usersError = tr("Enter a password without a line break.");
        emit usersChanged();
        return;
    }
    if (m_usersBusy) return;
    m_usersBusy = true;
    m_usersError.clear();
    m_usersStatus.clear();
    emit usersChanged();
    // One pkexec: create the account, then set its password from
    // stdin (never argv, never a staged file root re-opens by a
    // user-writable pathname -- the old 0600 cache file could be
    // swapped/symlinked before the prompt and set an attacker's
    // password). chpasswd is the only stdin reader.
    run(QStringLiteral("pkexec"),
        {QStringLiteral("sh"), QStringLiteral("-c"),
         QStringLiteral(
             "\"$1\" -m -c \"$4\" \"$3\" && \"$2\""),
         QStringLiteral("sh"),
         exeOr(QStringLiteral("useradd")),
         exeOr(QStringLiteral("chpasswd")),
         account, fullName},
        120000, kPkexecHint,
        [this, account](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        run(QStringLiteral("getent"),
            {QStringLiteral("passwd"), account}, 8000,
            QStringLiteral("Install glibc (getent) to list "
                           "accounts."),
            [this, account, setError](const CmdResult& r2) {
            m_usersBusy = false;
            const bool exists = r2.ok
                && r2.out.startsWith(account + QLatin1Char(':'));
            if (!setError.isEmpty())
                m_usersError = exists
                    ? tr("Account %1 exists, but setting it up "
                         "failed: %2").arg(account, setError)
                    : setError;
            else if (!exists)
                m_usersError = tr(
                    "Account %1 was created, but getent does "
                    "not list it yet.").arg(account);
            else
                m_usersStatus = tr("Account %1 created.")
                                    .arg(account);
            emit usersChanged();
            refreshUsers();
        });
    }, (account + QLatin1Char(':') + password + QLatin1Char('\n'))
           .toUtf8());
}
void SettingsBackend::changePassword(const QString& password) {
    if (password.isEmpty() || password.contains(QLatin1Char('\n'))) {
        m_usersError = tr("Enter a password without a line break.");
        emit usersChanged();
        return;
    }
    if (m_usersBusy) return;
    const QString me = userName();
    m_usersBusy = true;
    m_usersError.clear();
    m_usersStatus.clear();
    emit usersChanged();
    // Password on stdin only (see addUser).
    run(QStringLiteral("pkexec"),
        {exeOr(QStringLiteral("chpasswd"))},
        120000, kPkexecHint,
        [this, me](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        run(QStringLiteral("getent"),
            {QStringLiteral("passwd"), me}, 8000,
            QStringLiteral("Install glibc (getent) to list "
                           "accounts."),
            [this, me, setError](const CmdResult& r2) {
            m_usersBusy = false;
            if (!setError.isEmpty())
                m_usersError = setError;
            else if (!r2.ok
                     || !r2.out.startsWith(me + QLatin1Char(':')))
                m_usersError = tr(
                    "The password was changed, but getent does "
                    "not list %1.").arg(me);
            else
                m_usersStatus = tr("Password changed for %1.")
                                    .arg(me);
            emit usersChanged();
            refreshUsers();
        });
    }, (me + QLatin1Char(':') + password + QLatin1Char('\n'))
           .toUtf8());
}

void SettingsBackend::readGuestUser(std::function<void()> done) {
    run(QStringLiteral("getent"),
        {QStringLiteral("passwd"), QStringLiteral("guest")},
        8000,
        QStringLiteral("Install glibc (getent) to list "
                       "accounts."),
        [this, done](const CmdResult& r) {
        // getent exits 2 for a missing key: that is known-off,
        // not an error. Only a missing getent is unknown.
        if (r.error.contains(QStringLiteral("is not installed")))
            m_guestKnown = false;
        else {
            m_guestKnown = true;
            const QStringList f =
                r.out.trimmed().split(QLatin1Char(':'));
            m_guestUser = r.ok && f.size() >= 5
                && f.at(0) == QStringLiteral("guest")
                && f.at(4).split(QLatin1Char(',')).first().trimmed()
                       == QStringLiteral("Vision Guest");
        }
        emit usersChanged();
        if (done) done();
    });
}

void SettingsBackend::setGuestUser(bool on) {
    if (m_usersBusy) return;
    m_usersBusy = true;
    m_usersError.clear();
    m_usersStatus.clear();
    emit usersChanged();
    // Read first: a `guest` account we did not create (other
    // GECOS) is refused in both directions -- never adopted,
    // never deleted.
    run(QStringLiteral("getent"),
        {QStringLiteral("passwd"), QStringLiteral("guest")},
        8000,
        QStringLiteral("Install glibc (getent) to list "
                       "accounts."),
        [this, on](const CmdResult& r) {
        const QStringList f =
            r.out.trimmed().split(QLatin1Char(':'));
        const bool exists = r.ok && f.size() >= 5
            && f.at(0) == QStringLiteral("guest");
        const bool ours = exists
            && f.at(4).split(QLatin1Char(',')).first().trimmed()
                   == QStringLiteral("Vision Guest");
        if (exists && !ours) {
            m_usersBusy = false;
            m_usersError = tr(
                "An account named guest already exists and "
                "was not created here, so Settings will not "
                "adopt or delete it.");
            emit usersChanged();
            return;
        }
        if (on == ours) {
            m_usersBusy = false;
            m_guestKnown = true;
            m_guestUser = ours;
            emit usersChanged();
            return;
        }
        QStringList args;
        if (on) {
            // Empty password (passwd -d): Arch PAM nullok
            // lets Guest sign in at SDDM with no password,
            // like the macOS guest. Files persist until the
            // row is turned off -- the detail says so.
            args = {QStringLiteral("sh"), QStringLiteral("-c"),
                QStringLiteral(
                    "\"$1\" -m -c 'Vision Guest' guest && "
                    "\"$2\" -d guest"),
                QStringLiteral("sh"),
                exeOr(QStringLiteral("useradd")),
                exeOr(QStringLiteral("passwd"))};
        } else {
            args = {exeOr(QStringLiteral("userdel")),
                    QStringLiteral("-r"),
                    QStringLiteral("guest")};
        }
        run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
            [this, on](const CmdResult& r2) {
            const QString setError =
                r2.ok ? QString() : r2.error;
            readGuestUser([this, on, setError] {
                m_usersBusy = false;
                if (!setError.isEmpty())
                    m_usersError = setError;
                else if (!m_guestKnown || m_guestUser != on)
                    m_usersError = tr(
                        "Guest user was turned %1, but getent "
                        "still reports %2.")
                        .arg(on ? tr("on") : tr("off"),
                             m_guestKnown
                                 ? (m_guestUser
                                        ? tr("a guest account")
                                        : tr("no guest account"))
                                 : tr("unknown"));
                else
                    m_usersStatus = on
                        ? tr("Guest can sign in from the "
                             "sign-in screen with no password.")
                        : tr("Guest account and its files "
                             "were deleted.");
                emit usersChanged();
                refreshUsers();
            });
        });
    });
}

// --- Connect/System pending pass -----------------------------------
// Hotspot Share-from (NM route metrics), per-app CPU time (/proc),
// guest shared folders (Samba), Screen Time downtime (user
// timers), content restrictions (polkit rules) and the LUKS
// password read. Same honesty rules: writes settle on a re-read,
// missing tools/packages error before any password prompt, and
// unknowns are never shown as off.
void SettingsBackend::setHotspotShareFrom(const QString& label) {
    if (label != tr("Ethernet") && label != tr("Wi-Fi")) {
        networkFail(tr("Unknown hotspot uplink: %1").arg(label));
        return;
    }
    if (m_networkBusy) return;
    m_networkBusy = true;
    m_networkError.clear();
    emit networkChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("-t"), QStringLiteral("-f"),
         QStringLiteral("NAME,UUID,TYPE"),
         QStringLiteral("connection"), QStringLiteral("show")},
        10000, kNmHint, [this, label](const CmdResult& r) {
        if (!r.ok) { networkFail(r.error); return; }
        QVector<QStringList> jobs;
        int chosen = 0;
        for (const QString& line :
             r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList f = splitTerse(line);
            if (f.size() < 3) continue;
            const bool eth =
                f.at(2) == QStringLiteral("802-3-ethernet");
            const bool wifi =
                f.at(2) == QStringLiteral("802-11-wireless")
                && f.at(0) != QStringLiteral("Hotspot");
            if (!eth && !wifi) continue;
            const bool isChosen =
                eth == (label == tr("Ethernet"));
            if (isChosen) ++chosen;
            const QString metric = isChosen
                ? QStringLiteral("50") : QStringLiteral("600");
            jobs.append({f.at(1),
                         QStringLiteral("ipv4.route-metric"),
                         metric});
            jobs.append({f.at(1),
                         QStringLiteral("ipv6.route-metric"),
                         metric});
        }
        if (chosen == 0) {
            networkFail(tr(
                "No saved %1 profile exists, so the hotspot "
                "cannot share from %1. Connect %1 once first.")
                .arg(label));
            return;
        }
        nmModifyMany(jobs, [this, label](const QString& writeError) {
            readNetwork([this, label, writeError] {
                m_networkBusy = false;
                if (!writeError.isEmpty())
                    m_networkError = writeError;
                else if (m_hotspotShareFrom != label)
                    m_networkError = tr(
                        "Share from was set to %1, but the saved "
                        "profiles' route metrics still report %2.")
                        .arg(label,
                             m_hotspotShareFrom.isEmpty()
                                 ? tr("a mixed order")
                                 : m_hotspotShareFrom);
                emit networkChanged();
            });
        });
    });
}
void SettingsBackend::readEnergyByApp() {
    // CPU time per program from /proc/<pid>/stat (utime+stime,
    // USER_HZ=100 on Linux). This is a CPU-time ranking, not a
    // watt meter — the pane detail says exactly that.
    const QString procRoot = gatedTestRoot(
        "GLASS_SETTINGS_PROC_ROOT", QStringLiteral("/proc"));
    QMap<QString, qint64> ticks;
    const QStringList entries = QDir(procRoot).entryList(
        QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& e : entries) {
        bool numeric = false;
        e.toInt(&numeric);
        if (!numeric) continue;
        const QString stat = readTextFile(
            procRoot + QLatin1Char('/') + e
            + QStringLiteral("/stat"));
        const int close = stat.lastIndexOf(QLatin1Char(')'));
        const int open = stat.indexOf(QLatin1Char('('));
        if (open < 0 || close <= open) continue;
        const QString name = stat.mid(open + 1, close - open - 1);
        // Fields after comm: state is field 3, so utime/stime
        // (fields 14/15) are indexes 11/12 of the remainder.
        const QStringList rest = stat.mid(close + 2)
            .split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (rest.size() < 13 || name.isEmpty()) continue;
        ticks[name] += rest.at(11).toLongLong()
            + rest.at(12).toLongLong();
    }
    QVector<QPair<qint64, QString>> ranked;
    for (auto it = ticks.constBegin(); it != ticks.constEnd();
         ++it)
        if (it.value() > 0) ranked.append({it.value(), it.key()});
    std::sort(ranked.begin(), ranked.end(),
              [](const QPair<qint64, QString>& a,
                 const QPair<qint64, QString>& b) {
                  return a.first > b.first;
              });
    if (ranked.isEmpty()) {
        m_energyByApp = tr("No process data readable");
        return;
    }
    QStringList parts;
    for (int i = 0; i < qMin(3, ranked.size()); ++i) {
        const qint64 secs = ranked.at(i).first / 100;
        const QString dur = secs >= 3600
                ? tr("%1h %2m").arg(secs / 3600)
                      .arg((secs % 3600) / 60)
            : secs >= 60 ? tr("%1m").arg(secs / 60)
                         : tr("%1s").arg(secs);
        parts.append(ranked.at(i).second
                     + QLatin1Char(' ') + dur);
    }
    m_energyByApp = parts.join(QStringLiteral(" · "));
}
QString SettingsBackend::diskPasswordRequired() const {
    const QString enc = diskEncryption();
    if (enc.startsWith(tr("On")))
        return tr("Yes — LUKS passphrase at boot");
    if (enc.startsWith(tr("Encrypted volumes")))
        return tr("For encrypted volumes — root is not one");
    if (enc.startsWith(tr("Off")))
        return tr("No — root volume is not encrypted");
    return tr("Unknown — root device not readable");
}
void SettingsBackend::readGuestSharedFolders(
        std::function<void()> done) {
    const QString conf = etcRootDir()
        + QStringLiteral("/samba/smb.conf");
    if (!QFile::exists(conf)
        || trustedExe(QStringLiteral("testparm")).isEmpty()) {
        m_guestFoldersKnown = false;
        m_guestFolders = false;
        if (done) done();
        return;
    }
    run(QStringLiteral("testparm"),
        {QStringLiteral("-s"),
         QStringLiteral("--parameter-name=map to guest"),
         QStringLiteral("--section-name=global"), conf},
        15000,
        tr("Install samba for shared folders."),
        [this, done, conf](const CmdResult& r) {
        if (!r.ok) {
            m_guestFoldersKnown = false;
            m_guestFolders = false;
            if (done) done();
            return;
        }
        const bool mapped = r.out.trimmed().toLower()
            == QStringLiteral("bad user");
        // Batch1071: a leftover blanket `guest ok = yes` in
        // [global] (written by older builds, or hand-added)
        // defaults every share to guest-accessible; that is
        // not the per-share state this toggle claims, so it
        // must not read as cleanly on -- cycling the toggle
        // rewrites vision-guest.conf without it.
        run(QStringLiteral("testparm"),
            {QStringLiteral("-s"),
             QStringLiteral("--parameter-name=guest ok"),
             QStringLiteral("--section-name=global"), conf},
            15000,
            tr("Install samba for shared folders."),
            [this, done, mapped](const CmdResult& r2) {
            if (r2.ok) {
                m_guestFoldersKnown = true;
                m_guestFolders = mapped
                    && r2.out.trimmed().toLower()
                        != QStringLiteral("yes");
            } else {
                m_guestFoldersKnown = false;
                m_guestFolders = false;
            }
            if (done) done();
        });
    });
}
void SettingsBackend::setGuestSharedFolders(bool on) {
    if (m_usersBusy) return;
    const QString sambaDir = etcRootDir()
        + QStringLiteral("/samba");
    const QString conf = sambaDir + QStringLiteral("/smb.conf");
    const QString guestConf = sambaDir
        + QStringLiteral("/vision-guest.conf");
    // Existence first: no password prompt for a package that is
    // not installed (same rule as file sharing).
    if (!QFile::exists(conf)
        || trustedExe(QStringLiteral("testparm")).isEmpty()) {
        m_usersError = tr(
            "Samba is not installed (no smb.conf/testparm), so "
            "guests cannot connect to shared folders. Install "
            "samba and turn on file sharing first.");
        emit usersChanged();
        return;
    }
    // Batch1071: no `guest ok` in [global] -- Samba treats a
    // share parameter there as the default for every share,
    // so it made authenticated-only shares (and [homes] /
    // [printers]) guest-reachable. Per-share opt-in only;
    // see sambaguest.h.
    const QString guestContent =
        GlassSambaGuest::guestConfContent();
    // Batch78: trusted absolute systemctl (absent = refusal
    // before pkexec); a running smb must actually reload --
    // the old bare-name reload with failure swallowed read
    // clean while the running server kept the old guest
    // policy. A stopped server stays tolerant: it picks the
    // config up at next start, testparm re-read is the settle.
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        m_usersError = tr("systemctl is not installed, so "
                          "guest access to shared folders "
                          "cannot be applied.");
        emit usersChanged();
        return;
    }
    // One pkexec: install/remove the guest include, keep the
    // include line in smb.conf in step, reload smb if it runs.
    QStringList args;
    if (on) {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            kRootInstallFn + QStringLiteral(
                "vi \"$2\" 0644 \"$1\" && "
                "{ grep -q 'vision-guest.conf' \"$3\" || "
                "printf '\\n# Vision Settings guest access\\n"
                "include = %1\\n' >> \"$3\"; } && "
                "if \"$4\" is-active --quiet smb; "
                "then \"$4\" reload smb; fi")
                .arg(guestConf),
            QStringLiteral("sh"), guestContent, guestConf, conf,
            systemctl};
    } else {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            QStringLiteral(
                "rm -f \"$1\" && "
                "sed -i '/vision-guest.conf/d; "
                "/Vision Settings guest access/d' \"$2\" && "
                "if \"$3\" is-active --quiet smb; "
                "then \"$3\" reload smb; fi"),
            QStringLiteral("sh"), guestConf, conf, systemctl};
    }
    m_usersBusy = true;
    m_usersError.clear();
    emit usersChanged();
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readGuestSharedFolders([this, on, setError] {
            m_usersBusy = false;
            if (!setError.isEmpty())
                m_usersError = setError;
            else if (!m_guestFoldersKnown
                     || m_guestFolders != on)
                m_usersError = tr(
                    "Guest access to shared folders was turned "
                    "%1, but testparm still reports guest "
                    "access %2 (a blanket guest ok in [global] "
                    "also counts as not settled).")
                    .arg(on ? tr("on") : tr("off"),
                         m_guestFoldersKnown
                             ? (m_guestFolders
                                    ? tr("as Bad User")
                                    : tr("off"))
                             : tr("as unknown"));
            else
                m_usersStatus = on
                    ? tr("Guests can connect to shared folders "
                         "without an account (new connections).")
                    : tr("Guests can no longer connect to "
                         "shared folders without an account.");
            emit usersChanged();
        });
    });
}
void SettingsBackend::readDowntimeSpec() {
    const QString timerPath = configBaseDir()
        + QStringLiteral("/systemd/user/glass-downtime.timer");
    QFile f(timerPath);
    if (!f.exists()) return; // defaults stand, known set by caller
    if (!f.open(QIODevice::ReadOnly)) return;
    const QString text = QString::fromUtf8(f.readAll());
    static const QRegularExpression marker(QStringLiteral(
        "# vision-downtime: days=(.+) from=([0-9:]+) "
        "to=([0-9:]+) block=([01])"));
    const auto m = marker.match(text);
    if (!m.hasMatch()) return;
    m_downtime[QStringLiteral("days")] = m.captured(1).trimmed();
    m_downtime[QStringLiteral("from")] = m.captured(2);
    m_downtime[QStringLiteral("to")] = m.captured(3);
    m_downtime[QStringLiteral("block")] =
        m.captured(4) == QStringLiteral("1");
}
void SettingsBackend::applyDowntime(bool on) {
    if (screenTimeWriteRefused(tr("Downtime"))) return;
    if (m_wiredBusy) {
        // Queue the latest spec; the in-flight write re-applies
        // it on settle rather than dropping the edit.
        m_downtimePending = true;
        m_downtimePendingOn = on;
        m_downtimePendingSpec = m_downtime;
        return;
    }
    const QString days =
        m_downtime.value(QStringLiteral("days")).toString();
    const QString from =
        m_downtime.value(QStringLiteral("from")).toString();
    const QString to =
        m_downtime.value(QStringLiteral("to")).toString();
    const bool block =
        m_downtime.value(QStringLiteral("block")).toBool();
    const QString calendar = days == tr("Weekdays")
            ? QStringLiteral("Mon..Fri")
        : days == tr("Weekends")
            ? QStringLiteral("Sat,Sun") : QStringLiteral("*-*-*");
    const QString marker = QStringLiteral(
        "# vision-downtime: days=%1 from=%2 to=%3 block=%4\n")
        .arg(days, from, to, block ? QStringLiteral("1")
                                   : QStringLiteral("0"));
    // Batch89: `notify-send ...; loginctl lock-session` masked
    // a failed notification whenever the lock succeeded (locked
    // with no warning, unit success), and exeOr baked
    // /usr/bin/notify-send|loginctl even when absent, so Block
    // could read on yet never lock. ON is refused honestly when
    // notify-send (or loginctl with Block) is not in a trusted
    // directory; OFF always works. The start unit captures the
    // notify rc, still locks, and exits the first failure so it
    // is visible in the journal ($$ = systemd literal-$).
    const QString notify =
        trustedExe(QStringLiteral("notify-send"));
    const QString loginctl =
        trustedExe(QStringLiteral("loginctl"));
    if (on && (notify.isEmpty()
               || (block && loginctl.isEmpty()))) {
        wiredFail(tr("%1 was not found in a trusted system "
                     "directory, so Downtime cannot be turned "
                     "on.")
                      .arg(notify.isEmpty()
                               ? QStringLiteral("notify-send")
                               : QStringLiteral("loginctl")));
        return;
    }
    const QString notifyPath = notify.isEmpty()
        ? exeOr(QStringLiteral("notify-send")) : notify;
    const QString loginctlPath = loginctl.isEmpty()
        ? exeOr(QStringLiteral("loginctl")) : loginctl;
    // Start: notify, then lock when block is on. The password
    // still unlocks — no passcode backend exists (pane says so).
    const QString startService = block
        ? QStringLiteral(
              "[Unit]\nDescription=Vision Downtime starts\n\n"
              "[Service]\nType=oneshot\n"
              "ExecStart=/bin/sh -c \"%1 'Downtime' "
              "'Screen Time downtime has started.'; rc=$$?; "
              "%2 lock-session; lrc=$$?; "
              "if [ $$rc -ne 0 ]; then exit $$rc; fi; "
              "exit $$lrc\"\n")
              .arg(notifyPath, loginctlPath)
        : QStringLiteral(
              "[Unit]\nDescription=Vision Downtime starts\n\n"
              "[Service]\nType=oneshot\n"
              "ExecStart=%1 'Downtime' "
              "'Screen Time downtime has started.'\n")
              .arg(notifyPath);
    const QString endService = QStringLiteral(
        "[Unit]\nDescription=Vision Downtime ends\n\n"
        "[Service]\nType=oneshot\n"
        "ExecStart=%1 'Downtime ended' "
        "'Screen Time downtime is over.'\n")
        .arg(notifyPath);
    // By value: timerFor outlives this call in the async
    // setUserUnitTimer callbacks below.
    auto timerFor = [marker, calendar](const QString& what,
                                       const QString& time) {
        return marker + QStringLiteral(
            "[Unit]\nDescription=Vision Downtime %1\n\n"
            "[Timer]\nOnCalendar=%2 %3:00\nPersistent=false\n\n"
            "[Install]\nWantedBy=timers.target\n")
            .arg(what, calendar, time);
    };
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    setUserUnitTimer(QStringLiteral("glass-downtime.timer"),
                     startService, timerFor(tr("start"), from), on,
                     [this, on, endService, timerFor, to](
                         const QString& startError) {
        setUserUnitTimer(
            QStringLiteral("glass-downtime-end.timer"),
            endService, timerFor(tr("end"), to), on,
            [this, on, startError](const QString& endError) {
            readSecurityExtras(
                [this, on, startError, endError] {
                m_wiredBusy = false;
                const QString setError = !startError.isEmpty()
                    ? startError : endError;
                const bool known = m_downtime
                    .value(QStringLiteral("known")).toBool();
                const bool nowOn = m_downtime
                    .value(QStringLiteral("on")).toBool();
                if (!setError.isEmpty())
                    m_wiredError = setError;
                else if (!known || nowOn != on)
                    m_wiredError = tr(
                        "Downtime was turned %1, but its timer "
                        "still reports %2.")
                        .arg(on ? tr("on") : tr("off"),
                             known ? (nowOn ? tr("enabled")
                                            : tr("disabled"))
                                   : tr("unknown"));
                emit wiredChanged();
                if (m_downtimePending) {
                    m_downtimePending = false;
                    // The settle re-read restored the old spec
                    // from the marker; put the queued spec back.
                    m_downtime = m_downtimePendingSpec;
                    applyDowntime(m_downtimePendingOn);
                }
            });
        });
    });
}
void SettingsBackend::setDowntime(bool on) {
    if (screenTimeWriteRefused(tr("Downtime"))) return;
    applyDowntime(on);
}
void SettingsBackend::setDowntimeDays(const QString& label) {
    if (screenTimeWriteRefused(tr("Downtime"))) return;
    if (label != tr("Every day") && label != tr("Weekdays")
        && label != tr("Weekends")) {
        wiredFail(tr("Unknown downtime days: %1").arg(label));
        return;
    }
    m_downtime[QStringLiteral("days")] = label;
    applyDowntime(m_downtime.value(QStringLiteral("on"))
                      .toBool());
}
void SettingsBackend::setDowntimeFrom(const QString& label) {
    if (screenTimeWriteRefused(tr("Downtime"))) return;
    static const QRegularExpression timeRe(
        QStringLiteral("^([01][0-9]|2[0-3]):[0-5][0-9]$"));
    if (!timeRe.match(label).hasMatch()) {
        wiredFail(tr("Not a downtime start time: %1").arg(label));
        return;
    }
    m_downtime[QStringLiteral("from")] = label;
    applyDowntime(m_downtime.value(QStringLiteral("on"))
                      .toBool());
}
void SettingsBackend::setDowntimeTo(const QString& label) {
    if (screenTimeWriteRefused(tr("Downtime"))) return;
    static const QRegularExpression timeRe(
        QStringLiteral("^([01][0-9]|2[0-3]):[0-5][0-9]$"));
    if (!timeRe.match(label).hasMatch()) {
        wiredFail(tr("Not a downtime end time: %1").arg(label));
        return;
    }
    m_downtime[QStringLiteral("to")] = label;
    applyDowntime(m_downtime.value(QStringLiteral("on"))
                      .toBool());
}
void SettingsBackend::setDowntimeBlock(bool on) {
    if (screenTimeWriteRefused(tr("Downtime"))) return;
    m_downtime[QStringLiteral("block")] = on;
    applyDowntime(m_downtime.value(QStringLiteral("on"))
                      .toBool());
}
void SettingsBackend::readRestrictions() {
    QFile f(etcRootDir() + QStringLiteral(
        "/polkit-1/rules.d/48-vision-restrictions.rules"));
    if (!f.exists()) {
        // No rules file = no restrictions; that is a known
        // state, not a guess.
        m_restrictions = QVariantMap{
            {QStringLiteral("known"), true},
            {QStringLiteral("on"), false},
            {QStringLiteral("allowAccount"), true},
            {QStringLiteral("allowPasscode"), true}};
        return;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        m_restrictions[QStringLiteral("known")] = false;
        return;
    }
    const QString text = QString::fromUtf8(f.readAll());
    static const QRegularExpression marker(QStringLiteral(
        "// vision-restrictions: on=([01]) "
        "allow-account=([01]) allow-passcode=([01])"));
    const auto m = marker.match(text);
    if (!m.hasMatch()) {
        m_restrictions[QStringLiteral("known")] = false;
        return;
    }
    m_restrictions = QVariantMap{
        {QStringLiteral("known"), true},
        {QStringLiteral("on"),
         m.captured(1) == QStringLiteral("1")},
        {QStringLiteral("allowAccount"),
         m.captured(2) == QStringLiteral("1")},
        {QStringLiteral("allowPasscode"),
         m.captured(3) == QStringLiteral("1")}};
}
void SettingsBackend::applyRestrictions(const QVariantMap& want,
                                        const QString& what) {
    if (screenTimeWriteRefused(tr("Content & Privacy "
                                  "Restrictions")))
        return;
    if (m_wiredBusy) {
        m_restrictionsPending = want;
        m_restrictionsPendingWhat = what;
        return;
    }
    const bool on = want.value(QStringLiteral("on")).toBool();
    const bool allowAccount =
        want.value(QStringLiteral("allowAccount")).toBool();
    const bool allowPasscode =
        want.value(QStringLiteral("allowPasscode")).toBool();
    QString content = QStringLiteral(
        "// Managed by Vision Settings — Content & Privacy\n"
        "// Restrictions. While on, disallowed changes are\n"
        "// denied by polkit; terminal passwd bypasses polkit.\n"
        "// vision-restrictions: on=%1 allow-account=%2 "
        "allow-passcode=%3\n"
        "polkit.addRule(function(action, subject) {\n")
        .arg(on ? QStringLiteral("1") : QStringLiteral("0"),
             allowAccount ? QStringLiteral("1")
                          : QStringLiteral("0"),
             allowPasscode ? QStringLiteral("1")
                           : QStringLiteral("0"));
    if (on && !allowAccount)
        content += QStringLiteral(
            "    if (action.id == \"org.freedesktop.accounts."
            "user-administration\")\n"
            "        return polkit.Result.NO;\n");
    if (on && !allowPasscode)
        content += QStringLiteral(
            "    if (action.id == \"org.freedesktop.accounts."
            "change-own-password\")\n"
            "        return polkit.Result.NO;\n");
    content += QStringLiteral("});\n");
    const QString dest = etcRootDir() + QStringLiteral(
        "/polkit-1/rules.d/48-vision-restrictions.rules");
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    run(QStringLiteral("pkexec"), rootInstallArgs(content, dest),
        120000, kPkexecHint,
        [this, want, what](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readSecurityExtras([this, want, what, setError] {
            m_wiredBusy = false;
            const bool settled = m_restrictions
                    .value(QStringLiteral("known")).toBool()
                && m_restrictions.value(QStringLiteral("on"))
                       == want.value(QStringLiteral("on"))
                && m_restrictions
                       .value(QStringLiteral("allowAccount"))
                       == want.value(
                              QStringLiteral("allowAccount"))
                && m_restrictions
                       .value(QStringLiteral("allowPasscode"))
                       == want.value(
                              QStringLiteral("allowPasscode"));
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (!settled)
                m_wiredError = tr(
                    "%1 was saved, but the polkit rules file "
                    "does not confirm it.").arg(what);
            emit wiredChanged();
            if (!m_restrictionsPending.isEmpty()) {
                const QVariantMap pending =
                    m_restrictionsPending;
                const QString pendingWhat =
                    m_restrictionsPendingWhat;
                m_restrictionsPending.clear();
                applyRestrictions(pending, pendingWhat);
            }
        });
    });
}
void SettingsBackend::setRestrictions(bool on) {
    QVariantMap want = m_restrictionsPending.isEmpty()
        ? m_restrictions : m_restrictionsPending;
    want[QStringLiteral("on")] = on;
    applyRestrictions(want, tr("Restrictions"));
}
void SettingsBackend::setRestrictionAllow(const QString& key,
                                          bool allow) {
    if (key != QStringLiteral("account")
        && key != QStringLiteral("passcode")) {
        wiredFail(tr("Unknown restriction: %1").arg(key));
        return;
    }
    QVariantMap want = m_restrictionsPending.isEmpty()
        ? m_restrictions : m_restrictionsPending;
    want[key == QStringLiteral("account")
             ? QStringLiteral("allowAccount")
             : QStringLiteral("allowPasscode")] = allow;
    applyRestrictions(want,
                      key == QStringLiteral("account")
                          ? tr("Allow account changes")
                          : tr("Allow passcode changes"));
}

// --- Signed-software auto-allow / tracker block / web filter /
// Screen Time passcode / LUKS recovery status -------------------
// Same honesty rules as the rest: writes settle on a re-read,
// failures surface verbatim, unknowns are never shown as off.
void SettingsBackend::setSignedAutoAllow(bool on) {
    if (m_wiredBusy) return;
    if (on) {
        // No prompt for a mechanism that cannot run.
        for (const QString& tool : {QStringLiteral("firewall-cmd"),
                                    QStringLiteral("pacman"),
                                    QStringLiteral("ss")}) {
            if (trustedExe(tool).isEmpty()) {
                const QString e = tr(
                    "%1 is not installed, so signed software "
                    "cannot be allowed automatically. Install "
                    "firewalld, pacman and iproute2, then retry.")
                    .arg(tool);
                m_firewallError = e;
                wiredFail(e);
                emit connectChanged();
                return;
            }
        }
    }
    // The watcher: a listening socket counts as "signed" when
    // its executable is owned by a pacman package (distro
    // packaging is the signature Linux has here; the pane says
    // exactly that). Only ports this script opened are tracked
    // in the state file and closed again — a port the user
    // opened by hand is never adopted or removed.
    static const QString script = QString::fromUtf8(R"SH(#!/bin/sh
PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin; export PATH
# Managed by Vision Settings - automatically allow signed
# (pacman-packaged) software through firewalld. Removing this
# file and the glass-signed-auto-allow units turns it off.
state_dir=/var/lib/vision-signed-auto-allow
state="$state_dir/ports"
mkdir -p "$state_dir" || exit 1
touch "$state" || exit 1
# Failures surface (batch100): ss failure used to empty the
# desired set and strip every tracked port; add/remove partial
# failures orphaned ports permanent-open and untracked; cleanup
# truncated state even when removes failed -- all unit success
# while the settle readback only checks the timer. Failed
# removes stay tracked, state records before the runtime add,
# and the script exits rc so the journal shows it.
rc=0
if [ "$1" = cleanup ]; then
    # Nothing tracked = nothing to close, clean even when
    # firewalld is gone. With tracked ports, permanent removal
    # works offline; runtime removal only counts when the
    # daemon is up (down = runtime rules already gone).
    if [ ! -s "$state" ]; then exit 0; fi
    command -v firewall-cmd >/dev/null 2>&1 || {
        echo "signed-auto-allow: firewall-cmd missing" >&2
        exit 1; }
    if firewall-cmd --state >/dev/null 2>&1; then
        fw_up=1
    else
        fw_up=0
    fi
    kept=$(mktemp) || exit 1
    while read -r pp; do
        [ -n "$pp" ] || continue
        if firewall-cmd --permanent --remove-port="$pp" \
               >/dev/null 2>&1 \
           && { [ "$fw_up" -eq 0 ] \
                || firewall-cmd --remove-port="$pp" \
                       >/dev/null 2>&1; }; then
            :
        else
            echo "$pp" >> "$kept" || rc=1
            rc=1
        fi
    done < "$state"
    if sort -u "$kept" > "$state.tmp.$$" \
       && mv "$state.tmp.$$" "$state"; then :; else rc=1; fi
    rm -f "$kept" "$state.tmp.$$"
    exit $rc
fi
command -v firewall-cmd >/dev/null 2>&1 || {
    echo "signed-auto-allow: firewall-cmd missing" >&2; exit 1; }
firewall-cmd --state >/dev/null 2>&1 || {
    echo "signed-auto-allow: firewalld not running" >&2; exit 1; }
desired=$(mktemp) || exit 1
trap 'rm -f "$desired"' EXIT
listeners=$(ss -tulnpH 2>/dev/null) || {
    echo "signed-auto-allow: ss failed, keeping ports" >&2
    exit 1; }
# batch751: loopback-only listeners are not reachable from
# the network (the per-app firewall pane excludes them for
# exactly that reason); opening their port permanent+runtime
# in the default zone only leaves a standing opening a later
# wildcard binder inherits. Skip 127.0.0.0/8 and [::1].
printf '%s\n' "$listeners" | awk '{
    proto = $1; n = split($5, a, ":"); port = a[n]; pid = ""
    addr = substr($5, 1, length($5) - length(port) - 1)
    if (addr ~ /^127\./ || addr == "[::1]" || addr == "::1")
        next
    if (match($0, /pid=[0-9]+/))
        pid = substr($0, RSTART + 4, RLENGTH - 4)
    if (port ~ /^[0-9]+$/ && pid != "") print proto, port, pid
}' | while read -r proto port pid; do
    exe=$(readlink "/proc/$pid/exe" 2>/dev/null) || continue
    exe=${exe% (deleted)}
    if pacman -Qo "$exe" >/dev/null 2>&1; then
        echo "$port/$proto"
    fi
done | sort -u > "$desired" || exit 1
while read -r pp; do
    [ -n "$pp" ] || continue
    firewall-cmd --permanent --query-port="$pp" >/dev/null 2>&1
    q=$?
    if [ "$q" -eq 1 ]; then
        if firewall-cmd --permanent --add-port="$pp" \
               >/dev/null 2>&1; then
            echo "$pp" >> "$state" || rc=1
            firewall-cmd --add-port="$pp" >/dev/null 2>&1 \
                || rc=1
        else
            rc=1
        fi
    elif [ "$q" -ne 0 ]; then
        rc=1
    elif grep -qx "$pp" "$state"; then
        firewall-cmd --add-port="$pp" >/dev/null 2>&1 || rc=1
    else
        g=$?
        [ "$g" -eq 1 ] || rc=1
    fi
done < "$desired"
kept=$(mktemp) || exit 1
while read -r pp; do
    [ -n "$pp" ] || continue
    if grep -qx "$pp" "$desired"; then
        echo "$pp" >> "$kept" || rc=1
    else
        g=$?
        if [ "$g" -ne 1 ]; then
            echo "$pp" >> "$kept" || rc=1
            rc=1
        elif firewall-cmd --permanent --remove-port="$pp" \
                 >/dev/null 2>&1 \
             && firewall-cmd --remove-port="$pp" \
                 >/dev/null 2>&1; then
            :
        else
            echo "$pp" >> "$kept" || rc=1
            rc=1
        fi
    fi
done < "$state"
if sort -u "$kept" > "$state.tmp.$$" \
   && mv "$state.tmp.$$" "$state"; then :; else rc=1; fi
rm -f "$kept" "$state.tmp.$$"
exit $rc
)SH");
    const QString etc = etcRootDir();
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision: allow signed software "
        "through the firewall\nAfter=firewalld.service\n\n"
        "[Service]\nType=oneshot\nExecStart=/bin/sh "
        "%1/vision/signed-auto-allow.sh\n").arg(etc);
    const QString timer = QStringLiteral(
        "[Unit]\nDescription=Vision signed-software watcher\n\n"
        "[Timer]\nOnBootSec=2min\nOnUnitActiveSec=2min\n\n"
        "[Install]\nWantedBy=timers.target\n");
    const QString destDir = etc + QStringLiteral("/systemd/system");
    // Batch77: same as setBackgroundUpdates -- trusted
    // absolute systemctl into the root shell, off requires
    // cleanup + rm + daemon-reload success (disable exit
    // alone is not required: disabling an already-absent
    // timer fails, but the verified end state below is
    // what counts), and system is-active is verified after
    // pkexec (never clean on pkexec exit + is-enabled
    // alone).
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        const QString e = tr(
            "systemctl is not installed, so signed software "
            "cannot be allowed automatically.");
        m_firewallError = e;
        wiredFail(e);
        emit connectChanged();
        return;
    }
    QStringList args;
    if (on) {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            kRootInstallFn + QStringLiteral(
                "vi \"$4/vision/signed-auto-allow.sh\" 0755 \"$1\" && "
                "vi \"$3/glass-signed-auto-allow.service\" 0644 \"$2\" && "
                "vi \"$3/glass-signed-auto-allow.timer\" 0644 \"$5\" && "
                "\"$6\" daemon-reload && "
                "\"$6\" enable --now "
                "glass-signed-auto-allow.timer"),
            QStringLiteral("sh"), script, service, destDir,
            etc, timer, systemctl};
    } else {
        // Cleanup first (closes only watcher-opened ports),
        // then remove units + script; every step's failure
        // counts, never clean on a swallowed one.
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            QStringLiteral(
                "\"$3\" disable --now "
                "glass-signed-auto-allow.timer; "
                "if [ -f \"$2/vision/signed-auto-allow.sh\" ]; "
                "then sh \"$2/vision/signed-auto-allow.sh\" "
                "cleanup; fi; c=$?; "
                "rm -f \"$1/glass-signed-auto-allow.service\" "
                "\"$1/glass-signed-auto-allow.timer\" "
                "\"$2/vision/signed-auto-allow.sh\"; r=$?; "
                "\"$3\" daemon-reload; l=$?; "
                "[ \"$c\" -eq 0 ] && [ \"$r\" -eq 0 ] && "
                "[ \"$l\" -eq 0 ]"),
            QStringLiteral("sh"), destDir, etc, systemctl};
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    m_firewallError.clear();
    emit wiredChanged();
    emit connectChanged();
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, on](const CmdResult& r) {
        auto reRead = [this, on](const QString& setError) {
        readSecurityExtras([this, on, setError] {
            m_wiredBusy = false;
            QString e = setError;
            if (e.isEmpty()
                && (!m_signedAutoAllowKnown
                    || m_signedAutoAllow != on))
                e = tr("Automatically allow signed software "
                       "was turned %1, but its watcher timer "
                       "still reports %2.")
                        .arg(on ? tr("on") : tr("off"),
                             m_signedAutoAllowKnown
                                 ? (m_signedAutoAllow
                                        ? tr("enabled")
                                        : tr("disabled"))
                                 : tr("unknown"));
            m_wiredError = e;
            m_firewallError = e;
            emit wiredChanged();
            emit connectChanged();
        });
        };
        if (!r.ok) { reRead(r.error); return; }
        verifySystemUnitSwitch(
            QStringLiteral("glass-signed-auto-allow.timer"), on,
            tr("Automatically allow signed software"), reRead);
    });
}

// Curated tracker/ad domains (the well-known analytics and
// ad-network endpoints blocklists converge on). This is a
// domain block, not an IP-hiding relay — the pane says so.
// Security batch1130: shared by the reader and the setter so
// the read can verify every domain is blocked in BOTH
// families (see readTrackerBlock).
static const QStringList& trackerBlockDomains() {
    static const QStringList domains = {
        QStringLiteral("doubleclick.net"),
        QStringLiteral("ad.doubleclick.net"),
        QStringLiteral("stats.g.doubleclick.net"),
        QStringLiteral("googlesyndication.com"),
        QStringLiteral("pagead2.googlesyndication.com"),
        QStringLiteral("googleadservices.com"),
        QStringLiteral("adservice.google.com"),
        QStringLiteral("google-analytics.com"),
        QStringLiteral("www.google-analytics.com"),
        QStringLiteral("ssl.google-analytics.com"),
        QStringLiteral("googletagmanager.com"),
        QStringLiteral("connect.facebook.net"),
        QStringLiteral("pixel.facebook.com"),
        QStringLiteral("an.facebook.com"),
        QStringLiteral("analytics.twitter.com"),
        QStringLiteral("ads.twitter.com"),
        QStringLiteral("static.ads-twitter.com"),
        QStringLiteral("bat.bing.com"),
        QStringLiteral("c.bing.com"),
        QStringLiteral("clarity.ms"),
        QStringLiteral("www.clarity.ms"),
        QStringLiteral("ads.linkedin.com"),
        QStringLiteral("px.ads.linkedin.com"),
        QStringLiteral("snap.licdn.com"),
        QStringLiteral("analytics.tiktok.com"),
        QStringLiteral("ads.tiktok.com"),
        QStringLiteral("hotjar.com"),
        QStringLiteral("static.hotjar.com"),
        QStringLiteral("script.hotjar.com"),
        QStringLiteral("fullstory.com"),
        QStringLiteral("rs.fullstory.com"),
        QStringLiteral("mixpanel.com"),
        QStringLiteral("api.mixpanel.com"),
        QStringLiteral("segment.io"),
        QStringLiteral("api.segment.io"),
        QStringLiteral("amplitude.com"),
        QStringLiteral("api.amplitude.com"),
        QStringLiteral("cdn.heapanalytics.com"),
        QStringLiteral("scorecardresearch.com"),
        QStringLiteral("quantserve.com"),
        QStringLiteral("quantcount.com"),
        QStringLiteral("chartbeat.com"),
        QStringLiteral("static.chartbeat.com"),
        QStringLiteral("cdn.parsely.com"),
        QStringLiteral("widgets.outbrain.com"),
        QStringLiteral("cdn.taboola.com"),
        QStringLiteral("static.criteo.net"),
        QStringLiteral("amazon-adsystem.com"),
        QStringLiteral("ads.yahoo.com"),
        QStringLiteral("analytics.yahoo.com"),
        QStringLiteral("z.moatads.com"),
        QStringLiteral("adnxs.com"),
        QStringLiteral("ib.adnxs.com"),
        QStringLiteral("rubiconproject.com"),
        QStringLiteral("pubmatic.com"),
        QStringLiteral("openx.net"),
        QStringLiteral("casalemedia.com"),
        QStringLiteral("smartadserver.com"),
        QStringLiteral("2mdn.net"),
        QStringLiteral("track.hubspot.com"),
        QStringLiteral("widget.intercom.io"),
    };
    return domains;
}

void SettingsBackend::readTrackerBlock() {
    QFile f(etcRootDir() + QStringLiteral("/hosts"));
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) {
        m_trackerBlockKnown = false;
        m_trackerBlock = false;
        return;
    }
    m_trackerBlockKnown = true;
    // Security batch1130: the marker alone is not ON. The old
    // block carried only IPv4 0.0.0.0 entries, so on a
    // dual-stack network every listed domain still resolved
    // over IPv6 (AAAA from DNS, no hosts entry to override
    // it) while the toggle read ON. ON means every curated
    // domain has both a 0.0.0.0 and a :: entry; a legacy
    // IPv4-only block reads OFF, and turning it on rewrites
    // it dual-stack.
    const QString text = QString::fromUtf8(f.readAll());
    if (!text.contains(
            QStringLiteral("# vision-tracker-block begin"))) {
        m_trackerBlock = false;
        return;
    }
    QSet<QString> lines;
    for (const QString& raw : text.split(QLatin1Char('\n')))
        lines.insert(raw.trimmed());
    m_trackerBlock = true;
    for (const QString& d : trackerBlockDomains()) {
        if (!lines.contains(QStringLiteral("0.0.0.0 ") + d)
                || !lines.contains(QStringLiteral(":: ") + d)) {
            m_trackerBlock = false;
            break;
        }
    }
}
void SettingsBackend::setTrackerBlock(bool on) {
    if (m_wiredBusy) return;
    const QStringList& domains = trackerBlockDomains();
    QString block = QStringLiteral(
        "# vision-tracker-block begin\n"
        "# Managed by Vision Settings - tracker/ad domains\n"
        "# mapped to 0.0.0.0 and :: (both families, so IPv6\n"
        "# cannot resolve around the block). Removing this\n"
        "# block turns Limit IP address tracking off.\n");
    for (const QString& d : domains)
        block += QStringLiteral("0.0.0.0 ") + d
            + QLatin1Char('\n')
            + QStringLiteral(":: ") + d
            + QLatin1Char('\n');
    block += QStringLiteral("# vision-tracker-block end\n");
    const QString hosts = etcRootDir() + QStringLiteral("/hosts");
    QStringList args;
    if (on) {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            QStringLiteral(
                "touch \"$2\" && "
                "sed -i '/# vision-tracker-block begin/,"
                "/# vision-tracker-block end/d' \"$2\" && "
                "printf %s \"$1\" >> \"$2\""),
            QStringLiteral("sh"), block, hosts};
    } else {
        args = {QStringLiteral("sh"), QStringLiteral("-c"),
            QStringLiteral(
                "sed -i '/# vision-tracker-block begin/,"
                "/# vision-tracker-block end/d' \"$1\""),
            QStringLiteral("sh"), hosts};
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    m_networkError.clear();
    emit wiredChanged();
    emit networkChanged();
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, on](const CmdResult& r) {
        m_wiredBusy = false;
        readTrackerBlock();
        QString e = r.ok ? QString() : r.error;
        if (e.isEmpty()
            && (!m_trackerBlockKnown || m_trackerBlock != on))
            e = tr("Limit IP address tracking was turned %1, "
                   "but /etc/hosts still reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         m_trackerBlockKnown
                             ? (m_trackerBlock ? tr("the block")
                                               : tr("no block"))
                             : tr("an unreadable hosts file"));
        m_wiredError = e;
        m_networkError = e;
        emit wiredChanged();
        emit networkChanged();
    });
}

QString SettingsBackend::webContentFilter() const {
    if (!m_networkInfo.contains(QStringLiteral("manualDns")))
        return tr("Unknown");
    // Both families (batch1065, dnsplan.h): Limit only when
    // IPv6 auto DNS is ignored too -- a legacy IPv4-only
    // profile reads Custom until Limit is applied again.
    const auto state = GlassDns::webContent(
        m_networkInfo.value(QStringLiteral("manualDns"))
            .toString(),
        m_networkInfo.value(QStringLiteral("manualDns6"))
            .toString(),
        m_networkInfo.value(QStringLiteral("ignoreAutoDns4"))
                .toString()
            == QStringLiteral("yes"),
        m_networkInfo.value(QStringLiteral("ignoreAutoDns6"))
                .toString()
            == QStringLiteral("yes"));
    return state == GlassDns::WebContent::Limit
        ? tr("Limit adult websites")
        : state == GlassDns::WebContent::Unrestricted
            ? tr("Unrestricted") : tr("Custom DNS");
}
void SettingsBackend::setWebContentFilter(const QString& label) {
    if (screenTimeWriteRefused(tr("Web content"))) return;
    if (label == tr("Allowed websites only")) {
        wiredFail(tr("Allowed websites only needs an allowlist "
                     "proxy backend, which Vision does not have "
                     "yet — the choice was not saved as if it "
                     "worked. Limit adult websites is live."));
        return;
    }
    if (label != tr("Unrestricted")
        && label != tr("Limit adult websites")) {
        wiredFail(tr("Unknown web content setting: %1").arg(label));
        return;
    }
    const QString now = webContentFilter();
    if (now == label) {
        m_wiredError.clear();
        emit wiredChanged();
        return;
    }
    // A legacy IPv4-only family profile reads Custom
    // (batch1065) but holds only family resolvers, so
    // Unrestricted may still clear it; a genuinely custom
    // manual DNS is never silently wiped.
    if (label == tr("Unrestricted") && now == tr("Custom DNS")
            && !GlassDns::onlyFamilyResolvers(
                   m_networkInfo
                       .value(QStringLiteral("manualDns"))
                       .toString(),
                   m_networkInfo
                       .value(QStringLiteral("manualDns6"))
                       .toString())) {
        wiredFail(tr("This connection has custom manual DNS "
                     "(%1), so Unrestricted will not wipe it. "
                     "Clear it in Network › DNS Servers first.")
                      .arg((m_networkInfo
                                .value(QStringLiteral(
                                    "manualDns"))
                                .toString()
                            + QStringLiteral(" ")
                            + m_networkInfo
                                  .value(QStringLiteral(
                                      "manualDns6"))
                                  .toString())
                               .trimmed()));
        return;
    }
    const QString uuid = m_networkInfo
        .value(QStringLiteral("primaryUuid")).toString();
    const QString device = m_networkInfo
        .value(QStringLiteral("device")).toString();
    if (uuid.isEmpty()) {
        wiredFail(tr("No active connection — web content "
                     "filtering is set on the joined network's "
                     "profile. Join a network, then retry."));
        return;
    }
    if (m_networkBusy) return;
    const bool limit = label == tr("Limit adult websites");
    // Cloudflare for Families malware+adult resolvers, both
    // families (batch1065, dnsplan.h).
    const GlassDns::Plan plan = GlassDns::familyPlan(limit);
    m_networkBusy = true;
    m_wiredBusy = true;
    m_wiredError.clear();
    m_networkError.clear();
    emit networkChanged();
    emit wiredChanged();
    run(QStringLiteral("nmcli"),
        {QStringLiteral("connection"), QStringLiteral("modify"),
         QStringLiteral("uuid"), uuid,
         QStringLiteral("ipv4.dns"), plan.ipv4,
         QStringLiteral("ipv4.ignore-auto-dns"),
         plan.ignore4 ? QStringLiteral("yes")
                      : QStringLiteral("no"),
         QStringLiteral("ipv6.dns"), plan.ipv6,
         QStringLiteral("ipv6.ignore-auto-dns"),
         plan.ignore6 ? QStringLiteral("yes")
                      : QStringLiteral("no")},
        15000, kNmHint,
        [this, device, label](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        auto settle = [this, label, setError](
                          const QString& reapplyError) {
            readNetwork([this, label, setError, reapplyError] {
                m_networkBusy = false;
                m_wiredBusy = false;
                QString e = setError;
                if (e.isEmpty() && webContentFilter() != label)
                    e = tr("Web content was set to %1, but the "
                           "active profile's DNS still reports "
                           "%2.")
                            .arg(label, webContentFilter());
                else if (e.isEmpty() && !reapplyError.isEmpty())
                    e = tr("Saved on the profile; applying it "
                           "now failed (%1) — it takes effect "
                           "on the next reconnect.")
                            .arg(reapplyError);
                m_wiredError = e;
                m_networkError = e;
                emit networkChanged();
                emit wiredChanged();
            });
        };
        if (!setError.isEmpty() || device.isEmpty()) {
            settle(QString());
            return;
        }
        run(QStringLiteral("nmcli"),
            {QStringLiteral("device"), QStringLiteral("reapply"),
             device},
            20000, kNmHint,
            [settle](const CmdResult& r2) {
                settle(r2.ok ? QString() : r2.error); });
    });
}

// Screen Time passcode: salted hash + lock flag in one 0600
// JSON file. The code itself is never stored or logged.
static QString screenTimeFile() {
    return configBaseDir()
        + QStringLiteral("/vision-screentime.json");
}
static QJsonObject loadScreenTimeFile() {
    QFile f(screenTimeFile());
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
static QString screenTimeHash(const QString& salt,
                              const QString& code) {
    return QString::fromLatin1(QCryptographicHash::hash(
        (salt + QLatin1Char(':') + code).toUtf8(),
        QCryptographicHash::Sha256).toHex());
}
void SettingsBackend::readScreenTimeLock() {
    const QJsonObject o = loadScreenTimeFile();
    m_stPasscodeSet = !o.value(QStringLiteral("hash"))
                           .toString().isEmpty();
    m_stLocked = m_stPasscodeSet
        && o.value(QStringLiteral("locked")).toBool();
}
bool SettingsBackend::screenTimeWriteRefused(const QString& what) {
    readScreenTimeLock();
    if (!m_stLocked || m_stUnlocked) return false;
    const QString e = tr("%1 is locked. Enter the Screen "
                         "Time passcode in Screen Time to "
                         "make changes.").arg(what);
    // Do not clear another in-flight write's busy flag.
    if (m_wiredBusy) { m_wiredError = e; emit wiredChanged(); }
    else wiredFail(e);
    return true;
}
bool SettingsBackend::setScreenTimePasscode(
        const QString& current, const QString& newCode) {
    readScreenTimeLock();
    const QJsonObject o = loadScreenTimeFile();
    if (m_stPasscodeSet
        && screenTimeHash(o.value(QStringLiteral("salt")).toString(),
                          current)
               != o.value(QStringLiteral("hash")).toString()) {
        wiredFail(tr("The current Screen Time passcode does "
                     "not match, so nothing was changed."));
        return false;
    }
    if (newCode.isEmpty()) {
        QFile::remove(screenTimeFile());
        readScreenTimeLock();
        m_stUnlocked = false;
        m_stStatus = tr("Screen Time passcode removed; "
                        "settings are unlocked.");
        m_wiredError.clear();
        emit wiredChanged();
        return !m_stPasscodeSet;
    }
    static const QRegularExpression codeRe(
        QStringLiteral("^[0-9]{4,8}$"));
    if (!codeRe.match(newCode).hasMatch()) {
        wiredFail(tr("A Screen Time passcode is 4 to 8 digits."));
        return false;
    }
    QDir().mkpath(configBaseDir());
    const QString salt = QString::number(
                             QRandomGenerator::system()
                                 ->generate64(), 16)
        + QString::number(QRandomGenerator::system()
                              ->generate64(), 16);
    const QJsonObject out{
        {QStringLiteral("salt"), salt},
        {QStringLiteral("hash"), screenTimeHash(salt, newCode)},
        {QStringLiteral("locked"), m_stLocked}};
    QString error;
    if (!writeTextFile(screenTimeFile(),
                       QString::fromUtf8(QJsonDocument(out)
                                             .toJson()),
                       error)) {
        wiredFail(error);
        return false;
    }
    QFile::setPermissions(screenTimeFile(),
                          QFile::ReadOwner | QFile::WriteOwner);
    readScreenTimeLock();
    m_stUnlocked = true; // just proved/set it this session
    m_stStatus = tr("Screen Time passcode set.");
    m_wiredError.clear();
    emit wiredChanged();
    return m_stPasscodeSet;
}
bool SettingsBackend::verifyScreenTimePasscode(
        const QString& code) {
    readScreenTimeLock();
    if (!m_stPasscodeSet) {
        wiredFail(tr("No Screen Time passcode is set yet."));
        return false;
    }
    const QJsonObject o = loadScreenTimeFile();
    if (screenTimeHash(o.value(QStringLiteral("salt")).toString(),
                       code)
        != o.value(QStringLiteral("hash")).toString()) {
        wiredFail(tr("That Screen Time passcode does not "
                     "match; settings stay locked."));
        return false;
    }
    m_stUnlocked = true;
    m_stStatus = tr("Screen Time settings unlocked for this "
                    "Settings session.");
    m_wiredError.clear();
    emit wiredChanged();
    return true;
}
void SettingsBackend::setScreenTimeLocked(bool on) {
    readScreenTimeLock();
    if (on && !m_stPasscodeSet) {
        wiredFail(tr("Set a Screen Time passcode first — "
                     "locking without one would lock nobody "
                     "out and everybody in."));
        return;
    }
    if (!on && m_stLocked && !m_stUnlocked) {
        wiredFail(tr("Enter the Screen Time passcode first, "
                     "then turn the lock off."));
        return;
    }
    QJsonObject o = loadScreenTimeFile();
    o[QStringLiteral("locked")] = on;
    QString error;
    if (!writeTextFile(screenTimeFile(),
                       QString::fromUtf8(QJsonDocument(o)
                                             .toJson()),
                       error)) {
        wiredFail(error);
        return;
    }
    QFile::setPermissions(screenTimeFile(),
                          QFile::ReadOwner | QFile::WriteOwner);
    readScreenTimeLock();
    if (on) m_stUnlocked = false;
    m_stStatus = on ? tr("Screen Time settings are locked. "
                         "Downtime, restrictions and web "
                         "content changes need the passcode.")
                    : tr("Screen Time settings are unlocked.");
    m_wiredError.clear();
    emit wiredChanged();
}

void SettingsBackend::readLuksRecovery(
        std::function<void()> done) {
    // First crypttab entry names the encrypted device; its
    // key slots are the recovery-key surface (each slot is a
    // passphrase that can unlock the volume).
    QString device;
    const QString crypttab = readTextFile(
        etcRootDir() + QStringLiteral("/crypttab"));
    for (const QString& line : crypttab.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t.isEmpty() || t.startsWith(QLatin1Char('#')))
            continue;
        const QStringList f = t.split(
            QRegularExpression(QStringLiteral("\\s+")),
            Qt::SkipEmptyParts);
        if (f.size() >= 2) { device = f.at(1); break; }
    }
    if (device.isEmpty()) {
        m_luksRecovery = diskEncryption().startsWith(tr("On"))
            ? tr("Encrypted root; no crypttab entry to read "
                 "key slots from")
            : tr("No encrypted volume found");
        if (done) done();
        return;
    }
    if (device.startsWith(QStringLiteral("UUID=")))
        device = QStringLiteral("/dev/disk/by-uuid/")
            + device.mid(5);
    run(QStringLiteral("cryptsetup"),
        {QStringLiteral("luksDump"), device}, 15000,
        tr("Install cryptsetup to read LUKS key slots."),
        [this, device, done](const CmdResult& r) {
        if (!r.ok) {
            m_luksRecovery = tr("Key slots unreadable: %1")
                .arg(r.error.section(QLatin1Char('\n'), 0, 0));
        } else {
            int slotCount = 0;
            bool inKeyslots = false;
            for (const QString& line
                 : r.out.split(QLatin1Char('\n'))) {
                const QString t = line.trimmed();
                if (t == QStringLiteral("Keyslots:"))
                    inKeyslots = true;
                else if (inKeyslots
                         && !line.startsWith(QLatin1Char(' '))
                         && !line.startsWith(QLatin1Char('\t')))
                    inKeyslots = false;
                // LUKS1: "Key Slot 0: ENABLED"
                // LUKS2: "  0: luks2" under Keyslots:
                if (t.startsWith(QStringLiteral("Key Slot "))
                    && t.contains(QStringLiteral("ENABLED")))
                    ++slotCount;
                else if (inKeyslots
                         && QRegularExpression(
                                QStringLiteral("^[0-9]+: luks2"))
                                .match(t).hasMatch())
                    ++slotCount;
            }
            m_luksRecovery = tr(
                "%1 key slot(s) in use · add a recovery key: "
                "cryptsetup luksAddKey %2")
                .arg(slotCount).arg(device);
        }
        if (done) done();
    });
}

// --- Connect/System pending pass 2 -------------------------------------
// App source (pacman SigLevel), lockdown composite (USB default +
// stealth + Bluetooth discoverable), store content (Flatpak
// install polkit deny), daily app/screen limit (user timer
// counting non-idle minutes), login-window accessibility and
// device-profile live reads, Bluetooth pairing-agent read, and
// privacy mediating-service states. Same honesty rules: writes
// settle on a re-read, refusals are exact, unknowns never read
// as off, and rows with no consumer keep saying so in the pane.

void SettingsBackend::readAppSource() {
    QFile f(etcRootDir() + QStringLiteral("/pacman.conf"));
    if (!f.open(QIODevice::ReadOnly)) {
        m_appSource = tr("Unknown");
        return;
    }
    // Parse EVERY section, not just [options]: a per-repository
    // SigLevel overrides the global one in pacman, so reporting
    // the [options] label alone is false assurance while e.g.
    // [visionos] SigLevel = Optional (Vision packages are not
    // signed yet) still accepts unsigned Vision packages under
    // a "Store only" global setting. The label below therefore
    // names any repository whose own SigLevel is weaker than
    // the global claim as exempt. Nothing here rewrites the
    // [visionos] line: flipping it to Required TrustedOnly
    // before signed Vision packages exist would break Vision
    // updates, so until signing lands the exemption is stated,
    // not hidden.
    QString section;
    QString sigLevel;
    // repo name -> its SigLevel, in file order.
    QList<QPair<QString, QString>> repoLevels;
    for (const QString& line :
         QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t.startsWith(QLatin1Char('['))
            && t.contains(QLatin1Char(']'))) {
            section = t.mid(1, t.indexOf(QLatin1Char(']')) - 1)
                          .trimmed();
            continue;
        }
        if (t.startsWith(QLatin1Char('#'))) {
            // A commented-out section header ends the section
            // above it; its lines must not be attributed to
            // the previous repository.
            if (t.contains(QLatin1Char('['))) section.clear();
            continue;
        }
        if (section.isEmpty()) continue;
        static const QRegularExpression re(QStringLiteral(
            "^SigLevel\\s*=\\s*(.+)$"));
        const auto m = re.match(t);
        if (!m.hasMatch()) continue;
        const QString level = m.captured(1).trimmed();
        if (section == QStringLiteral("options")) {
            if (sigLevel.isEmpty()) sigLevel = level;
        } else {
            bool seen = false;
            for (const auto& repo : repoLevels)
                if (repo.first == section) seen = true;
            if (!seen) repoLevels.append({section, level});
        }
    }
    if (sigLevel.isEmpty()) {
        // pacman has a compiled default, but Settings will not
        // guess which policy a hand-edited file means.
        m_appSource = tr("Custom (no SigLevel set)");
        return;
    }
    // Strength of a SigLevel for the package-signature claim
    // this pane makes: Never < Optional (unsigned accepted)
    // < Required < Required TrustedOnly. -1 = not a level
    // this pane can rank, so it never qualifies or clears
    // the label by guesswork.
    const auto rank = [](const QString& level) {
        const QStringList tokens = level.split(
            QRegularExpression(QStringLiteral("\\s+")),
            Qt::SkipEmptyParts);
        if (tokens.contains(QStringLiteral("Never"))) return 0;
        if (tokens.contains(QStringLiteral("Required"))
            && tokens.contains(QStringLiteral("TrustedOnly")))
            return 3;
        if (tokens.contains(QStringLiteral("Required")))
            return 2;
        if (tokens.contains(QStringLiteral("Optional")))
            return 1;
        return -1;
    };
    const int globalRank = rank(sigLevel);
    QString label;
    if (globalRank == 0)
        label = tr("Anywhere");
    else if (globalRank == 3)
        label = tr("Store only");
    else if (globalRank == 2)
        label = tr("Store & known developers");
    else {
        m_appSource = tr("Custom (SigLevel %1)").arg(sigLevel);
        return;
    }
    QStringList exempt;
    for (const auto& repo : repoLevels) {
        const int repoRank = rank(repo.second);
        if (repoRank >= 0 && repoRank < globalRank)
            exempt.append(
                repo.first == QStringLiteral("visionos")
                    ? tr("Vision repo")
                    : tr("%1 repo").arg(repo.first));
    }
    m_appSource = exempt.isEmpty()
        ? label
        : tr("%1 (%2 exempt)")
              .arg(label, exempt.join(QStringLiteral(", ")));
}
void SettingsBackend::setAppSource(const QString& label) {
    QString sigLevel;
    if (label == tr("Store only"))
        sigLevel = QStringLiteral("Required TrustedOnly");
    else if (label == tr("Store & known developers"))
        sigLevel = QStringLiteral("Required DatabaseOptional");
    else if (label == tr("Anywhere"))
        sigLevel = QStringLiteral("Never");
    else {
        wiredFail(tr("Not an app source this pane offers: %1")
                      .arg(label));
        return;
    }
    if (m_wiredBusy) return;
    const QString conf = etcRootDir()
        + QStringLiteral("/pacman.conf");
    if (!QFile::exists(conf)) {
        wiredFail(tr("No pacman.conf at %1, so package signature "
                     "checking cannot be set here.").arg(conf));
        return;
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    // Replace the first SigLevel in [options], insert one at the
    // end of [options] when absent, or append an [options]
    // section when the file has none. Other sections untouched
    // on purpose: a repository SigLevel (today the unsigned
    // [visionos] Optional) keeps overriding this global level
    // until signed packages exist for that repository, and
    // readAppSource() says so in the label instead of letting
    // "Store only" claim more than pacman enforces.
    const QString script = QStringLiteral(
        "awk -v sig=\"$2\" '"
        "BEGIN { inOpt=0; seenOpt=0; done=0 } "
        "/^\\[options\\]/ { inOpt=1; seenOpt=1; print; next } "
        "/^\\[/ { if (inOpt && !done) "
        "{ print \"SigLevel = \" sig; done=1 } inOpt=0 } "
        "{ if (inOpt && !done && "
        "$0 ~ /^[ \\t]*SigLevel[ \\t]*=/) "
        "{ $0 = \"SigLevel = \" sig; done=1 } print } "
        "END { if (!done && inOpt) print \"SigLevel = \" sig; "
        "else if (!seenOpt) "
        "{ print \"[options]\"; print \"SigLevel = \" sig } }' "
        "\"$1\" > \"$1.vision-tmp\" && mv \"$1.vision-tmp\" \"$1\"");
    run(QStringLiteral("pkexec"),
        {QStringLiteral("sh"), QStringLiteral("-c"), script,
         QStringLiteral("sh"), conf, sigLevel},
        120000, kPkexecHint,
        [this, label](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readSecurityExtras([this, label, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (m_appSource == label)
                m_wiredError.clear();
            else if (m_appSource.startsWith(
                         label + QStringLiteral(" (")))
                // Applied, with a repository exemption the
                // global level cannot override (unsigned
                // [visionos] today). Say so plainly rather
                // than reporting unqualified success.
                m_wiredError = tr(
                    "Applications were set to %1. %2: a "
                    "repository SigLevel in pacman.conf "
                    "overrides the global level, so packages "
                    "from the exempt repository are not "
                    "signature-checked until that repository "
                    "is signed.")
                    .arg(label, m_appSource);
            else
                m_wiredError = tr(
                    "Applications were set to %1, but "
                    "pacman.conf still reports %2.")
                    .arg(label, m_appSource);
            emit wiredChanged();
        });
    });
}

void SettingsBackend::readLockdownState() {
    // Stealth half is the live sysctls, whoever set them
    // (same read as readFirewall, so the composite never
    // waits on it).
    readStealthState(m_stealthKnown, m_stealth);
    const bool usbKnown = m_usbBusCount == 0
        || m_usbAccessories == tr("Allow")
        || m_usbAccessories == tr("Deny");
    m_lockdownKnown = m_stealthKnown && usbKnown;
    m_lockdown = m_lockdownKnown && m_stealth
        && (m_usbBusCount == 0
            || m_usbAccessories == tr("Deny"));
}
void SettingsBackend::setLockdown(bool on) {
    if (m_wiredBusy) return;
    QDir usb(sysRootDir() + QStringLiteral("/bus/usb/devices"));
    QStringList paths;
    for (const QString& e :
         usb.entryList({QStringLiteral("usb*")},
                       QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString path = usb.filePath(e)
            + QStringLiteral("/authorized_default");
        if (QFile::exists(path)) paths.append(path);
    }
    const QString persist = stealthPersist(on);
    const QString conf = stealthConfPath();
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    // Security batch1120: the USB half gets the same udev
    // persistence rule as accessories Deny -- stealth was
    // persisted via sysctl.d but authorized_default reset
    // to 1 at boot, quietly dropping Lockdown's USB half.
    // On installs the rule, off removes it (off restores
    // USB Allow, as the row says), in the same pkexec.
    QStringList args = {QStringLiteral("sh"),
        QStringLiteral("-c"),
        QStringLiteral(
            "v=\"$1\"; s=\"$2\"; persist=\"$3\"; conf=\"$4\"; "
            "v4=\"$5\"; v6=\"$6\"; "
            "rule=\"$7\"; ruletext=\"$8\"; "
            "if [ \"$v\" = 0 ]; then "
            "mkdir -p \"$(dirname \"$rule\")\" && "
            "printf %s \"$ruletext\" > \"$rule\" || exit 1; "
            "else rm -f \"$rule\" || exit 1; fi; "
            "shift 8; for p in \"$@\"; do "
            "echo \"$v\" > \"$p\" || exit 1; done; "
            "printf %s \"$s\" > \"$v4\" && "
            "{ [ ! -e \"$v6\" ] || "
            "printf %s \"$s\" > \"$v6\"; } && "
            "mkdir -p \"$(dirname \"$conf\")\" && "
            "printf %s \"$persist\" > \"$conf\""),
        QStringLiteral("sh"),
        on ? QStringLiteral("0") : QStringLiteral("1"),
        on ? QStringLiteral("1") : QStringLiteral("0"),
        persist, conf, stealthV4Path(), stealthV6Path(),
        usbDenyRulePath(), usbDenyRuleContent()};
    args += paths;
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        auto settle = [this, on, setError](const QString& btError) {
            readSecurityExtras([this, on, setError, btError] {
                m_wiredBusy = false;
                if (!setError.isEmpty())
                    m_wiredError = setError;
                else if (!m_lockdownKnown || m_lockdown != on)
                    m_wiredError = tr(
                        "Lockdown mode was turned %1, but its "
                        "USB/stealth halves still report %2.")
                        .arg(on ? tr("on") : tr("off"),
                             m_lockdownKnown
                                 ? (m_lockdown ? tr("on")
                                               : tr("off"))
                                 : tr("unknown"));
                else if (on && !usbDenyRuleInstalled())
                    m_wiredError = tr(
                        "Lockdown is on, but the USB "
                        "persistence rule %1 is missing, so "
                        "its USB half would not survive a "
                        "restart.").arg(usbDenyRulePath());
                else if (!on && usbDenyRuleInstalled())
                    m_wiredError = tr(
                        "Lockdown is off, but the USB Deny "
                        "persistence rule %1 is still "
                        "installed, so a restart would hold "
                        "new accessories unauthorised again.")
                        .arg(usbDenyRulePath());
                else if (!btError.isEmpty())
                    m_wiredError = tr(
                        "Lockdown is on, but Bluetooth "
                        "discoverable could not be turned "
                        "off: %1").arg(btError);
                emit wiredChanged();
                emit connectChanged();
            });
        };
        // Discoverable off is a user-session BlueZ call, no
        // pkexec; only attempted when the adapter is powered.
        if (on && setError.isEmpty() && m_btPowered)
            run(QStringLiteral("bluetoothctl"),
                {QStringLiteral("discoverable"),
                 QStringLiteral("off")},
                10000, kBtHint,
                [settle](const CmdResult& r2) {
                settle(r2.ok
                           && r2.out.contains(
                                  QStringLiteral("succeeded"))
                       ? QString() : r2.error);
            });
        else
            settle(QString());
    });
}

void SettingsBackend::readStoreContent() {
    QFile f(etcRootDir() + QStringLiteral(
        "/polkit-1/rules.d/47-vision-store.rules"));
    if (!f.exists()) {
        m_storeContent = tr("All");
        return;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        m_storeContent = tr("Unknown");
        return;
    }
    const QString text = QString::fromUtf8(f.readAll());
    m_storeContent = text.contains(QStringLiteral(
            "// vision-store-content: none"))
        ? tr("None") : tr("Unknown");
}
void SettingsBackend::setStoreContent(const QString& label) {
    if (screenTimeWriteRefused(tr("Allowed store content")))
        return;
    if (label == tr("Age-appropriate")) {
        wiredFail(tr("Age-appropriate store content cannot be "
                     "enforced here: Flatpak and pacman carry no "
                     "age-rating gate Settings can switch on, so "
                     "nothing was changed."));
        return;
    }
    if (label != tr("All") && label != tr("None")) {
        wiredFail(tr("Not a store-content choice this pane "
                     "offers: %1").arg(label));
        return;
    }
    if (m_wiredBusy) return;
    const QString dest = etcRootDir() + QStringLiteral(
        "/polkit-1/rules.d/47-vision-store.rules");
    QStringList args;
    if (label == tr("None")) {
        const QString content = QStringLiteral(
            "// Managed by Vision Settings — Allowed store\n"
            "// content: None. Flatpak installs are denied by\n"
            "// polkit; pacman in a terminal is not gated.\n"
            "// vision-store-content: none\n"
            "polkit.addRule(function(action, subject) {\n"
            "    if (action.id == "
            "\"org.freedesktop.Flatpak.app-install\" ||\n"
            "        action.id == "
            "\"org.freedesktop.Flatpak.runtime-install\")\n"
            "        return polkit.Result.NO;\n"
            "});\n");
        args = rootInstallArgs(content, dest);
    } else {
        args = {QStringLiteral("rm"), QStringLiteral("-f"), dest};
    }
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, label](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readSecurityExtras([this, label, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (m_storeContent != label)
                m_wiredError = tr(
                    "Allowed store content was set to %1, but "
                    "the polkit rules file still reports %2.")
                    .arg(label, m_storeContent);
            emit wiredChanged();
        });
    });
}

static int appLimitMinutes(const QString& label) {
    if (label == QStringLiteral("2 hours")) return 120;
    if (label == QStringLiteral("4 hours")) return 240;
    if (label == QStringLiteral("6 hours")) return 360;
    if (label == QStringLiteral("8 hours")) return 480;
    return 0;
}
static QString appLimitUsageText(int minutes) {
    if (minutes <= 0)
        return QObject::tr("Not counted yet today");
    if (minutes < 60)
        return QObject::tr("%1 min today").arg(minutes);
    return QObject::tr("%1 h %2 min today")
        .arg(minutes / 60).arg(minutes % 60);
}
void SettingsBackend::readAppLimitSpec() {
    const QString timerPath = configBaseDir()
        + QStringLiteral("/systemd/user/glass-app-limit.timer");
    QFile f(timerPath);
    if (f.open(QIODevice::ReadOnly)) {
        static const QRegularExpression marker(QStringLiteral(
            "# vision-app-limit: limit=(.+) block=([01])"));
        const auto m = marker.match(
            QString::fromUtf8(f.readAll()));
        if (m.hasMatch()) {
            m_appLimit[QStringLiteral("limit")] =
                m.captured(1).trimmed();
            m_appLimit[QStringLiteral("block")] =
                m.captured(2) == QStringLiteral("1");
        }
    }
    // Usage state written by the watcher: "YYYY-MM-DD minutes
    // notified". A stale date means today has not counted yet.
    const QString stateHome =
        qEnvironmentVariable("XDG_STATE_HOME");
    const QString statePath = (stateHome.isEmpty()
            ? QDir::homePath() + QStringLiteral("/.local/state")
            : stateHome)
        + QStringLiteral("/vision/app-limit/usage");
    int minutes = 0;
    QFile state(statePath);
    if (state.open(QIODevice::ReadOnly)) {
        const QStringList fields =
            QString::fromUtf8(state.readAll()).trimmed()
                .split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (fields.size() >= 2
            && fields.at(0) == QDate::currentDate().toString(
                   Qt::ISODate))
            minutes = fields.at(1).toInt();
    }
    m_appLimit[QStringLiteral("usageToday")] =
        appLimitUsageText(minutes);
}
void SettingsBackend::applyAppLimit() {
    if (screenTimeWriteRefused(tr("App Limits"))) return;
    if (m_wiredBusy) {
        // Latest spec is already in m_appLimit; retry once the
        // in-flight write settles instead of dropping the edit.
        QTimer::singleShot(600, this,
                           [this] { applyAppLimit(); });
        return;
    }
    const QString limit =
        m_appLimit.value(QStringLiteral("limit")).toString();
    const bool block =
        m_appLimit.value(QStringLiteral("block")).toBool();
    const bool on = appLimitMinutes(limit) > 0;
    const QString marker = QStringLiteral(
        "# vision-app-limit: limit=%1 block=%2\n")
        .arg(limit, block ? QStringLiteral("1")
                          : QStringLiteral("0"));
    // The watcher script is user-owned; the timer runs it every
    // minute. Idle minutes (loginctl IdleHint) do not count.
    const QString scriptDir = QStandardPaths::writableLocation(
            QStandardPaths::GenericDataLocation)
        + QStringLiteral("/vision");
    QDir().mkpath(scriptDir);
    const QString scriptPath = scriptDir
        + QStringLiteral("/app-limit.sh");
    const QString script = QStringLiteral(
        "#!/bin/sh\n"
        "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
        "/usr/bin:/sbin:/bin; export PATH\n"
        "# Vision daily screen limit: count non-idle minutes,\n"
        "# notify at the limit, optionally lock the session.\n"
        "limit=%1\nblock=%2\n"
        "mkdir=%5\n"
        "date=%6\n"
        "id=%7\n"
        "mv=%8\n"
        "rm=%9\n"
        "state_dir=\"${XDG_STATE_HOME:-$HOME/.local/state}"
        "/vision/app-limit\"\n"
        "file=\"$state_dir/usage\"\n"
        "rc=0\n"
        "\"$mkdir\" -p \"$state_dir\" || rc=1\n"
        "write_state() {\n"
        "  if [ -d \"$file\" ]; then return 1; fi\n"
        "  tmp=\"$file.tmp.$$\"\n"
        "  if printf '%s %s %s\\n' \"$today\" "
        "\"$minutes\" \"$notified\" > \"$tmp\" "
        "&& \"$mv\" \"$tmp\" \"$file\"; then return 0; fi\n"
        "  \"$rm\" -f \"$tmp\"\n"
        "  return 1\n"
        "}\n"
        "today=$(\"$date\" +%F)\n"
        "if [ -z \"$today\" ]; then exit 1; fi\n"
        "saved=\"\"; minutes=0; notified=0\n"
        "if [ -f \"$file\" ]; then\n"
        "  read saved minutes notified < \"$file\"\n"
        "fi\n"
        "if [ \"$saved\" != \"$today\" ]; then\n"
        "  minutes=0; notified=0\n"
        "fi\n"
        "case \"$minutes\" in ''|*[!0-9]*) "
        "minutes=0; rc=1;; esac\n"
        "case \"$notified\" in 0|1) ;; "
        "*) notified=0; rc=1;; esac\n"
        "idle=$(\"%4\" show-user \"$(\"$id\" -un)\" -p IdleHint "
        "--value 2>/dev/null)\n"
        "irc=$?\n"
        "if [ \"$irc\" -eq 0 ] && [ \"$idle\" != \"yes\" ] && "
        "[ \"$idle\" != \"no\" ]; then\n"
        "  irc=1\n"
        "fi\n"
        "if [ \"$idle\" = \"no\" ]; then\n"
        "  minutes=$((minutes + 1))\n"
        "fi\n"
        "if [ \"$rc\" -eq 0 ]; then rc=$irc; fi\n"
        "write_state || rc=1\n"
        "if [ \"$limit\" -gt 0 ] && "
        "[ \"$minutes\" -ge \"$limit\" ]; then\n"
        "  if [ \"$notified\" != \"1\" ]; then\n"
        "    \"%3\" 'Screen Time limit' "
        "'You have reached your daily screen limit.'\n"
        "    nrc=$?\n"
        "    if [ \"$nrc\" -eq 0 ]; then\n"
        "      notified=1\n"
        "      write_state || rc=1\n"
        "    else\n"
        "      rc=$nrc\n"
        "    fi\n"
        "  fi\n"
        "  if [ \"$block\" = \"1\" ]; then\n"
        "    \"%4\" lock-session\n"
        "    lrc=$?\n"
        "    if [ \"$rc\" -eq 0 ]; then rc=$lrc; fi\n"
        "  fi\n"
        "fi\n"
        "exit $rc\n")
        .arg(appLimitMinutes(limit))
        .arg(block ? QStringLiteral("1") : QStringLiteral("0"),
             exeOr(QStringLiteral("notify-send")),
             exeOr(QStringLiteral("loginctl")),
             shellQuote(exeOr(QStringLiteral("mkdir"))),
             shellQuote(exeOr(QStringLiteral("date"))),
             shellQuote(exeOr(QStringLiteral("id"))),
             shellQuote(exeOr(QStringLiteral("mv"))),
             shellQuote(exeOr(QStringLiteral("rm"))));
    QString error;
    if (!writeTextFile(scriptPath, script, error)) {
        wiredFail(error);
        return;
    }
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision daily screen limit\n\n"
        "[Service]\nType=oneshot\nExecStart=/bin/sh %1\n")
        .arg(systemdQuotedPath(scriptPath));
    const QString timer = marker + QStringLiteral(
        "[Unit]\nDescription=Vision daily screen limit\n\n"
        "[Timer]\nOnBootSec=1min\nOnUnitActiveSec=1min\n"
        "Persistent=false\n\n"
        "[Install]\nWantedBy=timers.target\n");
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    setUserUnitTimer(QStringLiteral("glass-app-limit.timer"),
                     service, timer, on,
                     [this, on, limit](const QString& setError) {
        readSecurityExtras([this, on, limit, setError] {
            m_wiredBusy = false;
            const bool known = m_appLimit
                .value(QStringLiteral("known")).toBool();
            const bool nowOn = m_appLimit
                .value(QStringLiteral("on")).toBool();
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (!known || nowOn != on
                     || m_appLimit.value(
                            QStringLiteral("limit")).toString()
                            != limit)
                m_wiredError = tr(
                    "The daily screen limit was set to %1, "
                    "but its timer still reports %2.")
                    .arg(limit,
                         known ? (nowOn ? tr("enabled")
                                        : tr("disabled"))
                               : tr("unknown"));
            emit wiredChanged();
        });
    });
}
void SettingsBackend::setAppLimit(const QString& label) {
    if (screenTimeWriteRefused(tr("App Limits"))) return;
    if (label != tr("Off") && appLimitMinutes(label) == 0) {
        wiredFail(tr("Not a daily limit this pane offers: %1")
                      .arg(label));
        return;
    }
    m_appLimit[QStringLiteral("limit")] = label;
    applyAppLimit();
}
void SettingsBackend::setAppLimitBlock(bool on) {
    if (screenTimeWriteRefused(tr("App Limits"))) return;
    m_appLimit[QStringLiteral("block")] = on;
    applyAppLimit();
}

void SettingsBackend::readLoginAccessibility() {
    // Stock SDDM greeter: no accessibility menu to switch on.
    // What can be read honestly is whether a screen reader is
    // installed and whether the greeter config already names it.
    const bool orca = !trustedExe(
        QStringLiteral("orca")).isEmpty();
    bool configured = false;
    QStringList confs{etcRootDir()
                      + QStringLiteral("/sddm.conf")};
    QDir dropIns(etcRootDir()
                 + QStringLiteral("/sddm.conf.d"));
    for (const QString& name : dropIns.entryList(
             {QStringLiteral("*.conf")}, QDir::Files))
        confs.append(dropIns.filePath(name));
    for (const QString& path : confs) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)
            && QString::fromUtf8(f.readAll()).contains(
                   QStringLiteral("orca"),
                   Qt::CaseInsensitive))
            configured = true;
    }
    m_loginAccessibility = configured
        ? tr("Screen reader configured for the greeter")
        : orca
        ? tr("Orca installed · greeter has no accessibility menu")
        : tr("Orca not installed · greeter has no "
             "accessibility menu");
}
void SettingsBackend::readDeviceProfiles() {
    // Profile files an organisation would drop in; nothing on
    // Vision enrols or applies them yet, and the pane says so.
    int count = 0;
    for (const QString& dir :
         {etcRootDir() + QStringLiteral("/vision/profiles"),
          QStringLiteral("/var/lib/vision/profiles")})
        count += QDir(dir).entryList(QDir::Files).size();
    m_deviceProfiles = count == 0
        ? tr("None installed")
        : tr("%1 profile file(s) present").arg(count);
    m_enrolmentStatus = count == 0
        ? tr("Not managed")
        : tr("Profile files present · no enrolment agent "
             "applies them yet");
}
void SettingsBackend::readBtPairingAgent() {
    // Known pairing-agent processes in this session, from /proc
    // cmdlines. Absence is reported as absence: code pairing
    // then times out, it is never shown as working.
    static const QStringList agents = {
        QStringLiteral("blueman-applet"),
        QStringLiteral("blueberry-tray"),
        QStringLiteral("mate-bluetooth-applet"),
        QStringLiteral("kbluetooth"),
        QStringLiteral("bt-agent"),
        QStringLiteral("bluetooth-agent"),
        QStringLiteral("xfce4-bluetooth"),
    };
    QString found;
    QDir proc(QStringLiteral("/proc"));
    for (const QString& entry : proc.entryList(
             QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool numeric = false;
        entry.toInt(&numeric);
        if (!numeric) continue;
        QFile f(proc.filePath(entry)
                + QStringLiteral("/cmdline"));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QString exe = QFileInfo(QString::fromUtf8(
            f.readAll().split('\0').first())).fileName();
        if (agents.contains(exe)) { found = exe; break; }
    }
    const QString pairable = m_btPairable == QStringLiteral("yes")
            ? tr("adapter pairable")
        : m_btPairable == QStringLiteral("no")
            ? tr("adapter not pairable")
            : tr("pairable state not read yet");
    m_btPairingAgent = !found.isEmpty()
        ? tr("Agent running: %1 · %2").arg(found, pairable)
        : tr("No pairing agent running · %1 · code pairing "
             "will time out").arg(pairable);
}
void SettingsBackend::readPrivacySystemServices() {
    // Capability -> mediating service on Vision. Capabilities
    // with no mediator say so instead of inventing a service.
    struct Svc { const char* title; const char* unit; bool user;
                 const char* label; };
    static const Svc svcs[] = {
        {"Location Services", "geoclue.service", false, "GeoClue"},
        {"Bluetooth", "bluetooth.service", false, "BlueZ"},
        {"Microphone", "pipewire.service", true, "PipeWire"},
        {"Camera", "pipewire.service", true, "PipeWire"},
        {"Screen & System Audio Recording",
         "xdg-desktop-portal.service", true,
         "xdg-desktop-portal"},
        {"Files and Folders", "xdg-document-portal.service",
         true, "xdg-document-portal"},
        {"Contacts", "evolution-source-registry.service", true,
         "Evolution data server"},
        {"Calendars", "evolution-source-registry.service", true,
         "Evolution data server"},
        {"Reminders", "evolution-source-registry.service", true,
         "Evolution data server"},
        {"Accessibility (control)", "at-spi-dbus-bus.service",
         true, "AT-SPI"},
        {"Full Disk Access", "udisks2.service", false, "UDisks"},
        {"Local Network", "NetworkManager.service", false,
         "NetworkManager"},
    };
    QVariantMap out;
    for (const PrivacyCap& c : kPrivacyCaps)
        out.insert(QLatin1String(c.title),
                   tr("No system service mediates this"));
    for (const Svc& s : svcs)
        out.insert(QLatin1String(s.title), tr("Reading…"));
    m_privacyServices = out;
    emit privacyChanged();
    auto step = std::make_shared<std::function<void(int)>>();
    *step = [this, step](int i) {
        const int count = int(sizeof(svcs) / sizeof(svcs[0]));
        if (i >= count) { emit privacyChanged(); return; }
        const Svc& s = svcs[i];
        readUnitState(QLatin1String(s.unit), s.user,
                      [this, step, i, s](bool known, bool active) {
            m_privacyServices.insert(
                QLatin1String(s.title),
                !known ? tr("%1 not installed")
                             .arg(QLatin1String(s.label))
                : active ? tr("%1 active")
                               .arg(QLatin1String(s.label))
                         : tr("%1 not running")
                               .arg(QLatin1String(s.label)));
            (*step)(i + 1);
        });
    };
    (*step)(0);
}

// --- Pending-reduction pass: logind lid/power-key, CPU governor,
// BlueZ aliases, hostname, ask-to-buy, crash-report retention ----
// Same honesty rules as the rest of the backend: writes settle on
// a re-read, failures surface the tool's exact stderr, unknowns
// are never shown as off. Rows with no enforceable backend
// (Bluetooth ear/noise/mic firmware, family purchase/location/
// subscription sharing, Screen Time share-across-devices and
// communication limits, SDDM list/name login window) stay
// labelled backend-pending in the panes.
void SettingsBackend::setSleepPolicy(const QString& key,
                                     const QString& label) {
    const QMap<QString, QString> actions{
        {QStringLiteral("Sleep"), QStringLiteral("suspend")},
        {QStringLiteral("Hibernate"), QStringLiteral("hibernate")},
        {QStringLiteral("Lock"), QStringLiteral("lock")},
        {QStringLiteral("Do nothing"), QStringLiteral("ignore")},
        {QStringLiteral("Shut down"), QStringLiteral("poweroff")}};
    if ((key != QStringLiteral("lid")
         && key != QStringLiteral("lidExternal")
         && key != QStringLiteral("powerKey"))
        || !actions.contains(label)) {
        m_powerError = tr("Not a lid/power-key policy this pane "
                          "offers: %1").arg(label);
        emit powerChanged();
        return;
    }
    if (m_powerBusy) {
        m_powerError = tr("Power state is still being read; "
                          "try again in a moment.");
        emit powerChanged();
        return;
    }
    // Preserve the other keys' current effective values in the
    // same drop-in (an unrecognised raw value is left out rather
    // than copied into a file logind would reject).
    m_sleep = readSleepSettings();
    const QString thisKey = key == QStringLiteral("lid")
        ? QStringLiteral("HandleLidSwitch")
        : key == QStringLiteral("lidExternal")
            ? QStringLiteral("HandleLidSwitchExternalPower")
            : QStringLiteral("HandlePowerKey");
    QString content = QStringLiteral("[Login]\n");
    for (const QString& otherKey :
         {QStringLiteral("HandleLidSwitch"),
          QStringLiteral("HandleLidSwitchExternalPower"),
          QStringLiteral("HandlePowerKey")}) {
        if (otherKey == thisKey) continue;
        const QString otherRaw =
            m_sleep.value(otherKey).toString();
        if (actions.values().contains(otherRaw))
            content += otherKey + QLatin1Char('=') + otherRaw
                + QLatin1Char('\n');
    }
    content += thisKey + QLatin1Char('=') + actions.value(label)
        + QLatin1Char('\n');
    // Batch78: trusted absolute systemctl (absent = refusal
    // before pkexec) + logind still running after the HUP
    // reload, same class as setIdleLogout.
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        m_powerError = tr("systemctl is not installed, so the "
                          "lid/power-key policy cannot be "
                          "applied.");
        emit powerChanged();
        return;
    }
    const QString dropinDir = etcRootDir()
        + QStringLiteral("/systemd/logind.conf.d");
    const QString path = dropinDir
        + QStringLiteral("/98-vision-energy.conf");
    m_powerBusy = true; m_powerError.clear(); emit powerChanged();
    run(QStringLiteral("pkexec"),
        {QStringLiteral("sh"), QStringLiteral("-c"),
         QStringLiteral("mkdir -p \"$3\" "
                        "&& printf %s \"$1\" > \"$2\" && "
                        "\"$4\" kill -s HUP systemd-logind"),
         QStringLiteral("sh"), content, path, dropinDir,
         systemctl},
        120000, kPkexecHint,
        [this, thisKey, label, actions](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        m_sleep = readSleepSettings();
        if (!setError.isEmpty()) {
            m_powerBusy = false;
            m_powerError = setError;
            emit powerChanged();
        } else if (m_sleep.value(thisKey).toString()
                   != actions.value(label)) {
            m_powerBusy = false;
            m_powerError = tr("%1 was set to %2, but logind "
                              "config still reports %3 (another "
                              "drop-in may override it).")
                .arg(thisKey, label,
                     m_sleep.value(thisKey).toString());
            emit powerChanged();
        } else {
            verifySystemUnitRunning(
                QStringLiteral("systemd-logind"),
                tr("The lid/power-key policy"),
                [this](const QString& error) {
                m_powerBusy = false;
                m_powerError = error;
                emit powerChanged();
            });
        }
    });
}
void SettingsBackend::setCpuGovernor(const QString& label) {
    readCpuGovernor();
    if (!m_governorOptions.contains(label)) {
        m_powerError = m_governorOptions.isEmpty()
            ? tr("This machine exposes no cpufreq governor "
                 "(/sys/devices/system/cpu/cpu0/cpufreq), so the "
                 "governor cannot be set here.")
            : tr("Not a governor this CPU offers: %1").arg(label);
        emit powerChanged();
        return;
    }
    if (m_powerBusy) {
        m_powerError = tr("Power state is still being read; "
                          "try again in a moment.");
        emit powerChanged();
        return;
    }
    QDir cpuDir(sysRootDir()
                + QStringLiteral("/devices/system/cpu"));
    QStringList paths;
    for (const QString& e : cpuDir.entryList(
             {QStringLiteral("cpu[0-9]*")},
             QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString f = cpuDir.filePath(e) + QStringLiteral(
            "/cpufreq/scaling_governor");
        if (QFile::exists(f)) paths << f;
    }
    if (paths.isEmpty()) {
        m_powerError = tr("No CPU exposes a scaling_governor "
                          "file, so the governor cannot be set.");
        emit powerChanged();
        return;
    }
    // Boot persistence through cpupower's config, preserving any
    // other lines already there.
    const QString dest = etcRootDir()
        + QStringLiteral("/default/cpupower");
    QStringList lines = readTextFile(dest)
        .split(QLatin1Char('\n'));
    bool replaced = false;
    for (QString& line : lines)
        if (line.trimmed().startsWith(
                QStringLiteral("governor="))) {
            line = QStringLiteral("governor='") + label
                + QLatin1Char('\'');
            replaced = true;
        }
    if (!replaced)
        lines.append(QStringLiteral("governor='") + label
                     + QLatin1Char('\''));
    const QString cpupowerContent = lines.join(QLatin1Char('\n'))
        + QLatin1Char('\n');
    QStringList args{QStringLiteral("sh"), QStringLiteral("-c"),
        kRootInstallFn + QStringLiteral(
            "v=$1; c=$2; dest=$3; shift 3; "
            "for f; do printf %s \"$v\" > \"$f\" "
            "|| exit 1; done; vi \"$dest\" 0644 \"$c\""),
        QStringLiteral("sh"), label, cpupowerContent, dest};
    args += paths;
    m_powerBusy = true; m_powerError.clear(); emit powerChanged();
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, label](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readCpuGovernor();
        m_powerBusy = false;
        if (!setError.isEmpty())
            m_powerError = setError;
        else if (m_governor != label)
            m_powerError = tr("Governor was set to %1, but "
                              "cpufreq still reports %2.")
                .arg(label, m_governor.isEmpty()
                                ? tr("unknown") : m_governor);
        emit powerChanged();
    });
}
void SettingsBackend::setBluezAlias(
        const QString& suffix, const QString& iface,
        const QString& name,
        std::function<void(const QString&)> done) {
    QDir bt(sysRootDir() + QStringLiteral("/class/bluetooth"));
    QStringList adapters = bt.entryList(
        {QStringLiteral("hci*")},
        QDir::Dirs | QDir::NoDotAndDotDot);
    if (adapters.isEmpty()) adapters << QStringLiteral("hci0");
    auto step = std::make_shared<std::function<void(int, QString)>>();
    *step = [this, step, adapters, suffix, iface, name, done](
                int i, QString lastError) {
        if (i >= adapters.size()) { done(lastError); return; }
        run(QStringLiteral("busctl"),
            {QStringLiteral("set-property"),
             QStringLiteral("org.bluez"),
             QStringLiteral("/org/bluez/") + adapters.at(i)
                 + suffix,
             iface, QStringLiteral("Alias"),
             QStringLiteral("s"), name},
            10000,
            tr("Install systemd (busctl, in the base system) so "
               "Settings can talk to BlueZ."),
            [step, i, done](const CmdResult& r) {
            if (r.ok) done(QString());
            else (*step)(i + 1, r.error);
        });
    };
    (*step)(0, QString());
}
void SettingsBackend::renameBluetoothDevice(
        const QString& address, const QString& name) {
    static const QRegularExpression addrRe(
        QStringLiteral("^[0-9A-Fa-f]{2}(:[0-9A-Fa-f]{2}){5}$"));
    const QString trimmed = name.trimmed();
    if (!addrRe.match(address).hasMatch() || trimmed.isEmpty()) {
        m_btError = tr("Not a Bluetooth device name to set: %1")
                        .arg(name);
        emit bluetoothChanged();
        return;
    }
    if (m_btBusy) return;
    QString suffix = QStringLiteral("/dev_")
        + address.toUpper().replace(QLatin1Char(':'),
                                    QLatin1Char('_'));
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    setBluezAlias(suffix, QStringLiteral("org.bluez.Device1"),
                  trimmed,
                  [this, address, trimmed](const QString& error) {
        if (!error.isEmpty()) {
            m_btBusy = false; m_btError = error;
            emit bluetoothChanged();
            return;
        }
        run(QStringLiteral("bluetoothctl"),
            {QStringLiteral("info"), address}, 8000, kBtHint,
            [this, address, trimmed](const CmdResult& r) {
            m_btBusy = false;
            const QString fail =
                btFailure(r.ok, r.out, r.err, r.error);
            if (!fail.isEmpty()) {
                m_btError = fail;
            } else if (r.out.contains(QStringLiteral("Device "))) {
                m_btDetails = parseBtInfo(address, r.out);
                if (m_btDetails.value(QStringLiteral("name"))
                        .toString() != trimmed)
                    m_btError = tr("Device was renamed to %1, "
                                   "but BlueZ still reports %2.")
                        .arg(trimmed,
                             m_btDetails.value(
                                 QStringLiteral("name"))
                                 .toString());
            } else {
                m_btError = tr("bluetoothctl reported no device "
                               "%1 after the rename.").arg(address);
            }
            emit bluetoothChanged();
            refreshBluetooth(); // device list names re-read too
        });
    });
}
void SettingsBackend::setBluetoothAlias(const QString& name) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        m_btError = tr("The Bluetooth name cannot be empty.");
        emit bluetoothChanged();
        return;
    }
    if (m_btBusy) return;
    m_btBusy = true; m_btError.clear(); emit bluetoothChanged();
    setBluezAlias(QString(), QStringLiteral("org.bluez.Adapter1"),
                  trimmed,
                  [this, trimmed](const QString& error) {
        m_btBusy = false;
        if (!error.isEmpty()) {
            m_btError = error;
            emit bluetoothChanged();
            return;
        }
        emit bluetoothChanged();
        refreshBluetooth(); // alias settles on the show re-read
    });
}
void SettingsBackend::setHostName(const QString& name) {
    static const QRegularExpression hostRe(QStringLiteral(
        "^[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?$"));
    const QString trimmed = name.trimmed();
    if (!hostRe.match(trimmed).hasMatch()) {
        m_networkError = tr("Not a valid computer name: %1 "
                            "(letters, digits and hyphens, up "
                            "to 63 characters)").arg(name);
        emit networkChanged();
        return;
    }
    if (m_networkBusy) {
        m_networkError = tr("Network state is still being read; "
                            "try again in a moment.");
        emit networkChanged();
        return;
    }
    m_networkBusy = true; m_networkError.clear();
    emit networkChanged();
    run(QStringLiteral("pkexec"),
        {QStringLiteral("hostnamectl"),
         QStringLiteral("set-hostname"), trimmed},
        120000, kPkexecHint,
        [this, trimmed](const CmdResult& r) {
        m_networkBusy = false;
        if (!r.ok)
            m_networkError = r.error;
        else if (hostName() != trimmed)
            m_networkError = tr("Computer name was set to %1, "
                                "but the system still reports %2.")
                .arg(trimmed, hostName());
        emit networkChanged();
    });
}
void SettingsBackend::readAskToBuy() {
    QFile f(etcRootDir() + QStringLiteral(
        "/polkit-1/rules.d/49-vision-ask-to-buy.rules"));
    if (!f.exists()) {
        m_askToBuyKnown = true; m_askToBuy = false;
        return;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        m_askToBuyKnown = false;
        return;
    }
    const QString text = QString::fromUtf8(f.readAll());
    if (!text.contains(QStringLiteral("// vision-ask-to-buy:"))) {
        m_askToBuyKnown = false;
        return;
    }
    m_askToBuyKnown = true;
    m_askToBuy = text.contains(
        QStringLiteral("// vision-ask-to-buy: on=1"));
}
void SettingsBackend::setAskToBuy(bool on) {
    if (screenTimeWriteRefused(tr("Ask to buy"))) return;
    if (m_wiredBusy) return;
    const QString dest = etcRootDir() + QStringLiteral(
        "/polkit-1/rules.d/49-vision-ask-to-buy.rules");
    QStringList args;
    if (on) {
        const QString content = QStringLiteral(
            "// Managed by Vision Settings — Ask to buy.\n"
            "// Installing software demands administrator\n"
            "// authentication; without this rule the system\n"
            "// default applies.\n"
            "// vision-ask-to-buy: on=1\n"
            "polkit.addRule(function(action, subject) {\n"
            "    if (action.id ==\n"
            "        \"org.freedesktop.packagekit."
            "package-install\" ||\n"
            "        action.id ==\n"
            "        \"org.freedesktop.packagekit."
            "package-install-untrusted\" ||\n"
            // Batch1095: system Flatpak installs ask too;
            // Store's --user lane never reaches polkit and
            // is gated in Store itself (installgate.h).
            "        action.id ==\n"
            "        \"org.freedesktop.Flatpak.app-install\" ||\n"
            "        action.id ==\n"
            "        \"org.freedesktop.Flatpak."
            "runtime-install\" ||\n"
            "        (action.id ==\n"
            "         \"org.freedesktop.policykit.exec\" &&\n"
            "         action.lookup(\"program\") ==\n"
            "         \"/usr/bin/pacman\"))\n"
            "        return polkit.Result.AUTH_ADMIN_KEEP;\n"
            "});\n");
        args = rootInstallArgs(content, dest);
    } else {
        args = {QStringLiteral("rm"), QStringLiteral("-f"), dest};
    }
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    run(QStringLiteral("pkexec"), args, 120000, kPkexecHint,
        [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readSecurityExtras([this, on, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (!m_askToBuyKnown || m_askToBuy != on)
                m_wiredError = tr("Ask to buy was turned %1, "
                                  "but the polkit rules file "
                                  "does not confirm it.")
                    .arg(on ? tr("on") : tr("off"));
            emit wiredChanged();
        });
    });
}
// Security batch1140: effective systemd Storage= for
// coredump.conf/journald.conf, parsed the way systemd parses
// it. The old readers grouped drop-ins by directory (/usr/lib,
// then /run, then /etc, last wins) and read only the /etc main
// file, so a vendor 99-*.conf Storage=external overrode
// Settings' own /etc 49-vision-*.conf Storage=none in reality
// while the crash-report row settled OFF -- dumps kept being
// retained after the user turned retention off (same shape for
// journal storage). systemd instead: the main file is the
// first existing of /etc, /run, /usr/lib; drop-ins from all
// three .d directories sort lexicographically by filename
// regardless of directory, a same-named file in a stronger
// directory masks the weaker one, drop-ins override the main
// file, and Storage= counts only inside its section. An empty
// Storage= resets to the documented default.
static QString effectiveSystemdStorage(const QString& conf,
                                       const QString& section,
                                       const QString& fallback) {
    const QStringList dirs{
        etcRootDir() + QStringLiteral("/systemd"),
        gatedTestRoot("GLASS_SETTINGS_RUN_ROOT",
                      QStringLiteral("/run"))
            + QStringLiteral("/systemd"),
        gatedTestRoot("GLASS_SETTINGS_USRLIB_ROOT",
                      QStringLiteral("/usr/lib"))
            + QStringLiteral("/systemd")};
    QString storage = fallback;
    auto parse = [&](const QString& file) {
        bool inSection = false;
        for (const QString& raw :
             readTextFile(file).split(QLatin1Char('\n'))) {
            const QString t = raw.trimmed();
            if (t.startsWith(QLatin1Char('['))
                && t.endsWith(QLatin1Char(']'))) {
                inSection = t.mid(1, t.size() - 2).trimmed()
                            == section;
            } else if (inSection
                       && t.startsWith(QStringLiteral("Storage="))) {
                const QString v =
                    t.mid(8).trimmed().toLower();
                storage = v.isEmpty() ? fallback : v;
            }
        }
    };
    for (const QString& dir : dirs) {
        const QString main = dir + QLatin1Char('/') + conf;
        if (QFileInfo::exists(main)) {
            parse(main);
            break;
        }
    }
    QMap<QString, QString> dropins;  // basename -> path
    for (int i = dirs.size() - 1; i >= 0; --i) {
        const QString dropDir = dirs.at(i) + QLatin1Char('/')
                                + conf + QStringLiteral(".d");
        for (const QString& name :
             QDir(dropDir).entryList({QStringLiteral("*.conf")},
                                     QDir::Files, QDir::Name))
            dropins.insert(name, dropDir + QLatin1Char('/') + name);
    }
    for (const QString& file : dropins) parse(file);
    return storage;
}
void SettingsBackend::readCrashReports() {
    const QString storage = effectiveSystemdStorage(
        QStringLiteral("coredump.conf"),
        QStringLiteral("Coredump"), QStringLiteral("external"));
    m_crashReportsKnown = true;
    m_crashReports = storage != QStringLiteral("none");
}
void SettingsBackend::setCrashReports(bool on) {
    if (m_wiredBusy) return;
    const QString content = QStringLiteral(
        "# Managed by Vision Settings — crash-report retention.\n"
        "# Dumps stay on this computer; nothing is uploaded.\n"
        "[Coredump]\nStorage=%1\n")
        .arg(on ? QStringLiteral("external")
                : QStringLiteral("none"));
    // 99- so the choice also beats vendor drop-ins sorting
    // before it; the stale 49- file from older builds is
    // removed in the same approval so it cannot resurrect.
    const QString dest = etcRootDir() + QStringLiteral(
        "/systemd/coredump.conf.d/99-vision-crash-reports.conf");
    const QString stale = etcRootDir() + QStringLiteral(
        "/systemd/coredump.conf.d/49-vision-crash-reports.conf");
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    run(QStringLiteral("pkexec"),
        {QStringLiteral("sh"), QStringLiteral("-c"),
         kRootInstallFn
             + QStringLiteral("vi \"$2\" 0644 \"$1\" "
                              "&& rm -f \"$3\""),
         QStringLiteral("vision-crash-reports"), content, dest,
         stale},
        120000, kPkexecHint,
        [this, on](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readSecurityExtras([this, on, setError] {
            m_wiredBusy = false;
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (!m_crashReportsKnown
                     || m_crashReports != on)
                m_wiredError = tr("Crash-report retention was "
                                  "turned %1, but coredump "
                                  "config does not confirm it "
                                  "(another drop-in may "
                                  "override it).")
                    .arg(on ? tr("on") : tr("off"));
            emit wiredChanged();
        });
    });
}

void SettingsBackend::readJournalStorage() {
    // Effective journald Storage via effectiveSystemdStorage
    // (batch1140); unset anywhere is systemd's documented
    // auto default. Values the picker does not offer (none)
    // stay verbatim.
    const QString storage = effectiveSystemdStorage(
        QStringLiteral("journald.conf"),
        QStringLiteral("Journal"), QStringLiteral("auto"));
    m_journalStorage = storage == QStringLiteral("auto")
            ? tr("Automatic")
        : storage == QStringLiteral("persistent")
            ? tr("Persistent")
        : storage == QStringLiteral("volatile")
            ? tr("Volatile") : storage;
}
void SettingsBackend::setJournalStorage(const QString& label) {
    const QString value = label == tr("Automatic")
            ? QStringLiteral("auto")
        : label == tr("Persistent") ? QStringLiteral("persistent")
        : label == tr("Volatile") ? QStringLiteral("volatile")
                                  : QString();
    if (value.isEmpty()) {
        wiredFail(tr("Unknown system log storage: %1").arg(label));
        return;
    }
    if (m_wiredBusy) return;
    const QString content = QStringLiteral(
        "# Managed by Vision Settings \u2014 system log storage.\n"
        "[Journal]\nStorage=%1\n").arg(value);
    // 99- + stale 49- removal, as in setCrashReports.
    const QString dest = etcRootDir() + QStringLiteral(
        "/systemd/journald.conf.d/99-vision-journal-storage.conf");
    const QString stale = etcRootDir() + QStringLiteral(
        "/systemd/journald.conf.d/49-vision-journal-storage.conf");
    // Batch78: trusted absolute systemctl (absent = refusal
    // before pkexec) + journald still running after the
    // restart -- config re-read alone read clean when
    // journald died on restart and logging stayed broken.
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        wiredFail(tr("systemctl is not installed, so system "
                     "log storage cannot be applied."));
        return;
    }
    m_wiredBusy = true; m_wiredError.clear(); emit wiredChanged();
    // One approval: install the drop-in and restart journald so
    // it applies now, not at next boot. Content/dest travel as
    // argv, never interpolated into the shell string.
    run(QStringLiteral("pkexec"),
        {QStringLiteral("sh"), QStringLiteral("-c"),
         kRootInstallFn + QStringLiteral(
             "vi \"$2\" 0644 \"$1\" && rm -f \"$4\" && "
             "\"$3\" restart systemd-journald"),
         QStringLiteral("vision-journal-storage"), content, dest,
         systemctl, stale},
        120000, kPkexecHint,
        [this, label](const CmdResult& r) {
        const QString setError = r.ok ? QString() : r.error;
        readSecurityExtras([this, label, setError] {
            if (!setError.isEmpty()) {
                m_wiredBusy = false;
                m_wiredError = setError;
                emit wiredChanged();
            } else if (m_journalStorage != label) {
                m_wiredBusy = false;
                m_wiredError = tr(
                    "System log storage was set to %1, but "
                    "journald config still reports %2 (another "
                    "drop-in may override it).")
                    .arg(label, m_journalStorage);
                emit wiredChanged();
            } else {
                verifySystemUnitRunning(
                    QStringLiteral("systemd-journald"),
                    tr("System log storage"),
                    [this](const QString& error) {
                    m_wiredBusy = false;
                    m_wiredError = error;
                    emit wiredChanged();
                });
            }
        });
    });
}

// --- Pending-reduction pass 2: communication limits, Always
// Allowed, Bluetooth-device audio processing ------------------
// Communication limits freeze known communication apps with
// SIGSTOP (resumed with SIGCONT, only PIDs this watcher froze
// and whose /proc comm still matches) at the level chosen for
// outside/inside the Downtime window. It cannot tell people
// apart inside an app — Contacts Only / Specific Contacts are
// app exemptions, and the pane says so. Bluetooth noise/mic
// rows are PipeWire processing on this computer (echo-cancel
// source, remap-source channel, pause-on-disconnect watcher);
// the headset's own ANC and wear detection stay firmware and
// the pane says that too. Rows with no enforceable backend
// (family purchase/location/subscription sharing, Screen Time
// share-across-devices, SDDM list/name login window, Focus
// allowed people/filters) stay labelled backend-pending.
static QString commLevelCode(const QString& label) {
    if (label == QStringLiteral("Everyone"))
        return QStringLiteral("Everyone");
    if (label == QStringLiteral("Contacts Only"))
        return QStringLiteral("ContactsOnly");
    if (label == QStringLiteral("Specific Contacts"))
        return QStringLiteral("SpecificContacts");
    if (label == QStringLiteral("No One"))
        return QStringLiteral("NoOne");
    return QString();
}
static QString commLevelLabel(const QString& code) {
    if (code == QStringLiteral("Everyone"))
        return QStringLiteral("Everyone");
    if (code == QStringLiteral("ContactsOnly"))
        return QStringLiteral("Contacts Only");
    if (code == QStringLiteral("SpecificContacts"))
        return QStringLiteral("Specific Contacts");
    if (code == QStringLiteral("NoOne"))
        return QStringLiteral("No One");
    return QString();
}
void SettingsBackend::readCommLimitsSpec() {
    QFile f(configBaseDir()
            + QStringLiteral("/systemd/user/"
                             "glass-comm-limits.timer"));
    if (!f.open(QIODevice::ReadOnly)) return;
    static const QRegularExpression marker(QStringLiteral(
        "# vision-comm-limits: screen=(\\w+) downtime=(\\w+) "
        "always=(\\S*) specific=(\\S*)"));
    const auto m = marker.match(QString::fromUtf8(f.readAll()));
    if (!m.hasMatch()) return;
    const QString screen = commLevelLabel(m.captured(1));
    const QString downtime = commLevelLabel(m.captured(2));
    if (!screen.isEmpty())
        m_commLimits[QStringLiteral("duringScreenTime")] = screen;
    if (!downtime.isEmpty())
        m_commLimits[QStringLiteral("duringDowntime")] = downtime;
    m_commLimits[QStringLiteral("alwaysAllowed")] =
        m.captured(3).isEmpty()
            ? QStringList()
            : m.captured(3).split(QLatin1Char(','));
    m_commLimits[QStringLiteral("specificApps")] =
        m.captured(4).isEmpty()
            ? QStringList()
            : m.captured(4).split(QLatin1Char(','));
}
void SettingsBackend::applyCommLimits(bool on) {
    if (screenTimeWriteRefused(tr("Communication Limits")))
        return;
    if (m_wiredBusy) {
        // Latest spec is already in m_commLimits; retry once
        // the in-flight write settles instead of dropping it.
        QTimer::singleShot(600, this,
                           [this, on] { applyCommLimits(on); });
        return;
    }
    const QString screen = m_commLimits.value(
        QStringLiteral("duringScreenTime")).toString();
    const QString downtime = m_commLimits.value(
        QStringLiteral("duringDowntime")).toString();
    const QStringList always = m_commLimits.value(
        QStringLiteral("alwaysAllowed")).toStringList();
    const QStringList specific = m_commLimits.value(
        QStringLiteral("specificApps")).toStringList();
    const QString marker = QStringLiteral(
        "# vision-comm-limits: screen=%1 downtime=%2 "
        "always=%3 specific=%4\n")
        .arg(commLevelCode(screen), commLevelCode(downtime),
             always.join(QLatin1Char(',')),
             specific.join(QLatin1Char(',')));
    const QString scriptPath = visionScriptPath(
        QStringLiteral("glass-comm-limits.sh"));
    // Batch79: the watcher script checked Downtime with a
    // bare `systemctl --user is-enabled` under its pinned
    // PATH (/usr/local first) -- a shadow or a missing tool
    // silently dropped the Downtime level and kept only the
    // Screen Time level. Embed the trusted absolute path
    // (autotz-script pattern); turning on without one is an
    // honest refusal, turning off still resumes frozen apps
    // (the resume branch never reaches the check).
    const QString systemctlPath =
        trustedExe(QStringLiteral("systemctl"));
    if (on && systemctlPath.isEmpty()) {
        wiredFail(tr("systemctl is not installed, so "
                     "communication limits cannot check "
                     "Downtime."));
        return;
    }
    // The watcher runs every minute. It reads the Downtime
    // marker + timer state itself, so changing Downtime later
    // needs no rewrite here. Frozen PIDs are tracked with the
    // app and /proc comm seen at freeze time; a PID is only
    // resumed when its comm still matches, so a reused PID is
    // never signalled.
    QString commTools;
    for (const char* tool : {"mkdir", "touch", "cat", "cut",
                             "sed", "systemctl", "grep",
                             "head", "date", "mktemp", "rm",
                             "id", "stat", "mv"})
        commTools += QString::fromLatin1(tool) + QLatin1Char('=')
            + shellQuote(exeOr(QString::fromLatin1(tool)))
            + QLatin1Char('\n');
    const QString script = QStringLiteral(
        "#!/bin/sh\n"
        "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
        "/usr/bin:/sbin:/bin; export PATH\n"
        "# Managed by Vision Settings: communication limits.\n"
        "# Freezes known communication apps (SIGSTOP) that are\n"
        "# not exempt at the current level; resumes (SIGCONT)\n"
        "# only PIDs recorded here whose comm still matches.\n"
        "screen=%1\n"
        "downtime_level=%2\n"
        "%5"
        "always=\"%3\"\n"
        "specific=\"%4\"\n"
        "comm_apps=\"telegram-desktop signal-desktop discord"
        " Discord element-desktop thunderbird evolution geary"
        " mailspring slack Slack zoom teams skypeforlinux"
        " fractal nheko caprine viber wire-desktop"
        " deltachat-desktop simplex briar session-desktop"
        " whatsapp-for-linux franz ferdi rambox pidgin gajim"
        " dino kaidan hexchat weechat irssi senpai polari\"\n"
        "state_dir=\"${XDG_STATE_HOME:-$HOME/.local/state}"
        "/vision/comm-limits\"\n"
        "\"$mkdir\" -p \"$state_dir\" || exit 1\n"
        "state=\"$state_dir/frozen\"\n"
        "\"$touch\" \"$state\" || exit 1\n"
        "rc=0\n"
        "tmp=$(\"$mktemp\" \"$state_dir/.frozen.XXXXXX\")"
        " || exit 1\n"
        "trap '\"$rm\" -f \"$tmp\"' EXIT\n"
        "resume_pid() {\n"
        "  [ -d \"/proc/$1\" ] || return 0\n"
        "  cur=$(\"$cat\" \"/proc/$1/comm\" 2>/dev/null)\n"
        "  if [ -z \"$cur\" ]; then\n"
        "    [ -d \"/proc/$1\" ] && return 1\n"
        "    return 0\n"
        "  fi\n"
        "  [ \"$cur\" = \"$3\" ] || return 0\n"
        "  kill -CONT \"$1\" 2>/dev/null\n"
        "}\n"
        "if [ \"$1\" = resume ]; then\n"
        "  while read -r pid app comm; do\n"
        "    [ -n \"$pid\" ] || continue\n"
        "    if ! resume_pid \"$pid\" \"$app\" \"$comm\"; then\n"
        "      printf '%s %s %s\\n' \"$pid\" \"$app\" \"$comm\""
        " >> \"$tmp\" || rc=1\n"
        "      rc=1\n"
        "    fi\n"
        "  done < \"$state\"\n"
        "  \"$mv\" \"$tmp\" \"$state\" || rc=1\n"
        "  exit $rc\n"
        "fi\n"
        "mins() {\n"
        "  h=$(printf %s \"$1\" | \"$cut\" -d: -f1"
        " | \"$sed\" 's/^0//')\n"
        "  m=$(printf %s \"$1\" | \"$cut\" -d: -f2"
        " | \"$sed\" 's/^0//')\n"
        "  [ -z \"$h\" ] && h=0\n"
        "  [ -z \"$m\" ] && m=0\n"
        "  echo $((h * 60 + m))\n"
        "}\n"
        "level=$screen\n"
        "config_dir=\"${XDG_CONFIG_HOME:-$HOME/.config}\"\n"
        "dt_timer=\"$config_dir/systemd/user/"
        "glass-downtime.timer\"\n"
        "dt_state=disabled\n"
        "if [ -f \"$dt_timer\" ]; then\n"
        "  dt_state=$(\"$systemctl\" --user is-enabled"
        " glass-downtime.timer 2>/dev/null)\n"
        "  [ -n \"$dt_state\" ] || rc=1\n"
        "fi\n"
        "if [ \"$dt_state\" = enabled ]; then\n"
        "  marker=$(\"$grep\" '^# vision-downtime:'"
        " \"$dt_timer\" | \"$head\" -n 1)\n"
        "  from=$(printf %s \"$marker\""
        " | \"$sed\" -n 's/.*from=\\([0-9:]*\\).*/\\1/p')\n"
        "  to=$(printf %s \"$marker\""
        " | \"$sed\" -n 's/.*to=\\([0-9:]*\\).*/\\1/p')\n"
        "  dow=$(\"$date\" +%u)\n"
        "  day_ok=1\n"
        "  case \"$marker\" in\n"
        "    *days=Weekdays*) [ \"$dow\" -le 5 ] || day_ok=0 ;;\n"
        "    *days=Weekends*) [ \"$dow\" -ge 6 ] || day_ok=0 ;;\n"
        "  esac\n"
        "  if [ -z \"$from\" ] || [ -z \"$to\" ]; then\n"
        "    rc=1\n"
        "  elif [ \"$day_ok\" = 1 ]; then\n"
        "    now=$(mins \"$(\"$date\" +%H:%M)\")\n"
        "    f=$(mins \"$from\"); t=$(mins \"$to\")\n"
        "    if [ \"$f\" -lt \"$t\" ]; then\n"
        "      [ \"$now\" -ge \"$f\" ] && [ \"$now\" -lt \"$t\" ]"
        " && level=$downtime_level\n"
        "    elif [ \"$f\" -gt \"$t\" ]; then\n"
        "      { [ \"$now\" -ge \"$f\" ]"
        " || [ \"$now\" -lt \"$t\" ]; }"
        " && level=$downtime_level\n"
        "    fi\n"
        "  fi\n"
        "fi\n"
        "case \"$level\" in\n"
        "  Everyone) exempt=\" $comm_apps \" ;;\n"
        "  ContactsOnly) exempt=\" $always \" ;;\n"
        "  SpecificContacts) exempt=\" $always $specific \" ;;\n"
        "  *) exempt=\" \" ;;\n"
        "esac\n"
        "while read -r pid app comm; do\n"
        "  [ -n \"$pid\" ] || continue\n"
        "  case \"$exempt\" in\n"
        "    *\" $app \"*)\n"
        "      if ! resume_pid \"$pid\" \"$app\" \"$comm\"; then\n"
        "        printf '%s %s %s\\n' \"$pid\" \"$app\" \"$comm\""
        " >> \"$tmp\" || rc=1\n"
        "        rc=1\n"
        "      fi\n"
        "      continue ;;\n"
        "  esac\n"
        "  cur=$(\"$cat\" \"/proc/$pid/comm\" 2>/dev/null)\n"
        "  if [ \"$cur\" = \"$comm\" ]; then\n"
        "    printf '%s %s %s\\n' \"$pid\" \"$app\" \"$comm\""
        " >> \"$tmp\" || rc=1\n"
        "  elif [ -z \"$cur\" ] && [ -d \"/proc/$pid\" ]; then\n"
        "    rc=1\n"
        "  fi\n"
        "done < \"$state\"\n"
        "\"$mv\" \"$tmp\" \"$state\" || rc=1\n"
        "uid=$(\"$id\" -u)\n"
        "for app in $comm_apps; do\n"
        "  case \"$exempt\" in *\" $app \"*) continue ;; esac\n"
        "  short=$(printf %.15s \"$app\")\n"
        "  for proc in /proc/[0-9]*; do\n"
        "    pid=${proc#/proc/}\n"
        "    [ \"$pid\" = \"$$\" ] && continue\n"
        "    comm=$(\"$cat\" \"$proc/comm\" 2>/dev/null)\n"
        "    [ \"$comm\" = \"$short\" ] || continue\n"
        "    owner=$(\"$stat\" -c %u \"$proc\" 2>/dev/null)\n"
        "    [ \"$owner\" = \"$uid\" ] || continue\n"
        "    \"$grep\" -qx \"$pid $app $comm\" \"$state\""
        " && continue\n"
        "    if kill -STOP \"$pid\" 2>/dev/null; then\n"
        "      if ! printf '%s %s %s\\n' \"$pid\" \"$app\""
        " \"$comm\" >> \"$state\"; then\n"
        "        kill -CONT \"$pid\" 2>/dev/null\n"
        "        rc=1\n"
        "      fi\n"
        "    elif [ -d \"/proc/$pid\" ]; then\n"
        "      rc=1\n"
        "    fi\n"
        "  done\n"
        "done\n"
        "exit $rc\n")
        .arg(commLevelCode(screen), commLevelCode(downtime),
             always.join(QLatin1Char(' ')),
             specific.join(QLatin1Char(' ')),
             commTools);
    QString error;
    if (!writeTextFile(scriptPath, script, error)) {
        wiredFail(error);
        return;
    }
    const QString service = QStringLiteral(
        "[Unit]\nDescription=Vision communication limits\n\n"
        "[Service]\nType=oneshot\nExecStart=/bin/sh %1\n")
        .arg(systemdQuotedPath(scriptPath));
    const QString timer = marker + QStringLiteral(
        "[Unit]\nDescription=Vision communication limits\n\n"
        "[Timer]\nOnBootSec=1min\nOnUnitActiveSec=1min\n"
        "Persistent=false\n\n"
        "[Install]\nWantedBy=timers.target\n");
    m_wiredBusy = true;
    m_wiredError.clear();
    emit wiredChanged();
    auto settle = [this, on, screen, downtime, always,
                   specific](const QString& setError) {
        readSecurityExtras(
            [this, on, screen, downtime, always, specific,
             setError] {
            m_wiredBusy = false;
            const bool known = m_commLimits.value(
                QStringLiteral("known")).toBool();
            const bool nowOn = m_commLimits.value(
                QStringLiteral("on")).toBool();
            if (!setError.isEmpty())
                m_wiredError = setError;
            else if (!known || nowOn != on
                     || m_commLimits.value(QStringLiteral(
                            "duringScreenTime")).toString()
                            != screen
                     || m_commLimits.value(QStringLiteral(
                            "duringDowntime")).toString()
                            != downtime
                     || m_commLimits.value(QStringLiteral(
                            "alwaysAllowed")).toStringList()
                            != always
                     || m_commLimits.value(QStringLiteral(
                            "specificApps")).toStringList()
                            != specific)
                m_wiredError = tr(
                    "Communication limits were set, but their "
                    "timer still reports %1.")
                    .arg(known ? (nowOn ? tr("enabled")
                                        : tr("disabled"))
                               : tr("unknown"));
            emit wiredChanged();
        });
    };
    if (!on) {
        // Resume anything frozen before disabling, so turning
        // limits off never leaves an app stopped.
        run(QStringLiteral("/bin/sh"),
            {scriptPath, QStringLiteral("resume")}, 15000,
            tr("Install a POSIX shell (/bin/sh)."),
            [this, service, timer, settle](const CmdResult& r) {
            if (!r.ok) { settle(r.error); return; }
            setUserUnitTimer(
                QStringLiteral("glass-comm-limits.timer"),
                service, timer, false, settle);
        });
        return;
    }
    setUserUnitTimer(QStringLiteral("glass-comm-limits.timer"),
                     service, timer, true,
                     [this, scriptPath, settle](
                         const QString& setError) {
        if (!setError.isEmpty()) { settle(setError); return; }
        // Enforce once now instead of at the next minute tick.
        run(QStringLiteral("/bin/sh"), {scriptPath}, 30000,
            tr("Install a POSIX shell (/bin/sh)."),
            [settle](const CmdResult& r) {
            settle(r.ok ? QString() : r.error);
        });
    });
}
void SettingsBackend::setCommLimits(bool on) {
    if (screenTimeWriteRefused(tr("Communication Limits")))
        return;
    applyCommLimits(on);
}
void SettingsBackend::setCommLimitLevel(const QString& which,
                                        const QString& label) {
    if (screenTimeWriteRefused(tr("Communication Limits")))
        return;
    const bool screen = which == QStringLiteral("screen");
    if ((!screen && which != QStringLiteral("downtime"))
        || commLevelCode(label).isEmpty()
        || (screen && label == tr("No One"))
        || (!screen && label == tr("Everyone"))) {
        wiredFail(tr("Not a communication limit this pane "
                     "offers: %1").arg(label));
        return;
    }
    m_commLimits[screen
                     ? QStringLiteral("duringScreenTime")
                     : QStringLiteral("duringDowntime")] = label;
    applyCommLimits(m_commLimits.value(QStringLiteral("on"))
                        .toBool());
}
void SettingsBackend::setCommLimitApps(const QString& which,
                                       const QStringList& apps) {
    if (screenTimeWriteRefused(tr("Communication Limits")))
        return;
    const bool always = which == QStringLiteral("always");
    if (!always && which != QStringLiteral("specific")) {
        wiredFail(tr("Unknown communication app list: %1")
                      .arg(which));
        return;
    }
    static const QRegularExpression nameRe(
        QStringLiteral("^[A-Za-z0-9._+-]{1,64}$"));
    QStringList clean;
    for (const QString& raw : apps) {
        const QString name = raw.trimmed();
        if (name.isEmpty()) continue;
        if (!nameRe.match(name).hasMatch()) {
            wiredFail(tr(
                "Not a process name this pane accepts: %1 "
                "(letters, digits, . _ + - only)").arg(name));
            return;
        }
        if (!clean.contains(name)) clean.append(name);
    }
    if (clean.size() > 32) {
        wiredFail(tr("At most 32 process names per list."));
        return;
    }
    m_commLimits[always ? QStringLiteral("alwaysAllowed")
                        : QStringLiteral("specificApps")] = clean;
    applyCommLimits(m_commLimits.value(QStringLiteral("on"))
                        .toBool());
}

void SettingsBackend::readBtAudio(std::function<void()> done) {
    run(QStringLiteral("pactl"),
        {QStringLiteral("list"), QStringLiteral("short"),
         QStringLiteral("modules")},
        8000, kPactlHint, [this, done](const CmdResult& r) {
        m_btNoiseKnown = r.ok;
        m_btNoiseModule.clear();
        m_btMicModule.clear();
        m_btMicMaster.clear();
        QString micSide;
        if (r.ok)
            for (const QString& line :
                 r.out.split(QLatin1Char('\n'))) {
                const QStringList f =
                    line.split(QLatin1Char('\t'));
                if (f.size() < 3) continue;
                if (f.at(1) == QStringLiteral("module-echo-cancel")
                    && f.at(2).contains(QStringLiteral(
                           "glass-noise-cancel")))
                    m_btNoiseModule = f.at(0);
                if (f.at(1)
                        == QStringLiteral("module-remap-source")
                    && (f.at(2).contains(QStringLiteral(
                            "glass-mic-left"))
                        || f.at(2).contains(QStringLiteral(
                               "glass-mic-right")))) {
                    m_btMicModule = f.at(0);
                    micSide = f.at(2).contains(QStringLiteral(
                                  "glass-mic-left"))
                        ? QStringLiteral("Left")
                        : QStringLiteral("Right");
                    static const QRegularExpression masterRe(
                        QStringLiteral("master=([^\\s]+)"));
                    const auto mm = masterRe.match(f.at(2));
                    if (mm.hasMatch())
                        m_btMicMaster = mm.captured(1);
                }
            }
        run(QStringLiteral("pactl"),
            {QStringLiteral("get-default-source")}, 8000,
            kPactlHint,
            [this, micSide, done](const CmdResult& r2) {
            const QString def =
                r2.ok ? r2.out.trimmed() : QString();
            m_btNoise = !m_btNoiseModule.isEmpty()
                            && def == QStringLiteral(
                                   "glass-noise-cancel")
                ? QStringLiteral("Noise cancelling")
                : QStringLiteral("Off");
            m_btMicChannel = !m_btMicModule.isEmpty()
                                 && (def == QStringLiteral(
                                         "glass-mic-left")
                                     || def == QStringLiteral(
                                            "glass-mic-right"))
                ? micSide
                : QStringLiteral("Automatic");
            readUnitEnabled(
                QStringLiteral("glass-bt-pause.service"), true,
                [this, done](bool known, bool on) {
                m_btPauseKnown = known;
                m_btPause = on;
                emit bluetoothChanged();
                if (done) done();
            });
        });
    });
}
void SettingsBackend::setBtNoiseControl(const QString& label) {
    if (label != tr("Off")
        && label != tr("Noise cancelling")) {
        m_btError = tr("Not a noise-control mode this pane "
                       "offers: %1").arg(label);
        emit bluetoothChanged();
        return;
    }
    if (m_btBusy) {
        // A read/write is in flight; retry once it
        // settles instead of dropping the toggle.
        QTimer::singleShot(300, this,
                           [this, label] { setBtNoiseControl(label); });
        return;
    }
    m_btBusy = true;
    m_btError.clear();
    emit bluetoothChanged();
    auto settle = [this, label](const QString& setError) {
        readBtAudio([this, label, setError] {
            m_btBusy = false;
            if (!setError.isEmpty())
                m_btError = setError;
            else if (!m_btNoiseKnown || m_btNoise != label)
                m_btError = tr(
                    "Noise control was set to %1, but "
                    "PipeWire still reports %2.")
                    .arg(label,
                         m_btNoiseKnown ? m_btNoise
                                        : tr("unknown"));
            emit bluetoothChanged();
        });
    };
    if (label == tr("Off")) {
        auto unload = [this, settle] {
            if (m_btNoiseModule.isEmpty()) {
                settle(QString());
                return;
            }
            run(QStringLiteral("pactl"),
                {QStringLiteral("unload-module"),
                 m_btNoiseModule},
                8000, kPactlHint,
                [settle](const CmdResult& r) {
                settle(r.ok ? QString() : r.error);
            });
        };
        if (m_prevSource.isEmpty()
            || m_prevSource
                   == QStringLiteral("glass-noise-cancel")) {
            unload();
            return;
        }
        run(QStringLiteral("pactl"),
            {QStringLiteral("set-default-source"),
             m_prevSource},
            8000, kPactlHint,
            [unload](const CmdResult&) { unload(); });
        return;
    }
    run(QStringLiteral("pactl"),
        {QStringLiteral("get-default-source")}, 8000,
        kPactlHint, [this, settle](const CmdResult& r) {
        if (r.ok && r.out.trimmed()
                        != QStringLiteral("glass-noise-cancel"))
            m_prevSource = r.out.trimmed();
        auto makeDefault = [this, settle] {
            run(QStringLiteral("pactl"),
                {QStringLiteral("set-default-source"),
                 QStringLiteral("glass-noise-cancel")},
                8000, kPactlHint,
                [settle](const CmdResult& r3) {
                settle(r3.ok ? QString() : r3.error);
            });
        };
        if (!m_btNoiseModule.isEmpty()) {
            makeDefault();
            return;
        }
        run(QStringLiteral("pactl"),
            {QStringLiteral("load-module"),
             QStringLiteral("module-echo-cancel"),
             QStringLiteral("source_name=glass-noise-cancel"),
             QStringLiteral("sink_name="
                            "glass-noise-cancel-sink"),
             QStringLiteral("aec_method=webrtc")},
            10000, kPactlHint,
            [makeDefault, settle](const CmdResult& r2) {
            if (!r2.ok) { settle(r2.error); return; }
            makeDefault();
        });
    });
}
void SettingsBackend::setBtMicChannel(const QString& label) {
    if (label != tr("Automatic") && label != tr("Left")
        && label != tr("Right")) {
        m_btError = tr("Not a microphone channel this pane "
                       "offers: %1").arg(label);
        emit bluetoothChanged();
        return;
    }
    if (m_btBusy) {
        // A read/write is in flight; retry once it
        // settles instead of dropping the toggle.
        QTimer::singleShot(300, this,
                           [this, label] { setBtMicChannel(label); });
        return;
    }
    m_btBusy = true;
    m_btError.clear();
    emit bluetoothChanged();
    auto settle = [this, label](const QString& setError) {
        readBtAudio([this, label, setError] {
            m_btBusy = false;
            if (!setError.isEmpty())
                m_btError = setError;
            else if (!m_btNoiseKnown
                     || m_btMicChannel != label)
                m_btError = tr(
                    "Microphone channel was set to %1, but "
                    "PipeWire still reports %2.")
                    .arg(label,
                         m_btNoiseKnown ? m_btMicChannel
                                        : tr("unknown"));
            emit bluetoothChanged();
        });
    };
    auto unloadExisting = [this](std::function<void()> next) {
        if (m_btMicModule.isEmpty()) { next(); return; }
        run(QStringLiteral("pactl"),
            {QStringLiteral("unload-module"), m_btMicModule},
            8000, kPactlHint,
            [next](const CmdResult&) { next(); });
    };
    if (label == tr("Automatic")) {
        const QString master = !m_btMicMaster.isEmpty()
            ? m_btMicMaster : m_prevSource;
        auto finish = [unloadExisting, settle] {
            unloadExisting([settle] { settle(QString()); });
        };
        if (master.isEmpty()
            || master.startsWith(QStringLiteral("glass-mic-"))) {
            finish();
            return;
        }
        run(QStringLiteral("pactl"),
            {QStringLiteral("set-default-source"), master},
            8000, kPactlHint,
            [finish](const CmdResult&) { finish(); });
        return;
    }
    run(QStringLiteral("pactl"),
        {QStringLiteral("get-default-source")}, 8000,
        kPactlHint,
        [this, label, settle, unloadExisting](
            const CmdResult& r) {
        QString master = r.ok ? r.out.trimmed() : QString();
        if (master.startsWith(QStringLiteral("glass-mic-")))
            master = m_btMicMaster;
        static const QRegularExpression srcRe(
            QStringLiteral("^[A-Za-z0-9._-]+$"));
        if (!srcRe.match(master).hasMatch()) {
            settle(tr("No default microphone to take the %1 "
                      "channel from. Connect a microphone "
                      "first.").arg(label));
            return;
        }
        m_prevSource = master;
        const QString side = label == tr("Left")
            ? QStringLiteral("left") : QStringLiteral("right");
        unloadExisting([this, master, side, settle] {
            run(QStringLiteral("pactl"),
                {QStringLiteral("load-module"),
                 QStringLiteral("module-remap-source"),
                 QStringLiteral("master=") + master,
                 QStringLiteral("source_name=glass-mic-")
                     + side,
                 QStringLiteral("master_channel_map=front-")
                     + side,
                 QStringLiteral("channel_map=mono")},
                10000, kPactlHint,
                [this, side, settle](const CmdResult& r2) {
                if (!r2.ok) { settle(r2.error); return; }
                run(QStringLiteral("pactl"),
                    {QStringLiteral("set-default-source"),
                     QStringLiteral("glass-mic-") + side},
                    8000, kPactlHint,
                    [settle](const CmdResult& r3) {
                    settle(r3.ok ? QString() : r3.error);
                });
            });
        });
    });
}
void SettingsBackend::setBtPauseOnDisconnect(bool on) {
    if (m_btBusy) {
        // A read/write is in flight; retry once it
        // settles instead of dropping the toggle.
        QTimer::singleShot(300, this,
                           [this, on] { setBtPauseOnDisconnect(on); });
        return;
    }
    const QString scriptPath = visionScriptPath(
        QStringLiteral("glass-bt-pause.sh"));
    // Poll Bluetooth sinks; when the last one disappears,
    // pause every MPRIS player. Wear detection inside the
    // earbuds is firmware — this reacts to disconnect, and
    // the pane detail says exactly that.
    // Failures surface (batch98): a pactl failure used to
    // read as count 0 (grep on empty input) and pause every
    // player although nothing disconnected; busctl list /
    // Pause failures were discarded and prev still cleared,
    // losing the retry. Now a failed cycle keeps prev, logs
    // to the journal, and retries; only a real 1->0 sink
    // transition pauses, and prev clears only once every
    // Pause call lands.
    const QString script = QStringLiteral(
        "#!/bin/sh\n"
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
            "/usr/bin:/sbin:/bin; export PATH\n"
        "# Managed by Vision Settings: pause media when the\n"
        "# last Bluetooth audio sink disconnects.\n"
        "pactl=$1\n"
        "busctl=$2\n"
        "grep=%1\n"
        "awk=%2\n"
        "sleep=%3\n"
        "prev=\"\"\n"
        "set -f\n"
        "while true; do\n"
        "  if ! sinks=$(\"$pactl\" list short sinks); then\n"
        "    echo 'glass-bt-pause: pactl list failed,"
        " keeping previous sink count' >&2\n"
        "    \"$sleep\" 2; continue\n"
        "  fi\n"
        "  count=$(printf '%s\\n' \"$sinks\""
        " | \"$grep\" -ci bluez)\n"
        "  if [ -n \"$prev\" ] && [ \"$prev\" -gt 0 ]"
        " && [ \"$count\" -eq 0 ]; then\n"
        "    if ! names=$(\"$busctl\" --user list); then\n"
        "      echo 'glass-bt-pause: busctl list failed,"
        " will retry pause' >&2\n"
        "      \"$sleep\" 2; continue\n"
        "    fi\n"
        "    failed=0\n"
        "    for name in $(printf '%s\\n' \"$names\""
        " | \"$awk\" '{print $1}'"
        " | \"$grep\" '^org\\.mpris\\.MediaPlayer2\\.'); do\n"
        "      \"$busctl\" --user call \"$name\""
        " /org/mpris/MediaPlayer2"
        " org.mpris.MediaPlayer2.Player Pause"
        " >/dev/null || failed=1\n"
        "    done\n"
        "    if [ \"$failed\" -ne 0 ]; then\n"
        "      echo 'glass-bt-pause: Pause failed,"
        " will retry' >&2\n"
        "      \"$sleep\" 2; continue\n"
        "    fi\n"
        "  fi\n"
        "  prev=$count\n"
        "  \"$sleep\" 2\n"
        "done\n")
        .arg(shellQuote(exeOr(QStringLiteral("grep"))),
             shellQuote(exeOr(QStringLiteral("awk"))),
             shellQuote(exeOr(QStringLiteral("sleep"))));
    QString error;
    if (!writeTextFile(scriptPath, script, error)) {
        m_btError = error;
        emit bluetoothChanged();
        return;
    }
    const QString unit = QStringLiteral(
        "[Unit]\n"
        "Description=Vision: pause media on Bluetooth "
        "disconnect\n\n"
        "[Service]\n"
        "ExecStart=/bin/sh %1 \"%2\" \"%3\"\n"
        "Restart=on-failure\n\n"
        "[Install]\nWantedBy=default.target\n")
        .arg(systemdQuotedPath(scriptPath),
             exeOr(QStringLiteral("pactl")),
             exeOr(QStringLiteral("busctl")));
    m_btBusy = true;
    m_btError.clear();
    emit bluetoothChanged();
    setUserService(QStringLiteral("glass-bt-pause.service"),
                   unit, on,
                   [this, on](const QString& setError) {
        readUnitEnabled(
            QStringLiteral("glass-bt-pause.service"), true,
            [this, on, setError](bool known, bool nowOn) {
            m_btBusy = false;
            m_btPauseKnown = known;
            m_btPause = nowOn;
            if (!setError.isEmpty())
                m_btError = setError;
            else if (!known || nowOn != on)
                m_btError = tr(
                    "Pause on disconnect was turned %1, but "
                    "its user service still reports %2.")
                    .arg(on ? tr("on") : tr("off"),
                         known ? (nowOn ? tr("enabled")
                                        : tr("disabled"))
                               : tr("unknown"));
            emit bluetoothChanged();
        });
    });
}
