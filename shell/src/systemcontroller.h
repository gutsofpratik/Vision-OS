#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVector>
// Honest system hooks: shell out to NetworkManager/BlueZ/PipeWire CLIs that
// ship in the ISO; every call reports success/failure to QML, never fakes state.
// Availability is reported separately from on/off so the UI can show
// "Unavailable" instead of a confident grey Off when a backend is missing.
// Lock authentication is real PAM (pam_unix via the system-auth stack, or a
// glass-shell service file when packaging ships one) when libpam was present
// at build time; otherwise authAvailable is false and the lock screen must
// show its labelled prototype fallback. authenticate() never fakes success.
class SystemController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(System)
    QML_SINGLETON
    Q_PROPERTY(bool wifiOn READ wifiOn NOTIFY changed)
    Q_PROPERTY(bool wifiAvailable READ wifiAvailable NOTIFY changed)
    // Active VPN/WireGuard connection from NetworkManager (empty
    // name = none active). MenuBar shows it only while Settings >
    // VPN > Show VPN status in menu bar is on.
    Q_PROPERTY(bool vpnActive READ vpnActive NOTIFY changed)
    Q_PROPERTY(QString vpnName READ vpnName NOTIFY changed)
    Q_PROPERTY(bool bluetoothOn READ bluetoothOn NOTIFY changed)
    Q_PROPERTY(bool bluetoothAvailable READ bluetoothAvailable NOTIFY changed)
    Q_PROPERTY(int volume READ volume NOTIFY changed)
    Q_PROPERTY(bool volumeMuted READ volumeMuted NOTIFY changed)
    Q_PROPERTY(int brightness READ brightness NOTIFY changed)
    Q_PROPERTY(int battery READ battery NOTIFY changed)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    // Installer-written ~/.vision-hint (empty when none saved).
    Q_PROPERTY(QString passwordHint READ passwordHint CONSTANT)
    Q_PROPERTY(bool authAvailable READ authAvailable NOTIFY changed)
    Q_PROPERTY(bool authenticating READ authenticating NOTIFY changed)
    // Caps Lock for the lock screen. Real state, honestly sourced:
    // keyboard LED via /sys/class/leds (*capslock*) first, then evdev
    // EVIOCGLED on readable /dev/input keyboards, then -- only when no
    // LED is readable -- inference from typed letters (Qt exposes no
    // Caps Lock modifier, so QML reports letter case XOR Shift).
    // capsLockKnown is false until one of those actually reports;
    // capsLockSource names which one, for the UI label. Never guessed.
    Q_PROPERTY(bool capsLock READ capsLock NOTIFY changed)
    Q_PROPERTY(bool capsLockKnown READ capsLockKnown NOTIFY changed)
    Q_PROPERTY(QString capsLockSource READ capsLockSource NOTIFY changed)
