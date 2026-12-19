#pragma once
#include <QByteArray>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>

// People & Pets (macOS Photos grammar, honest scope): people are
// named and tagged BY THE USER -- there is no face/pet recognition
// in this build, nothing is scanned and nothing leaves the
// computer. A person is just a name plus the library paths the
// user tagged with it, persisted as JSON in the app config dir
// (people.json, beside favourites.json). Pure QtCore logic so
// tests/people-test.cpp can exercise it headlessly; the backend
// owns the file, the live-library check and the status line.
namespace GlassPeople {

struct Person {
    QString id;        // stable, generated once (UUID, no braces)
    QString name;      // as typed, whitespace-normalised
    QStringList paths; // tagged photo paths, tag order, deduped
};

// Trim + collapse internal whitespace runs to single spaces, so
// "  Mom  " and "Mom" are the same person and the card never
// shows padding. Case is preserved for display.
QString normalizedName(const QString& name);

// A name the UI may save: non-empty after normalising, at most
// 80 characters, no control characters. (It is never a filename,
// so slashes and punctuation are fine.)
bool validName(const QString& name);

// Tolerant reader for people.json: {"version":1,"people":[...]}.
// Entries with an empty id or an invalid name are dropped, never
// guessed at; duplicate ids and duplicate (case-insensitive)
// names merge into the first entry, unioning their tags, so a
// hand-edited file loses no tags on the next save. `ok` (when
// given) is false only when the bytes are not JSON of that shape
// at all -- the backend then refuses to overwrite the file.
QList<Person> parsePeople(const QByteArray& bytes, bool* ok = nullptr);

// Versioned JSON for people.json (the shape parsePeople reads).
QByteArray serializePeople(const QList<Person>& people);

int indexOfId(const QList<Person>& people, const QString& id);
// Case-insensitive, on normalised names. `excludeId` lets a
// rename keep its own name (case change only).
int indexOfName(const QList<Person>& people, const QString& name,
                const QString& excludeId = QString());

// Mutations return false (list untouched) on an invalid/duplicate
// name, a duplicate/empty id, or an unknown id.
bool addPerson(QList<Person>& people, const QString& id,
               const QString& name);
bool renamePerson(QList<Person>& people, const QString& id,
                  const QString& name);
// Removes the person and their tags. Photo files are never
// touched -- that is the backend's promise to state, this only
// drops the record.
bool removePerson(QList<Person>& people, const QString& id);

struct TagOutcome {
    bool found = false; // the person exists
    int changed = 0;    // newly tagged (tag) / untagged (untag)
    int unchanged = 0;  // already tagged / was not tagged
};
// Tag/untag every path (deduped first; empty paths ignored).
// Counts are exact so the backend status line can report partial
// success honestly instead of claiming the whole batch landed.
TagOutcome tagPaths(QList<Person>& people, const QString& id,
                    const QStringList& paths);
TagOutcome untagPaths(QList<Person>& people, const QString& id,
                      const QStringList& paths);

// [{id, name}] for everyone tagged in `path`, name order -- the
// Info inspector's chips.
QVariantList peopleForPath(const QList<Person>& people,
                           const QString& path);

// Card data for the People list against the live library: each
// map {id, name, count, missingCount, cover, paths} where paths
// holds only tagged photos still in `livePaths` (tag order),
// count is its size, missingCount the tagged paths no longer in
// the library (trashed/moved -- the tag is kept, so restoring
// the file brings it back), and cover the first live tagged
// photo ("" when none). Sorted by count descending, then name.
QVariantList summarize(const QList<Person>& people,
                       const QSet<QString>& livePaths);

} // namespace GlassPeople
