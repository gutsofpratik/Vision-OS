#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <functional>
// Pane registry + search index + real system backends, one per pane:
//   Wi-Fi     -> nmcli        (NetworkManager, in the ISO package list)
//   Bluetooth -> bluetoothctl (bluez-utils, in the ISO package list)
//   Sound     -> wpctl        (WirePlumber, in the ISO package list)
//   Display   -> /sys/class/backlight (+ brightnessctl if installed;
//                it is NOT in the ISO package list yet) and QScreen
//   General   -> QSysInfo / environment, read-only facts
//   Known Wi-Fi -> nmcli connection profiles (forget / auto-join)
//   Defaults  -> xdg-settings (browser) + xdg-mime (mail, files)
//   Login     -> ~/.config/autostart (+ /etc/xdg/autostart, read-only)
// No fake state: every toggle/slider shows only what the backend
// confirmed by re-reading after a change, and every failure surfaces
// the tool's exact stderr (or "tool not installed") in the pane.
// Users (accountsservice) and Privacy (portal Permission Ledger) are
// still honest placeholders — no backend exists for them yet.
class SettingsBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Backend)
    QML_SINGLETON
    Q_PROPERTY(bool wifiBusy READ wifiBusy NOTIFY wifiChanged)
    Q_PROPERTY(bool wifiStateKnown READ wifiStateKnown NOTIFY wifiChanged)
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled NOTIFY wifiChanged)
    Q_PROPERTY(QString wifiError READ wifiError NOTIFY wifiChanged)
    Q_PROPERTY(QVariantList wifiNetworks READ wifiNetworks NOTIFY wifiChanged)
    Q_PROPERTY(bool bluetoothBusy READ bluetoothBusy NOTIFY bluetoothChanged)
    Q_PROPERTY(bool bluetoothPowerKnown READ bluetoothPowerKnown NOTIFY bluetoothChanged)
    Q_PROPERTY(bool bluetoothPowered READ bluetoothPowered NOTIFY bluetoothChanged)
    Q_PROPERTY(bool bluetoothDiscoverable READ bluetoothDiscoverable NOTIFY bluetoothChanged)
    Q_PROPERTY(QString bluetoothController READ bluetoothController NOTIFY bluetoothChanged)
    Q_PROPERTY(QString bluetoothError READ bluetoothError NOTIFY bluetoothChanged)
    Q_PROPERTY(QVariantList bluetoothDevices READ bluetoothDevices NOTIFY bluetoothChanged)
    // Volumes are 0..1, -1 = unknown / not read yet.
    Q_PROPERTY(bool soundBusy READ soundBusy NOTIFY soundChanged)
    Q_PROPERTY(QString soundError READ soundError NOTIFY soundChanged)
    Q_PROPERTY(double outputVolume READ outputVolume NOTIFY soundChanged)
    Q_PROPERTY(bool outputMuted READ outputMuted NOTIFY soundChanged)
    Q_PROPERTY(double inputVolume READ inputVolume NOTIFY soundChanged)
    Q_PROPERTY(bool inputMuted READ inputMuted NOTIFY soundChanged)
    Q_PROPERTY(QVariantList soundSinks READ soundSinks NOTIFY soundChanged)
    Q_PROPERTY(QVariantList soundSources READ soundSources NOTIFY soundChanged)
    Q_PROPERTY(bool displayBusy READ displayBusy NOTIFY displayChanged)
    Q_PROPERTY(QString displayError READ displayError NOTIFY displayChanged)
    Q_PROPERTY(QVariantList backlights READ backlights NOTIFY displayChanged)
    Q_PROPERTY(QVariantList screens READ screens NOTIFY displayChanged)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    Q_PROPERTY(QString osName READ osName CONSTANT)
    Q_PROPERTY(QString kernel READ kernel CONSTANT)
    Q_PROPERTY(QString cpuArch READ cpuArch CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString homePath READ homePath CONSTANT)
    Q_PROPERTY(QString initialPane READ initialPane CONSTANT)
    // QA deep links (screenshot proof of subpages/sheets):
    // GLASS_SETTINGS_SUB=<subpage-id> GLASS_SETTINGS_SHEET=<id>,
    // or --sub=<id> / --sheet=<id>. Inert when unset.
    Q_PROPERTY(QString initialSub READ initialSub CONSTANT)
    Q_PROPERTY(QString initialSheet READ initialSheet CONSTANT)
    Q_PROPERTY(QString initialSubTitle READ initialSubTitle CONSTANT)
    Q_PROPERTY(QString uptime READ uptime CONSTANT)
    Q_PROPERTY(QString memory READ memory CONSTANT)
    // General / About / Network / Energy real facts (read live).
    Q_PROPERTY(QString processor READ processor CONSTANT)
    Q_PROPERTY(QString graphics READ graphics CONSTANT)
    Q_PROPERTY(QString displaySummary READ displaySummary CONSTANT)
    Q_PROPERTY(QString storageSummary READ storageSummary CONSTANT)
    Q_PROPERTY(QString dateTime READ dateTime CONSTANT)
    Q_PROPERTY(QString timeZone READ timeZone CONSTANT)
    Q_PROPERTY(QString language READ language CONSTANT)
    Q_PROPERTY(QVariantList networkInterfaces READ networkInterfaces CONSTANT)
    Q_PROPERTY(QString firewallStatus READ firewallStatus CONSTANT)
    Q_PROPERTY(QString energyStatus READ energyStatus CONSTANT)
    Q_PROPERTY(QString cpuGovernor READ cpuGovernor CONSTANT)
    Q_PROPERTY(double storageUsedFraction READ storageUsedFraction CONSTANT)
    Q_PROPERTY(QVariantList storageCategories READ storageCategories CONSTANT)
    Q_PROPERTY(QString trashSize READ trashSize CONSTANT)
    Q_PROPERTY(QString defaultBrowser READ defaultBrowser NOTIFY defaultsChanged)
    // Known Wi-Fi networks: saved NetworkManager profiles
    // [{name, uuid, ssid, autoconnect, active, device}].
    Q_PROPERTY(bool knownWifiBusy READ knownWifiBusy NOTIFY knownWifiChanged)
    Q_PROPERTY(QString knownWifiError READ knownWifiError NOTIFY knownWifiChanged)
    Q_PROPERTY(QVariantList knownWifiNetworks READ knownWifiNetworks NOTIFY knownWifiChanged)
    // Default apps (xdg): current id + display name per role and the
    // candidate .desktop apps for that role [{id, name}].
    Q_PROPERTY(bool defaultsBusy READ defaultsBusy NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultsError READ defaultsError NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultBrowserId READ defaultBrowserId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultMailId READ defaultMailId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultMail READ defaultMail NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultFileManagerId READ defaultFileManagerId NOTIFY defaultsChanged)
    Q_PROPERTY(QString defaultFileManager READ defaultFileManager NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList browserApps READ browserApps NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList mailApps READ mailApps NOTIFY defaultsChanged)
    Q_PROPERTY(QVariantList fileManagerApps READ fileManagerApps NOTIFY defaultsChanged)
    // Login items: [{name, exec, fileName, scope ("user"|"system"),
    // enabled}] plus installed apps that can be added [{id, name}].
    Q_PROPERTY(QString loginError READ loginError NOTIFY loginChanged)
    Q_PROPERTY(QVariantList loginItems READ loginItems NOTIFY loginChanged)
    Q_PROPERTY(QVariantList loginApps READ loginApps NOTIFY loginChanged)
    // System Update: real Arch updates (checkupdates / pacman -Qu,
    // read-only), snapshot-first apply. Never a fake count.
    Q_PROPERTY(bool systemUpdateBusy READ systemUpdateBusy NOTIFY systemUpdateChanged)
    Q_PROPERTY(bool systemUpdateChecked READ systemUpdateChecked NOTIFY systemUpdateChanged)
    Q_PROPERTY(QString systemUpdateStatus READ systemUpdateStatus NOTIFY systemUpdateChanged)
    Q_PROPERTY(QVariantList systemUpdates READ systemUpdates NOTIFY systemUpdateChanged)
    Q_PROPERTY(QString snapshotStatus READ snapshotStatus NOTIFY systemUpdateChanged)
