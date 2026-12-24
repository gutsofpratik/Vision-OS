// Group-by bucket harness: key normalisation, name/kind/date/size
// labels at their exact boundaries, and group ordering ranks.
#include "grouping.h"
#include <QCoreApplication>
#include <cstdio>
#include <limits>

static int failures = 0, checks = 0;
static void expect(const QString& what, const QString& got,
                   const QString& want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got '%s' want '%s'\n", qPrintable(what),
                    qPrintable(got), qPrintable(want));
    }
}
static void expectRank(const QString& key, const QString& a,
                       const QString& b) { // a must sort before b
    ++checks;
    const int ra = grouping::rankFor(key, a);
    const int rb = grouping::rankFor(key, b);
    const bool ok = ra < rb
        || (ra == rb && a.compare(b, Qt::CaseInsensitive) < 0);
    if (!ok) {
        ++failures;
        std::printf("FAIL rank %s: '%s'(%d) !< '%s'(%d)\n",
                    qPrintable(key), qPrintable(a), ra, qPrintable(b), rb);
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QDateTime now(QDate(2026, 12, 19), QTime(6, 30));
    auto label = [&](const QString& key, const QString& name,
                     const QString& kind, bool isDir, qint64 size,
                     const QDateTime& mod) {
        return grouping::labelFor(key, name, kind, isDir, size, mod, now);
    };
    auto daysAgo = [&](int d) {
        return QDateTime(now.date().addDays(-d), QTime(23, 59));
    };

    // Key normalisation: unknown/empty/garbage -> none, no label.
    expect("key none", grouping::normalisedKey(""), "none");
    expect("key garbage", grouping::normalisedKey("bogus"), "none");
    expect("key tags", grouping::normalisedKey(" Tags "), "tags");
    expect("key added", grouping::normalisedKey(" Added "), "added");
    expect("key case/space", grouping::normalisedKey(" Kind "), "kind");
    expect("none label", label("none", "a.txt", "Text", false, 1, now), "");
    expect("garbage label", label("bogus", "a.txt", "Text", false, 1, now), "");

    // Name: letter upper-cased; digits, dots, empty -> "#".
    expect("name lower", label("name", "apple.txt", "", false, 0, now), "A");
    expect("name upper", label("name", "Zebra", "", true, 0, now), "Z");
    expect("name digit", label("name", "2026-report.pdf", "", false, 0, now), "#");
    expect("name hidden", label("name", ".config", "", true, 0, now), "#");
    expect("name empty", label("name", "", "", false, 0, now), "#");
    expectRank("name", "A", "Z");
    expectRank("name", "Z", "#");

    // Kind: the Kind-column string verbatim; empty kind -> File.
    expect("kind folder", label("kind", "Docs", "Folder", true, 0, now), "Folder");
    expect("kind image", label("kind", "a.png", "Image", false, 0, now), "Image");
    expect("kind empty", label("kind", "a", "", false, 0, now), "File");
    expectRank("kind", "Folder", "Archive"); // folders first, not alpha
    expectRank("kind", "Archive", "Image");

    // Modified: calendar-day buckets at every boundary. daysAgo()
    // uses 23:59, so "1 day ago" is ~6.5h before `now` — a 24-hour
    // window would wrongly call it Today.
    expect("mod today", label("modified", "a", "", false, 0, daysAgo(0)), "Today");
    expect("mod future", label("modified", "a", "", false, 0,
                                QDateTime(now.date().addDays(3), QTime(0, 0))),
           "Today");
    expect("mod yesterday", label("modified", "a", "", false, 0, daysAgo(1)), "Yesterday");
    expect("mod 2d", label("modified", "a", "", false, 0, daysAgo(2)), "Previous 7 Days");
    expect("mod 7d", label("modified", "a", "", false, 0, daysAgo(7)), "Previous 7 Days");
    expect("mod 8d", label("modified", "a", "", false, 0, daysAgo(8)), "Previous 30 Days");
    expect("mod 30d", label("modified", "a", "", false, 0, daysAgo(30)), "Previous 30 Days");
    expect("mod 31d same year",
           label("modified", "a", "", false, 0, daysAgo(31)), "This Year");
    expect("mod last year",
           label("modified", "a", "", false, 0,
                 QDateTime(QDate(2025, 12, 31), QTime(12, 0))), "Earlier");
    expect("mod invalid", label("modified", "a", "", false, 0, QDateTime()),
           "Unknown Date");
    expectRank("modified", "Today", "Yesterday");
    expectRank("modified", "Yesterday", "Previous 7 Days");
    expectRank("modified", "Previous 7 Days", "Previous 30 Days");
    expectRank("modified", "Previous 30 Days", "This Year");
    expectRank("modified", "This Year", "Earlier");
    expectRank("modified", "Earlier", "Unknown Date");

    // Added: same calendar-day ladder over the birth time the
    // model passes in; no birth time is Unknown, never Today.
    expect("added today", label("added", "a", "", false, 0, daysAgo(0)),
           "Today");
    expect("added yesterday",
           label("added", "a", "", false, 0, daysAgo(1)), "Yesterday");
    expect("added 8d", label("added", "a", "", false, 0, daysAgo(8)),
           "Previous 30 Days");
    expect("added last year",
           label("added", "a", "", false, 0,
                 QDateTime(QDate(2025, 12, 31), QTime(12, 0))),
           "Earlier");
    expect("added invalid", label("added", "a", "", false, 0, QDateTime()),
           "Unknown Date");
    expectRank("added", "Today", "Yesterday");
    expectRank("added", "Earlier", "Unknown Date");

    // Size: folders never pretend to be 0 bytes; exact thresholds
    // fall into the next bucket up.
    const qint64 KB = 1024, MB = 1024 * KB;
    expect("size folder", label("size", "Docs", "Folder", true, 0, now), "Folders");
    expect("size zero", label("size", "a", "", false, 0, now), "Zero Bytes");
    expect("size 1", label("size", "a", "", false, 1, now), "Small (< 100 KB)");
    expect("size 100KB-1", label("size", "a", "", false, 100 * KB - 1, now),
           "Small (< 100 KB)");
    expect("size 100KB", label("size", "a", "", false, 100 * KB, now),
           "Medium (< 10 MB)");
    expect("size 10MB-1", label("size", "a", "", false, 10 * MB - 1, now),
           "Medium (< 10 MB)");
    expect("size 10MB", label("size", "a", "", false, 10 * MB, now),
           "Large (< 100 MB)");
    expect("size 100MB-1", label("size", "a", "", false, 100 * MB - 1, now),
           "Large (< 100 MB)");
    expect("size 100MB", label("size", "a", "", false, 100 * MB, now),
           "Huge (≥ 100 MB)");
    expectRank("size", "Folders", "Zero Bytes");
    expectRank("size", "Zero Bytes", "Small (< 100 KB)");
    expectRank("size", "Small (< 100 KB)", "Medium (< 10 MB)");
    expectRank("size", "Medium (< 10 MB)", "Large (< 100 MB)");
    expectRank("size", "Large (< 100 MB)", "Huge (≥ 100 MB)");

    // Tags: earliest in Finder order wins whatever the stored
    // order; preset spelling is canonical; custom tags are
    // alphabetical; blank entries ignored; untagged last.
    auto tagLabel = [&](const QStringList& tags) {
        return grouping::labelFor("tags", "a", "", false, 0, now, now,
                                  tags);
    };
    expect("tags none", tagLabel({}), "No Tags");
    expect("tags blank", tagLabel({"", "  "}), "No Tags");
    expect("tags preset", tagLabel({"Blue"}), "Blue");
    expect("tags preset case", tagLabel({"red"}), "Red");
    expect("tags stored order ignored", tagLabel({"Blue", "Red"}), "Red");
    expect("tags stored order ignored 2", tagLabel({"Grey", "Orange"}),
           "Orange");
    expect("tags preset beats custom", tagLabel({"Work", "Grey"}), "Grey");
    expect("tags custom alpha", tagLabel({"Work", "Home"}), "Home");
    expect("tags custom trimmed", tagLabel({"  Work "}), "Work");
    expectRank("tags", "Red", "Orange");
    expectRank("tags", "Purple", "Grey");
    expectRank("tags", "Grey", "Home"); // presets before custom
    expectRank("tags", "Home", "Work"); // custom A-Z
    expectRank("tags", "Work", "No Tags"); // untagged last
    expectRank("tags", "Red", "No Tags");

    // batch523: label integrity for crafted stored values. A
    // custom tag that differs only by case must not make the
    // group depend on stored order; a real tag literally named
    // "No Tags" is not the untagged group; bidi/control/format
    // characters in a hand-written xattr must not spoof or blank
    // the header; invalid now/size must not fabricate a bucket;
    // an astral-plane first letter is a letter, not "#".
    expect("batch523 tags case-tie order 1",
           tagLabel({"banana", "Banana"}), "Banana");
    expect("batch523 tags case-tie order 2",
           tagLabel({"Banana", "banana"}), "Banana");
    expect("batch523 tags real No Tags", tagLabel({"No Tags"}),
           "No Tags (tag)");
    expect("batch523 tags real no tags case", tagLabel({"no tags"}),
           "no tags (tag)");
    expect("batch523 tags No Tags (tag) distinct",
           tagLabel({"No Tags (tag)"}), "No Tags (tag) (tag)");
    expectRank("tags", "No Tags (tag)", "No Tags");
    expect("batch523 tags bidi/control stripped",
           tagLabel({QStringLiteral("\u202EWork\u0007")}), "Work");
    expect("batch523 tags preset bidi stripped",
           tagLabel({QStringLiteral("R\u202Eed")}), "Red");
    expect("batch523 tags invisible only",
           tagLabel({QStringLiteral("\u200B")}), "No Tags");
    expect("batch523 tags invisible does not win",
           tagLabel({QStringLiteral("\u200B"), "Home"}), "Home");
    expect("batch523 tags newline separated",
           tagLabel({QStringLiteral("a\nb")}), "a b");
    expect("batch523 tags ZWJ preserved",
           tagLabel({QStringLiteral("a\u200Db")}),
           QStringLiteral("a\u200Db"));
    expect("batch523 mod invalid now",
           grouping::labelFor("modified", "a", "", false, 0, now,
                              QDateTime()),
           "Unknown Date");
    expect("batch523 size negative",
           label("size", "a", "", false, -1, now), "Unknown Size");
    expect("batch523 size min",
           label("size", "a", "", false,
                 std::numeric_limits<qint64>::min(), now),
           "Unknown Size");
    expectRank("size", "Huge (≥ 100 MB)", "Unknown Size");
    expect("batch523 name astral letter",
           label("name", QString::fromUcs4(U"\U00010428abc"), "",
                 false, 0, now),
           QString::fromUcs4(U"\U00010400"));
    expect("batch523 name astral non-letter",
           label("name", QString::fromUcs4(U"\U0001F600abc"), "",
                 false, 0, now),
           "#");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
