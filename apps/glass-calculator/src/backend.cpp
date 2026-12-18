#include "backend.h"
#include <QClipboard>
#include <QRegularExpression>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSettings>
#include <algorithm>
#include <cmath>
#include <limits>
namespace {
struct Parser {
    QString s; int i = 0; bool ok = true; bool degrees = false;
    double ans = 0; bool hasAns = false; QString why;
    QHash<QString, double> vars; // Math Notes variables (lowercase)
    int depth = 0;
    // macOS percent context: 200 + 10% == 220 (10% of 200), while a
    // standalone 10% == 0.1 and 200 x 10% == 20. postfix() records a
    // trailing percent; expr() applies it against the left operand
    // only when the whole term was that percent.
    bool pctFlag = false; double pctRaw = 0;
    // Bounds recursion (pasted "((((..."): each nesting level passes
    // through unary()+primary(), so 400 ~= 200 bracket levels.
    struct Guard {
        Parser& p;
        explicit Guard(Parser& pp) : p(pp) {
            if (++p.depth > 400) p.fail(QStringLiteral("expression is nested too deeply"));
        }
        ~Guard() { --p.depth; }
    };
    void fail(const QString& w) { if (ok) why = w; ok = false; }
    void ws() { while (i < s.size() && s[i].isSpace()) i++; }
    QChar peek() { ws(); return i < s.size() ? s[i] : QChar(); }
    double expr() { double v = term(); pctFlag = false;
        while (ok) { QChar c = peek();
        if (c == '+' || c == QChar(0x2212) || c == '-') {
            i++; const double base = v; double t = term();
            if (pctFlag) t = base * pctRaw / 100.0;
            pctFlag = false;
            v = (c == '-') ? base - t : base + t;
        } else break; } return v; }
    // term: * / mod, plus implicit multiplication before ( number name π
    double term() { double v = unary(); int ops = 0;
        while (ok) { QChar c = peek();
        if (c == '*' || c == QChar(0x00D7)) { i++; ops++; v *= unary(); }
        else if (c == '/' || c == QChar(0x00F7)) { i++; ops++; double r = unary();
            if (r == 0) { fail(QStringLiteral("division by zero")); return 0; } v /= r; }
        else if (c == '(' || c.isDigit() || c.isLetter() || c == QChar(0x03C0)) { ops++; v *= unary(); }
        else break; }
        if (ops > 0) pctFlag = false; // percent was part of a product
        return v; }
    // Power binds tighter than unary minus: -2^2 = -(2^2) = -4, while
    // the exponent itself may be signed (2^-2) and right-associative.
    double power() { double v = postfix(); if (peek() == '^') { pctFlag = false; i++;
        double e = unary(); double r = std::pow(v, e);
        if (!std::isfinite(r)) fail(QStringLiteral("that power is out of range"));
        return r; } return v; }
    double unary() { Guard g(*this); if (!ok) return 0; QChar c = peek();
        if (c == '-' || c == QChar(0x2212)) { i++; double r = -unary();
            if (pctFlag) pctRaw = -pctRaw; return r; }
        if (c == '+') { i++; return unary(); }
        return power(); }
    double postfix() { double v = primary(); while (ok) { QChar c = peek();
        if (c == '!') { i++;
            if (v < 0 || v != std::floor(v) || v > 170) {
                fail(QStringLiteral("factorial needs a whole number from 0 to 170")); return 0; }
            v = std::tgamma(v + 1);
        } else if (c == '%') {
            // Percent postfix when what follows cannot continue a modulo
            // (end, operator, closing bracket); otherwise a % b is modulo
            // handled here so precedence matches * and /.
            int save = i; i++; QChar n = peek();
            if (n.isNull() || n == ')' || n == '+' || n == '-' || n == '*' ||
                n == '/' || n == QChar(0x00D7) || n == QChar(0x00F7) ||
                n == '(' || n == QChar(0x03C0)) {
                pctFlag = true; pctRaw = v; v /= 100.0;
            } else { pctFlag = false; double r = power();
                if (r == 0) { fail(QStringLiteral("modulo by zero")); return 0; }
                v = std::fmod(v, r); }
            (void)save;
        } else break; } return v; }
    double primary() { Guard g(*this); if (!ok) return 0; QChar c = peek();
        if (c.isNull()) { fail(QStringLiteral("expression ends early")); return 0; }
        if (c == '(') { i++; double v = expr();
            if (peek() == ')') i++; else fail(QStringLiteral("missing closing bracket"));
            return v; }
        if (c == QChar(0x03C0)) { i++; return M_PI; }
        if (c == QChar(0x221A)) { i++; double a = unary();
            if (a < 0) fail(QStringLiteral("square root of a negative number"));
            return std::sqrt(a); }
        if (c.isDigit() || c == '.') { int st = i; bool dot = false;
            while (i < s.size() && (s[i].isDigit() || (s[i] == '.' && !dot))) {
                if (s[i] == '.') dot = true; i++; }
            // scientific notation, only when digits follow the e
            if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
                int j = i + 1; if (j < s.size() && (s[j] == '+' || s[j] == '-')) j++;
                if (j < s.size() && s[j].isDigit()) {
                    i = j; while (i < s.size() && s[i].isDigit()) i++; } }
            bool numOk = false; double v = s.mid(st, i - st).toDouble(&numOk);
            if (!numOk) fail(QStringLiteral("that number is not readable"));
            return v; }
        int st = i; while (i < s.size() && (s[i].isLetter() || s[i].isDigit())) i++;
        QString name = s.mid(st, i - st).toLower();
        if (name.isEmpty()) { fail(QStringLiteral("unexpected character")); i++; return 0; }
        if (name == QStringLiteral("pi")) return M_PI;
        if (name == QStringLiteral("tau")) return 2 * M_PI;
        if (name == QStringLiteral("phi")) return 1.6180339887498949;
        if (name == QStringLiteral("e")) return M_E;
        if (name == QStringLiteral("ans")) {
            if (!hasAns) fail(QStringLiteral("no previous answer yet"));
            return ans; }
        if (vars.contains(name)) return vars.value(name);
        if (peek() != '(') { fail(QStringLiteral("unknown name: %1").arg(name)); return 0; }
        i++; double a = expr();
        if (peek() == ')') i++; else fail(QStringLiteral("missing closing bracket"));
        const double toRad = degrees ? M_PI / 180.0 : 1.0;
        const double fromRad = degrees ? 180.0 / M_PI : 1.0;
        auto dom = [&](bool bad, const QString& w) { if (bad) fail(w); };
        if (name == QStringLiteral("sin")) return std::sin(a * toRad);
        if (name == QStringLiteral("cos")) return std::cos(a * toRad);
        if (name == QStringLiteral("tan")) {
            if (degrees && std::fabs(std::fmod(std::fabs(a), 180.0) - 90.0) < 1e-12)
                fail(QStringLiteral("tan is undefined at 90 degrees"));
            return std::tan(a * toRad); }
        if (name == QStringLiteral("asin")) { dom(a < -1 || a > 1, QStringLiteral("asin needs −1 to 1")); return std::asin(a) * fromRad; }
        if (name == QStringLiteral("acos")) { dom(a < -1 || a > 1, QStringLiteral("acos needs −1 to 1")); return std::acos(a) * fromRad; }
        if (name == QStringLiteral("atan")) return std::atan(a) * fromRad;
        if (name == QStringLiteral("sinh")) return std::sinh(a);
        if (name == QStringLiteral("cosh")) return std::cosh(a);
        if (name == QStringLiteral("tanh")) return std::tanh(a);
        if (name == QStringLiteral("asinh")) return std::asinh(a);
        if (name == QStringLiteral("acosh")) { dom(a < 1, QStringLiteral("acosh needs 1 or more")); return std::acosh(a); }
        if (name == QStringLiteral("atanh")) { dom(a <= -1 || a >= 1, QStringLiteral("atanh needs between −1 and 1")); return std::atanh(a); }
        if (name == QStringLiteral("sqrt")) { dom(a < 0, QStringLiteral("square root of a negative number")); return std::sqrt(a); }
        if (name == QStringLiteral("cbrt")) return std::cbrt(a);
        if (name == QStringLiteral("log") || name == QStringLiteral("log10")) {
            dom(a <= 0, QStringLiteral("log of zero or a negative number")); return std::log10(a); }
        if (name == QStringLiteral("log2")) { dom(a <= 0, QStringLiteral("log of zero or a negative number")); return std::log2(a); }
        if (name == QStringLiteral("ln")) { dom(a <= 0, QStringLiteral("ln of zero or a negative number")); return std::log(a); }
        if (name == QStringLiteral("exp")) return std::exp(a);
        if (name == QStringLiteral("abs")) return std::fabs(a);
        if (name == QStringLiteral("floor")) return std::floor(a);
        if (name == QStringLiteral("ceil")) return std::ceil(a);
        if (name == QStringLiteral("round")) return std::round(a);
        fail(QStringLiteral("unknown function: %1").arg(name)); return 0; }
};
// Math Notes graph lines: "y = <expr in x>" or "f(x) = <expr>".
// Not a graph when x was assigned a value above (then it is plain
// arithmetic), when the left side is a reserved function/constant
// name, or when the expression never mentions x.
bool graphExprOf(const QString& line, const QHash<QString, double>& vars,
                 QString& label, QString& expr) {
    if (vars.contains(QStringLiteral("x"))) return false;
    static const QRegularExpression re(
        QStringLiteral("^\\s*([A-Za-z][A-Za-z0-9]*)(\\s*\\(\\s*x\\s*\\))?"
                       "\\s*=\\s*(.+)$"),
        QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(line);
    if (!m.hasMatch()) return false;
    const QString name = m.captured(1).toLower();
    const bool fnForm = !m.captured(2).isEmpty();
    if (!fnForm && name != QStringLiteral("y")) return false;
    static const QHash<QString, bool> reserved{
        {"pi", true}, {"tau", true}, {"phi", true}, {"e", true},
        {"ans", true}, {"sin", true}, {"cos", true}, {"tan", true},
        {"asin", true}, {"acos", true}, {"atan", true},
        {"sinh", true}, {"cosh", true}, {"tanh", true},
        {"asinh", true}, {"acosh", true}, {"atanh", true},
        {"sqrt", true}, {"cbrt", true}, {"log", true},
        {"log10", true}, {"log2", true}, {"ln", true},
        {"exp", true}, {"abs", true}, {"floor", true},
        {"ceil", true}, {"round", true}, {"x", true}};
    if (reserved.contains(name)) return false;
    expr = m.captured(3).trimmed();
    static const QRegularExpression xRe(QStringLiteral("\\bx\\b"),
        QRegularExpression::CaseInsensitiveOption);
    if (!xRe.match(expr).hasMatch()) return false;
    label = fnForm ? name + QStringLiteral("(x)") : QStringLiteral("y");
    return true;
}
bool evalAtX(const QString& expr, bool degrees,
             const QHash<QString, double>& vars, double ans, bool hasAns,
             double x, double& out) {
    Parser p;
    p.s = expr; p.degrees = degrees; p.ans = ans; p.hasAns = hasAns;
    p.vars = vars;
    p.vars.insert(QStringLiteral("x"), x);
    const double v = p.expr(); p.ws();
    if (!p.ok || p.i != expr.size() || !std::isfinite(v)) return false;
    out = v;
    return true;
}
// A graph line must actually evaluate somewhere near the origin:
// "y = x + nosuchname" stays a note instead of promising a graph.
// Domain-limited curves (ln x, sqrt(x-5), 1/x) pass via the spread.
bool graphValid(const QString& expr, bool degrees,
                const QHash<QString, double>& vars, double ans,
                bool hasAns) {
    for (double x : {-5.0, -2.0, -1.0, -0.5, 0.0, 0.5, 1.0, 2.0, 5.0}) {
        double v = 0;
        if (evalAtX(expr, degrees, vars, ans, hasAns, x, v)) return true;
    }
    return false;
}
struct Unit { QString symbol; QString name; double factor; };
const QHash<QString, QVector<Unit>>& table() {
    static const QHash<QString, QVector<Unit>> t{
        {QStringLiteral("Length"), {{"mm","millimetres",0.001},{"cm","centimetres",0.01},
            {"m","metres",1},{"km","kilometres",1000},{"in","inches",0.0254},
            {"ft","feet",0.3048},{"yd","yards",0.9144},{"mi","miles",1609.344},
            {"nmi","nautical miles",1852}}},
        {QStringLiteral("Mass"), {{"mg","milligrams",1e-6},{"g","grams",0.001},
            {"kg","kilograms",1},{"t","tonnes",1000},{"oz","ounces",0.028349523125},
            {"lb","pounds",0.45359237},{"st","stone",6.35029318}}},
        {QStringLiteral("Volume"), {{"mL","millilitres",0.001},{"L","litres",1},
            {"m3","cubic metres",1000},{"US gal","US gallons",3.785411784},
            {"US fl oz","US fluid ounces",0.0295735295625},{"cup","US cups",0.2365882365}}},
        {QStringLiteral("Area"), {{"cm2","square centimetres",0.0001},{"m2","square metres",1},
            {"ha","hectares",10000},{"km2","square kilometres",1000000},
            {"acre","acres",4046.8564224},{"ft2","square feet",0.09290304},
            {"mi2","square miles",2589988.110336}}},
        {QStringLiteral("Speed"), {{"m/s","metres per second",1},{"km/h","kilometres per hour",1.0/3.6},
            {"mph","miles per hour",0.44704},{"kn","knots",1852.0/3600.0}}},
        {QStringLiteral("Time"), {{"ms","milliseconds",0.001},{"s","seconds",1},
            {"min","minutes",60},{"h","hours",3600},{"day","days",86400},
            {"week","weeks",604800},{"year","years (365 days)",31536000}}},
        {QStringLiteral("Data"), {{"B","bytes",1},{"KB","kilobytes (×1000)",1000},
            {"MB","megabytes (×1000²)",1e6},{"GB","gigabytes (×1000³)",1e9},
            {"TB","terabytes (×1000⁴)",1e12},{"KiB","kibibytes (×1024)",1024},
            {"MiB","mebibytes (×1024²)",1048576},{"GiB","gibibytes (×1024³)",1073741824},
            {"TiB","tebibytes (×1024⁴)",1099511627776.0}}},
        {QStringLiteral("Pressure"), {{"Pa","pascals",1},{"kPa","kilopascals",1000},
            {"bar","bar",100000},{"atm","atmospheres",101325},
            {"psi","pounds per square inch",6894.757293168}}},
        {QStringLiteral("Energy"), {{"J","joules",1},{"kJ","kilojoules",1000},
            {"cal","calories",4.184},{"kcal","kilocalories",4184},
            {"Wh","watt-hours",3600},{"kWh","kilowatt-hours",3600000}}},
        {QStringLiteral("Power"), {{"W","watts",1},{"kW","kilowatts",1000},
            {"MW","megawatts",1e6},{"hp","horsepower (mechanical)",745.6998715822702}}},
        {QStringLiteral("Angle"), {{"deg","degrees",1},{"rad","radians",57.29577951308232},
            {"grad","gradians",0.9},{"turn","turns",360}}},
        {QStringLiteral("Temperature"), {{"°C","degrees Celsius",1},
            {"°F","degrees Fahrenheit",1},{"K","kelvin",1}}},
    };
    return t;
}
double toCelsius(double v, const QString& from) {
    if (from == QStringLiteral("°F")) return (v - 32) * 5.0 / 9.0;
    if (from == QStringLiteral("K")) return v - 273.15;
    return v;
}
double fromCelsius(double c, const QString& to) {
    if (to == QStringLiteral("°F")) return c * 9.0 / 5.0 + 32;
    if (to == QStringLiteral("K")) return c + 273.15;
    return c;
}
} // namespace

