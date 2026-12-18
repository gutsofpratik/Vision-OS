#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

PresentationBackend::PresentationBackend(QObject* parent) : QObject(parent) {}
static QString expandPath(const QString& path) {
    QString p = path.trimmed();
    QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    if (p == QStringLiteral("~")) return home;
    if (p.startsWith(QStringLiteral("~/"))) p = home + p.mid(1);
    return QDir::cleanPath(p);
}
QVariant PresentationBackend::saveDeck(const QString& path, const QVariantList& slides) const {
    QString p = expandPath(path);
    if (p.isEmpty())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Type a path first, e.g. ~/Documents/deck.json")}};
    if (!QFileInfo(p).absoluteDir().exists())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Folder does not exist: ")
                    + QFileInfo(p).absolutePath()}};
    QJsonArray arr;
    for (const QVariant& v : slides) {
        QVariantMap s = v.toMap();
        arr << QJsonObject{{QStringLiteral("title"), s.value(QStringLiteral("title")).toString()},
                           {QStringLiteral("body"), s.value(QStringLiteral("body")).toString()}};
    }
    QSaveFile f(p);
    QByteArray data = QJsonDocument(QJsonObject{{QStringLiteral("slides"), arr}}).toJson();
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Could not write ") + p}};
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("error"), QString()}};
}
QVariant PresentationBackend::loadDeck(const QString& path) const {
    QString p = expandPath(path);
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly))
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("No readable file at ") + p}};
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()
        || !doc.object().value(QStringLiteral("slides")).isArray())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("That file is not a saved deck (JSON with a slides list).")}};
    QVariantList slides;
    for (const QJsonValue& v : doc.object().value(QStringLiteral("slides")).toArray()) {
        QJsonObject o = v.toObject();
        slides << QVariantMap{{QStringLiteral("title"), o.value(QStringLiteral("title")).toString()},
                              {QStringLiteral("body"), o.value(QStringLiteral("body")).toString()}};
    }
    if (slides.isEmpty())
        slides << QVariantMap{{QStringLiteral("title"), QString()},
                              {QStringLiteral("body"), QString()}};
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("slides"), slides}, {QStringLiteral("error"), QString()}};
}
