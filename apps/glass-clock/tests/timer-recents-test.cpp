// Harness for Timer Recents rules (src/timerrecents.*): sanitize
// stored data, dedupe, cap, label cleaning, remove.
#include "timerrecents.h"
#include <QCoreApplication>
#include <QVariantMap>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static QVariantMap row(int s, const QString& l) {
    return {{QStringLiteral("seconds"), s}, {QStringLiteral("label"), l}};
}
static int secsAt(const QVariantList& l, int i) {
    return l.value(i).toMap().value(QStringLiteral("seconds")).toInt();
}
static QString labelAt(const QVariantList& l, int i) {
    return l.value(i).toMap().value(QStringLiteral("label")).toString();
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace TimerRecents;

    expect(cleanLabel(QStringLiteral("  Pasta\n  night ""))
               == QStringLiteral("Pasta night"),
           "label simplified to one line");
    expect(cleanLabel(QString(200, QLatin1Char('x'))).size() == kMaxLabel,
           "label capped");
    expect(cleanLabel(QString()).isEmpty(), "empty label stays empty");

    // Sanitize: junk dropped, dupes collapse, order kept.
    const QVariantList dirty = {
        row(720, QStringLiteral("Pasta")), row(0, QStringLiteral("zero")),
        row(-5, QString()), row(kMaxSeconds + 1, QStringLiteral("huge")),
        row(720, QStringLiteral("pasta")), row(300, QString()),
        QVariantMap{{QStringLiteral("label"), QStringLiteral("no secs")}},
        QStringLiteral("not a map")};
    const QVariantList clean = sanitize(dirty);
    expect(clean.size() == 2, "sanitize drops junk and dupes");
    expect(secsAt(clean, 0) == 720 && labelAt(clean, 0) == "Pasta",
           "sanitize keeps newest first");
    expect(secsAt(clean, 1) == 300 && labelAt(clean, 1).isEmpty(),
           "sanitize keeps unlabelled");

    // Record: front, dedupe moves up, same duration other label kept.
    QVariantList list;
    list = record(list, 300, QString());
    list = record(list, 720, QStringLiteral("Pasta"));
    list = record(list, 300, QString());
    expect(list.size() == 2 && secsAt(list, 0) == 300
               && secsAt(list, 1) == 720,
           "re-record moves to front, no duplicate");
    list = record(list, 720, QStringLiteral("Tea"));
    expect(list.size() == 3 && labelAt(list, 0) == "Tea",
           "same duration, different label is its own recent");
    list = record(list, 720, QStringLiteral("  TEA "));
    expect(list.size() == 3 && labelAt(list, 0) == "TEA",
           "case/space-insensitive dedupe");
    expect(record(list, 0, QStringLiteral("x")) == list,
           "zero duration not recorded");
    expect(record(list, kMaxSeconds + 60, QString()) == list,
           "over-a-day duration not recorded");

    // Cap: oldest falls off.
    QVariantList many;
    for (int i = 1; i <= kMaxRecents + 3; ++i)
        many = record(many, i * 60, QString());
    expect(many.size() == kMaxRecents, "capped at kMaxRecents");
    expect(secsAt(many, 0) == (kMaxRecents + 3) * 60, "newest at front");
    expect(secsAt(many, kMaxRecents - 1) == 4 * 60, "oldest dropped");

    // Remove: exact pair only, case-insensitive label.
    QVariantList two = record(record({}, 720, "Pasta"), 720, "Tea");
    two = remove(two, 720, QStringLiteral("pasta"));
    expect(two.size() == 1 && labelAt(two, 0) == "Tea",
           "remove deletes only the matching pair");
    expect(remove(two, 999, QString()) == two,
           "remove of absent recent is a no-op");
    expect(sanitize({}).isEmpty() && record({}, 60, "x").size() == 1,
           "empty in, one out");

    std::printf("%s (%d/%d checks)\n",
                failures == 0 ? "ALL PASS" : "FAILURES",
                checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
