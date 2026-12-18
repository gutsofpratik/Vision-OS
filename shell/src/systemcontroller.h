#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QTimer>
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
    // Clipboard history for Search (Settings > Search): captured on
    // clipboard change only while both clipboard-history prefs are
    // on, capped/deduped, stored shell-local. Turning either pref
    // off stops capture; Search clears the store on seeing it off.
    Q_INVOKABLE QStringList clipboardHistory() const;
    Q_INVOKABLE void clearClipboardHistory();
    // Async PAM verify for the current user; result via authFinished().
    // The password copy is wiped after use; a second call while one is in
    // flight is refused through authFinished(false, ...), not queued.
    Q_INVOKABLE void authenticate(const QString& password);
    Q_INVOKABLE bool lockSession();
    // Settings > Sound earcons, gated by the shared customize/*
    // prefs read at play time. kind: alert|volume|startup.
    // Returns false when disabled, set to None, or no player/tone.
    Q_INVOKABLE bool playEarcon(const QString& kind); // loginctl lock-session (external lockers)
signals:
    void changed();
    void authFinished(bool ok, const QString& message);
private:
    bool run(const QString& prog,const QStringList& args,QString* out=nullptr) const;
    QString backlightDir() const;
    void setCapsLock(bool on,bool known,const QString& source);
    void noteClipboard();
    bool m_wifi=false,m_wifiAvail=false,m_bt=false,m_btAvail=false,m_muted=false;
    bool m_authenticating=false;
    bool m_capsLock=false,m_capsKnown=false;
    QString m_capsSource;
    QTimer m_capsTimer;
    QVector<int> m_evdevFds;   // readable keyboards with a Caps LED
    int m_capsPolls=0;
    int m_vol=-1,m_bright=-1,m_batt=-1;
};
