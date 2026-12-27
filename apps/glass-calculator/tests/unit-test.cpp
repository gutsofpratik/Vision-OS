// Backend harness: unit conversion in Math Notes + the expression
// evaluator, against the real parser and factor table. No QML, no
// fakes: asserts converted values with canonical unit labels,
// temperature affine behaviour, SI vs binary data, quantity
// variables, honest errors (unknown / incompatible / currency),
// prose lines staying notes, and plain-arithmetic regressions.
// Run via tests/run-unit-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDate>
#include <QVariantList>
#include <QVariantMap>
#include <cmath>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QStringList notes(CalcBackend& c, const QString& text,
                         bool deg = false) {
    return c.evaluateNotes(text, deg);
}
static QString ans1(CalcBackend& c, const QString& line, bool deg = false) {
    const QStringList a = notes(c, line, deg);
    return a.isEmpty() ? QString() : a.first();
}
// Answer shape "= <number> <unit>": value within relTol, exact label.
static bool valueIs(const QString& answer, double expected,
                    const QString& unit, double relTol = 1e-9) {
    if (!answer.startsWith(QStringLiteral("= "))) return false;
    const QString rest = answer.mid(2);
    const int sp = rest.indexOf(' ');
    // Backend batch633: an integer answer has no space, and the
    // old early return accepted ANY integer (200 + 2^50% = 300
    // passed a check expecting 201.414...). Compare the value.
    if (sp < 0) {
        if (!unit.isEmpty()) return false;
        bool okInt = false;
        const double vInt = QString(rest).remove(',').toDouble(&okInt);
        return okInt && std::fabs(vInt - expected)
            <= relTol * qMax(1.0, std::fabs(expected));
    }
    bool ok = false;
    const double v = QString(rest.left(sp)).remove(',').toDouble(&ok);
    if (!ok || rest.mid(sp + 1) != unit) return false;
    return std::fabs(v - expected)
        <= relTol * qMax(1.0, std::fabs(expected));
}
static void expectConv(CalcBackend& c, const QString& line, double expected,
                       const QString& unit) {
    const QString a = ans1(c, line);
    check(valueIs(a, expected, unit),
          QStringLiteral("%1  ->  %2 (want %3 %4)")
              .arg(line, a).arg(expected).arg(unit));
}
static void expectError(CalcBackend& c, const QString& text, int index,
                        const QString& needle) {
    const QStringList a = notes(c, text);
    const QString got = index < a.size() ? a.at(index) : QStringLiteral("<none>");
    check(got.startsWith(QStringLiteral("⚠ ")) && got.contains(needle),
          QStringLiteral("error for line %1 of [%2] -> %3 (want ⚠ …%4…)")
              .arg(index).arg(text, got, needle));
}
static void expectBlank(CalcBackend& c, const QString& line) {
    check(ans1(c, line).isEmpty(),
          QStringLiteral("note stays blank: %1 -> [%2]")
              .arg(line, ans1(c, line)));
}
// Date answer "= yyyy-MM-dd" for a shift of today. The expected
// date is computed both before and after the call so a midnight
// crossing mid-check cannot flake the test.
static void expectDateShift(CalcBackend& c, const QString& line,
                            int days, int months = 0, int years = 0) {
    auto shifted = [&](const QDate& d) {
        return QStringLiteral("= ")
            + d.addDays(days).addMonths(months).addYears(years)
                  .toString(Qt::ISODate);
    };
    const QString before = shifted(QDate::currentDate());
    const QString got = ans1(c, line);
    const QString after = shifted(QDate::currentDate());
    check(got == before || got == after,
          QStringLiteral("%1  ->  %2 (want %3)")
              .arg(line, got, before));
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-calculator-unit-test");
    CalcBackend calc;

    // The task's examples, verbatim.
    expectConv(calc, "5 km in miles", 3.1068559611866697, "mi");
    expectConv(calc, "100 cm to m", 1, "m");
    expectConv(calc, "72 F in C", 22.22222222222222, "°C");
    expectConv(calc, "2 kg in lb", 4.409245243697551, "lb");
    expectConv(calc, "1 GiB in MiB", 1024, "MiB");
    // Lowercase temperature letters, exactly as typed in the task.
    expectConv(calc, "72 f in c", 22.22222222222222, "°C");
    expectConv(calc, "0 c to f", 32, "°F");
    // Volume / time / SI data rungs not covered above.
    expectConv(calc, "2.5 l in ml", 2500, "mL");
    expectConv(calc, "500 ml to l", 0.5, "L");
    expectConv(calc, "1 day in h", 24, "h");
    expectConv(calc, "45 s in min", 0.75, "min");
    expectConv(calc, "2 GB in KB", 2000000, "KB");
    expectConv(calc, "1 MB in KB", 1000, "KB");
    expectConv(calc, "1500 g in kg", 1.5, "kg");

    // Temperature is affine, not a ratio.
    expectConv(calc, "100 °C in °F", 212, "°F");
    expectConv(calc, "32°F in °C", 0, "°C");
    expectConv(calc, "-40 C in F", -40, "°F");
    expectConv(calc, "0 K in C", -273.15, "°C");
    expectConv(calc, "273.15 K in F", 32, "°F");
    expectConv(calc, "98.6 fahrenheit in celsius", 37, "°C");
    expectConv(calc, "100 degrees celsius in degrees fahrenheit", 212, "°F");
    expectError(calc, "-300 C in K", 0, "below absolute zero");
    expectError(calc, "-1 K in C", 0, "below absolute zero");
    expectError(calc, "20 C + 5 C in F", 0, "temperatures don't add");

    // SI data vs binary data, labelled distinctly, never conflated.
    expectConv(calc, "1 GB in MB", 1000, "MB");
    expectConv(calc, "1 GiB in GB", 1.073741824, "GB");
    expectConv(calc, "1 KB in KiB", 0.9765625, "KiB");
    expectConv(calc, "1 MiB in KiB", 1024, "KiB");
    expectConv(calc, "8 bit in B", 1, "B");
    expectConv(calc, "1 byte in bits", 8, "bit");
    expectConv(calc, "1 PiB in TiB", 1024, "TiB");
    expectConv(calc, "1 PB in TB", 1000, "TB");
    expectConv(calc, "500 mb in gb", 0.5, "GB"); // label shows MB reading

    // Length / mass / volume / time / speed / the rest of the table.
    expectConv(calc, "1 mi in km", 1.609344, "km");
    expectConv(calc, "3 feet in inches", 36, "in");
    expectConv(calc, "5 kilometers in miles", 3.1068559611866697, "mi");
    expectConv(calc, "5 in in cm", 12.7, "cm"); // inches, then connector
    expectConv(calc, "1 lb in oz", 16, "oz");
    expectConv(calc, "2 pounds in ounces", 32, "oz");
    expectConv(calc, "1 L in mL", 1000, "mL");
    expectConv(calc, "1 US gal in L", 3.785411784, "L");
    expectConv(calc, "2 h in min", 120, "min");
    expectConv(calc, "90 minutes in hours", 1.5, "h");
    expectConv(calc, "36 km/h in m/s", 10, "m/s");
    expectConv(calc, "60 mph in km/h", 96.56064, "km/h");
    expectConv(calc, "10 meters per second in km/h", 36, "km/h");
    expectConv(calc, "1 ft/s in mph", 0.3048 / 0.44704, "mph");
    expectConv(calc, "1 acre in m2", 4046.8564224, "m2");
    expectConv(calc, "5 square meters in ft2", 5 / 0.09290304, "ft2");
    expectConv(calc, "1 atm in kPa", 101.325, "kPa");
    expectConv(calc, "1 kWh in J", 3600000, "J");
    expectConv(calc, "1 hp in W", 745.6998715822702, "W");
    expectConv(calc, "180 deg in rad", M_PI, "rad");
    expectConv(calc, "1 turn in deg", 360, "deg");

    // Attached units, expression left sides, chains, other spellings.
    expectConv(calc, "5km in mi", 3.1068559611866697, "mi");
    expectConv(calc, "100cm to m", 1, "m");
    expectConv(calc, "(2+3) km in m", 5000, "m");
    expectConv(calc, "2 + 3 km in m", 5000, "m"); // (2+3) km, as before
    expectConv(calc, "2*5 km in m", 10000, "m");
    expectConv(calc, "sqrt(16) km in m", 4000, "m");
    expectConv(calc, "50% km in m", 500, "m");
    expectConv(calc, "5 km in mi in ft", 5000 / 0.3048, "ft");
    expectConv(calc, "convert 5 km to mi", 3.1068559611866697, "mi");
    expectConv(calc, "5 km -> mi", 3.1068559611866697, "mi");
    expectConv(calc, "5 km → mi", 3.1068559611866697, "mi");
    expectConv(calc, "5 km into mi", 3.1068559611866697, "mi");
    expectConv(calc, "5 km in mi.", 3.1068559611866697, "mi");
    expectConv(calc, "1e3 km in m", 1000000, "m");
    expectConv(calc, "1e-3 km in m", 1, "m");
    expectConv(calc, "90° in rad", M_PI / 2, "rad");

    // Sums and scaling of quantities.
    expectConv(calc, "5 km + 500 m in m", 5500, "m");
    expectConv(calc, "5 km + 500 m", 5.5, "km");
    expectConv(calc, "1 h + 30 min in min", 90, "min");
    expectConv(calc, "2 kg - 500 g in g", 1500, "g");
    expectConv(calc, "5 km * 3 in m", 15000, "m");
    expectConv(calc, "10 km / 2 in m", 5000, "m");
    expectConv(calc, "36 km/h * 2 in mph", 72 / 1.609344, "mph");
    expectError(calc, "5 km + 500 g in kg", 0, "incompatible");
    expectError(calc, "5 km + 500 in m", 0, "has no unit");

    // Variables: plain, quantity-tracking, redefinition, reserved.
    QStringList a = notes(calc, "rent = 12400\nrent / 4\nrent + 600");
    check(a.size() == 3 && valueIs(a.at(1), 3100, "")
              && valueIs(a.at(2), 13000, ""),
          "rent = 12400 still works: " + a.join(" | "));
    a = notes(calc, "distance = 5\ndistance km in mi");
    check(a.size() == 2 && valueIs(a.at(1), 3.1068559611866697, "mi"),
          "variable value with explicit unit converts: " + a.join(" | "));
    expectError(calc, "distance = 5\ndistance in mi", 1, "has no unit");
    a = notes(calc,
              "trip = 5 km\ntrip in mi\ntrip\ntrip2 = trip\ntrip2 in m\n"
              "trip + 500 m in m\ntrip * 2");
    check(a.size() == 7 && valueIs(a.at(0), 5, "km")
              && valueIs(a.at(1), 3.1068559611866697, "mi")
              && valueIs(a.at(2), 5, "km")
              && valueIs(a.at(3), 5, "km")
              && valueIs(a.at(4), 5000, "m")
              && valueIs(a.at(5), 5500, "m")
              && valueIs(a.at(6), 10, ""),
          "quantity variable tracks unit: " + a.join(" | "));
    a = notes(calc, "trip = 5 km\ntrip = 10\ntrip in mi");
    check(a.size() == 3 && a.at(2).contains("has no unit"),
          "plain reassignment clears the unit: " + a.join(" | "));
    a = notes(calc, "a = 5 km in mi\na in km\na * 2");
    check(a.size() == 3 && valueIs(a.at(1), 5, "km")
              && valueIs(a.at(2), 2 * 3.1068559611866697, ""),
          "converted assignment remembers target unit: " + a.join(" | "));
    a = notes(calc, "m = 2\n3m\n3 m in ft\ny = m x");
    check(a.size() == 4 && valueIs(a.at(1), 6, "")
              && valueIs(a.at(2), 3 / 0.3048, "ft")
              && a.at(3) == QStringLiteral("Graph"),
          "variable named m: slope arithmetic + metres conversion: "
              + a.join(" | "));
    a = notes(calc, "h = 2\n3h");
    check(a.size() == 2 && valueIs(a.at(1), 6, ""),
          "variable named h keeps implicit multiplication: "
              + a.join(" | "));
    expectBlank(calc, "pi = 3");
    expectBlank(calc, "sin = 3");
    expectBlank(calc, "in = 5");
    expectBlank(calc, "to = 5");
    check(ans1(calc, "pi").startsWith(QStringLiteral("= 3.14159")),
          "pi still pi after reserved assignment attempt");

    // Honest errors, never guessed; failed assignment assigns nothing.
    a = notes(calc, "converted = 72 f in c\nconverted in k\nconverted");
    check(a.size() == 3 && valueIs(a.at(0), 22.22222222222222, "°C")
              && valueIs(a.at(1), 295.3722222222222, "K")
              && valueIs(a.at(2), 22.22222222222222, "°C"),
          "variable holds converted temperature with unit: "
              + a.join(" | "));
    expectError(calc, "1 l in kg", 0, "incompatible: L/kg");
    expectError(calc, "3 h in km", 0, "incompatible: h/km");
    expectError(calc, "5 km in kg", 0, "incompatible: km/kg");
    expectError(calc, "5 furlong in m", 0, "unknown unit: furlong");
    expectError(calc, "5 km in furlongs", 0, "unknown unit: furlongs");
    expectError(calc, "5 Mb in MB", 0, "unknown unit: Mb");
    expectError(calc, "5 mW in W", 0, "unknown unit: mW");
    expectError(calc, "100 usd in eur", 0, "no currency rates");
    expectError(calc, "100 dollars in rupees", 0, "no currency rates");
    expectError(calc, "5 km in dollars", 0, "no currency rates");
    expectError(calc, "1/0 km in m", 0, "division by zero");
    expectError(calc, "5 in km", 0, "missing source unit");
    a = notes(calc, "b = 7\nb = 5 km in kg\nb");
    check(a.size() == 3 && a.at(1).startsWith(QStringLiteral("⚠ "))
              && valueIs(a.at(2), 7, ""),
          "failed conversion assignment keeps previous value: "
              + a.join(" | "));
    a = notes(calc, "c = 5 furlong in m\nc");
    check(a.size() == 2 && a.at(0).startsWith(QStringLiteral("⚠ "))
              && a.at(1).isEmpty(),
          "unknown-unit assignment assigns nothing: " + a.join(" | "));

    // Prose stays notes.
    expectBlank(calc, "Rent share");
    expectBlank(calc, "meeting at 5 in office");
    expectBlank(calc, "5 people");
    expectBlank(calc, "chapter 5 in book");
    expectBlank(calc, "I live in Pune");
    expectBlank(calc, "Groceries");
    expectBlank(calc, "alarm"); // never sheds its trailing "m"
    // Shaped exactly like a conversion, so it errors honestly
    // instead of guessing what "people" means as a unit.
    expectError(calc, "5 people in room", 0, "unknown unit: people");

    // Plain-arithmetic regressions.
    check(valueIs(ans1(calc, "12400 / 4"), 3100, ""), "12400 / 4");
    check(valueIs(ans1(calc, "85000 × 15%"), 12750, ""), "85000 × 15%");
    check(valueIs(ans1(calc, "200 + 10%"), 220, ""), "200 + 10% = 220");
    check(valueIs(ans1(calc, "10 % 3"), 1, ""), "10 % 3 modulo");
    // Backend batch633: a percent consumed inside an exponent /
    // radical / fraction operand is not the trailing percent of
    // the whole additive term, so it must not become a percent
    // of the left operand (200 + 2^50% was 300, not 201.414...).
    check(valueIs(ans1(calc, "200 + 2^50%"), 201.4142135623731, "", 1e-6),
          "200 + 2^50% exponent percent");
    check(valueIs(ans1(calc, "200 - 2^50%"), 198.5857864376269, "", 1e-6),
          "200 - 2^50% exponent percent");
    check(valueIs(ans1(calc, "200 + -2^50%"), 198.5857864376269, "", 1e-6),
          "200 + -2^50% exponent percent");
    check(valueIs(ans1(calc, "200 + 2^50 percent"), 201.4142135623731, "", 1e-6),
          "200 + 2^50 percent word exponent");
    check(valueIs(ans1(calc, QStringLiteral("200 + \u221a50%")),
                  200.70710678118655, "", 1e-6),
          "200 + radical 50% operand percent");
    check(valueIs(ans1(calc, "200 + half of 10%"), 200.05, "", 1e-6),
          "200 + half of 10% operand percent");
    check(valueIs(ans1(calc, "200 + 10%3%"), 200.01, "", 1e-6),
          "200 + 10%3% modulo-rhs percent");
    // The percent-of-base rule itself is preserved when the
    // percent really is the outermost trailing postfix.
    check(valueIs(ans1(calc, "200 + sqrt(2)%"), 202.8284271247462, "", 1e-6),
          "200 + sqrt(2)% percent of base");
    check(valueIs(ans1(calc, "200 + 3!%"), 212, "", 1e-6),
          "200 + 3!% percent of base");
    check(valueIs(ans1(calc, "200 - 10%"), 180, ""), "200 - 10% = 180");
    check(valueIs(ans1(calc, "2^50%"), 1.4142135623730951, "", 1e-6),
          "2^50% standalone");
    // Batch1123: a percent before a named constant is the same
    // percent-times-factor as before the π glyph or the word
    // form ("50%π" / "50 percent pi" = π/2), never modulo by
    // that constant. Exact answer text, not valueIs: a bare
    // number answer has no unit space for valueIs to parse.
    check(ans1(calc, "50%pi") == QStringLiteral("= 1.57079632679"),
          "50%pi percent-times-pi: " + ans1(calc, "50%pi"));
    check(ans1(calc, "50%π") == QStringLiteral("= 1.57079632679"),
          "50%π unchanged: " + ans1(calc, "50%π"));
    check(ans1(calc, "50 percent pi")
              == QStringLiteral("= 1.57079632679"),
          "50 percent pi unchanged: " + ans1(calc, "50 percent pi"));
    check(ans1(calc, "50%tau") == QStringLiteral("= 3.14159265359"),
          "50%tau percent-times-tau: " + ans1(calc, "50%tau"));
    check(ans1(calc, "50%phi") == QStringLiteral("= 0.809016994375"),
          "50%phi percent-times-phi: " + ans1(calc, "50%phi"));
    check(ans1(calc, "50%e") == QStringLiteral("= 1.35914091423"),
          "50%e percent-times-e: " + ans1(calc, "50%e"));
    check(ans1(calc, "200 + 10%pi")
              == QStringLiteral("= 200.314159265"),
          "200 + 10%pi product, not percent-of-base: "
              + ans1(calc, "200 + 10%pi"));
    // Modulo by a number or a variable is untouched.
    check(notes(calc, "x = 3\n10 % x").value(1)
              == QStringLiteral("= 1"),
          "10 % x modulo by variable unchanged");
    calc.evaluateEx("6", false, true); // ans = 6
    check(calc.evaluateEx("50%ans", false, false).toMap()
                  .value("value").toDouble() == 3.0,
          "50%ans percent-times-ans");
    check(valueIs(ans1(calc, "2π"), 2 * M_PI, ""), "2π implicit");
    check(valueIs(ans1(calc, "5!"), 120, ""), "5! factorial");
    check(valueIs(ans1(calc, "sin(90)", true), 1, ""), "sin(90) DEG");
    check(ans1(calc, "tan(90)", true).isEmpty(),
          "tan(90) DEG stays a note, not 1.6e16");

    // Expression evaluator (keypad path) converts too.
    QVariantMap r = calc.evaluateEx("5 km in miles", false, false).toMap();
    check(r.value("ok").toBool()
              && std::fabs(r.value("value").toDouble()
                           - 3.1068559611866697) < 1e-12
              && r.value("unit").toString() == QStringLiteral("mi")
              && r.value("category").toString() == QStringLiteral("Length")
              && r.value("text").toString().endsWith(QStringLiteral(" mi")),
          "evaluateEx 5 km in miles: " + r.value("text").toString());
    r = calc.evaluateEx("72 F in C", false, false).toMap();
    check(r.value("ok").toBool()
              && std::fabs(r.value("value").toDouble()
                           - 22.22222222222222) < 1e-12
              && r.value("text").toString().endsWith(QStringLiteral(" °C")),
          "evaluateEx 72 F in C: " + r.value("text").toString());
    r = calc.evaluateEx("1 GiB in MiB", false, false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 1024
              && r.value("unit").toString() == QStringLiteral("MiB"),
          "evaluateEx 1 GiB in MiB");
    r = calc.evaluateEx("5 km in kg", false, false).toMap();
    check(!r.value("ok").toBool()
              && r.value("error").toString().contains("incompatible"),
          "evaluateEx incompatible is an error");
    r = calc.evaluateEx("100 usd in eur", false, false).toMap();
    check(!r.value("ok").toBool()
              && r.value("error").toString().contains("currency"),
          "evaluateEx currency refused, not faked");
    r = calc.evaluateEx("2 + 3", false, false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 5
              && !r.contains("unit"),
          "evaluateEx plain arithmetic unchanged");
    r = calc.evaluateEx("5 km", false, false).toMap();
    check(r.value("ok").toBool()
              && r.value("text").toString() == QStringLiteral("5 km"),
          "evaluateEx bare quantity carries its unit");
    calc.evaluateEx("5 km in m", false, true); // ans = 5000
    r = calc.evaluateEx("ans m in km", false, false).toMap();
    check(r.value("ok").toBool()
              && std::fabs(r.value("value").toDouble() - 5) < 1e-12,
          "evaluateEx ans converts back: " + r.value("text").toString());

    // Convert mode shares the table and the absolute-zero honesty.
    r = calc.convertEx(1, "Data", "GiB", "MiB", false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 1024,
          "convertEx GiB -> MiB");
    r = calc.convertEx(-300, "Temperature", "°C", "K", false).toMap();
    check(!r.value("ok").toBool()
              && r.value("error").toString().contains("absolute zero"),
          "convertEx below absolute zero refused");
    // batch423: the intermediate v * factor must not overflow or
    // underflow when the converted result itself is representable
    // (identity conversions included), while a result genuinely
    // past DBL_MAX and non-finite inputs stay honest errors.
    r = calc.convertEx(1e308, "Length", "km", "mi", false).toMap();
    check(r.value("ok").toBool()
              && std::fabs(r.value("value").toDouble()
                           / 6.21371192237334e307 - 1) < 1e-12,
          "batch423 convertEx 1e308 km -> mi not false out-of-range: "
              + r.value("text").toString()
              + r.value("error").toString());
    r = calc.convertEx(1e308, "Length", "km", "km", false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 1e308,
          "batch423 convertEx identity 1e308 km -> km");
    r = calc.convertEx(1e-320, "Mass", "mg", "mg", false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 1e-320,
          "batch423 convertEx identity 1e-320 mg -> mg not zero");
    r = calc.convertEx(9.9e307, "Temperature", "°C", "°F", false).toMap();
    check(r.value("ok").toBool()
              && std::fabs(r.value("value").toDouble() / 1.782e308 - 1)
                     < 1e-12,
          "batch423 convertEx 9.9e307 C -> F not false out-of-range: "
              + r.value("text").toString()
              + r.value("error").toString());
    r = calc.convertEx(1e308, "Length", "km", "mm", false).toMap();
    check(!r.value("ok").toBool()
              && r.value("error").toString().contains("out of range"),
          "batch423 convertEx truly out-of-range still refused");
    r = calc.convertEx(INFINITY, "Length", "km", "mi", false).toMap();
    check(!r.value("ok").toBool(),
          "batch423 convertEx infinite input refused");
    r = calc.convertEx(NAN, "Length", "km", "mi", false).toMap();
    check(!r.value("ok").toBool(),
          "batch423 convertEx NaN input refused");
    // A saved manual rate can be any positive finite double; its
    // reciprocal factor must not overflow to inf (or fall back to
    // a placeholder factor) when the result is representable.
    check(calc.setCurrencyRate("EUR", 1e-320),
          "batch423 tiny manual rate saved");
    r = calc.convertEx(1e-320, "Currency", "EUR", "USD", false).toMap();
    check(r.value("ok").toBool()
              && std::fabs(r.value("value").toDouble() - 1) < 1e-12,
          "batch423 convertEx 1e-320 EUR -> USD at tiny rate: "
              + r.value("text").toString()
              + r.value("error").toString());
    check(calc.clearCurrencyRate("EUR"), "batch423 tiny rate cleared");
    check(calc.units("Data").contains("bit")
              && calc.units("Data").contains("PB")
              && calc.units("Data").contains("PiB")
              && calc.units("Speed").contains("ft/s"),
          "Convert lists bit/PB/PiB/ft/s");

    // Spelled-out numbers: same parser, so Math Notes, quantities,
    // conversions and the keypad evaluator all inherit them.
    expectConv(calc, "five km in miles", 3.1068559611866697, "mi");
    expectConv(calc, "twenty five km in m", 25000, "m");
    expectConv(calc, "a hundred km in m", 100000, "m");
    expectConv(calc, "zero point five km in m", 500, "m");
    expectConv(calc, "seventy-two f in c", 22.22222222222222, "°C");
    expectConv(calc, "minus forty c in f", -40, "°F");
    expectConv(calc, "twenty-five km + five km in m", 30000, "m");
    check(ans1(calc, "twenty-five + three") == QStringLiteral("= 28"),
          "twenty-five + three = 28: " + ans1(calc, "twenty-five + three"));
    check(ans1(calc, "twenty - five") == QStringLiteral("= 15"),
          "spaced hyphen stays subtraction: " + ans1(calc, "twenty - five"));
    check(ans1(calc, "one hundred and five") == QStringLiteral("= 105"),
          "one hundred and five: " + ans1(calc, "one hundred and five"));
    check(ans1(calc, "two thousand twenty-four")
              == QStringLiteral("= 2,024"),
          "two thousand twenty-four: "
              + ans1(calc, "two thousand twenty-four"));
    check(ans1(calc, "one million two hundred thousand")
              == QStringLiteral("= 1,200,000"),
          "scales descend: "
              + ans1(calc, "one million two hundred thousand"));
    check(ans1(calc, "three point one four") == QStringLiteral("= 3.14"),
          "three point one four: " + ans1(calc, "three point one four"));
    check(ans1(calc, "five + three * two") == QStringLiteral("= 11"),
          "spelled precedence: " + ans1(calc, "five + three * two"));
    check(ans1(calc, "five minus three") == QStringLiteral("= 2"),
          "five minus three is subtraction, not 5 x -3: "
              + ans1(calc, "five minus three"));
    check(ans1(calc, "five plus three") == QStringLiteral("= 8"),
          "five plus three: " + ans1(calc, "five plus three"));
    check(ans1(calc, "two hundred plus ten percent")
              == QStringLiteral("= 220"),
          "word operator keeps percent context: "
              + ans1(calc, "two hundred plus ten percent"));
    check(ans1(calc, "fifty percent") == QStringLiteral("= 0.5"),
          "fifty percent: " + ans1(calc, "fifty percent"));
    check(ans1(calc, "two hundred + ten percent")
              == QStringLiteral("= 220"),
          "macOS percent context, spelled: "
              + ans1(calc, "two hundred + ten percent"));
    a = notes(calc, "trip = five km\ntrip in mi");
    check(a.size() == 2 && valueIs(a.at(0), 5, "km")
              && valueIs(a.at(1), 3.1068559611866697, "mi"),
          "spelled quantity variable: " + a.join(" | "));
    a = notes(calc, "five = 3\nfive\nfive + one");
    check(a.size() == 3 && a.at(1) == QStringLiteral("= 3")
              && a.at(2) == QStringLiteral("= 4"),
          "variable named five wins over the number word: "
              + a.join(" | "));
    expectError(calc, "five dollars in rupees", 0, "no currency rates");
    expectError(calc, "five furlong in m", 0, "unknown unit: furlong");
    expectBlank(calc, "I have five apples");
    expectBlank(calc, "one day at a time");
    expectBlank(calc, "chapter five in book");
    expectBlank(calc, "five in the morning");
    expectBlank(calc, "hundred");
    expectBlank(calc, "a meeting");
    r = calc.evaluateEx("five km in miles", false, false).toMap();
    check(r.value("ok").toBool()
              && std::fabs(r.value("value").toDouble()
                           - 3.1068559611866697) < 1e-12
              && r.value("unit").toString() == QStringLiteral("mi"),
          "evaluateEx five km in miles: " + r.value("text").toString());
    r = calc.evaluateEx("twenty-five + three", false, false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 28,
          "evaluateEx twenty-five + three");
    check(ans1(calc, "y = x + five") == QStringLiteral("Graph"),
          "y = x + five answers Graph");

    // Word operators + fraction words (same parser, same gates).
    check(ans1(calc, "five times three") == QStringLiteral("= 15"),
          "five times three: " + ans1(calc, "five times three"));
    check(ans1(calc, "ten divided by four") == QStringLiteral("= 2.5"),
          "ten divided by four: " + ans1(calc, "ten divided by four"));
    check(ans1(calc, "six multiplied by seven") == QStringLiteral("= 42"),
          "six multiplied by seven: "
              + ans1(calc, "six multiplied by seven"));
    check(ans1(calc, "six over three") == QStringLiteral("= 2"),
          "six over three: " + ans1(calc, "six over three"));
    check(ans1(calc, "two plus three times four") == QStringLiteral("= 14"),
          "word precedence: " + ans1(calc, "two plus three times four"));
    r = calc.evaluateEx("10 divided by zero", false, false).toMap();
    check(!r.value("ok").toBool()
              && r.value("error").toString().contains("division by zero"),
          "word division by zero is named: "
              + r.value("error").toString());
    check(ans1(calc, "half of twenty") == QStringLiteral("= 10"),
          "half of twenty: " + ans1(calc, "half of twenty"));
    check(ans1(calc, "three quarters of 100") == QStringLiteral("= 75"),
          "three quarters of 100: "
              + ans1(calc, "three quarters of 100"));
    check(ans1(calc, "one third of nine") == QStringLiteral("= 3"),
          "one third of nine: " + ans1(calc, "one third of nine"));
    check(ans1(calc, "a quarter of 80") == QStringLiteral("= 20"),
          "a quarter of 80: " + ans1(calc, "a quarter of 80"));
    check(ans1(calc, "half") == QStringLiteral("= 0.5"),
          "half alone: " + ans1(calc, "half"));
    check(ans1(calc, "two fifths + one fifth") == QStringLiteral("= 0.6"),
          "fraction sum: " + ans1(calc, "two fifths + one fifth"));
    expectConv(calc, "half km in m", 500, "m");
    expectConv(calc, "three quarters km in m", 750, "m");
    a = notes(calc, "half = 3\nhalf\nhalf of ten");
    check(a.size() == 3 && a.at(1) == QStringLiteral("= 3")
              && a.at(2).isEmpty(),
          "variable named half wins, no fraction-of hijack: "
              + a.join(" | "));
    expectBlank(calc, "five times a day");
    expectBlank(calc, "half day trip");
    expectBlank(calc, "quarter past five");

    // Graph lines with conversions sample the affine rewrite.
    check(ans1(calc, "y = x km in mi") == QStringLiteral("Graph"),
          "y = x km in mi answers Graph");
    QVariantMap g = calc.graphNotes("y = x km in mi", false, -10, 10).toMap();
    QVariantList series = g.value("series").toList();
    bool found = false;
    if (series.size() == 1) {
        check(series.first().toMap().value("expr").toString()
                  == QStringLiteral("x km in mi"),
              "graph legend keeps the written equation");
        for (const QVariant& v :
             series.first().toMap().value("points").toList()) {
            const QVariantMap pt = v.toMap();
            if (std::fabs(pt.value("x").toDouble() - 1) < 1e-9)
                found = std::fabs(pt.value("y").toDouble()
                                  - 0.621371192237334) < 1e-9;
        }
    }
    check(found, "graph y=x km in mi passes through (1, 0.621371…)");
    g = calc.graphNotes("y = x °C in °F", false, -10, 10).toMap();
    series = g.value("series").toList();
    found = false;
    if (series.size() == 1)
        for (const QVariant& v :
             series.first().toMap().value("points").toList()) {
            const QVariantMap pt = v.toMap();
            if (std::fabs(pt.value("x").toDouble()) < 1e-9)
                found = std::fabs(pt.value("y").toDouble() - 32) < 1e-9;
        }
    check(found, "graph y=x °C in °F passes through (0, 32) affine");
    expectError(calc, "y = x km in kg", 0, "incompatible");
    expectError(calc, "y = x in mi", 0, "missing source unit");

    // Manual currency rates: nothing saved -> refused (above);
    // only rates the user saves ever convert, at exactly those
    // rates, and clearing them turns currency off again.
    check(calc.currencyRates().isEmpty()
              && calc.currencyRatesUpdated().isEmpty(),
          "no manual rates saved at first");
    check(!calc.setCurrencyRate("USD", 1)
              && !calc.setCurrencyRate("XXX", 2)
              && !calc.setCurrencyRate("INR", 0)
              && !calc.setCurrencyRate("INR", -80)
              && calc.currencyRates().isEmpty(),
          "base/unknown/non-positive rates refused, nothing saved");
    check(calc.setCurrencyRate("inr", 80)
              && calc.setCurrencyRate("EUR", 0.8),
          "manual rates saved (code case-insensitive)");
    check(calc.currencyRates().value("INR").toDouble() == 80
              && !calc.currencyRatesUpdated().isEmpty(),
          "saved rates + change date readable");
    expectConv(calc, "100 usd in inr", 8000, "INR");
    expectConv(calc, "8000 rupees in dollars", 100, "USD");
    expectConv(calc, "100 eur in inr", 10000, "INR");
    expectConv(calc, "five dollars in rupees", 400, "INR");
    expectConv(calc, "50 $ in inr", 4000, "INR");
    a = notes(calc, "rent = 500 dollars\nrent in rupees");
    check(a.size() == 2 && valueIs(a.at(1), 40000, "INR"),
          "currency quantity variable converts: " + a.join(" | "));
    expectError(calc, "100 usd in gbp", 0, "no currency rates");
    expectError(calc, "5 km in dollars", 0, "incompatible: km/USD");
    r = calc.convertEx(100, "Currency", "USD", "INR", false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 8000
              && r.value("formula").toString().contains("manual rate"),
          "convertEx currency at the manual rate, labelled: "
              + r.value("formula").toString());
    r = calc.convertEx(100, "Currency", "USD", "GBP", false).toMap();
    check(!r.value("ok").toBool()
              && r.value("error").toString()
                     .contains("no manual rate for GBP"),
          "convertEx names the missing rate: "
              + r.value("error").toString());
    r = calc.convertEx(7, "Currency", "INR", "INR", false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 7,
          "convertEx same currency is identity");
    check(calc.categories().contains("Currency")
              && calc.units("Currency").contains("INR")
              && calc.unitName("Currency", "INR") == "Indian rupees",
          "Currency category lists codes with names");
    {
        CalcBackend second;
        check(second.currencyRates().value("INR").toDouble() == 80,
              "manual rates persist across instances");
    }
    check(calc.setCurrencyRate("INR", 100), "rate updated");
    expectConv(calc, "100 usd in inr", 10000, "INR");
    check(calc.clearCurrencyRate("EUR")
              && !calc.clearCurrencyRate("EUR"),
          "clearing a rate once, then it is gone");
    expectError(calc, "100 eur in inr", 0, "no currency rates");
    check(calc.clearCurrencyRate("INR")
              && calc.currencyRates().isEmpty()
              && calc.currencyRatesUpdated().isEmpty(),
          "last rate cleared, currency off again");
    expectError(calc, "100 usd in inr", 0, "no currency rates");

    // Date arithmetic (numi-style): strict anchored shapes only,
    // ISO date answers in Math Notes, day counts as plain numbers.
    expectDateShift(calc, "today + 30 days", 30);
    expectDateShift(calc, "today - 2 weeks", -14);
    expectDateShift(calc, "30 days from today", 30);
    expectDateShift(calc, "today + 0 days", 0);
    expectDateShift(calc, "1 week from today", 7);
    expectDateShift(calc, "today + 1 day", 1);
    expectDateShift(calc, "today + 1 month", 0, 1);
    expectDateShift(calc, "today - 1 year", 0, 0, -1);
    expectDateShift(calc, "Today + 30 Days", 30); // case-insensitive
    expectDateShift(calc, "today+30 days", 30);
    expectDateShift(calc, "today plus 3 days", 3);
    expectDateShift(calc, "today minus 3 days", -3);
    expectDateShift(calc, "today + 30 days.", 30); // sentence period
    check(ans1(calc, "days between 2026-01-01 and 2026-02-01")
              == QStringLiteral("= 31"),
          "days between Jan and Feb 2026: "
              + ans1(calc, "days between 2026-01-01 and 2026-02-01"));
    check(ans1(calc, "days between 2026-02-01 and 2026-01-01")
              == QStringLiteral("= 31"),
          "days between is a magnitude, order-free");
    check(ans1(calc, "days between 2026-01-01 and 2026-01-01")
              == QStringLiteral("= 0"),
          "days between same day is 0");
    check(ans1(calc, "days between 2024-02-01 and 2024-03-01")
              == QStringLiteral("= 29"),
          "days between across leap February is 29");
    a = notes(calc,
              "span = days between 2026-01-01 and 2026-02-01\nspan + 1");
    check(a.size() == 2 && a.at(0) == QStringLiteral("= 31")
              && a.at(1) == QStringLiteral("= 32"),
          "day-count assignment stores the number: " + a.join(" | "));
    // Impossible dates / out-of-range shifts error honestly.
    expectError(calc, "days between 2026-02-30 and 2026-03-01", 0,
                "invalid date: 2026-02-30");
    expectError(calc, "days between 2026-01-01 and 2026-13-01", 0,
                "invalid date: 2026-13-01");
    expectError(calc, "today + 999999999 days", 0, "out of range");
    expectError(calc, "today + 99999 years", 0, "out of range");
    // Strict guard: near-misses keep their old meaning / stay notes.
    expectConv(calc, "30 days in h", 720, "h"); // still a conversion
    expectBlank(calc, "today");
    expectBlank(calc, "today + 30");
    expectBlank(calc, "30 days from now");
    expectBlank(calc, "30 days from today we ship");
    expectBlank(calc, "days between 2026-01-01 and tomorrow");
    // These two are claimed by the older quantity-sum parser and
    // error honestly ("… has no unit"), exactly as before dates
    // existed; the point is only that they are not date answers.
    check(!ans1(calc, "meeting today + 30 days")
               .startsWith(QStringLiteral("= 20")),
          "prose around a date shape is not a date: "
              + ans1(calc, "meeting today + 30 days"));
    check(!ans1(calc, "today + thirty days")
               .startsWith(QStringLiteral("= 20")),
          "spelled-out count is not a date shape: "
              + ans1(calc, "today + thirty days"));
    a = notes(calc, "today = 5\ntoday + 30 days");
    check(a.size() == 2 && a.at(0) == QStringLiteral("= 5")
              && !a.at(1).startsWith(QStringLiteral("= 20")),
          "variable named today wins over the date keyword: "
              + a.join(" | "));
    // Expression evaluator: date in text/date, Julian day in value,
    // ans left as the last numeric result; day count is numeric.
    calc.evaluateEx("2 + 3", false, true); // ans = 5
    {
        const QDate before = QDate::currentDate().addDays(30);
        r = calc.evaluateEx("today + 30 days", false, true).toMap();
        const QDate after = QDate::currentDate().addDays(30);
        check(r.value("ok").toBool()
                  && (r.value("text").toString()
                          == before.toString(Qt::ISODate)
                      || r.value("text").toString()
                          == after.toString(Qt::ISODate))
                  && r.value("date").toString()
                      == r.value("text").toString()
                  && (r.value("value").toDouble()
                          == double(before.toJulianDay())
                      || r.value("value").toDouble()
                          == double(after.toJulianDay()))
                  && !r.contains("unit"),
              "evaluateEx today + 30 days: "
                  + r.value("text").toString());
    }
    check(!calc.tape().isEmpty()
              && calc.tape().first().startsWith(
                     QStringLiteral("today + 30 days = 20")),
          "date result lands on the tape: "
              + (calc.tape().isEmpty() ? QString() : calc.tape().first()));
    r = calc.evaluateEx("ans", false, false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 5,
          "date result leaves ans numeric: "
              + r.value("text").toString());
    r = calc.evaluateEx("days between 2026-01-01 and 2026-02-01",
                        false, false).toMap();
    check(r.value("ok").toBool() && r.value("value").toDouble() == 31
              && r.value("text").toString() == QStringLiteral("31"),
          "evaluateEx days between: " + r.value("text").toString());
    r = calc.evaluateEx("today - 2 weeks", false, false).toMap();
    check(r.value("ok").toBool()
              && r.value("date").toString()
                  == QDate::currentDate().addDays(-14)
                         .toString(Qt::ISODate),
          "evaluateEx today - 2 weeks: " + r.value("text").toString());
    r = calc.evaluateEx("days between 2026-02-30 and 2026-03-01",
                        false, false).toMap();
    check(!r.value("ok").toBool()
              && r.value("error").toString().contains("invalid date"),
          "evaluateEx invalid date is an error: "
              + r.value("error").toString());

    // Backend batch1063: implicit multiplication before a radical.
    // term() multiplied implicitly before "(", a number, a name
    // and pi, but not before the radical sign primary() accepts,
    // so "2√9" was an error while "2(3)", "2pi" and "√9" worked.
    for (const auto& tc : {
             std::pair<QString, double>{QStringLiteral("2√9"), 6},
             {QStringLiteral("(1+1)√16"), 8},
             {QStringLiteral("2√9+1"), 7},
             {QStringLiteral("10-2√9"), 4},
             {QStringLiteral("3√2"), 3 * std::sqrt(2.0)},
             {QStringLiteral("√9"), 3},
             {QStringLiteral("2(3)"), 6}}) {
        r = calc.evaluateEx(tc.first, false, false).toMap();
        check(r.value("ok").toBool()
                  && std::fabs(r.value("value").toDouble() - tc.second)
                         < 1e-12,
              QStringLiteral("batch1063 %1 -> %2 (want %3)")
                  .arg(tc.first, r.value("text").toString())
                  .arg(tc.second));
    }
    r = calc.evaluateEx(QStringLiteral("2√-9"), false, false).toMap();
    check(!r.value("ok").toBool(),
          "batch1063 2√-9 stays an error: "
              + r.value("error").toString());

    std::printf("%d checks, %s\n", checks,
                failures ? qPrintable(QStringLiteral("FAILURES: %1")
                                          .arg(failures))
                         : "ALL PASS");
    return failures ? 1 : 0;
}