public:
    explicit SystemController(QObject* parent=nullptr);
    ~SystemController() override;
    bool wifiOn() const { return m_wifi; }
    bool wifiAvailable() const { return m_wifiAvail; }
    bool vpnActive() const { return !m_vpnName.isEmpty(); }
    QString vpnName() const { return m_vpnName; }
    bool bluetoothOn() const { return m_bt; }
    bool bluetoothAvailable() const { return m_btAvail; }
    int volume() const { return m_vol; }          // -1 = no sink / wpctl missing
    bool volumeMuted() const { return m_muted; }
    int brightness() const { return m_bright; }    // -1 = no backlight (desktop/VM)
    int battery() const { return m_batt; }         // -1 = no battery (desktop/VM)
    QString userName() const;
    QString passwordHint() const;
    bool authAvailable() const;
    bool authenticating() const { return m_authenticating; }
    bool capsLock() const { return m_capsLock; }
    bool capsLockKnown() const { return m_capsKnown; }
    QString capsLockSource() const { return m_capsSource; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void refreshCapsLock();
    // QML typing inference (letter case XOR Shift, CapsLock key flip).
    // Ignored while a real LED source is reporting -- LED wins.
    Q_INVOKABLE void noteCapsLockInference(bool on);
    Q_INVOKABLE bool setWifi(bool on);
    Q_INVOKABLE bool setBluetooth(bool on);
    Q_INVOKABLE bool setVolume(int pct);
    Q_INVOKABLE bool setMuted(bool muted);
    Q_INVOKABLE bool setBrightness(int pct);       // clamped 5..100, never black-screen
    Q_INVOKABLE bool copyText(const QString& text);
    // Settings > Desktop & Dock > Click wallpaper to reveal
    // desktop: ask KWin (kglobalaccel "Show Desktop") to minimise
    // windows to the desktop. False when KWin/the shortcut is not
    // reachable -- never a faked reveal.
    Q_INVOKABLE bool showDesktop();
    // Settings > Trackpad/Mouse > Swipe between full-screen
    // apps: ask KWin (kglobalaccel "Switch to Next/Previous
    // Desktop") to move one Space. dir > 0 = next, < 0 =
    // previous. False when KWin/the shortcut is unreachable.
    Q_INVOKABLE bool switchDesktop(int dir);
    // Settings > Displays > Automatically adjust brightness:
    // ambient-light sensor (IIO illuminance) -> backlight, only
    // while the pref is on and a sensor exists. Returns true when
    // a brightness was applied. Timer-driven; invokable for QA.
    Q_INVOKABLE bool applyAutoBrightness();
    // Settings > Displays > True Tone: ambient-light sensor
    // (same IIO source) drives the display white point through
    // KWin NightColor (Constant mode, temperature from lux).
    // While on it overrides the Night Shift schedule; turning
    // it off restores the NightColor state from before it first
    // applied. No sensor = no change. Timer-driven; QA-invokable.
    Q_INVOKABLE bool applyTrueTone();
    // Clipboard history for Search (Settings > Search): captured on
    // clipboard change only while both clipboard-history prefs are
    // on, capped/deduped, stored shell-local. Turning either pref
    // off stops capture; Search clears the store on seeing it off.
    Q_INVOKABLE QStringList clipboardHistory() const;
    Q_INVOKABLE void clearClipboardHistory();
    // Calendar events for Search (Settings > Search > Calendar
    // events): read-only view of glass-calendar's local events.json
    // (title/date/time/location), matched case-insensitively.
    // Missing/corrupt file = no rows, never invented events.
    Q_INVOKABLE QVariantList calendarEvents(const QString& term,
                                            int limit) const;
    // More Search sources (Settings > Search > Results From),
    // same read-only local-data pattern: glass-contacts
    // contacts.json (name/email/phone/org), glass-dictionary
    // user words (word/definition; the system wordlist has no
    // definitions and is not presented as if it did), and
    // glass-mail drafts + glass-messages conversations.
    // Missing/corrupt file = no rows.
    Q_INVOKABLE QVariantList contactResults(const QString& term,
                                            int limit) const;
    Q_INVOKABLE QVariantList dictionaryResults(const QString& term,
                                               int limit) const;
    Q_INVOKABLE QVariantList mailMessageResults(const QString& term,
                                                int limit) const;
    // Async PAM verify for the current user; result via authFinished().
    // The password copy is wiped after use; a second call while one is in
    // flight is refused through authFinished(false, ...), not queued.
    Q_INVOKABLE void authenticate(const QString& password);
    Q_INVOKABLE bool lockSession();
    // Settings > Sound earcons, gated by the shared customize/*
    // prefs read at play time. kind: alert|volume|startup.
    // Returns false when disabled, set to None, or no player/tone.
    Q_INVOKABLE bool playEarcon(const QString& kind); // loginctl lock-session (external lockers)
    // Settings > Accessibility > Speak typing feedback: shell text
    // fields call this with each completed word; gated here by the
    // shared a11y pref, spoken with the shared voice/rate via
    // spd-say/espeak. Returns false when the row is off, the word
    // is empty/oversized, or no speech tool is installed.
    Q_INVOKABLE bool speakTypingFeedback(const QString& word);
    // Settings > Accessibility > Type to speak: the shell's
    // Accessibility panel calls this with the typed text; gated
    // here by the shared a11y pref, spoken with the shared
    // voice/rate via spd-say/espeak. False when the row is off,
    // the text is empty, or no speech tool is installed.
    Q_INVOKABLE bool speakTyped(const QString& text);
    // Settings > Accessibility > Accessibility Shortcut panel
    // toggles. Screen reader mirrors the Settings backend exactly
    // (kaccessrc flag + Orca autostart entry + start/stop Orca;
    // false when Orca is not installed). Zoom is the KWin zoom
    // effect (kwinrc [Plugins] zoomEnabled + reconfigure), the
    // same store the Settings Zoom row writes. State is re-read
    // from those stores, never cached or faked.
    Q_INVOKABLE bool screenReaderEnabled() const;
    Q_INVOKABLE bool setScreenReader(bool on);
    Q_INVOKABLE bool zoomEffectEnabled() const;
    Q_INVOKABLE bool setZoomEffect(bool on);
    // Settings > Accessibility > Accessibility Shortcut > Colour
    // filters: panel tile over the same kwinrc [Plugins]
    // colorblindnesscorrectionEnabled store the Settings Colour
    // filters row writes (PersonalInput setKwinToggle), re-read
    // after every write, KWin asked to reconfigure.
    Q_INVOKABLE bool colourFiltersEnabled() const;
    Q_INVOKABLE bool setColourFilters(bool on);
    // Settings > Displays > Allow resolution changes from the
    // menu bar: the menu-bar Display icon lists the primary
    // output's modes (kscreen-doctor -j, deduped by size keeping
    // the fastest refresh) and applies one (kscreen-doctor
    // output.<name>.mode.<id>, confirmed by re-reading
    // currentModeId). Both calls refuse while the row is off --
    // the gate lives here, not only in QML -- and return
    // empty/false when kscreen-doctor is absent or unreadable.
    // Entries: {output, id, label, current}.
    Q_INVOKABLE QVariantList displayModes();
    Q_INVOKABLE bool setDisplayMode(const QString& output,
                                    const QString& modeId);
signals:
    void changed();
    void authFinished(bool ok, const QString& message);
private:
    bool run(const QString& prog,const QStringList& args,QString* out=nullptr,
             int timeoutMs=3000) const;
    QString backlightDir() const;
    void setCapsLock(bool on,bool known,const QString& source);
    void noteClipboard();
    // 30s network poll: VPN state for the menu bar + the Settings >
    // Wi-Fi > Notify when a known network is available consumer.
    // Known = saved 802-11-wireless profile SSID (hotspot excluded);
    // available = in NetworkManager's cached scan, not the network
    // already joined. Edge-triggered: one notification when a known
    // SSID appears, re-armed only after it leaves range (or the
    // pref is switched on). First poll after start seeds silently
    // so a shell restart never re-notifies what is already here.
    void refreshNetwork();
    void checkKnownWifi();
    void notifyKnownNetworks(const QStringList& ssids);
    void notifyShell(const QString& summary, const QString& body);
    // Settings > Devices / Apps consumers, polled every 4s:
    // USB connection notifications (new /sys/bus/usb/devices entry)
    // and removable-media action (new mount under /run/media/<user>
    // or /media/<user>: Ask notifies, Open in Files opens it, Do
    // nothing ignores it). First scan seeds silently.
    void checkDevices();
    // Settings > Accessibility > Speak selection: selection
    // clipboard changes, debounced, spoken via spd-say/espeak
    // with the shared a11y voice/rate (same store as Settings).
    void noteSelection();
    void speakSelection();
    bool speakText(const QString& text); // shared voice/rate/tool
    bool m_wifi=false,m_wifiAvail=false,m_bt=false,m_btAvail=false,m_muted=false;
    bool m_authenticating=false;
    bool m_capsLock=false,m_capsKnown=false;
    QString m_capsSource;
    QTimer m_capsTimer;
    QTimer m_netTimer;
    QTimer m_deviceTimer;
    QTimer m_speakTimer;
    QTimer m_autoBrightTimer;
    int m_lastAutoBright = -1; // last pct we set; -1 = none yet
    int m_lastTrueToneTemp = -1; // K we set; -1 = not applied
    QString m_trueTonePriorActive, m_trueTonePriorMode,
        m_trueTonePriorTemp; // NightColor before True Tone
    QStringList m_usbSeen, m_mountSeen;
    bool m_devicesSeeded = false;
    QString m_pendingSpeech, m_lastSpoken;
    QString m_vpnName;
    QStringList m_knownSsids;      // cached saved-profile SSIDs
    qint64 m_knownSsidsAt = 0;     // ms epoch of last cache fill
    QStringList m_knownInRange;    // last poll's available known set
    bool m_notifyPrefWas = false;
    bool m_netSeeded = false;
    QVector<int> m_evdevFds;   // readable keyboards with a Caps LED
    int m_capsPolls=0;
    int m_vol=-1,m_bright=-1,m_batt=-1;
};
