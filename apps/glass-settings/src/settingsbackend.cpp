#include "settingsbackend.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QStorageInfo>
#include <QLocale>
#include <QDateTime>
#include <QTimeZone>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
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

SettingsBackend::SettingsBackend(QObject* parent) : QObject(parent) {}

QVariant SettingsBackend::prefGet(const QString& category, const QString& key,
                                  const QVariant& fallback) const {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-settings"));
    return s.value(category + QLatin1Char('/') + key, fallback);
}
void SettingsBackend::prefSet(const QString& category, const QString& key,
                              const QVariant& value) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-settings"));
    s.setValue(category + QLatin1Char('/') + key, value);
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
