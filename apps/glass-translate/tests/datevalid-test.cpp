// Backend batch728: Translate dateWord must refuse dates that
// do not exist (31 Feb, 29 Feb in a non-leap year, 31 Apr,
// year 0000, mixed separators) instead of speaking them as
// real dates. Real dates, incl. leap-day, keep working.
#include "backend.h"
#include <QGuiApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
    else std::printf("ok: %s\n", what);
}
static bool known(TranslateBackend& b, const char* s) {
    return b.dateWord(QString::fromLatin1(s), QStringLiteral("en"))
        .toMap().value(QStringLiteral("known")).toBool();
}
static QString word(TranslateBackend& b, const char* s) {
    return b.dateWord(QString::fromLatin1(s), QStringLiteral("en"))
        .toMap().value(QStringLiteral("word")).toString();
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS-test"));
    app.setApplicationName(QStringLiteral("glass-translate-date-test"));
    TranslateBackend b;

    check(word(b, "19/12/2026") == QStringLiteral("19 December 2026"),
          "real DMY date spoken");
    check(word(b, "2026-12-19") == QStringLiteral("19 December 2026"),
          "real ISO date spoken");
    check(known(b, "29/02/2024"), "leap day 2024 accepted");
    check(known(b, "29/02/2000"), "leap day 2000 (divisible by 400) accepted");
    check(known(b, "31/01/2026") && known(b, "30/04/2026"),
          "month-end real dates accepted");
    check(!known(b, "31/02/2026"), "31 Feb refused");
    check(!known(b, "29/02/2025"), "29 Feb non-leap refused");
    check(!known(b, "29/02/1900"), "29 Feb 1900 (century non-leap) refused");
    check(!known(b, "31/04/2026"), "31 Apr refused");
    check(!known(b, "2026-02-31"), "ISO 31 Feb refused");
    check(!known(b, "19/12/0000"), "year 0000 refused");
    check(!known(b, "19/12-2026"), "mixed separators refused");
    check(!known(b, "19-12/2026"), "mixed separators (dash first) refused");
    check(known(b, "19-12-2026"), "dash DMY accepted");

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
