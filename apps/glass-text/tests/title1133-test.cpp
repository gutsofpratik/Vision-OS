// Backend batch1133 title1133 harness: both title-case paths
// (transform.h titleCase, depth3.h smartTitle) treated only the
// ASCII apostrophe as word-internal and judged letters per QChar,
// so the curly apostrophe every word processor writes split the
// word ("don’t" -> "Don’T", "l’amour" -> "L’Amour") and a
// combining mark restarted it ("cafe\u0301x" -> "Cafe\u0301X",
// Devanagari vowel signs likewise). A mark or an apostrophe
// between letters is part of the word, never a new word start.
#include "depth3.h"
#include "transform.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void checkEq(const QString& got, const QString& want,
                    const char* what) {
    checks++;
    const bool ok = got == want;
    std::printf("%s %s (got %s want %s)\n", ok ? "PASS" : "FAIL",
                what, qPrintable(got), qPrintable(want));
    if (!ok) failures++;
}
static QString title(const QString& s) {
    auto r = textxform::transform(s, 0, int(s.size()),
                                  textxform::Op::Title);
    return s.left(r.rangeStart) + r.replacement + s.mid(r.rangeEnd);
}
static QString smart(const QString& s) {
    return textdepth3::smartTitle(s);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString rsquo = QString(QChar(0x2019)); // ’
    const QString acute = QString(QChar(0x0301)); // combining ´

    // The defect: curly apostrophe split the word.
    checkEq(title(QStringLiteral("don") + rsquo
                  + QStringLiteral("t stop")),
            QStringLiteral("Don") + rsquo + QStringLiteral("t Stop"),
            "title curly apostrophe");
    checkEq(title(QStringLiteral("l") + rsquo
                  + QStringLiteral("amour fou")),
            QStringLiteral("L") + rsquo + QStringLiteral("amour Fou"),
            "title elision");
    checkEq(smart(QStringLiteral("don") + rsquo
                  + QStringLiteral("t stop believing")),
            QStringLiteral("Don") + rsquo
                + QStringLiteral("t Stop Believing"),
            "smart curly apostrophe");
    // The defect: combining mark restarted the word.
    checkEq(title(QStringLiteral("cafe") + acute
                  + QStringLiteral("x noir")),
            QStringLiteral("Cafe") + acute + QStringLiteral("x Noir"),
            "title combining mark");
    checkEq(smart(QStringLiteral("cafe") + acute
                  + QStringLiteral("x noir")),
            QStringLiteral("Cafe") + acute + QStringLiteral("x Noir"),
            "smart combining mark");
    // Devanagari: vowel sign is a spacing mark, word continues.
    const QString hindi = QString::fromUtf8("हिंदी भाषा");
    checkEq(title(hindi), hindi, "title devanagari unchanged");

    // Existing grammar unchanged.
    checkEq(title(QStringLiteral("hello WORLD. don't STOP")),
            QStringLiteral("Hello World. Don't Stop"),
            "title ascii apostrophe");
    checkEq(title(QStringLiteral("mother-in-law")),
            QStringLiteral("Mother-In-Law"), "title hyphen");
    checkEq(title(QStringLiteral("abc123def ghi")),
            QStringLiteral("Abc123def Ghi"), "title digits");
    checkEq(smart(QStringLiteral("the lord of the rings")),
            QStringLiteral("The Lord of the Rings"),
            "smart minor words");
    checkEq(smart(QStringLiteral("NASA and the iPhone")),
            QStringLiteral("NASA and the iPhone"),
            "smart acronym mixed");
    // A trailing/leading apostrophe is not word-internal.
    checkEq(title(QStringLiteral("'tis the season")),
            QStringLiteral("'Tis The Season"), "title leading quote");
    checkEq(smart(QStringLiteral("the dogs' bones")),
            QStringLiteral("The Dogs' Bones"), "smart trailing quote");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
