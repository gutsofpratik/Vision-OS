#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QVariantList>
#include <QVariant>

// Real system information for support reports, read live from this
// device: /etc/os-release (Vision OS identity when running Vision OS,
// the actual host OS named honestly on a dev machine), kernel,
// /proc/cpuinfo + meminfo + uptime, GPU from /sys/class/drm,
// storage via QStorageInfo, displays via QGuiApplication screens,
// battery from /sys/class/power_supply. No serial numbers, MAC or IP
// addresses are collected. Unknown values say so, never invented.
class AboutBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(About)
    QML_SINGLETON
    // Flat rows [{section,label,value}] and grouped [{title,rows:[…]}].
    Q_PROPERTY(QVariantList info READ info NOTIFY changed)
    Q_PROPERTY(QVariantList sections READ sections NOTIFY changed)
    // System Information tree: [{name, rows, children:[{name, rows}]}]
    // Hardware / Network / Software, real Linux data only.
    Q_PROPERTY(QVariantList tree READ tree NOTIFY changed)
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY changed)
    // Hero fields.
    Q_PROPERTY(QString osName READ osName NOTIFY changed)
    Q_PROPERTY(QString osVersion READ osVersion NOTIFY changed)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY changed)
    Q_PROPERTY(QString chipSummary READ chipSummary NOTIFY changed)
    Q_PROPERTY(QString memorySummary READ memorySummary NOTIFY changed)
    Q_PROPERTY(QString storageSummary READ storageSummary NOTIFY changed)
    Q_PROPERTY(QString graphicsSummary READ graphicsSummary NOTIFY changed)
    Q_PROPERTY(bool onGlassOS READ onGlassOS NOTIFY changed)
    // 0..1 fractions for the memory / storage bars (-1 = unknown).
    Q_PROPERTY(double memoryUsedFraction READ memoryUsedFraction NOTIFY changed)
    Q_PROPERTY(double storageUsedFraction READ storageUsedFraction NOTIFY changed)
    Q_PROPERTY(QString storageDetail READ storageDetail NOTIFY changed)
    Q_PROPERTY(QString memoryDetail READ memoryDetail NOTIFY changed)
public:
    explicit AboutBackend(QObject* parent = nullptr);
    QVariantList info() const { return m_info; }
    QVariantList sections() const { return m_sections; }
    QVariantList tree() const { return m_tree; }
    QString summaryText() const { return m_summary; }
    QString osName() const { return m_osName; }
    QString osVersion() const { return m_osVersion; }
    QString deviceName() const { return m_deviceName; }
    QString chipSummary() const { return m_chip; }
    QString memorySummary() const { return m_memory; }
    QString storageSummary() const { return m_storage; }
    QString graphicsSummary() const { return m_graphics; }
    bool onGlassOS() const { return m_onGlassOS; }
    double memoryUsedFraction() const { return m_memFraction; }
    double storageUsedFraction() const { return m_storageFraction; }
    QString storageDetail() const { return m_storageDetail; }
    QString memoryDetail() const { return m_memoryDetail; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool copySummary();
    // Copy one selected detail row (Edit > Copy, batch717 F2).
    Q_INVOKABLE bool copyText(const QString& text);
    // Save the same report Copy puts on the clipboard as a text file
    // in Documents (macOS System Information "Save" grammar). Never
    // overwrites: "Vision OS System Report.txt", then "… 2.txt", …
    // Returns {ok, path, error} — path is the real file written.
    Q_INVOKABLE QVariant saveSummary();
signals:
    void changed();
private:
    QVariantList m_info;
    QVariantList m_sections;
    QVariantList m_tree;
    QString m_summary;
    QString m_osName, m_osVersion, m_deviceName;
    QString m_chip, m_memory, m_storage, m_graphics;
    QString m_storageDetail, m_memoryDetail;
    bool m_onGlassOS = false;
    double m_memFraction = -1;
    double m_storageFraction = -1;
};