CalcBackend::CalcBackend(QObject* parent) : QObject(parent) {
    QSettings st;
    m_memory = st.value(QStringLiteral("memory"), 0.0).toDouble();
    m_ans = st.value(QStringLiteral("ans"), 0.0).toDouble();
    m_hasAns = st.contains(QStringLiteral("ans"));
    QJsonDocument doc = QJsonDocument::fromJson(
        st.value(QStringLiteral("tape")).toString().toUtf8());
    m_notes = st.value(QStringLiteral("notes")).toString();
    for (const QJsonValue& v : doc.array()) {
        QJsonObject o = v.toObject();
        m_entries << QVariantMap{{QStringLiteral("expr"), o.value("expr").toString()},
            {QStringLiteral("result"), o.value("result").toString()},
            {QStringLiteral("kind"), o.value("kind").toString()}};
    }
}
void CalcBackend::setNotes(const QString& text) {
    if (text == m_notes) return;
    m_notes = text;
    QSettings st;
    st.setValue(QStringLiteral("notes"), m_notes);
    emit changed();
}
QVariant CalcBackend::prefGet(const QString& key, const QVariant& fallback) const {
    QSettings st;
    return st.value(QStringLiteral("ui/") + key, fallback);
}
void CalcBackend::prefSet(const QString& key, const QVariant& value) {
    QSettings st;
    st.setValue(QStringLiteral("ui/") + key, value);
}
void CalcBackend::save() const {
    QSettings st;
    st.setValue(QStringLiteral("memory"), m_memory);
    if (m_hasAns) st.setValue(QStringLiteral("ans"), m_ans);
    QJsonArray arr;
    for (const QVariant& v : m_entries) {
        QVariantMap m = v.toMap(); QJsonObject o;
        o["expr"] = m.value("expr").toString();
        o["result"] = m.value("result").toString();
        o["kind"] = m.value("kind").toString();
        arr << o;
    }
    st.setValue(QStringLiteral("tape"),
                QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
}
QStringList CalcBackend::tape() const {
    QStringList out;
    for (const QVariant& v : m_entries) {
        QVariantMap m = v.toMap();
        out << m.value("expr").toString() + QStringLiteral(" = ")
               + m.value("result").toString();
    }
    return out;
}
void CalcBackend::pushTape(const QString& expr, const QString& result, const QString& kind) {
    // Re-pressing = on the same expression must not flood the tape.
    if (!m_entries.isEmpty()) {
        QVariantMap top = m_entries.first().toMap();
        if (top.value("expr").toString() == expr
            && top.value("result").toString() == result) return;
    }
    m_entries.prepend(QVariantMap{{QStringLiteral("expr"), expr},
        {QStringLiteral("result"), result}, {QStringLiteral("kind"), kind}});
    while (m_entries.size() > 60) m_entries.removeLast();
}
QString CalcBackend::format(double v) const {
    if (!std::isfinite(v)) return QStringLiteral("—");
    if (v == 0) return QStringLiteral("0");
    double a = std::fabs(v);
    if (a >= 1e15 || a < 1e-9) {
        QString s = QString::number(v, 'e', 9);
        int epos = s.indexOf('e');
        QString mant = s.left(epos), expo = s.mid(epos);
        while (mant.contains('.') && mant.endsWith('0')) mant.chop(1);
        if (mant.endsWith('.')) mant.chop(1);
        return mant + expo;
    }
    // 12 significant digits, grouped, no trailing-zero noise.
    QString s = QString::number(v, 'g', 12);
    if (s.contains('e') || s.contains('E')) {
        // 'g' switches to exponent form at 12 digits (999999999999999
        // -> "1e+15"); in the plain range, expand and group instead.
        const int decimals = qBound(0, 11 - int(std::floor(std::log10(a))), 12);
        QString grouped = QLocale(QLocale::English).toString(v, 'f', decimals);
        if (grouped.contains('.')) {
            while (grouped.endsWith('0')) grouped.chop(1);
            if (grouped.endsWith('.')) grouped.chop(1);
        }
        return grouped;
    }
    bool ok = false; double back = s.toDouble(&ok);
    if (!ok) return s;
    int decimals = 0;
    if (s.contains('.')) decimals = int(s.size() - s.indexOf('.') - 1);
    QLocale loc(QLocale::English);
    QString grouped = loc.toString(back, 'f', decimals);
    if (grouped.contains('.')) {
        while (grouped.endsWith('0')) grouped.chop(1);
        if (grouped.endsWith('.')) grouped.chop(1);
    }
    return grouped;
}
QVariant CalcBackend::evaluateEx(const QString& e, bool degrees, bool record) {
    QString trimmed = e.trimmed();
    if (trimmed.size() > 4096)
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("expression is too long")}});
    if (trimmed.isEmpty())
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("type an expression first")}});
    Parser p; p.s = e; p.degrees = degrees; p.ans = m_ans; p.hasAns = m_hasAns;
    double v = p.expr(); p.ws();
    if (p.ok && p.i != e.size()) p.fail(QStringLiteral("unexpected trailing characters"));
    if (p.ok && !std::isfinite(v)) p.fail(QStringLiteral("result is out of range"));
    if (!p.ok) {
        if (record) { m_error = p.why; emit changed(); }
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
            {QStringLiteral("error"), p.why}});
    }
    if (record) {
        m_error.clear(); m_ans = v; m_hasAns = true;
        pushTape(trimmed, format(v), QStringLiteral("calc"));
        save(); emit changed();
    }
    return QVariant(QVariantMap{{QStringLiteral("ok"), true},
        {QStringLiteral("value"), v}, {QStringLiteral("text"), format(v)}});
}
QVariantMap CalcBackend::processNotes(const QString& text, bool degrees,
                                      double xmin, double xmax,
                                      bool wantGraph) {
    if (!std::isfinite(xmin) || !std::isfinite(xmax) || xmax <= xmin) {
        xmin = -10; xmax = 10;
    }
    struct RawSeries { QString label, expr; QVector<QPair<double, double>> pts; };
    QVector<RawSeries> rawSeries;
    int graphTotal = 0;
    static const QHash<QString, bool> reserved{
        {"pi", true}, {"tau", true}, {"phi", true}, {"e", true},
        {"ans", true}, {"sin", true}, {"cos", true}, {"tan", true},
        {"asin", true}, {"acos", true}, {"atan", true},
        {"sinh", true}, {"cosh", true}, {"tanh", true},
        {"asinh", true}, {"acosh", true}, {"atanh", true},
        {"sqrt", true}, {"cbrt", true}, {"log", true},
        {"log10", true}, {"log2", true}, {"ln", true},
        {"exp", true}, {"abs", true}, {"floor", true},
        {"ceil", true}, {"round", true}};
    QHash<QString, double> vars;
    QStringList out;
    for (const QString& line : text.split('\n')) {
        const QString t = line.trimmed();
        QString answer;
        if (!t.isEmpty() && t.size() <= 4096) {
            QString gLabel, gExpr;
            if (graphExprOf(t, vars, gLabel, gExpr)
                    && graphValid(gExpr, degrees, vars, m_ans, m_hasAns)) {
                answer = QStringLiteral("Graph");
                ++graphTotal;
                if (wantGraph && rawSeries.size() < 6) {
                    RawSeries rs{gLabel, gExpr, {}};
                    const int samples = 241;
                    for (int k = 0; k < samples; ++k) {
                        const double x = xmin + (xmax - xmin) * k
                            / (samples - 1);
                        double y = 0;
                        const bool ok = evalAtX(gExpr, degrees, vars,
                                                m_ans, m_hasAns, x, y);
                        rs.pts.append({x, ok ? y
                            : std::numeric_limits<double>::quiet_NaN()});
                    }
                    rawSeries.append(rs);
                }
                out << answer;
                continue;
            }
            QString expr = t, assign;
            const int eq = t.indexOf('=');
            if (eq > 0) {
                const QString lhs = t.left(eq).trimmed().toLower();
                bool nameOk = !lhs.isEmpty() && lhs.at(0).isLetter();
                for (const QChar c : lhs)
                    if (!c.isLetterOrNumber()) nameOk = false;
                if (nameOk && !reserved.contains(lhs)) {
                    assign = lhs;
                    expr = t.mid(eq + 1).trimmed();
                } else if (nameOk) {
                    expr.clear(); // reserved name: stays a note
                }
                // Non-name left side ("12400 / 4 ="): trailing "="
                // is decoration, evaluate the left side.
                if (assign.isEmpty() && !nameOk)
                    expr = t.left(eq).trimmed();
            }
            bool hasDigitOrVar = false;
            for (const QChar c : expr)
                if (c.isDigit()) hasDigitOrVar = true;
            if (!hasDigitOrVar)
                for (auto it = vars.cbegin(); it != vars.cend(); ++it)
                    if (expr.toLower().contains(it.key()))
                        hasDigitOrVar = true;
            if (!expr.isEmpty() && hasDigitOrVar) {
                // Unit conversion inside Math Notes:
                // "5 km in mi", "trip = 120 km/h to mph",
                // "100 \u00b0C in \u00b0F". Same exact factor table as
                // Convert mode; both units must share a category,
                // otherwise the line stays a note (never guessed).
                static const QRegularExpression convRe(
                    QStringLiteral("^(.+?)\\s+([A-Za-z\\x{00b0}][A-Za-z0-9\\x{00b0}/]*)"
                                   "\\s+(?:in|to)\\s+"
                                   "([A-Za-z\\x{00b0}][A-Za-z0-9\\x{00b0}/]*)$"),
                    QRegularExpression::CaseInsensitiveOption);
                const auto cm = convRe.match(expr);
                bool converted = false;
                if (cm.hasMatch()) {
                    auto lookup = [](const QString& raw, QString& cat,
                                     const Unit*& unit) {
                        static const QHash<QString, QString> alias{
                            {"celsius", "\u00b0C"}, {"fahrenheit", "\u00b0F"},
                            {"kelvin", "K"}, {"kilometres", "km"},
                            {"kilometers", "km"}, {"metres", "m"},
                            {"meters", "m"}, {"miles", "mi"},
                            {"inches", "in"}, {"feet", "ft"},
                            {"grams", "g"}, {"kilograms", "kg"},
                            {"litres", "L"}, {"liters", "L"},
                            {"hours", "h"}, {"minutes", "min"},
                            {"seconds", "s"}, {"days", "day"},
                            {"weeks", "week"}, {"years", "year"}};
                        const QString want = alias.value(raw.toLower(), raw);
                        const Unit* ci = nullptr;
                        QString ciCat;
                        int ciHits = 0;
                        for (auto it = table().cbegin();
                             it != table().cend(); ++it)
                            for (const Unit& u : it.value()) {
                                if (u.symbol == want) {
                                    cat = it.key(); unit = &u; return true;
                                }
                                if (u.symbol.compare(want,
                                        Qt::CaseInsensitive) == 0) {
                                    ci = &u; ciCat = it.key(); ++ciHits;
                                }
                            }
                        if (ciHits == 1) {
                            cat = ciCat; unit = ci; return true;
                        }
                        return false;
                    };
                    QString fromCat, toCat;
                    const Unit *fromU = nullptr, *toU = nullptr;
                    if (lookup(cm.captured(2), fromCat, fromU)
                            && lookup(cm.captured(3), toCat, toU)
                            && fromCat == toCat) {
                        Parser p;
                        p.s = cm.captured(1); p.degrees = degrees;
                        p.ans = m_ans; p.hasAns = m_hasAns; p.vars = vars;
                        const double v = p.expr(); p.ws();
                        if (p.ok && p.i == p.s.size()
                                && std::isfinite(v)) {
                            const double result =
                                fromCat == QStringLiteral("Temperature")
                                ? fromCelsius(toCelsius(v, fromU->symbol),
                                              toU->symbol)
                                : v * fromU->factor / toU->factor;
                            if (std::isfinite(result)) {
                                if (!assign.isEmpty())
                                    vars.insert(assign, result);
                                answer = QStringLiteral("= ")
                                    + format(result) + QLatin1Char(' ')
                                    + toU->symbol;
                                converted = true;
                            }
                        }
                    }
                }
                if (converted) { out << answer; continue; }
                Parser p;
                p.s = expr; p.degrees = degrees;
                p.ans = m_ans; p.hasAns = m_hasAns; p.vars = vars;
                const double v = p.expr(); p.ws();
                if (p.ok && p.i == expr.size() && std::isfinite(v)) {
                    if (!assign.isEmpty()) vars.insert(assign, v);
                    answer = QStringLiteral("= ") + format(v);
                }
            }
        }
        out << answer;
    }
    QVariantMap result{{QStringLiteral("answers"), out},
                       {QStringLiteral("total"), graphTotal},
                       {QStringLiteral("truncated"),
                        graphTotal > rawSeries.size()},
                       {QStringLiteral("xmin"), xmin},
                       {QStringLiteral("xmax"), xmax}};
    if (!wantGraph) return result;
    // Shared y-range across series, Tukey-fence clipped so an
    // asymptote (tan, 1/x) does not flatten every other curve;
    // ordinary curves (x^2 on [-10,10]) keep their full range.
    QVector<double> ys;
    for (const RawSeries& rs : rawSeries)
        for (const auto& pt : rs.pts)
            if (std::isfinite(pt.second)) ys.append(pt.second);
    double ymin = -10, ymax = 10;
    if (!ys.isEmpty()) {
        std::sort(ys.begin(), ys.end());
        auto quantile = [&ys](double q) {
            const double pos = q * (ys.size() - 1);
            const int lo = int(std::floor(pos));
            const int hi = qMin(lo + 1, int(ys.size()) - 1);
            return ys[lo] + (ys[hi] - ys[lo]) * (pos - lo);
        };
        const double q1 = quantile(0.25), q3 = quantile(0.75);
        const double iqr = q3 - q1;
        ymin = qMax(ys.first(), q1 - 1.5 * iqr);
        ymax = qMin(ys.last(), q3 + 1.5 * iqr);
        if (ymax - ymin < 1e-9) { ymin -= 1; ymax += 1; }
        const double pad = (ymax - ymin) * 0.05;
        ymin -= pad; ymax += pad;
    }
    const double yRange = ymax - ymin;
    QVariantList series;
    for (const RawSeries& rs : rawSeries) {
        QVariantList points;
        bool segmentStart = true;
        double prevY = 0;
        for (const auto& pt : rs.pts) {
            if (!std::isfinite(pt.second)) { segmentStart = true; continue; }
            // Break at asymptotes: a huge jump, or a sign flip where
            // both sides are already off the top/bottom of the plot.
            if (!segmentStart
                    && (std::fabs(pt.second - prevY) > 20 * yRange
                        || (prevY * pt.second < 0
                            && std::fabs(prevY) > yRange
                            && std::fabs(pt.second) > yRange)))
                segmentStart = true;
            points << QVariantMap{{QStringLiteral("x"), pt.first},
                                  {QStringLiteral("y"), pt.second},
                                  {QStringLiteral("brk"), segmentStart}};
            prevY = pt.second;
            segmentStart = false;
        }
        series << QVariantMap{{QStringLiteral("label"), rs.label},
                              {QStringLiteral("expr"), rs.expr},
                              {QStringLiteral("points"), points}};
    }
    result[QStringLiteral("series")] = series;
    result[QStringLiteral("ymin")] = ymin;
    result[QStringLiteral("ymax")] = ymax;
    return result;
}
QStringList CalcBackend::evaluateNotes(const QString& text, bool degrees) {
    return processNotes(text, degrees, -10, 10, false)
        .value(QStringLiteral("answers")).toStringList();
}
QVariant CalcBackend::graphNotes(const QString& text, bool degrees,
                                 double xmin, double xmax) {
    return processNotes(text, degrees, xmin, xmax, true);
}
double CalcBackend::evaluate(const QString& e) {
    QVariantMap r = evaluateEx(e, false, true).toMap();
    return r.value("ok").toBool() ? r.value("value").toDouble() : 0.0;
}
void CalcBackend::memoryClear() { m_memory = 0; save(); emit changed(); }
void CalcBackend::memoryStore(double v) { m_memory = v; save(); emit changed(); }
void CalcBackend::memoryAdd(double v) { m_memory += v; save(); emit changed(); }
void CalcBackend::memorySubtract(double v) { m_memory -= v; save(); emit changed(); }
void CalcBackend::clearTape() { m_entries.clear(); save(); emit changed(); }
void CalcBackend::removeTape(int index) {
    if (index >= 0 && index < m_entries.size()) {
        m_entries.removeAt(index); save(); emit changed(); } }
