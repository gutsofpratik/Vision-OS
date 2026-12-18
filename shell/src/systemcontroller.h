#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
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
    Q_PROPERTY(bool authAvailable READ authAvailable NOTIFY changed)
    Q_PROPERTY(bool authenticating READ authenticating NOTIFY changed)
public:
    explicit SystemController(QObject* parent=nullptr);
    bool wifiOn() const { return m_wifi; }
    bool wifiAvailable() const { return m_wifiAvail; }
    bool bluetoothOn() const { return m_bt; }
    bool bluetoothAvailable() const { return m_btAvail; }
    int volume() const { return m_vol; }          // -1 = no sink / wpctl missing
    bool volumeMuted() const { return m_muted; }
    int brightness() const { return m_bright; }    // -1 = no backlight (desktop/VM)
    int battery() const { return m_batt; }         // -1 = no battery (desktop/VM)
    QString userName() const;
    bool authAvailable() const;
    bool authenticating() const { return m_authenticating; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool setWifi(bool on);
    Q_INVOKABLE bool setBluetooth(bool on);
    Q_INVOKABLE bool setVolume(int pct);
    Q_INVOKABLE bool setMuted(bool muted);
    Q_INVOKABLE bool setBrightness(int pct);       // clamped 5..100, never black-screen
    Q_INVOKABLE bool copyText(const QString& text);
    // Async PAM verify for the current user; result via authFinished().
    // The password copy is wiped after use; a second call while one is in
    // flight is refused through authFinished(false, ...), not queued.
    Q_INVOKABLE void authenticate(const QString& password);
    Q_INVOKABLE bool lockSession(); // loginctl lock-session (external lockers)
signals:
    void changed();
    void authFinished(bool ok, const QString& message);
private:
    bool run(const QString& prog,const QStringList& args,QString* out=nullptr) const;
    QString backlightDir() const;
    bool m_wifi=false,m_wifiAvail=false,m_bt=false,m_btAvail=false,m_muted=false;
    bool m_authenticating=false;
    int m_vol=-1,m_bright=-1,m_batt=-1;
};
