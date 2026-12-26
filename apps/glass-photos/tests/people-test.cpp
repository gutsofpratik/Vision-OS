// Harness: People & Pets manual tagging core (src/people.*).
// Pure logic, no GUI: name normalisation/validation, JSON
// round-trip + tolerant parse (duplicate id/name merge, invalid
// entries dropped, non-JSON refused), add/rename/remove rules,
// tag/untag exact counts, merge-two-people + cover choice, per-
// photo lookup, and the card summary
// against a live-library set (missing tags kept, cover, order).
// No face recognition exists to test -- people are user-named.
#include "people.h"
#include <QVariantMap>
#include <cstdio>
#include <utility>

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

    // Cover choice: only a tagged photo, persisted, falls back
    // honestly when the chosen file leaves the library, and the
    // choice dies with its tag.
    QList<Person> fam;
    addPerson(fam, "id-mum", "Mum");
    addPerson(fam, "id-mom2", "Mom (2)");
    tagPaths(fam, "id-mum", {"/p/1.jpg", "/p/2.jpg", "/p/3.jpg"});
    tagPaths(fam, "id-mom2", {"/p/2.jpg", "/p/4.jpg"});
    check(!setCover(fam, "id-mum", "/p/4.jpg"),
          "cover must be tagged with that person");
    check(!setCover(fam, "id-nope", "/p/1.jpg"),
          "cover for unknown person refused");
    check(setCover(fam, "id-mum", "/p/3.jpg"), "choose cover");
    const QSet<QString> famLive{"/p/1.jpg", "/p/2.jpg", "/p/3.jpg",
                                "/p/4.jpg"};
    QVariantMap mumCard = summarize(fam, famLive)[0].toMap();
    check(mumCard.value("cover").toString()
                  == QStringLiteral("/p/3.jpg")
              && mumCard.value("coverChosen").toBool(),
          "chosen cover shown, marked chosen");
    mumCard = summarize(fam, {"/p/1.jpg", "/p/2.jpg"})[0].toMap();
    check(mumCard.value("cover").toString()
                  == QStringLiteral("/p/1.jpg")
              && !mumCard.value("coverChosen").toBool(),
          "chosen cover missing: first live, not claimed chosen");
    check(fam[0].coverPath == QStringLiteral("/p/3.jpg"),
          "missing chosen cover kept for restore");
    const QList<Person> famBack =
        parsePeople(serializePeople(fam), &ok);
    check(ok && famBack[0].coverPath == QStringLiteral("/p/3.jpg")
              && famBack[1].coverPath.isEmpty(),
          "cover round-trips through JSON");
    check(setCover(fam, "id-mum", ""), "clear cover choice");
    check(fam[0].coverPath.isEmpty()
              && !serializePeople(fam).contains("\"cover\""),
          "cleared cover writes no cover key");
    setCover(fam, "id-mum", "/p/2.jpg");
    untagPaths(fam, "id-mum", {"/p/2.jpg"});
    check(fam[0].coverPath.isEmpty(),
          "untagging the cover clears the choice");
    tagPaths(fam, "id-mum", {"/p/2.jpg"});

    // Merge: keeper id/name/order win, tags union with exact
    // counts, merged record gone, cover adoption rules.
    setCover(fam, "id-mom2", "/p/4.jpg");
    MergeOutcome mo = mergePeople(fam, "id-mum", "id-mum");
    check(!mo.found && fam.size() == 2, "merge into self refused");
    mo = mergePeople(fam, "id-mum", "id-nope");
    check(!mo.found && fam.size() == 2, "merge unknown refused");
    mo = mergePeople(fam, "id-mum", "id-mom2");
    check(mo.found && mo.movedTags == 1 && mo.alreadyTagged == 1,
          "merge counts moved vs already-tagged");
    check(fam.size() == 1 && fam[0].id == QStringLiteral("id-mum")
              && fam[0].paths
                     == QStringList({"/p/1.jpg", "/p/3.jpg",
                                     "/p/2.jpg", "/p/4.jpg"}),
          "merge unions tags, keeper order first");
    check(fam[0].coverPath == QStringLiteral("/p/4.jpg"),
          "keeper without cover adopts merged cover");
    addPerson(fam, "id-dad", "Dad");
    tagPaths(fam, "id-dad", {"/p/9.jpg"});
    setCover(fam, "id-dad", "/p/9.jpg");
    mo = mergePeople(fam, "id-mum", "id-dad");
    check(mo.found && mo.movedTags == 1
              && fam[0].coverPath == QStringLiteral("/p/4.jpg"),
          "keeper's chosen cover beats merged cover");

    // Hand-edited cover naming an untagged photo is dropped on
    // parse; a duplicate entry's cover survives the parse merge.
    const QList<Person> coverParse = parsePeople(
        R"({"version":1,"people":[
            {"id":"1","name":"Mom","paths":["/p/a.jpg"],
             "cover":"/p/zzz.jpg"},
            {"id":"1","name":"Mother","paths":["/p/b.jpg"],
             "cover":"/p/b.jpg"}]})",
        &ok);
    check(ok && coverParse.size() == 1
              && coverParse[0].coverPath
                     == QStringLiteral("/p/b.jpg"),
          "untagged cover dropped, duplicate cover adopted");

    // Batch738: one person, two Unicode spellings. "Jose" with a
    // composed U+00E9 and the same name typed decomposed
    // (e + U+0301, what some keyboards/filesystems produce) are
    // the same visible name: adding/renaming onto it must be
    // refused as a duplicate, a stored file holding both
    // spellings must merge into one person with tags unioned,
    // and the stored name is the composed spelling.
    const QString joseNfc = QStringLiteral("Jos\u00e9");
    const QString joseNfd = QStringLiteral("Jose\u0301");
    const QString joseUpperNfd = QStringLiteral("JOSE\u0301");
    QList<Person> uni;
    check(addPerson(uni, "id-jose", joseNfd), "add decomposed name");
    check(uni[0].name == joseNfc,
          "stored name is composed (NFC), not decomposed");
    check(!addPerson(uni, "id-jose2", joseNfc),
          "composed spelling of same name refused as duplicate");
    check(!addPerson(uni, "id-jose3", joseUpperNfd),
          "uppercase decomposed same name refused as duplicate");
    check(uni.size() == 1, "duplicate spellings created nobody");
    check(addPerson(uni, "id-ana", QStringLiteral("Ana")),
          "add second person for rename check");
    check(!renamePerson(uni, "id-ana", joseNfd),
          "rename onto decomposed spelling refused");
    check(renamePerson(uni, "id-jose", joseUpperNfd),
          "rename own name, decomposed uppercase, allowed");
    const QList<Person> uniParse = parsePeople(
        QStringLiteral(
            "{\"version\":1,\"people\":["
            "{\"id\":\"1\",\"name\":\"%1\","
            "\"paths\":[\"/p/a.jpg\"]},"
            "{\"id\":\"2\",\"name\":\"%2\","
            "\"paths\":[\"/p/b.jpg\"]}]}")
            .arg(joseNfc, joseNfd)
            .toUtf8(),
        &ok);
    check(ok && uniParse.size() == 1
              && uniParse[0].paths
                     == QStringList({"/p/a.jpg", "/p/b.jpg"}),
          "stored composed+decomposed merge, tags unioned");


    // Backend batch978: people order is reading order, not
    // codepoint order. Accented names must not all fall after
    // Zebra, and numbered names read 2 before 10 -- in the
    // per-photo list and in the equal-count card tie-break.
    QList<Person> order;
    for (const auto& [id, name] : {
             std::pair{"id-zebra", "Zebra"},
             std::pair{"id-studio10", "Studio 10"},
             std::pair{"id-emile", "\xC3\x89mile"},
             std::pair{"id-studio2", "Studio 2"},
             std::pair{"id-asa", "\xC3\x85sa"},
             std::pair{"id-alvarez", "\xC3\x81lvarez"}}) {
        addPerson(order, id, QString::fromUtf8(name));
        tagPaths(order, id, {"/p/shared.jpg"});
    }
    QStringList got;
    for (const QVariant& v : peopleForPath(order, "/p/shared.jpg"))
        got << v.toMap().value("name").toString();
    check(got == QStringList({QString::fromUtf8("\xC3\x81lvarez"),
                              QString::fromUtf8("\xC3\x85sa"),
                              QString::fromUtf8("\xC3\x89mile"),
                              "Studio 2", "Studio 10", "Zebra"}),
          "peopleForPath reading order (batch978)");
    got.clear();
    for (const QVariant& v : summarize(order, {"/p/shared.jpg"}))
        got << v.toMap().value("name").toString();
    check(got == QStringList({QString::fromUtf8("\xC3\x81lvarez"),
                              QString::fromUtf8("\xC3\x85sa"),
                              QString::fromUtf8("\xC3\x89mile"),
                              "Studio 2", "Studio 10", "Zebra"}),
          "summarize equal-count reading order (batch978)");

    std::printf("%s\n", failures == 0 ? "ALL PASS" : "FAILURES PRESENT");
    return failures == 0 ? 0 : 1;
}
