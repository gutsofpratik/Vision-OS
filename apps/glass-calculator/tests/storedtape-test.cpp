// Stored-state load harness (backend batch343): drifted/hostile
// QSettings tape/memory/ans must not invent blank tape rows, exceed
// the 60-entry tape cap pushTape enforces, or poison memory/ans
// with non-finite values; valid state round-trips byte-exact.
// Run via tests/run-storedtape-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <cmath>
#include <cstdio>
#include <limits>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static void seed(const QString& tape, const QVariant& memory,
                 const QVariant& ans, bool hasAns) {
    QSettings st;
    st.clear();
    st.setValue(QStringLiteral("tape"), tape);
    st.setValue(QStringLiteral("memory"), memory);
    if (hasAns) st.setValue(QStringLiteral("ans"), ans);
    st.sync();
}
static QString tapeJson(const QJsonArray& a) {
    return QString::fromUtf8(
        QJsonDocument(a).toJson(QJsonDocument::Compact));
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-calculator-storedtape-test");

    // Mixed drift: only the two real rows may survive, in order.
    QJsonArray mixed;
    mixed << QJsonObject{{"expr", "2+3"}, {"result", "5"}, {"kind", "calc"}}
          << QStringLiteral("junk") << 42 << QJsonValue()
          << QJsonArray{1, 2} << QJsonObject{}
          << QJsonObject{{"expr", ""}, {"result", "5"}, {"kind", "calc"}}
          << QJsonObject{{"expr", "   "}, {"result", "5"}, {"kind", "calc"}}
          << QJsonObject{{"expr", "2+3"}, {"result", ""}, {"kind", "calc"}}
          << QJsonObject{{"expr", 7}, {"result", "7"}, {"kind", "calc"}}
          << QJsonObject{{"expr", "7"}, {"result", 7}, {"kind", "calc"}}
          << QJsonObject{{"expr", QString(5000, QLatin1Char('1'))},
                         {"result", "1"}, {"kind", "calc"}}
          << QJsonObject{{"expr", " 1 km -> mi "}, {"result", "0.621 mi"},
                         {"kind", "bogus-kind"}}
          << QJsonObject{{"expr", "5 km -> mi"}, {"result", "3.107 mi"},
                         {"kind", "convert"}};
    seed(tapeJson(mixed), QStringLiteral("inf"),
         QStringLiteral("nan"), true);
    {
        CalcBackend c;
        const QVariantList e = c.tapeEntries();
        check(e.size() == 3,
              QStringLiteral("mixed tape loads 3 real rows (got %1)")
                  .arg(e.size()));
        check(e.size() == 3
                  && e.at(0).toMap().value("expr") == "2+3"
                  && e.at(1).toMap().value("expr") == "1 km -> mi"
                  && e.at(1).toMap().value("kind") == "calc"
                  && e.at(2).toMap().value("kind") == "convert",
              QStringLiteral("rows trimmed, unknown kind normalized, "
                             "convert kept"));
        check(c.tape().size() == 3
                  && !c.tape().contains(QStringLiteral(" = ")),
              QStringLiteral("no blank ' = ' tape rows"));
        check(c.memory() == 0.0 && !c.hasMemory(),
              QStringLiteral("stored inf memory loads as no memory"));
        const QVariantMap r =
            c.evaluateEx(QStringLiteral("ans+1"), false, false).toMap();
        check(!r.value("ok").toBool(),
              QStringLiteral("stored nan ans is not a usable ans"));
        // Next save must not write the invented rows back canonically.
        c.memoryClear();
        QSettings st;
        const QJsonArray saved = QJsonDocument::fromJson(
            st.value(QStringLiteral("tape")).toString().toUtf8()).array();
        check(saved.size() == 3,
              QStringLiteral("persisted tape has only real rows (got %1)")
                  .arg(saved.size()));
    }

    // Load cap matches pushTape's 60, newest (first) kept.
    QJsonArray many;
    for (int i = 0; i < 10001; ++i)
        many << QJsonObject{{"expr", QStringLiteral("%1+0").arg(i)},
                            {"result", QString::number(i)},
                            {"kind", "calc"}};
    seed(tapeJson(many), 0.0, QVariant(), false);
    {
        CalcBackend c;
        check(c.tapeEntries().size() == 60,
              QStringLiteral("10001 stored rows load capped at 60 (got %1)")
                  .arg(c.tapeEntries().size()));
        check(c.tapeEntries().size() == 60
                  && c.tapeEntries().first().toMap().value("expr") == "0+0"
                  && c.tapeEntries().last().toMap().value("expr") == "59+0",
              QStringLiteral("newest 60 kept in order"));
    }

    // Junk-typed memory/ans must not invent values.
    seed(QStringLiteral("[]"), QStringLiteral("junk"),
         QStringLiteral("junk"), true);
    {
        CalcBackend c;
        check(c.memory() == 0.0 && !c.hasMemory(),
              QStringLiteral("junk memory loads as no memory"));
        const QVariantMap r =
            c.evaluateEx(QStringLiteral("ans+1"), false, false).toMap();
        check(!r.value("ok").toBool(),
              QStringLiteral("junk ans does not invent ans=0"));
    }

    // Valid state round-trips; non-finite memory intake is refused.
    QJsonArray valid;
    valid << QJsonObject{{"expr", "6*7"}, {"result", "42"},
                         {"kind", "calc"}};
    seed(tapeJson(valid), -2.5, 42.0, true);
    {
        CalcBackend c;
        check(c.memory() == -2.5 && c.hasMemory(),
              QStringLiteral("valid memory preserved"));
        const QVariantMap r =
            c.evaluateEx(QStringLiteral("ans+1"), false, false).toMap();
        check(r.value("ok").toBool() && r.value("value").toDouble() == 43.0,
              QStringLiteral("valid ans preserved (ans+1=43)"));
        check(c.tapeEntries().size() == 1
                  && c.tapeEntries().first().toMap().value("result") == "42",
              QStringLiteral("valid tape row preserved"));
        c.memoryStore(std::numeric_limits<double>::infinity());
        check(c.memory() == -2.5,
              QStringLiteral("memoryStore(inf) refused, memory kept"));
        c.memoryAdd(std::numeric_limits<double>::quiet_NaN());
        check(c.memory() == -2.5 && std::isfinite(c.memory()),
              QStringLiteral("memoryAdd(nan) refused, memory kept"));
    }
    {
        CalcBackend c; // reload what the block above saved
        check(c.memory() == -2.5,
              QStringLiteral("saved memory reloads finite and exact"));
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
