#include "backend.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSettings>
#include <cmath>
namespace {
struct Parser {
    QString s; int i = 0; bool ok = true; bool degrees = false;
    double ans = 0; bool hasAns = false; QString why;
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
