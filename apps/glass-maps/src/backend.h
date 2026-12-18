#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QVariantList>

// Saved map pins (name / latitude / longitude / note), persisted as JSON
// in the app data folder, with full create/edit/delete. Pins and place
// searches open in OpenStreetMap in the browser. Embedded map tiles are
// NOT built yet — the UI labels that honestly instead of faking a map.
// No pins are seeded; the list starts empty.
class MapsBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Maps)
    QML_SINGLETON
    Q_PROPERTY(QVariantList pins READ pins NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit MapsBackend(QObject* parent = nullptr);
    QVariantList pins() const { return m_pins; }
    QString error() const { return m_error; }
    Q_INVOKABLE bool addPin(const QString& name, double lat, double lon,
                            const QString& note);
    Q_INVOKABLE bool updatePin(int index, const QString& name, double lat,
                               double lon, const QString& note);
    Q_INVOKABLE void removePin(int index);
    Q_INVOKABLE void openPin(int index);
    Q_INVOKABLE void openSearch(const QString& query);
signals:
    void changed();
private:
    QString storePath() const;
    void load();
    void save() const;
    bool validate(const QString& name, double lat, double lon);
    QVariantList m_pins; // maps: name, lat, lon, note
    QString m_error;
};
