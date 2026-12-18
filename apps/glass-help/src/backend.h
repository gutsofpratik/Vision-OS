#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Offline handbook. Topics describe what Vision actually does today,
// including its limits -- no feature is described as working when it is not.
class HelpBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Help)
    QML_SINGLETON
    Q_PROPERTY(QVariantList topics READ topics CONSTANT)
    Q_PROPERTY(QString error READ error CONSTANT)
public:
    explicit HelpBackend(QObject* parent = nullptr);
    QVariantList topics() const { return m_topics; }
    QString error() const { return QString(); }
    Q_INVOKABLE QVariantList search(const QString& query) const;
signals: void changed();
private:
    QVariantList m_topics;
};