QStringList CalcBackend::categories() const {
    return {QStringLiteral("Length"), QStringLiteral("Mass"),
            QStringLiteral("Temperature"), QStringLiteral("Volume"),
            QStringLiteral("Area"), QStringLiteral("Speed"), QStringLiteral("Time"),
            QStringLiteral("Data"), QStringLiteral("Pressure"),
            QStringLiteral("Energy"), QStringLiteral("Power"), QStringLiteral("Angle")};
}
QStringList CalcBackend::units(const QString& category) const {
    QStringList out;
    for (const Unit& u : table().value(category)) out << u.symbol;
    return out;
}
QString CalcBackend::unitName(const QString& category, const QString& unit) const {
    for (const Unit& u : table().value(category))
        if (u.symbol == unit) return u.name;
    return unit;
}
QVariant CalcBackend::convertEx(double value, const QString& category,
                                const QString& from, const QString& to, bool record) {
    auto bad = [&](const QString& w) {
        if (record) { m_error = w; emit changed(); }
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
            {QStringLiteral("error"), w}}); };
    QVector<Unit> us = table().value(category);
    const Unit *fu = nullptr, *tu = nullptr;
    for (const Unit& u : us) {
        if (u.symbol == from) fu = &u;
        if (u.symbol == to) tu = &u;
    }
    if (!fu || !tu) return bad(QStringLiteral("unknown category or unit"));
    double result = category == QStringLiteral("Temperature")
        ? fromCelsius(toCelsius(value, from), to)
        : value * fu->factor / tu->factor;
    if (!std::isfinite(result)) return bad(QStringLiteral("result is not finite"));
    QString text = QStringLiteral("%1 %2 = %3 %4").arg(format(value), from,
                                                       format(result), to);
    double one = category == QStringLiteral("Temperature")
        ? fromCelsius(toCelsius(1, from), to) : fu->factor / tu->factor;
    QString formula = category == QStringLiteral("Temperature")
        ? QStringLiteral("affine scale — offset and ratio both apply")
        : QStringLiteral("1 %1 = %2 %3").arg(from, format(one), to);
    if (record) {
        m_error.clear();
        pushTape(QStringLiteral("%1 %2 → %3").arg(format(value), from, to),
                 QStringLiteral("%1 %2").arg(format(result), to),
                 QStringLiteral("convert"));
        save(); emit changed();
    }
    return QVariant(QVariantMap{{QStringLiteral("ok"), true},
        {QStringLiteral("value"), result}, {QStringLiteral("text"), text},
        {QStringLiteral("formula"), formula}});
}
QVariant CalcBackend::convert(double value, const QString& category,
                              const QString& from, const QString& to) {
    return convertEx(value, category, from, to, true);
}
bool CalcBackend::copyText(const QString& text) {
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip) return false;
    clip->setText(text);
    return true;
}
QString CalcBackend::clipboardText() const {
    QClipboard* clip = QGuiApplication::clipboard();
    return clip ? clip->text() : QString();
}
