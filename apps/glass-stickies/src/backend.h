#pragma once
#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Sticky notes persisted as JSON in AppDataLocation. Nothing seeded.
class StickiesBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Stickies)
    QML_SINGLETON
    Q_PROPERTY(QVariantList stickies READ stickies NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit StickiesBackend(QObject* parent = nullptr);
    ~StickiesBackend() override;
    QVariantList stickies() const { return m_stickies; }
    QString error() const { return m_error; }
    Q_INVOKABLE QString createSticky();
    Q_INVOKABLE void updateText(const QString& id, const QString& text);
    Q_INVOKABLE void cycleColour(const QString& id);
    Q_INVOKABLE void removeSticky(const QString& id);
signals: void changed();
private:
    void persist();
    void schedulePersist();
    QVariantList m_stickies; QString m_error;
    QTimer m_persistTimer; bool m_dirty = false;
};
