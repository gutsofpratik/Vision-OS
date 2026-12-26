#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <memory>
class QFileSystemWatcher;
class QSettings;
class QTimer;
// Persisted appearance preferences shared by shell + apps.
// Storage: QSettings("GlassOS", "glass-ui") -> ~/.config/GlassOS/glass-ui.conf
// Live cross-process propagation: a QFileSystemWatcher on the
// conf file reloads values another process (Settings) wrote and
// emits the per-property NOTIFYs, so running apps repaint their
// appearance without a restart. Theme.qml mirrors Prefs via
// Connections, so no per-app wiring is needed.
class GlassPreferences : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Prefs)
    QML_SINGLETON
    // Per-property NOTIFY: one shared changed() made every Prefs
    // binding re-evaluate on any single change (a glassAlpha drag
    // repainted dark/accent/a11y readers per tick). changed() is
    // still emitted for coarse listeners.
    Q_PROPERTY(bool dark READ dark WRITE setDark NOTIFY darkChanged)
    Q_PROPERTY(QString accent READ accent WRITE setAccent NOTIFY accentChanged)
    Q_PROPERTY(double glassAlpha READ glassAlpha WRITE setGlassAlpha NOTIFY glassAlphaChanged)
    Q_PROPERTY(bool reduceTransparency READ reduceTransparency WRITE setReduceTransparency NOTIFY reduceTransparencyChanged)
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY reduceMotionChanged)
    Q_PROPERTY(bool increaseContrast READ increaseContrast WRITE setIncreaseContrast NOTIFY increaseContrastChanged)
public:
    explicit GlassPreferences(QObject* parent = nullptr);
    ~GlassPreferences() override;
    bool dark() const { return m_dark; }
    QString accent() const { return m_accent; }
    double glassAlpha() const { return m_glassAlpha; }
    bool reduceTransparency() const { return m_reduceTransparency; }
    bool reduceMotion() const { return m_reduceMotion; }
    bool increaseContrast() const { return m_increaseContrast; }
    // batch1052 (Testing1049 F1/F8): per-app sidebar memory,
    // keyed by applicationName so the shared toggle/sidebar
    // persist centrally -- no per-caller wiring. -1 = unset.
    Q_INVOKABLE int sidebarState() const;
    Q_INVOKABLE void setSidebarState(bool open);
    Q_INVOKABLE int sidebarWidthState() const;
    Q_INVOKABLE void setSidebarWidthState(int width);
    void setDark(bool v); void setAccent(const QString& v);
    void setGlassAlpha(double v); void setReduceTransparency(bool v);
    void setReduceMotion(bool v); void setIncreaseContrast(bool v);
signals:
    void changed();
    void darkChanged();
    void accentChanged();
    void glassAlphaChanged();
    void reduceTransparencyChanged();
    void reduceMotionChanged();
    void increaseContrastChanged();
private:
    void save(quint32 keyBit); // coalesced: schedules writeNow()
    void writeNow();
    void reloadFromDisk(); // external write: adopt + notify
    void queueReload();    // stamp-gated debounce entry
    // One QSettings for the singleton's life: constructing it per
    // coalesced flush re-resolved the config path/registry each time.
    std::unique_ptr<QSettings> m_settings;
    QFileSystemWatcher* m_watcher = nullptr;
    QTimer* m_saveTimer = nullptr;
    QTimer* m_watchTimer = nullptr; // debounce external writes
    // Last seen conf stamp: the watched directory also holds
    // the shell's glass-rects/marker files, rewritten on every
    // overlay toggle -- unrelated directory events must not
    // reload prefs each time.
    qint64 m_fileMtimeMs = -1;
    qint64 m_fileSize = -1;
    quint32 m_dirtyKeys = 0; // bitmask: write only changed keys
    bool m_dark = true;
    QString m_accent = QStringLiteral("#0a84ff"); // blue ON (Pratik, Dec 16)
    double m_glassAlpha = 0.2; // Clear default (Settings Clear preset)
    bool m_reduceTransparency = false;
    bool m_reduceMotion = false;
    bool m_increaseContrast = false;
};
