// Backend batch959: language-picker search was diacritic-blind
// and whole-query-only (testing339 P2, never taken): "espanol"
// found nothing though the native name is Español, and
// "simplified chinese" missed "Chinese (Simplified)".
#include "languages.h"
#include <QCoreApplication>
#include <cstdio>
static int fails = 0, total = 0;
static bool has(const QString& q, const QString& code) {
    for (const QVariant& v : GlassLanguages::search(q))
        if (v.toMap().value(QStringLiteral("code")).toString() == code)
            return true;
    return false;
}
static QString first(const QString& q) {
    const QVariantList r = GlassLanguages::search(q);
    return r.isEmpty() ? QString()
        : r.first().toMap().value(QStringLiteral("code")).toString();
}
static void check(const char* name, bool ok) {
    ++total;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++fails;
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // Diacritic-free native names (English name does not contain them).
    check("espanol -> es", has(QStringLiteral("espanol"), QStringLiteral("es")));
    check("francais -> fr", has(QStringLiteral("francais"), QStringLiteral("fr")));
    check("slovencina -> sk", has(QStringLiteral("slovencina"), QStringLiteral("sk")));
    check("romana -> ro", has(QStringLiteral("romana"), QStringLiteral("ro")));
    check("cestina -> cs", has(QStringLiteral("cestina"), QStringLiteral("cs")));
    check("turkce -> tr", has(QStringLiteral("turkce"), QStringLiteral("tr")));
    check("tieng viet -> vi", has(QStringLiteral("tieng viet"), QStringLiteral("vi")));
    check("olelo -> haw", has(QStringLiteral("olelo"), QStringLiteral("haw")));
    // Accented query still works, composed and decomposed.
    check("español -> es", has(QString::fromUtf8("espa\xc3\xb1ol"), QStringLiteral("es")));
    check("espan+combining tilde -> es",
          has(QString::fromUtf8("espan\xcc\x83ol"), QStringLiteral("es")));
    // Token order / cross-field tokens.
    check("simplified chinese -> zh-CN",
          has(QStringLiteral("simplified chinese"), QStringLiteral("zh-CN")));
    check("kurmanji kurdish -> ku",
          has(QStringLiteral("kurmanji kurdish"), QStringLiteral("ku")));
    check("creole haitian -> ht",
          has(QStringLiteral("creole haitian"), QStringLiteral("ht")));
    check("zh cn -> zh-CN", has(QStringLiteral("zh cn"), QStringLiteral("zh-CN")));
    // Code containment (testing339: cn/tw found nothing).
    check("cn -> zh-CN", has(QStringLiteral("cn"), QStringLiteral("zh-CN")));
    check("tw -> zh-TW", has(QStringLiteral("tw"), QStringLiteral("zh-TW")));
    // Ranking / regressions.
    check("fr first is fr", first(QStringLiteral("fr")) == QStringLiteral("fr"));
    check("french first is fr", first(QStringLiteral("french")) == QStringLiteral("fr"));
    check("fran first is fr", first(QStringLiteral("fran")) == QStringLiteral("fr"));
    check("empty returns catalog", GlassLanguages::search(QString()).size() > 100);
    check("nonsense empty", GlassLanguages::search(QStringLiteral("zzzzqq")).isEmpty());
    check("marks-only empty",
          GlassLanguages::search(QString::fromUtf8("\xcc\x83")).isEmpty());
    std::printf("%d/%d %s\n", total - fails, total,
                fails ? "FAILURES" : "ALL PASS");
    return fails ? 1 : 0;
}
