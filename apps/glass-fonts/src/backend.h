#pragma once
#include <QByteArray>
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
class QProcess;
class QTimer;

// Real installed fonts from fontconfig (fc-list). If fc-list is missing
// the error is shown; no font list is ever invented. Installing or
// removing fonts is not built yet.
class FontsBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Fonts)
    QML_SINGLETON
    Q_PROPERTY(QVariantList families READ families NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    explicit FontsBackend(QObject* parent = nullptr);
    ~FontsBackend() override;
    QVariantList families() const { return m_families; }
    QString error() const { return m_error; }
    bool busy() const { return m_busy; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QVariantList search(const QString& query) const;
signals: void changed();
private:
    void startRefresh();
    void drain();
    void finishRun(int exitCode, int exitStatus);
    void failRun(const QString& message);
    QVariantList m_families; QString m_error;
    QProcess* m_proc = nullptr;
    QTimer* m_timer = nullptr;
    QByteArray m_out, m_err;
    bool m_busy = false;
    bool m_pending = false;
    bool m_overStdout = false;
    bool m_timedOut = false;
};
