// Harness: People & Pets manual tagging core (src/people.*).
// Pure logic, no GUI: name normalisation/validation, JSON
// round-trip + tolerant parse (duplicate id/name merge, invalid
// entries dropped, non-JSON refused), add/rename/remove rules,
// tag/untag exact counts, per-photo lookup, and the card summary
// against a live-library set (missing tags kept, cover, order).
// No face recognition exists to test -- people are user-named.
#include "people.h"
#include <QVariantMap>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

int main() {
    using namespace GlassPeople;

    // Names: normalised for display/compare, bounded, no controls.
    check(normalizedName(QStringLiteral("  Mom   Soni "))
              == QStringLiteral("Mom Soni"),
          "name trimmed + whitespace collapsed");
    check(validName(QStringLiteral("Biscuit (the cat)")),
          "ordinary pet name valid");
    check(!validName(QStringLiteral("   ")), "blank name invalid");
    check(!validName(QString(81, QLatin1Char('x'))),
          "81-char name invalid");
    check(validName(QString(80, QLatin1Char('x'))),
          "80-char name valid");
    check(!validName(QStringLiteral("a\x01" "b")),
          "control character invalid");

    // Add / duplicate rules (name compare is case-insensitive).
    QList<Person> people;
    check(addPerson(people, "id-mom", "Mom"), "add Mom");
    check(addPerson(people, "id-cat", " Biscuit "),
          "add Biscuit (padded name stored clean)");
    check(people[1].name == QStringLiteral("Biscuit"),
          "stored name is normalised");
    check(!addPerson(people, "id-x", "mom"),
          "duplicate name (case) refused");
    check(!addPerson(people, "id-mom", "Other"),
          "duplicate id refused");
    check(!addPerson(people, "", "Nobody"), "empty id refused");
    check(!addPerson(people, "id-y", "  "), "blank name refused");
    check(people.size() == 2, "refused adds left the list untouched");

    // Tagging: exact added/already counts, dedupe, empty ignored.
    TagOutcome t = tagPaths(people, "id-mom",
                            {"/p/a.jpg", "/p/b.jpg", "/p/a.jpg", ""});
    check(t.found && t.changed == 2 && t.unchanged == 0,
          "tag two photos (dupe + empty ignored)");
    t = tagPaths(people, "id-mom", {"/p/b.jpg", "/p/c.jpg"});
    check(t.changed == 1 && t.unchanged == 1,
          "re-tag counts already-tagged honestly");
    check(people[0].paths
              == QStringList({"/p/a.jpg", "/p/b.jpg", "/p/c.jpg"}),
          "tag order preserved");
    t = tagPaths(people, "id-nope", {"/p/a.jpg"});
    check(!t.found && t.changed == 0, "tagging unknown person refused");
    tagPaths(people, "id-cat", {"/p/b.jpg"});

    // Per-photo lookup, name order.
    const QVariantList inB = peopleForPath(people, "/p/b.jpg");
    check(inB.size() == 2
              && inB[0].toMap().value("name").toString()
                     == QStringLiteral("Biscuit")
              && inB[1].toMap().value("name").toString()
                     == QStringLiteral("Mom"),
          "peopleForPath lists both, name order");
    check(peopleForPath(people, "/p/zzz.jpg").isEmpty(),
          "untagged photo has nobody");

    // Untag counts; untagging the untagged is unchanged, not error.
    t = untagPaths(people, "id-mom", {"/p/c.jpg", "/p/zzz.jpg"});
    check(t.found && t.changed == 1 && t.unchanged == 1,
          "untag counts removed + not-tagged");

    // Rename: own name in another case is fine, another's is not.
    check(renamePerson(people, "id-mom", "MOM"),
          "rename to own name, new case");
    check(!renamePerson(people, "id-mom", "biscuit"),
          "rename onto another person refused");
    check(!renamePerson(people, "id-nope", "X"),
          "rename unknown refused");
    check(renamePerson(people, "id-mom", "Mom"), "rename back");

    // Summary against the live library: /p/b.jpg was trashed, so
    // Mom keeps the tag as missing; cover is first live tag.
    const QSet<QString> live{"/p/a.jpg", "/p/c.jpg"};
    const QVariantList cards = summarize(people, live);
    check(cards.size() == 2, "two cards");
    const QVariantMap mom = cards[0].toMap();
    check(mom.value("name").toString() == QStringLiteral("Mom")
              && mom.value("count").toInt() == 1
              && mom.value("missingCount").toInt() == 1
              && mom.value("cover").toString()
                     == QStringLiteral("/p/a.jpg")
              && mom.value("paths").toStringList()
                     == QStringList({"/p/a.jpg"}),
          "card: live count, missing kept, cover, live paths");
    const QVariantMap cat = cards[1].toMap();
    check(cat.value("count").toInt() == 0
              && cat.value("missingCount").toInt() == 1
              && cat.value("cover").toString().isEmpty(),
          "all-missing person: zero count, no cover invented");
    // Count order: tag Biscuit into a live photo twice over.
    tagPaths(people, "id-cat", {"/p/a.jpg", "/p/c.jpg"});
    check(summarize(people, live)[0].toMap().value("name").toString()
              == QStringLiteral("Biscuit"),
          "cards sorted by live count descending");

    // JSON round-trip preserves ids, names, tag order.
    bool ok = false;
    const QList<Person> back = parsePeople(serializePeople(people), &ok);
    check(ok && back.size() == 2 && back[0].id == QStringLiteral("id-mom")
              && back[0].paths == people[0].paths
              && back[1].name == QStringLiteral("Biscuit"),
          "serialize/parse round-trip");

    // Tolerant parse: junk entries dropped, duplicate id and
    // duplicate name merged with tags unioned (nothing lost).
    const QByteArray messy = R"({"version":1,"people":[
        {"id":"1","name":"Mom","paths":["/p/a.jpg","/p/a.jpg",""]},
        {"id":"1","name":"Mother","paths":["/p/b.jpg"]},
        {"id":"2","name":" mom ","paths":["/p/c.jpg"]},
        {"id":"","name":"Ghost","paths":[]},
        {"id":"3","name":"  ","paths":[]},
        {"name":"NoId","paths":[]},
        "not an object",
        {"id":"4","name":"Dad","paths":"not a list"}
    ]})";
    const QList<Person> parsed = parsePeople(messy, &ok);
    check(ok && parsed.size() == 2, "messy file: two real people");
    check(parsed[0].name == QStringLiteral("Mom")
              && parsed[0].paths
                     == QStringList({"/p/a.jpg", "/p/b.jpg", "/p/c.jpg"}),
          "duplicate id + name merged, tags unioned deduped");
    check(parsed[1].name == QStringLiteral("Dad")
              && parsed[1].paths.isEmpty(),
          "non-list paths read as no tags");

    // Not JSON of the right shape: ok=false, empty -- the backend
    // must refuse to overwrite such a file.
    check(parsePeople("hello", &ok).isEmpty() && !ok,
          "non-JSON refused");
    check(parsePeople(R"([{"id":"1","name":"Mom"}])", &ok).isEmpty()
              && !ok,
          "bare array refused (versioned object required)");
    check(parsePeople(R"({"version":1})", &ok).isEmpty() && !ok,
          "missing people list refused");
    check(parsePeople(R"({"version":1,"people":[]})", &ok).isEmpty()
              && ok,
          "empty people list is valid");

    // Remove drops the record + tags only.
    check(removePerson(people, "id-cat") && people.size() == 1,
          "remove person");
    check(!removePerson(people, "id-cat"), "remove twice refused");
    check(peopleForPath(people, "/p/a.jpg").size() == 1,
          "removed person's tags are gone");

    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
