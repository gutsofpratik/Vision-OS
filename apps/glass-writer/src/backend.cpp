#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

static QString recentPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/recent.json");
}
WriterBackend::WriterBackend(QObject* parent) : QObject(parent) {
    QFile f(recentPath());
    if (f.open(QIODevice::ReadOnly)) {
        QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject())
            for (const QJsonValue& v : doc.object().value(QStringLiteral("recent")).toArray())
                m_recent << v.toString();
    }
}
QString WriterBackend::home() const {
    return QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
}
QString WriterBackend::expand(const QString& path) const {
    QString p = path.trimmed();
    if (p == QStringLiteral("~")) return home();
    if (p.startsWith(QStringLiteral("~/"))) p = home() + p.mid(1);
    return QDir::cleanPath(p);
}
void WriterBackend::remember(const QString& path) {
    m_recent.removeAll(path); m_recent.prepend(path);
    while (m_recent.size() > 12) m_recent.removeLast();
    QDir().mkpath(QFileInfo(recentPath()).absolutePath());
    QJsonArray arr; for (const QString& r : m_recent) arr << r;
    QSaveFile f(recentPath());
    if (f.open(QIODevice::WriteOnly)) {
        const QByteArray bytes =
            QJsonDocument(QJsonObject{{QStringLiteral("recent"), arr}})
                .toJson();
        // A short write (full disk) must not rename a truncated
        // recents file over the good one (backend114).
        if (f.write(bytes) == bytes.size()) f.commit();
        else f.cancelWriting();
    }
    emit changed();
}
QVariant WriterBackend::readFile(const QString& path) {
    QString p = expand(path);
    QFileInfo fi(p);
    if (!fi.isFile())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("No file at ") + p}};
    if (fi.size() > 2 * 1024 * 1024)
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("File is over the 2 MB editor limit.")}};
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly))
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Could not open ") + p}};
    QString text = QString::fromUtf8(f.readAll());
    remember(p);
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("text"), text}, {QStringLiteral("error"), QString()}};
}
QVariant WriterBackend::writeFile(const QString& path, const QString& text) {
    QString p = expand(path);
    if (p.isEmpty())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Type a file path first, e.g. ~/Documents/note.md")}};
    QFileInfo fi(p);
    if (!fi.absoluteDir().exists())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Folder does not exist: ")
                    + fi.absolutePath() + QStringLiteral(" — create it in Files first.")}};
    QSaveFile f(p);
    if (!f.open(QIODevice::WriteOnly))
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Could not write ") + p}};
    const QByteArray bytes = text.toUtf8();
    // A short write (full disk / size limit) must never rename
    // the truncated temp over the document and claim success:
    // the original stays byte-exact and the pane shows the
    // failure (backend114; same shape as Spreadsheet/Presentation).
    if (f.write(bytes) != bytes.size()) {
        QString osError = f.errorString();
        if (osError.isEmpty()
            || osError == QStringLiteral("Unknown error"))
            osError = QStringLiteral(
                "the write came up short — the disk may be full");
        f.cancelWriting();
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("path"), p},
                {QStringLiteral("error"),
                 QStringLiteral("Could not save ") + p
                     + QStringLiteral(" (") + osError
                     + QStringLiteral(") — the original file was "
                                      "left unchanged.")}};
    }
    if (!f.commit())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Could not save ") + p}};
    remember(p);
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("error"), QString()}};
}
