#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Real installed fonts from fontconfig (fc-list). If fc-list is missing
// the error is shown; no font list is ever invented. Installing or
// removing fonts is not built yet.
class FontsBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Fonts)
    QML_SINGLETON
    Q_PROPERTY(QVariantList families READ families NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit FontsBackend(QObject* parent = nullptr);
    QVariantList families() const { return m_families; }
    QString error() const { return m_error; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantList search(const QString& query) const;
signals: void changed();
private:
    QVariantList m_families; QString m_error;
};
