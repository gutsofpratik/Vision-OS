// Harness for src/recovery.h: dirty-only filtering, JSON
// round trip (Unicode, newlines, quotes), corrupt snapshots
// recovering nothing, and the entry cap.
#include "recovery.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace textrecovery;

    const QList<Entry> in = {
        {QStringLiteral("~/Documents/untitled.txt"),
         QStringLiteral("draft \"quoted\"\nsecond line — ünïcode"),
         QString(), QStringLiteral("UTF-8 · LF")},
        {QStringLiteral("/home/u/clean.txt"),
         QStringLiteral("same"), QStringLiteral("same"),
         QStringLiteral("UTF-8 · LF")}, // clean: dropped
        {QStringLiteral("  "), QStringLiteral("x"), QString(),
         QString()}, // no path: dropped
        {QStringLiteral("/home/u/win.txt"),
         QStringLiteral("edited"), QStringLiteral("original"),
         QStringLiteral("UTF-16LE · CRLF")},
    };
    const QList<Entry> out = decode(encode(in));
    check(out.size() == 2, "only dirty, pathed entries survive");
    check(out.at(0).text == in.at(0).text
              && out.at(0).path == in.at(0).path,
          "unicode/newline/quote round trip");
    check(out.at(1).format == QStringLiteral("UTF-16LE · CRLF")
              && out.at(1).savedText == QStringLiteral("original"),
          "format + saved text round trip");

    check(decode(QByteArray("not json")).isEmpty(),
          "corrupt snapshot recovers nothing");
    check(decode(QByteArray("{}")).isEmpty(),
          "non-array snapshot recovers nothing");
    check(decode(encode({})).isEmpty(), "empty stays empty");
    check(decode(QByteArray(
              "[{\"path\":\"/a\",\"text\":\"same\","
              "\"savedText\":\"same\"}]")).isEmpty(),
          "clean entry in file is dropped on decode");

    QList<Entry> many;
    for (int i = 0; i < kMaxEntries + 5; ++i)
        many.append({QStringLiteral("/f%1.txt").arg(i),
                     QStringLiteral("new"), QStringLiteral("old"),
                     QString()});
    check(decode(encode(many)).size() == kMaxEntries,
          "entry cap honoured");

    const QVariantList vl = toVariantList(out);
    check(fromVariantList(vl).size() == 2
              && vl.at(0).toMap().value(QStringLiteral("path"))
                     .toString() == in.at(0).path,
          "variant list conversion");

    // Format-only conversion: text untouched, format differs
    // from disk — must survive encode/decode (the old gap).
    const QList<Entry> fmtOnly = {
        {QStringLiteral("/home/u/a.txt"), QStringLiteral("same"),
         QStringLiteral("same"), QStringLiteral("UTF-16LE · CRLF"),
         QStringLiteral("UTF-8 · LF")},
        {QStringLiteral("/home/u/b.txt"), QStringLiteral("same"),
         QStringLiteral("same"), QStringLiteral("UTF-8 · LF"),
         QStringLiteral("UTF-8 · LF")}, // truly clean: dropped
    };
    const QList<Entry> fmtOut = decode(encode(fmtOnly));
    check(fmtOut.size() == 1
              && fmtOut.at(0).format == QStringLiteral("UTF-16LE · CRLF")
              && fmtOut.at(0).savedFormat == QStringLiteral("UTF-8 · LF"),
          "format-only conversion is recovered");
    check(decode(QByteArray(
              "[{\"path\":\"/a\",\"text\":\"same\","
              "\"savedText\":\"same\",\"format\":\"UTF-8 · CRLF\","
              "\"savedFormat\":\"UTF-8 · LF\"}]")).size() == 1,
          "format-only entry in file survives decode");

    std::printf("recovery-test: %d/%d PASS\n",
                checks - failures, checks);
    return failures ? 1 : 0;
}
