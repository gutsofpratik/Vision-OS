// Backend batch678 deckentries harness: loadDeck coerced every
// slides[] entry with toObject()/toString(), so a shared deck
// with non-object entries or numeric title/body loaded as blank
// slides with ok=true -- and the next Save overwrote the file
// with those blanks, destroying the real content. A 2 MB deck
// of ~100k empty objects also loaded whole into the slide list.
// Malformed entries and over-cap decks are refused honestly;
// saveDeck refuses the same shapes so it never writes a deck
// loadDeck would refuse.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    std::fflush(stdout);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    PresentationBackend b;
    QTemporaryDir dir;
    if (!dir.isValid()) { std::printf("FAIL tempdir\n"); return 1; }
    auto writeDeck = [&](const QString& name, const QByteArray& data) {
        const QString path = dir.filePath(name);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size())
            return QString();
        return path;
    };
    auto loadOk = [&](const QString& name, const QByteArray& data) {
        return b.loadDeck(writeDeck(name, data)).toMap()
            .value(QStringLiteral("ok")).toBool();
    };

    // Legit decks still load, incl. missing keys and extra fields.
    const QVariantMap good = b.loadDeck(writeDeck(
        QStringLiteral("good.json"),
        R"({"slides":[{"title":"T","body":"B","extra":1},{"title":"Only"}]})"))
        .toMap();
    check("valid deck loads", good.value(QStringLiteral("ok")).toBool());
    const QVariantList goodSlides =
        good.value(QStringLiteral("slides")).toList();
    check("valid deck content intact",
          goodSlides.size() == 2
          && goodSlides[0].toMap().value(QStringLiteral("body")).toString()
                 == QStringLiteral("B")
          && goodSlides[1].toMap().value(QStringLiteral("title")).toString()
                 == QStringLiteral("Only"));
    check("empty slides still one blank slide",
          loadOk(QStringLiteral("empty.json"), R"({"slides":[]})"));

    // Malformed entries are refused, never blanked.
    check("non-object slide refused",
          !loadOk(QStringLiteral("str.json"),
                  R"({"slides":[{"title":"T","body":"B"},"orphan"]})"));
    check("numeric title refused",
          !loadOk(QStringLiteral("numtitle.json"),
                  R"({"slides":[{"title":123,"body":"real"}]})"));
    check("numeric body refused",
          !loadOk(QStringLiteral("numbody.json"),
                  R"({"slides":[{"title":"T","body":456}]})"));
    check("null body refused",
          !loadOk(QStringLiteral("nullbody.json"),
                  R"({"slides":[{"title":"T","body":null}]})"));
    check("array title refused",
          !loadOk(QStringLiteral("arrtitle.json"),
                  R"({"slides":[{"title":["T"],"body":"B"}]})"));

    // Slide-count cap: at cap loads, over cap refused.
    QByteArray many = R"({"slides":[)";
    for (int i = 0; i < 2000; ++i) {
        if (i) many += ',';
        many += R"({"title":"t","body":"b"})";
    }
    many += "]}";
    check("2000 slides load", loadOk(QStringLiteral("cap.json"), many));
    QByteArray over = R"({"slides":[)";
    for (int i = 0; i < 2001; ++i) {
        if (i) over += ',';
        over += "{}";
    }
    over += "]}";
    check("2001 slides refused", !loadOk(QStringLiteral("over.json"), over));

    // saveDeck never writes a deck loadDeck would refuse, and a
    // refused save leaves the previous deck byte-exact.
    const QString target = dir.filePath(QStringLiteral("target.json"));
    QVariantList oneSlide{QVariantMap{{QStringLiteral("title"), QStringLiteral("Keep")},
                                      {QStringLiteral("body"), QStringLiteral("Me")}}};
    check("normal save ok",
          b.saveDeck(target, oneSlide).toMap()
              .value(QStringLiteral("ok")).toBool());
    QFile before(target);
    before.open(QIODevice::ReadOnly);
    const QByteArray beforeBytes = before.readAll();
    QVariantList tooMany(2001, QVariantMap{{QStringLiteral("title"), QString()},
                                           {QStringLiteral("body"), QString()}});
    check("over-cap save refused",
          !b.saveDeck(target, tooMany).toMap()
               .value(QStringLiteral("ok")).toBool());
    QVariantList badEntry{QVariantMap{{QStringLiteral("title"), 123},
                                      {QStringLiteral("body"), QStringLiteral("B")}}};
    check("non-string save refused",
          !b.saveDeck(target, badEntry).toMap()
               .value(QStringLiteral("ok")).toBool());
    QFile after(target);
    after.open(QIODevice::ReadOnly);
    check("refused saves preserve previous deck",
          after.readAll() == beforeBytes);
    check("saved deck round-trips",
          b.loadDeck(target).toMap().value(QStringLiteral("ok")).toBool());

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
