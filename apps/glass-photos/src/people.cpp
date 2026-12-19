#include "people.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>
#include <algorithm>

namespace GlassPeople {

QString normalizedName(const QString& name) {
    return name.simplified();
}

bool validName(const QString& name) {
    const QString clean = normalizedName(name);
    if (clean.isEmpty() || clean.size() > 80) return false;
    for (const QChar c : clean)
        if (c.category() == QChar::Other_Control) return false;
    return true;
}

static QStringList cleanPaths(const QStringList& paths) {
    QStringList out;
    for (const QString& p : paths)
        if (!p.isEmpty() && !out.contains(p)) out << p;
    return out;
}

QList<Person> parsePeople(const QByteArray& bytes, bool* ok) {
    if (ok) *ok = false;
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return {};
    const QJsonValue list = doc.object().value(QStringLiteral("people"));
    if (!list.isArray()) return {};
    if (ok) *ok = true;
    QList<Person> people;
    for (const QJsonValue& v : list.toArray()) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        const QString id = o.value(QStringLiteral("id")).toString();
        const QString name =
            normalizedName(o.value(QStringLiteral("name")).toString());
        if (id.isEmpty() || !validName(name)) continue;
        QStringList paths;
        for (const QJsonValue& p :
             o.value(QStringLiteral("paths")).toArray())
            if (p.isString()) paths << p.toString();
        paths = cleanPaths(paths);
        // A duplicate id or duplicate name is the same person
        // written twice (hand edit, older bug): merge the tags
        // into the first entry instead of dropping them.
        int at = indexOfId(people, id);
        if (at < 0) at = indexOfName(people, name);
        if (at >= 0) {
            people[at].paths =
                cleanPaths(people[at].paths + paths);
        } else {
            people << Person{id, name, paths};
        }
    }
    return people;
}

QByteArray serializePeople(const QList<Person>& people) {
    QJsonArray arr;
    for (const Person& person : people) {
        QJsonArray paths;
        for (const QString& p : person.paths) paths.append(p);
        arr.append(QJsonObject{
            {QStringLiteral("id"), person.id},
            {QStringLiteral("name"), person.name},
            {QStringLiteral("paths"), paths}});
    }
    return QJsonDocument(QJsonObject{
                             {QStringLiteral("version"), 1},
                             {QStringLiteral("people"), arr}})
        .toJson();
}

int indexOfId(const QList<Person>& people, const QString& id) {
    for (int i = 0; i < people.size(); ++i)
        if (people[i].id == id) return i;
    return -1;
}

int indexOfName(const QList<Person>& people, const QString& name,
                const QString& excludeId) {
    const QString want = normalizedName(name);
    for (int i = 0; i < people.size(); ++i)
        if (people[i].id != excludeId
            && people[i].name.compare(want, Qt::CaseInsensitive) == 0)
            return i;
    return -1;
}

bool addPerson(QList<Person>& people, const QString& id,
               const QString& name) {
    if (id.isEmpty() || !validName(name)) return false;
    if (indexOfId(people, id) >= 0 || indexOfName(people, name) >= 0)
        return false;
    people << Person{id, normalizedName(name), {}};
    return true;
}

bool renamePerson(QList<Person>& people, const QString& id,
                  const QString& name) {
    const int at = indexOfId(people, id);
    if (at < 0 || !validName(name)) return false;
    if (indexOfName(people, name, id) >= 0) return false;
    people[at].name = normalizedName(name);
    return true;
}

bool removePerson(QList<Person>& people, const QString& id) {
    const int at = indexOfId(people, id);
    if (at < 0) return false;
    people.removeAt(at);
    return true;
}

static TagOutcome setTagged(QList<Person>& people, const QString& id,
                            const QStringList& paths, bool tagged) {
    TagOutcome out;
    const int at = indexOfId(people, id);
    if (at < 0) return out;
    out.found = true;
    for (const QString& path : cleanPaths(paths)) {
        const bool has = people[at].paths.contains(path);
        if (tagged && !has) {
            people[at].paths << path;
            ++out.changed;
        } else if (!tagged && has) {
            people[at].paths.removeAll(path);
            ++out.changed;
        } else {
            ++out.unchanged;
        }
    }
    return out;
}

TagOutcome tagPaths(QList<Person>& people, const QString& id,
                    const QStringList& paths) {
    return setTagged(people, id, paths, true);
}

TagOutcome untagPaths(QList<Person>& people, const QString& id,
                      const QStringList& paths) {
    return setTagged(people, id, paths, false);
}

QVariantList peopleForPath(const QList<Person>& people,
                           const QString& path) {
    QVariantList out;
    for (const Person& person : people)
        if (person.paths.contains(path))
            out << QVariantMap{{QStringLiteral("id"), person.id},
                               {QStringLiteral("name"), person.name}};
    std::sort(out.begin(), out.end(),
              [](const QVariant& a, const QVariant& b) {
                  return a.toMap()
                             .value(QStringLiteral("name"))
                             .toString()
                             .compare(b.toMap()
                                          .value(QStringLiteral("name"))
                                          .toString(),
                                      Qt::CaseInsensitive)
                      < 0;
              });
    return out;
}

QVariantList summarize(const QList<Person>& people,
                       const QSet<QString>& livePaths) {
    QVariantList out;
    for (const Person& person : people) {
        QStringList live;
        int missing = 0;
        for (const QString& path : person.paths) {
            if (livePaths.contains(path))
                live << path;
            else
                ++missing;
        }
        out << QVariantMap{
            {QStringLiteral("id"), person.id},
            {QStringLiteral("name"), person.name},
            {QStringLiteral("count"), live.size()},
            {QStringLiteral("missingCount"), missing},
            {QStringLiteral("cover"),
             live.isEmpty() ? QString() : live.first()},
            {QStringLiteral("paths"), live}};
    }
    std::sort(out.begin(), out.end(),
              [](const QVariant& a, const QVariant& b) {
                  const QVariantMap am = a.toMap(), bm = b.toMap();
                  const int ac = am.value(QStringLiteral("count")).toInt();
                  const int bc = bm.value(QStringLiteral("count")).toInt();
                  if (ac != bc) return ac > bc;
                  return am.value(QStringLiteral("name"))
                             .toString()
                             .compare(bm.value(QStringLiteral("name"))
                                          .toString(),
                                      Qt::CaseInsensitive)
                      < 0;
              });
    return out;
}

} // namespace GlassPeople
