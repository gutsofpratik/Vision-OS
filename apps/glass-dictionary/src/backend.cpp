#include "backend.h"
#include <QFile>
#include <QTextStream>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QVariantList loadList(const QString& name) {
    QFile f(dataFile(name));
    if (!f.open(QIODevice::ReadOnly)) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(f.readAll(), &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    QFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return true;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
} // namespace

DictionaryBackend::DictionaryBackend(QObject* parent) : QObject(parent) {
    const QStringList candidates = {
        QStringLiteral("/usr/share/dict/words"),
        QStringLiteral("/usr/share/dict/american-english"),
        QStringLiteral("/usr/share/dict/british-english"),
        QStringLiteral("/usr/share/hunspell/en_US.dic")};
    for (const QString& path : candidates) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        QTextStream in(&f);
        while (!in.atEnd() && m_words.size() < 300000) {
            QString w = in.readLine().trimmed();
            int slash = w.indexOf(QLatin1Char('/')); // hunspell flags
            if (slash > 0) w = w.left(slash);
            if (!w.isEmpty() && !w[0].isDigit()) m_words << w;
        }
        if (!m_words.isEmpty()) { m_wordlistPath = path; break; }
    }
    m_userWords = loadList(QStringLiteral("dictionary.json"));
}
QVariantList DictionaryBackend::search(const QString& query) const {
    QString q = query.trimmed().toLower();
    QVariantList out;
    if (q.isEmpty()) return out;
    for (const QVariant& v : m_userWords) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("word")).toString().toLower().startsWith(q))
            out << QVariantMap{{QStringLiteral("word"), m.value(QStringLiteral("word"))},
                {QStringLiteral("definition"), m.value(QStringLiteral("definition"))},
                {QStringLiteral("source"), QStringLiteral("Your word")}};
    }
    for (const QString& w : m_words) {
        if (out.size() >= 60) break;
        if (w.toLower().startsWith(q))
            out << QVariantMap{{QStringLiteral("word"), w},
                {QStringLiteral("definition"), QString()},
                {QStringLiteral("source"), QStringLiteral("System wordlist")}};
    }
    return out;
}
void DictionaryBackend::persist() {
    m_error = saveList(QStringLiteral("dictionary.json"), m_userWords) ? QString()
        : QStringLiteral("Could not write dictionary.json in the app data folder.");
    emit changed();
}
void DictionaryBackend::addWord(const QString& word, const QString& definition) {
    if (word.trimmed().isEmpty()) return;
    m_userWords.prepend(QVariantMap{{QStringLiteral("id"), newId()},
        {QStringLiteral("word"), word.trimmed()},
        {QStringLiteral("definition"), definition.trimmed()}});
    persist();
}
void DictionaryBackend::removeWord(const QString& id) {
    for (int i = 0; i < m_userWords.size(); ++i)
        if (m_userWords[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_userWords.removeAt(i); break; }
    persist();
}