public:
    explicit SettingsBackend(QObject* parent = nullptr);
    Q_INVOKABLE QVariant prefGet(const QString& category, const QString& key,
                                 const QVariant& fallback) const;
    Q_INVOKABLE void prefSet(const QString& category, const QString& key,
                             const QVariant& value);
    // Shared personalisation store (~/.config/GlassOS/glass-ui.conf,
    // common/glasswallpaper.h): wallpaper/* and customize/* keys the
    // shell actually renders. prefGet/prefSet above stay Settings-local.
    // sharedGet falls back to the legacy glass-settings-team1 value for
    // customize/* so choices saved before the shared store carry over.
    Q_INVOKABLE QVariant sharedGet(const QString& key,
                                   const QVariant& fallback) const;
    Q_INVOKABLE void sharedSet(const QString& key, const QVariant& value);
    // Built-in wallpapers: [{id, name, darkUrl, lightUrl, exists}]
    Q_INVOKABLE QVariantList wallpaperBuiltins() const;
    // Copy a user-picked picture into ~/.local/share/GlassOS/wallpapers
    // (so moving/deleting the original can't break desktop/lock) after
    // verifying it really decodes as an image. Returns
    // {ok: bool, path: stored path, error: exact failure text}.
    Q_INVOKABLE QVariantMap importWallpaper(const QString& url);
    Q_INVOKABLE QStringList panes() const;
    // Sidebar groups: [{title, panes:[...]}] in display order.
    Q_INVOKABLE QVariantList paneGroups() const;
    Q_INVOKABLE QString paneSubtitle(const QString& pane) const;
    // Search-to-row: "Pane › Row" hits (synonyms incl. Hinglish basics,
    // e.g. "awaz" -> Sound, as in the B2 prototype).
    Q_INVOKABLE QStringList search(const QString& query) const;

    bool wifiBusy() const { return m_wifiBusy; }
    bool wifiStateKnown() const { return m_wifiStateKnown; }
    bool wifiEnabled() const { return m_wifiEnabled; }
    QString wifiError() const { return m_wifiError; }
    QVariantList wifiNetworks() const { return m_wifiNetworks; }
    Q_INVOKABLE void refreshWifi(bool rescan = false);
    Q_INVOKABLE void setWifiEnabled(bool on);
    // NOTE: nmcli takes the password as an argument, so it is briefly
    // visible in the process list. Documented in README; the real fix
    // is a NetworkManager D-Bus secret agent, not a shell trick.
    Q_INVOKABLE void connectWifi(const QString& ssid, const QString& password);
    Q_INVOKABLE void disconnectWifi();
    // Saved profiles, re-read from nmcli after every change; a change
    // that does not re-read as requested surfaces the exact error.
    bool knownWifiBusy() const { return m_knownWifiBusy; }
    QString knownWifiError() const { return m_knownWifiError; }
    QVariantList knownWifiNetworks() const { return m_knownWifi; }
    Q_INVOKABLE void refreshKnownWifi();
    Q_INVOKABLE void forgetKnownWifi(const QString& uuid);
    Q_INVOKABLE void setKnownWifiAutoJoin(const QString& uuid, bool on);

    bool defaultsBusy() const { return m_defaultsBusy; }
    QString defaultsError() const { return m_defaultsError; }
    QString defaultBrowserId() const { return m_defaultBrowserId; }
    QString defaultMailId() const { return m_defaultMailId; }
    QString defaultMail() const { return m_defaultMailName; }
    QString defaultFileManagerId() const { return m_defaultFileManagerId; }
    QString defaultFileManager() const { return m_defaultFileManagerName; }
    QVariantList browserApps() const { return m_browserApps; }
    QVariantList mailApps() const { return m_mailApps; }
    QVariantList fileManagerApps() const { return m_fileManagerApps; }
    Q_INVOKABLE void refreshDefaultApps();
    // role: "browser" | "mail" | "fileManager"; desktopId must be one
    // of that role's candidate .desktop ids. Re-reads to confirm.
    Q_INVOKABLE void setDefaultApp(const QString& role,
                                   const QString& desktopId);

    QString loginError() const { return m_loginError; }
    QVariantList loginItems() const { return m_loginItems; }
    QVariantList loginApps() const { return m_loginApps; }
    Q_INVOKABLE void refreshLoginItems();
    // User items only; system items (/etc/xdg/autostart) are read-only.
    Q_INVOKABLE void setLoginItemEnabled(const QString& fileName, bool on);
    Q_INVOKABLE void removeLoginItem(const QString& fileName);
    // Copy an installed app's .desktop into ~/.config/autostart.
    Q_INVOKABLE void addLoginItem(const QString& desktopId);

    bool bluetoothBusy() const { return m_btBusy; }
    bool bluetoothPowerKnown() const { return m_btPowerKnown; }
    bool bluetoothPowered() const { return m_btPowered; }
    bool bluetoothDiscoverable() const { return m_btDiscoverable; }
    QString bluetoothController() const { return m_btController; }
    QString bluetoothError() const { return m_btError; }
    QVariantList bluetoothDevices() const { return m_btDevices; }
    Q_INVOKABLE void refreshBluetooth();
    Q_INVOKABLE void setBluetoothPowered(bool on);
    Q_INVOKABLE void setBluetoothDiscoverable(bool on);
    Q_INVOKABLE void scanBluetooth(); // 10s discovery, then re-list
    Q_INVOKABLE void bluetoothDeviceAction(const QString& verb, const QString& address);

    bool soundBusy() const { return m_soundBusy; }
    QString soundError() const { return m_soundError; }
    double outputVolume() const { return m_outputVolume; }
    bool outputMuted() const { return m_outputMuted; }
    double inputVolume() const { return m_inputVolume; }
    bool inputMuted() const { return m_inputMuted; }
    QVariantList soundSinks() const { return m_sinks; }
    QVariantList soundSources() const { return m_sources; }
    Q_INVOKABLE void refreshSound();
    Q_INVOKABLE void setOutputVolume(double v); // coalesced while busy
    Q_INVOKABLE void setInputVolume(double v);
    Q_INVOKABLE void setOutputMuted(bool muted);
    Q_INVOKABLE void setInputMuted(bool muted);
    Q_INVOKABLE void setDefaultSoundDevice(int id);

    bool displayBusy() const { return m_displayBusy; }
    QString displayError() const { return m_displayError; }
    QVariantList backlights() const { return m_backlights; }
    QVariantList screens() const { return m_screens; }
    Q_INVOKABLE void refreshDisplay();
    Q_INVOKABLE void setBrightness(const QString& name, int percent);

    QString hostName() const;
    QString osName() const;
    QString kernel() const;
    QString cpuArch() const;
    QString qtVersion() const;
    QString userName() const;
    QString homePath() const;
    QString initialPane() const;
    QString initialSub() const;
    QString initialSheet() const;
    QString initialSubTitle() const;
    QString uptime() const;
    QString memory() const;
    QString processor() const;
    QString graphics() const;
    QString displaySummary() const;
    QString storageSummary() const;
    QString dateTime() const;
    QString timeZone() const;
    QString language() const;
    QVariantList networkInterfaces() const;
    QString firewallStatus() const;
    QString energyStatus() const;
    QString cpuGovernor() const;
    double storageUsedFraction() const;
    QVariantList storageCategories() const;
    QString trashSize() const;
    QString defaultBrowser() const;
    bool systemUpdateBusy() const { return m_sysBusy; }
    bool systemUpdateChecked() const { return m_sysChecked; }
    QString systemUpdateStatus() const { return m_sysStatus; }
    QVariantList systemUpdates() const { return m_sysUpdates; }
    QString snapshotStatus() const;
    Q_INVOKABLE void checkSystemUpdates();
    Q_INVOKABLE void applySystemUpdates(); // snapshot first, then -Syu
