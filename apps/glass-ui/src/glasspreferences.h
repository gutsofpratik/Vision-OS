#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <memory>
class QSettings;
class QTimer;
// Persisted appearance preferences shared by shell + apps.
// Storage: QSettings("GlassOS", "glass-ui") -> ~/.config/GlassOS/glass-ui.conf
// TODO(arch): live cross-process propagation (D-Bus signal) so changing
// accent/glass in Settings repaints running apps; today each process
// reads at startup. Labelled honestly, not faked.
class GlassPreferences : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Prefs)
    QML_SINGLETON
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY changed)
    Q_PROPERTY(QString accent READ accent WRITE setAccent NOTIFY changed)
    Q_PROPERTY(double glassAlpha READ glassAlpha WRITE setGlassAlpha NOTIFY changed)
    Q_PROPERTY(bool reduceTransparency READ reduceTransparency WRITE setReduceTransparency NOTIFY changed)
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY changed)
    Q_PROPERTY(bool increaseContrast READ increaseContrast WRITE setIncreaseContrast NOTIFY changed)
public:
    explicit GlassPreferences(QObject* parent = nullptr);
    ~GlassPreferences() override;
    bool dark() const { return m_dark; }
    QString accent() const { return m_accent; }
    double glassAlpha() const { return m_glassAlpha; }
    bool reduceTransparency() const { return m_reduceTransparency; }
    bool reduceMotion() const { return m_reduceMotion; }
    bool increaseContrast() const { return m_increaseContrast; }
    void setDark(bool v); void setAccent(const QString& v);
    void setGlassAlpha(double v); void setReduceTransparency(bool v);
    void setReduceMotion(bool v); void setIncreaseContrast(bool v);
signals: void changed();
private:
    void save(quint32 keyBit); // coalesced: schedules writeNow()
    void writeNow();
    // One QSettings for the singleton's life: constructing it per
    // coalesced flush re-resolved the config path/registry each time.
    std::unique_ptr<QSettings> m_settings;
    QTimer* m_saveTimer = nullptr;
    quint32 m_dirtyKeys = 0; // bitmask: write only changed keys
    bool m_dark = true;
    QString m_accent = QStringLiteral("#0a84ff"); // blue ON (Pratik, Dec 16)
    double m_glassAlpha = 0.2; // Clear default (Settings Clear preset)
    bool m_reduceTransparency = false;
    bool m_reduceMotion = false;
    bool m_increaseContrast = false;
};
