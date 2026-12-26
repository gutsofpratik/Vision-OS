#include "people.h"
#include <QCollator>
#include <QLocale>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>
#include <algorithm>

namespace GlassPeople {

QString normalizedName(const QString& name) {
    // Batch738: compose to NFC as well as collapsing space.
    // The same visible name arrives decomposed (e + U+0301)
    // from some keyboards and filesystems and composed
    // (U+00E9) from others; stored decomposed, it compared
    // unequal to its composed twin, so one person could be
    // added twice with tags split across both records and a
    // stored file holding both spellings never merged.
    return name.simplified().normalized(
        QString::NormalizationForm_C);
}

// Identity key for duplicate detection: composed, case-folded,
// composed again (folding can itself decompose). Display
// names keep their typed case; only identity folds.
static QString nameKey(const QString& name) {
    return normalizedName(name)
        .toCaseFolded()
        .normalized(QString::NormalizationForm_C);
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
        // Chosen cover (absent in files written before cover
        // choice existed): kept only when it is a tagged path.
        QString cover =
            o.value(QStringLiteral("cover")).toString();
        if (!paths.contains(cover)) cover.clear();
        // A duplicate id or duplicate name is the same person
        // written twice (hand edit, older bug): merge the tags
        // into the first entry instead of dropping them.
        int at = indexOfId(people, id);
        if (at < 0) at = indexOfName(people, name);
        if (at >= 0) {
            people[at].paths =
                cleanPaths(people[at].paths + paths);
            if (people[at].coverPath.isEmpty()
                && people[at].paths.contains(cover))
                people[at].coverPath = cover;
        } else {
            people << Person{id, name, paths, cover};
        }
    }
    return people;
}

QByteArray serializePeople(const QList<Person>& people) {
    QJsonArray arr;
    for (const Person& person : people) {
        QJsonArray paths;
        for (const QString& p : person.paths) paths.append(p);
        QJsonObject entry{{QStringLiteral("id"), person.id},
                          {QStringLiteral("name"), person.name},
                          {QStringLiteral("paths"), paths}};
        // Only a tagged cover is written; no choice, no key, so
        // older builds read the file exactly as before.
        if (person.paths.contains(person.coverPath))
            entry.insert(QStringLiteral("cover"), person.coverPath);
        arr.append(entry);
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
    const QString want = nameKey(name);
    for (int i = 0; i < people.size(); ++i)
        if (people[i].id != excludeId
            && nameKey(people[i].name) == want)
            return i;
    return -1;
}

bool addPerson(QList<Person>& people, const QString& id,
               const QString& name) {
    if (id.isEmpty() || !validName(name)) return false;
    if (indexOfId(people, id) >= 0 || indexOfName(people, name) >= 0)
        return false;
    people << Person{id, normalizedName(name), {}, QString()};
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

MergeOutcome mergePeople(QList<Person>& people, const QString& keepId,
                         const QString& mergeId) {
    MergeOutcome out;
    if (keepId == mergeId) return out;
    const int keepAt = indexOfId(people, keepId);
    const int mergeAt = indexOfId(people, mergeId);
    if (keepAt < 0 || mergeAt < 0) return out;
    out.found = true;
    const Person merged = people[mergeAt];
    for (const QString& path : merged.paths) {
        if (people[keepAt].paths.contains(path)) {
            ++out.alreadyTagged;
        } else {
            people[keepAt].paths << path;
            ++out.movedTags;
        }
    }
    if (people[keepAt].coverPath.isEmpty()
        && people[keepAt].paths.contains(merged.coverPath))
        people[keepAt].coverPath = merged.coverPath;
    people.removeAt(mergeAt);
    return out;
}

bool setCover(QList<Person>& people, const QString& id,
              const QString& path) {
    const int at = indexOfId(people, id);
    if (at < 0) return false;
    if (!path.isEmpty() && !people[at].paths.contains(path))
        return false;
    people[at].coverPath = path;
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
            // The chosen cover is no longer tagged with this
            // person; the choice goes with the tag instead of
            // pointing at somebody else's photo.
            if (people[at].coverPath == path)
                people[at].coverPath.clear();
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

namespace {

// Backend batch978: reading order, not codepoint order. The
// per-photo list and the equal-count card tie-break compared
// names with QString::compare(Qt::CaseInsensitive), so every
// accented name (Álvarez, Émile, Åsa) sorted after Zebra and
// numbered names read "Studio 10" before "Studio 2". Collate
// in the user's locale with numeric runs by value; a C/POSIX
// locale has no collation rules (Qt falls back to codepoints,
// numeric mode included), so fall back to en_US there rather
// than silently keeping codepoint order. Exact-spelling then
// id ties keep the order deterministic.
bool peopleSort978(const QVariantMap& a, const QVariantMap& b,
                   const QCollator& collator) {
    const QString na = a.value(QStringLiteral("name")).toString();
    const QString nb = b.value(QStringLiteral("name")).toString();
    const int byName = collator.compare(na, nb);
    if (byName != 0) return byName < 0;
    if (na != nb) return na < nb;
    return a.value(QStringLiteral("id")).toString()
         < b.value(QStringLiteral("id")).toString();
}

QCollator peopleCollator978() {
    QLocale locale = QLocale::system();
    if (locale.language() == QLocale::C)
        locale = QLocale(QStringLiteral("en_US"));
    QCollator collator(locale);
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    return collator;
}

} // namespace

QVariantList peopleForPath(const QList<Person>& people,
                           const QString& path) {
    QVariantList out;
    for (const Person& person : people)
        if (person.paths.contains(path))
            out << QVariantMap{{QStringLiteral("id"), person.id},
                               {QStringLiteral("name"), person.name}};
    const QCollator collator = peopleCollator978();
    std::sort(out.begin(), out.end(),
              [&collator](const QVariant& a, const QVariant& b) {
                  return peopleSort978(a.toMap(), b.toMap(), collator);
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
        const bool chosenLive =
            !person.coverPath.isEmpty() && live.contains(person.coverPath);
        out << QVariantMap{
            {QStringLiteral("id"), person.id},
            {QStringLiteral("name"), person.name},
            {QStringLiteral("count"), live.size()},
            {QStringLiteral("missingCount"), missing},
            {QStringLiteral("cover"),
             chosenLive ? person.coverPath
                        : (live.isEmpty() ? QString() : live.first())},
            {QStringLiteral("coverChosen"), chosenLive},
            {QStringLiteral("paths"), live}};
    }
    const QCollator collator = peopleCollator978();
    std::sort(out.begin(), out.end(),
              [&collator](const QVariant& a, const QVariant& b) {
                  const QVariantMap am = a.toMap(), bm = b.toMap();
                  const int ac = am.value(QStringLiteral("count")).toInt();
                  const int bc = bm.value(QStringLiteral("count")).toInt();
                  if (ac != bc) return ac > bc;
                  return peopleSort978(am, bm, collator);
              });
    return out;
}

} // namespace GlassPeople
