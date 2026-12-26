#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

// Mirroring (Pratik Dec 23, 2026): KDE Connect presented as the
// Vision phone-mirroring app, macOS iPhone-Mirroring grammar.
// The stock KDE Connect window never opens; this backend talks
// to the same daemon through kdeconnect-cli (trusted dirs only)
// and the per-device config the Settings toggles already write.
//
// Honesty rules, same as the rest of Vision OS:
//  - No daemon / no kdeconnect-cli / no device = that exact
//    state on screen, never a fake "connected" phone.
//  - Battery is read from the daemon's battery plugin over
//    D-Bus; absent plugin or unreachable device = unknown (-1),
//    never an invented percentage.
//  - KDE Connect cannot mirror the phone screen. The Mirror
//    pane says so plainly and only offers a real mirror when
//    scrcpy is actually installed (USB/Android); it never
//    fakes a live phone display.
//  - Plugin toggles write the real per-device config and
//    re-read it; the phone-side plugin must also be on.
class MirrorBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Mirror)
    QML_SINGLETON
    // [{id,name,type,paired,reachable,battery,charging,
    //   notifications,clipboard,share}] battery -1 = unknown.
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(bool daemonAvailable READ daemonAvailable
               NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    // batch992 F3/F8: an action (pair/ring/send/plugin
    // restart) is in flight; QML disables the verbs so a
    // double-click cannot fire the CLI twice.
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool mirrorToolAvailable READ mirrorToolAvailable
               NOTIFY changed)
    Q_PROPERTY(QString thisDeviceName READ thisDeviceName
               NOTIFY changed)
    Q_PROPERTY(bool localNetworkMasterOn READ masterOn
               NOTIFY changed)
public:
    explicit MirrorBackend(QObject* parent = nullptr);
    QVariantList devices() const { return m_devices; }
    bool daemonAvailable() const { return m_daemonAvailable; }
    bool scanning() const { return m_scanning; }
    bool busy() const { return m_busy || m_pluginBusy; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    bool mirrorToolAvailable() const { return m_mirrorTool; }
    QString thisDeviceName() const { return m_thisDevice; }
    bool masterOn() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void pair(const QString& id);
    Q_INVOKABLE void unpair(const QString& id);
    Q_INVOKABLE void ping(const QString& id);
    Q_INVOKABLE void ring(const QString& id);
    Q_INVOKABLE void sendFile(const QString& id,
                              const QString& path);
    Q_INVOKABLE void sendText(const QString& id,
                              const QString& text);
    // plugin: "notifications" | "clipboard" | "share"
    Q_INVOKABLE void setPlugin(const QString& id,
                               const QString& plugin, bool on);
    Q_INVOKABLE void startMirror(const QString& id);
    Q_INVOKABLE void clearMessage();
signals:
    void changed();
    // batch992 F6: QML clears the send field only on success.
    void sendTextFinished(bool ok);
private:
    bool refuseIfMasterOff();
    void runCli(const QStringList& args,
                const std::function<void(bool, const QString&,
                                         const QString&)>& done);
    void finishRefresh(const QString& pairedOut,
                       const QString& availableOut, bool ok);
    void fetchBattery(const QString& id);
    void setStatus(const QString& s) {
        m_status = s; m_error.clear(); emit changed();
    }
    void setError(const QString& s) {
        m_error = s; m_status.clear(); emit changed();
    }
    QVariantList m_devices;
    bool m_daemonAvailable = false;
    bool m_scanning = false;
    bool m_busy = false;
    bool m_pluginBusy = false;
    class QProcess* m_mirrorProc = nullptr;
    class QTimer* m_pollTimer = nullptr;
    bool m_mirrorTool = false;
    QString m_status, m_error, m_thisDevice;
    int m_refreshGen = 0;
};
