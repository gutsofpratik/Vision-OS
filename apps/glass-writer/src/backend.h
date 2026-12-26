#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

// Plain-text / Markdown file IO for the Writer. Paths are typed by the
// user (no file dialog in glass-ui yet); ~ expands to the home folder.
// Recent files persist as JSON in AppDataLocation.
class WriterBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Writer)
    QML_SINGLETON
    Q_PROPERTY(QStringList recent READ recent NOTIFY changed)
    Q_PROPERTY(QString home READ home CONSTANT)
public:
    explicit WriterBackend(QObject* parent = nullptr);
    QStringList recent() const { return m_recent; }
    QString home() const;
    Q_INVOKABLE QVariant readFile(const QString& path);
    Q_INVOKABLE QVariant writeFile(const QString& path, const QString& text);
    // Save-As overwrite confirm (testing574 F2): existence probe
    // with no recents side effect (readFile would remember()).
    Q_INVOKABLE bool exists(const QString& path) const;
    // Recents context menu (testing574 F7).
    Q_INVOKABLE void removeRecent(const QString& path);
    // Deliberate preview-link open (testing574 F12), same
    // trusted-xdg-open + scrubbed-env shape as glass-text batch66.
    Q_INVOKABLE QVariant openLink(const QString& link);
signals: void changed();
private:
    QString expand(const QString& path) const;
    void remember(const QString& path);
    void persistRecent() const;
    QStringList m_recent;
};