signals:
    void wifiChanged();
    void knownWifiChanged();
    void defaultsChanged();
    void loginChanged();
    void bluetoothChanged();
    void soundChanged();
    void displayChanged();
    void systemUpdateChanged();
private:
    struct CmdResult {
        bool ok = false; // exit 0, no timeout, tool present
        QString out, err;
        QString error;   // exact failure text, empty when ok
    };
    using CmdCallback = std::function<void(const CmdResult&)>;
    // Async, timeout-guarded, never through a shell (args stay args, so
    // SSIDs/device names cannot inject). missingHint names the package
    // to install when the tool is absent.
    void run(const QString& program, const QStringList& args, int timeoutMs,
             const QString& missingHint, CmdCallback cb);
    void listWifiNetworks();
    void listKnownWifi(std::function<void()> done = {});
    void readDefaultApps(std::function<void()> done);
    void refreshVolumes(bool fullStatus);
    void applyVolume(bool output, double v);

    bool m_wifiBusy = false, m_wifiStateKnown = false, m_wifiEnabled = false;
    QString m_wifiError;
    QVariantList m_wifiNetworks;

    bool m_knownWifiBusy = false;
    QString m_knownWifiError;
    QVariantList m_knownWifi;
    bool m_defaultsBusy = false;
    QString m_defaultsError;
    QString m_defaultBrowserId, m_defaultBrowserName;
    QString m_defaultMailId, m_defaultMailName;
    QString m_defaultFileManagerId, m_defaultFileManagerName;
    QVariantList m_browserApps, m_mailApps, m_fileManagerApps;
    QString m_loginError;
    QVariantList m_loginItems, m_loginApps;

    bool m_btBusy = false, m_btPowerKnown = false, m_btPowered = false, m_btDiscoverable = false;
    QString m_btController, m_btError;
    QVariantList m_btDevices;

    bool m_soundBusy = false;
    QString m_soundError;
    double m_outputVolume = -1, m_inputVolume = -1;
    bool m_outputMuted = false, m_inputMuted = false;
    QVariantList m_sinks, m_sources;
    double m_pendingOutputVolume = -1, m_pendingInputVolume = -1;

    bool m_displayBusy = false;
    QString m_displayError;
    QVariantList m_backlights, m_screens;
    bool m_sysBusy = false, m_sysChecked = false;
    QString m_sysStatus;
    QVariantList m_sysUpdates;
};
