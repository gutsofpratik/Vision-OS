#include "backend.h"
#include <QProcess>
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
CodeBackend::CodeBackend(QObject* parent) : QObject(parent) {
    QFile f(recentPath());
    if (f.open(QIODevice::ReadOnly)) {
        QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject())
            for (const QJsonValue& v : doc.object().value(QStringLiteral("recent")).toArray())
                m_recent << v.toString();
    }
}
QString CodeBackend::expand(const QString& path) const {
    QString p = path.trimmed();
    QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    if (p == QStringLiteral("~")) return home;
    if (p.startsWith(QStringLiteral("~/"))) p = home + p.mid(1);
    return QDir::cleanPath(p);
}
void CodeBackend::remember(const QString& path) {
    m_recent.removeAll(path); m_recent.prepend(path);
    while (m_recent.size() > 12) m_recent.removeLast();
    QDir().mkpath(QFileInfo(recentPath()).absolutePath());
    QJsonArray arr; for (const QString& r : m_recent) arr << r;
    QSaveFile f(recentPath());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("recent"), arr}}).toJson());
        f.commit();
    }
    emit changed();
}
QVariant CodeBackend::readFile(const QString& path) {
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
QVariant CodeBackend::writeFile(const QString& path, const QString& text) {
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
    f.write(text.toUtf8());
    if (!f.commit())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Could not save ") + p}};
    remember(p);
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("error"), QString()}};
}

QString CodeBackend::interpreterFor(const QString& language) const {
    if (language == QStringLiteral("python")) {
        QString p = QStandardPaths::findExecutable(QStringLiteral("python3"));
        return p.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("python")) : p;
    }
    if (language == QStringLiteral("javascript"))
        return QStandardPaths::findExecutable(QStringLiteral("node"));
    return QString();
}
QVariant CodeBackend::runBuffer(const QString& language, const QString& text) const {
    QString interp = interpreterFor(language);
    QString want = language == QStringLiteral("python")
        ? QStringLiteral("python3") : QStringLiteral("node");
    if (interp.isEmpty())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), QString()},
                {QStringLiteral("error"), QStringLiteral("No ") + want
                    + QStringLiteral(" interpreter found on PATH — install it to run ")
                    + language + QStringLiteral(" here. Nothing was executed.")}};
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    QString tmp = dir + QStringLiteral("/run-buffer.")
        + (language == QStringLiteral("python") ? QStringLiteral("py") : QStringLiteral("js"));
    QFile f(tmp);
    if (!f.open(QIODevice::WriteOnly))
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), QString()},
                {QStringLiteral("error"), QStringLiteral("Could not write temp file ") + tmp}};
    f.write(text.toUtf8()); f.close();
    QProcess proc;
    proc.setProgram(interp);
    proc.setArguments({tmp});
    proc.setWorkingDirectory(QStandardPaths::writableLocation(QStandardPaths::HomeLocation));
    proc.start();
    if (!proc.waitForStarted(3000))
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), QString()},
                {QStringLiteral("error"), QStringLiteral("Could not start ") + interp}};
    bool finished = proc.waitForFinished(5000);
    if (!finished) { proc.kill(); proc.waitForFinished(1000); }
    QString out = QString::fromUtf8(proc.readAllStandardOutput());
    QString errOut = QString::fromUtf8(proc.readAllStandardError());
    QString combined = out + (errOut.isEmpty() ? QString()
        : (out.isEmpty() ? errOut : QStringLiteral("\n[stderr]\n") + errOut));
    if (!finished)
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), combined},
                {QStringLiteral("error"), QStringLiteral("Timed out after 5 seconds and was stopped.")}};
    return QVariantMap{{QStringLiteral("ok"), proc.exitCode() == 0},
            {QStringLiteral("exitCode"), proc.exitCode()},
            {QStringLiteral("output"), combined},
            {QStringLiteral("error"), proc.exitCode() == 0 ? QString()
                : QStringLiteral("Exited with code ") + QString::number(proc.exitCode())}};
}
