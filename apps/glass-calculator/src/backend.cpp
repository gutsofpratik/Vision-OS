#include "backend.h"
#include <QClipboard>
#include <QDateTime>
#include <QRegularExpression>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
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
        bool wordSub = false;
        if (c == '+' || c == QChar(0x2212) || c == '-') {
            i++; const double base = v; double t = term();
            if (pctFlag) t = base * pctRaw / 100.0;
            pctFlag = false;
            v = (c == '-') ? base - t : base + t;
        } else if (c.isLetter() && wordOperator(wordSub)) {
            const double base = v; double t = term();
            if (pctFlag) t = base * pctRaw / 100.0;
            pctFlag = false;
            v = wordSub ? base - t : base + t;
        } else break; } return v; }
    // term: * / mod, plus implicit multiplication before ( number
    // name π √ (batch1063: "2√9" was an error while "2(3)",
    // "2pi" and a bare "√9" all evaluated)
    double term() { double v = unary(); int ops = 0;
        while (ok) { QChar c = peek();
        if (c == '*' || c == QChar(0x00D7)) { i++; ops++; v *= unary(); }
        else if (c == '/' || c == QChar(0x00F7)) { i++; ops++; double r = unary();
            if (r == 0) { fail(QStringLiteral("division by zero")); return 0; } v /= r; }
        else if (c.isLetter()) { bool sub = false; bool divide = false;
            if (wordOperator(sub, false)) break; // expr() owns plus/minus
            if (wordMulDiv(divide)) { ops++; double r = unary();
                if (divide && r == 0) {
                    fail(QStringLiteral("division by zero")); return 0; }
                v = divide ? v / r : v * r; }
            else { ops++; v *= unary(); } }
        else if (c == '(' || c.isDigit() || c == QChar(0x03C0)
                 || c == QChar(0x221A)) { ops++; v *= unary(); }
        else break; }
        if (ops > 0) pctFlag = false; // percent was part of a product
        return v; }
    // Power binds tighter than unary minus: -2^2 = -(2^2) = -4, while
    // the exponent itself may be signed (2^-2) and right-associative.
    double power() { double v = postfix(); if (peek() == '^') { pctFlag = false; i++;
        double e = unary();
        // Backend batch633: a percent inside the exponent
        // (2^50%) was consumed there; it is not the trailing
        // percent of the whole term, so expr() must not turn
        // it into a percent of the left operand (200 + 2^50%
        // gave 300 instead of 201.414...).
        pctFlag = false;
        double r = std::pow(v, e);
        if (!std::isfinite(r)) fail(QStringLiteral("that power is out of range"));
        return r; } return v; }
    double unary() { Guard g(*this); if (!ok) return 0; QChar c = peek();
        if (c == '-' || c == QChar(0x2212)) { i++; double r = -unary();
            if (pctFlag) pctRaw = -pctRaw; return r; }
        if (c == '+') { i++; return unary(); }
        return power(); }
    // Spelled-out numbers ("five", "twenty-five", "one hundred and
    // five", "three point one four", "a thousand"): macOS Math
    // Notes grammar, same parser, so quantities and conversions
    // inherit it ("five km in miles"). A variable of the same name
    // wins (primary checks vars first), so old notes that assigned
    // e.g. "five = 3" keep their meaning. "a"/"an" count as one
    // only before hundred/a scale ("a hundred"), never bare, so
    // "a + 2" with no such variable stays an honest unknown name.
    static const QHash<QString, double>& smallWords() {
        static const QHash<QString, double> m{
            {"zero", 0}, {"one", 1}, {"two", 2}, {"three", 3},
            {"four", 4}, {"five", 5}, {"six", 6}, {"seven", 7},
            {"eight", 8}, {"nine", 9}, {"ten", 10}, {"eleven", 11},
            {"twelve", 12}, {"thirteen", 13}, {"fourteen", 14},
            {"fifteen", 15}, {"sixteen", 16}, {"seventeen", 17},
            {"eighteen", 18}, {"nineteen", 19}};
        return m;
    }
    static const QHash<QString, double>& tensWords() {
        static const QHash<QString, double> m{
            {"twenty", 20}, {"thirty", 30}, {"forty", 40},
            {"fifty", 50}, {"sixty", 60}, {"seventy", 70},
            {"eighty", 80}, {"ninety", 90}};
        return m;
    }
    static const QHash<QString, double>& scaleWords() {
        static const QHash<QString, double> m{
            {"thousand", 1e3}, {"million", 1e6},
            {"billion", 1e9}, {"trillion", 1e12}};
        return m;
    }
    // Next pure-letter word at/after i (a trailing digit makes it a
    // name like "five2", not a number word). Does not consume.
    bool peekWord(QString& word, int& end) const {
        int j = i;
        while (j < s.size() && s[j].isSpace()) j++;
        const int st = j;
        while (j < s.size() && s[j].isLetter()) j++;
        if (j == st || (j < s.size() && s[j].isDigit())) return false;
        word = s.mid(st, j - st).toLower();
        end = j;
        return true;
    }
    // Does the word ending at wordEnd start a spelled number?
    bool startsSpelled(const QString& w, int wordEnd) {
        if (smallWords().contains(w) || tensWords().contains(w))
            return true;
        if (w != QStringLiteral("a") && w != QStringLiteral("an"))
            return false;
        const int save = i;
        i = wordEnd;
        QString nw;
        int ne = 0;
        const bool okNext = peekWord(nw, ne)
            && (nw == QStringLiteral("hundred")
                || scaleWords().contains(nw));
        i = save;
        return okNext;
    }
    // Binary "plus"/"minus" between operands ("five minus three"
    // is 2, never five times negative three). Consumed only when a
    // real operand follows and no variable bears the name, so
    // prose and old notes keep their meaning.
    bool wordOperator(bool& subtract, bool consume = true) {
        QString w;
        int we = 0;
        if (!peekWord(w, we)) return false;
        if (w != QStringLiteral("plus")
                && w != QStringLiteral("minus"))
            return false;
        if (vars.contains(w)) return false;
        if (!operandFollows(we)) return false;
        subtract = w == QStringLiteral("minus");
        if (consume) i = we;
        return true;
    }
    // Is there a real operand at/after pos? Shared gate for word
    // operators, so prose ("five times a day" -- "a" alone is not an
    // operand) never becomes arithmetic.
    bool operandFollows(int pos) {
        const int save = i;
        i = pos;
        const QChar c = peek();
        bool operand = c.isDigit() || c == '(' || c == '-'
            || c == QChar(0x03C0);
        if (!operand && c.isLetter()) {
            QString nw;
            int ne = 0;
            if (peekWord(nw, ne)) {
                operand = startsSpelled(nw, ne) || vars.contains(nw)
                    || fractionDenominator(nw) > 0
                    || ((nw == QStringLiteral("a")
                         || nw == QStringLiteral("an"))
                        && fractionAfterArticle(ne))
                    || nw == QStringLiteral("pi")
                    || nw == QStringLiteral("tau")
                    || nw == QStringLiteral("phi")
                    || nw == QStringLiteral("e")
                    || nw == QStringLiteral("ans")
                    || nw == QStringLiteral("minus")
                    || nw == QStringLiteral("negative");
                if (!operand) {
                    const int save2 = i;
                    i = ne;
                    operand = peek() == '('; // a function call
                    i = save2;
                }
            }
        }
        i = save;
        return operand;
    }
    // Word multiplication/division at term() precedence: "times",
    // "multiplied by", "divided by", "over" ("five times three",
    // "ten divided by four", "six over three"). Same honesty gates
    // as plus/minus: a variable of that name wins, and a real
    // operand must follow ("five times a day" stays prose).
    bool wordMulDiv(bool& divide) {
        QString w; int we = 0;
        if (!peekWord(w, we) || vars.contains(w)) return false;
        int end = we;
        if (w == QStringLiteral("multiplied")
                || w == QStringLiteral("divided")) {
            const int save = i; i = we;
            QString by; int be = 0;
            const bool okBy = peekWord(by, be)
                && by == QStringLiteral("by") && !vars.contains(by);
            i = save;
            if (!okBy) return false;
            end = be;
        } else if (w != QStringLiteral("times")
                && w != QStringLiteral("over")) {
            return false;
        }
        if (!operandFollows(end)) return false;
        divide = w == QStringLiteral("divided")
            || w == QStringLiteral("over");
        i = end;
        return true;
    }
    // Fraction denominator words: "three quarters", "one third",
    // "two fifths". Returns the denominator or 0.
    static double fractionDenominator(const QString& w) {
        static const QHash<QString, double> m{
            {"half", 2}, {"halves", 2}, {"third", 3}, {"thirds", 3},
            {"quarter", 4}, {"quarters", 4}, {"fourth", 4},
            {"fourths", 4}, {"fifth", 5}, {"fifths", 5},
            {"sixth", 6}, {"sixths", 6}, {"seventh", 7},
            {"sevenths", 7}, {"eighth", 8}, {"eighths", 8},
            {"ninth", 9}, {"ninths", 9}, {"tenth", 10},
            {"tenths", 10}, {"hundredth", 100}, {"hundredths", 100}};
        return m.value(w, 0);
    }
    bool fractionAfterArticle(int pos) {
        const int save = i; i = pos;
        QString w; int we = 0;
        const bool r = peekWord(w, we)
            && fractionDenominator(w) > 0 && !vars.contains(w);
        i = save;
        return r;
    }
    // "<fraction> of <operand>" scales the operand ("half of
    // twenty", "three quarters of 100"); without "of" the fraction
    // stands alone. "of" is consumed only before a real operand.
    double fractionOf(double frac) {
        QString w; int we = 0;
        if (peekWord(w, we) && w == QStringLiteral("of")
                && !vars.contains(w) && operandFollows(we)) {
            i = we;
            const double operand = unary();
            pctFlag = false; // batch633: operand percent, as in power()
            return frac * operand;
        }
        return frac;
    }
    // Consume a spelled number whose first word primary() already
    // read (i sits just past it). Continuation words are consumed
    // only while the grammar stays valid — scales strictly
    // decreasing, "and" only after hundred/a scale, "point" only
    // before digit words, a hyphen joins tens-ones only when
    // unspaced ("twenty-five" = 25, "twenty - five" = 15) — so an
    // invalid tail is left for the caller (implicit multiplication
    // or an honest unknown name), never silently swallowed.
    double spelledNumber(const QString& first) {
        double total = 0, group = 0, lastScale = 1e100;
        bool groupHas = false, afterHundred = false;
        bool afterScale = false, tensPending = false;
        QString w = first;
        int wEnd = i;
        bool firstWord = true;
        while (true) {
            if ((w == QStringLiteral("a")
                 || w == QStringLiteral("an")) && firstWord) {
                group = 1;
                groupHas = true;
            } else if (smallWords().contains(w)) {
                const double v = smallWords().value(w);
                if (v == 0) {
                    if (!firstWord) break; // "zero" stands alone
                    group = 0;
                    groupHas = true;
                } else if (tensPending) {
                    if (v > 9) break; // "twenty ten" is not 30
                    group += v;
                    tensPending = false;
                    afterHundred = afterScale = false;
                } else if (!groupHas) {
                    group = v;
                    groupHas = true;
                    afterScale = false;
                } else if (afterHundred) {
                    group += v;
                    afterHundred = false;
                } else break;
            } else if (tensWords().contains(w)) {
                const double v = tensWords().value(w);
                if (!groupHas) {
                    group = v;
                    groupHas = true;
                    afterScale = false;
                } else if (afterHundred) {
                    group += v;
                    afterHundred = false;
                } else break;
                tensPending = true;
            } else if (w == QStringLiteral("hundred")) {
                if (!groupHas || afterHundred || group < 1
                        || group >= 100)
                    break;
                group *= 100;
                afterHundred = true;
                tensPending = afterScale = false;
            } else if (scaleWords().contains(w)) {
                const double v = scaleWords().value(w);
                if (!groupHas || group <= 0 || v >= lastScale) break;
                total += group * v;
                group = 0;
                groupHas = afterHundred = tensPending = false;
                afterScale = true;
                lastScale = v;
            } else break;
            i = wEnd;
            firstWord = false;
            if (tensPending && i + 1 < s.size() && s[i] == '-'
                    && s[i + 1].isLetter()) {
                const int save = i;
                i++;
                QString hw;
                int he = 0;
                if (peekWord(hw, he) && smallWords().contains(hw)
                        && smallWords().value(hw) >= 1
                        && smallWords().value(hw) <= 9) {
                    w = hw;
                    wEnd = he;
                    continue;
                }
                i = save;
            }
            QString nw;
            int ne = 0;
            if (!peekWord(nw, ne)) break;
            if (nw == QStringLiteral("and")
                    && (afterHundred || afterScale)) {
                const int save = i;
                i = ne;
                QString aw;
                int ae = 0;
                if (peekWord(aw, ae)
                        && ((smallWords().contains(aw)
                             && smallWords().value(aw) >= 1)
                            || tensWords().contains(aw))) {
                    w = aw;
                    wEnd = ae;
                    continue;
                }
                i = save;
                break;
            }
            if (nw == QStringLiteral("point")) {
                const int save = i;
                i = ne;
                double frac = 0, place = 0.1;
                int digits = 0;
                QString dw;
                int de = 0;
                while (peekWord(dw, de) && smallWords().contains(dw)
                       && smallWords().value(dw) <= 9) {
                    frac += smallWords().value(dw) * place;
                    place /= 10;
                    digits++;
                    i = de;
                }
                if (digits == 0) {
                    i = save;
                    break;
                }
                return total + group + frac;
            }
            w = nw;
            wEnd = ne;
        }
        return total + group;
    }
    double postfix() { double v = primary(); while (ok) { QChar c = peek();
        if (c.isLetter()) {
            // "fifty percent" / "10 percent": the word form of the
            // % postfix, same macOS percent context. A variable
            // named "percent" keeps implicit multiplication.
            QString w;
            int we = 0;
            if (peekWord(w, we) && w == QStringLiteral("percent")
                    && !vars.contains(w)) {
                i = we;
                pctFlag = true;
                pctRaw = v;
                v /= 100.0;
            } else break;
        } else if (c == '!') { i++;
            if (v < 0 || v != std::floor(v) || v > 170) {
                fail(QStringLiteral("factorial needs a whole number from 0 to 170")); return 0; }
            v = std::tgamma(v + 1);
        } else if (c == '%') {
            // Percent postfix when what follows cannot continue a modulo
            // (end, operator, closing bracket); otherwise a % b is modulo
            // handled here so precedence matches * and /.
            // Batch1123: a named constant after % is the same
            // implicit factor as the π glyph / a bracket, which
            // already read as percent-times-factor ("50%π" and
            // "50 percent pi" are π/2) — "50%pi" must not read
            // as 50 modulo π. Modulo by a number or a variable
            // ("10 % 3", "10 % x") is untouched: only the
            // reserved constant names primary() itself claims
            // before any variable are percent factors here.
            int save = i; i++; QChar n = peek();
            QString word;
            int wordEnd = 0;
            const bool namedConstant = n.isLetter()
                && peekWord(word, wordEnd)
                && (word == QStringLiteral("pi")
                    || word == QStringLiteral("tau")
                    || word == QStringLiteral("phi")
                    || word == QStringLiteral("e")
                    || word == QStringLiteral("ans"));
            if (namedConstant || n.isNull() || n == ')' || n == '+'
                || n == '-' || n == '*' ||
                n == '/' || n == QChar(0x00D7) || n == QChar(0x00F7) ||
                n == '(' || n == QChar(0x03C0)) {
                pctFlag = true; pctRaw = v; v /= 100.0;
            } else { pctFlag = false; double r = power();
                pctFlag = false; // batch633: modulo-rhs percent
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
            pctFlag = false; // batch633: radical-operand percent
            if (a < 0) fail(QStringLiteral("square root of a negative number"));
            return std::sqrt(a); }
        if (c.isDigit() || c == '.') { int st = i; bool dot = false;
            while (i < s.size() && (s[i].isDigit() || s[i] == ','
                                    || (s[i] == '.' && !dot))) {
                if (s[i] == '.') dot = true; i++; }
            // scientific notation, only when digits follow the e
            if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
                int j = i + 1; if (j < s.size() && (s[j] == '+' || s[j] == '-')) j++;
                if (j < s.size() && s[j].isDigit()) {
                    i = j; while (i < s.size() && s[i].isDigit()) i++; } }
            QString numText = s.mid(st, i - st);
            // Backend batch768: format() displays grouped numbers
            // ("1,234,567.5") but this scanner stopped at the
            // first comma, so the calculator could not read back
            // its own result ("1,000 + 1" was an error). Accept
            // exactly the grouping format() emits -- first group
            // 1-3 digits, then groups of three, commas only in
            // the integer part. Malformed comma forms ("1,00",
            // "1,0000") stay unreadable rather than guessed: a
            // comma is a decimal separator in other locales.
            if (numText.contains(',')) {
                int epos = numText.indexOf('e');
                if (epos < 0) epos = numText.indexOf('E');
                const QString mantissa = epos < 0
                    ? numText : numText.left(epos);
                const QString intPart = mantissa.section('.', 0, 0);
                const QStringList groups = intPart.split(',');
                bool grouped = !mantissa.section('.', 1).contains(',')
                    && groups.first().size() >= 1
                    && groups.first().size() <= 3;
                for (int g = 1; grouped && g < groups.size(); ++g)
                    grouped = groups.at(g).size() == 3;
                for (const QString& g : groups)
                    for (const QChar ch : g)
                        grouped = grouped && ch.isDigit();
                if (!grouped) {
                    fail(QStringLiteral("that number is not readable"));
                    return 0;
                }
                numText.remove(',');
            }
            bool numOk = false; double v = numText.toDouble(&numOk);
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
        // Bare fraction word: "half", "quarter of 100". A variable
        // of the same name already won above.
        if (fractionDenominator(name) > 0)
            return fractionOf(1.0 / fractionDenominator(name));
        // "a half" / "an eighth of 40".
        if ((name == QStringLiteral("a")
             || name == QStringLiteral("an"))
            && fractionAfterArticle(i)) {
            QString w; int we = 0;
            peekWord(w, we); i = we;
            return fractionOf(1.0 / fractionDenominator(w));
        }
        if (startsSpelled(name, i)) {
            const double n = spelledNumber(name);
            // "three quarters (of 100)": a denominator word right
            // after a whole spelled numerator makes a fraction.
            // Decimals/scales ("one point five thirds") do not.
            QString w; int we = 0;
            if (n == std::floor(n) && n > 0 && peekWord(w, we)
                    && fractionDenominator(w) > 0
                    && !vars.contains(w)) {
                i = we;
                return fractionOf(n / fractionDenominator(w));
            }
            return n;
        }
        if (name == QStringLiteral("minus")
                || name == QStringLiteral("negative")) {
            // "minus forty C in F": only directly before a spelled
            // number, so the words stay unknown names elsewhere.
            QString nw;
            int ne = 0;
            if (peekWord(nw, ne) && startsSpelled(nw, ne)) {
                i = ne;
                return -spelledNumber(nw);
            }
        }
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
// Does text mention a spelled-out number? Gates Math Notes lines
// with no digit ("five km in miles" calculates, prose without a
// number word stays a note) and lets the conversion parser treat
// "five furlong in m" like its digit form. "a"/"an" count only
// before hundred/a scale, matching the parser.
bool mentionsSpelledNumber(const QString& text) {
    const QStringList words = text.toLower().split(
        QRegularExpression(QStringLiteral("[^a-z]+")),
        Qt::SkipEmptyParts);
    for (int k = 0; k < words.size(); ++k) {
        const QString& w = words.at(k);
        if (Parser::smallWords().contains(w)
                || Parser::tensWords().contains(w)
                || Parser::scaleWords().contains(w)
                || w == QStringLiteral("hundred")
                || Parser::fractionDenominator(w) > 0)
            return true;
        if ((w == QStringLiteral("a") || w == QStringLiteral("an"))
                && k + 1 < words.size()
                && (words.at(k + 1) == QStringLiteral("hundred")
                    || Parser::scaleWords().contains(words.at(k + 1))))
            return true;
    }
    return false;
}
// Does expr mention the graph variable x? A digit may sit directly
// before it ("2x" is implicit multiplication, as the parser reads
// it), but a letter/underscore before or a letter/digit/underscore
// after makes it part of a longer name ("ax", "xy", "x2" are names,
// not x). Plain \bx\b is wrong here: it rejects "2x".
bool mentionsGraphX(const QString& expr) {
    static const QRegularExpression xRe(
        QStringLiteral("(?<![A-Za-z_])x(?![A-Za-z0-9_])"),
        QRegularExpression::CaseInsensitiveOption);
    return xRe.match(expr).hasMatch();
}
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
        {"ceil", true}, {"round", true}, {"x", true},
        {"in", true}, {"to", true}, {"into", true}, {"convert", true}};
    if (reserved.contains(name)) return false;
    expr = m.captured(3).trimmed();
    if (!mentionsGraphX(expr)) return false;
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
// factor is long double: a manual currency rate can be any
// positive finite double, so its reciprocal factor (and the
// intermediate v * factor) can overflow/underflow double
// even when the converted result is representable (batch423).
struct Unit { QString symbol; QString name; long double factor; };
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
            {"mph","miles per hour",0.44704},{"ft/s","feet per second",0.3048},
            {"kn","knots",1852.0/3600.0}}},
        {QStringLiteral("Time"), {{"ms","milliseconds",0.001},{"s","seconds",1},
            {"min","minutes",60},{"h","hours",3600},{"day","days",86400},
            {"week","weeks",604800},{"year","years (365 days)",31536000}}},
        {QStringLiteral("Data"), {{"bit","bits",0.125},{"B","bytes",1},
            {"KB","kilobytes (×1000)",1000},
            {"MB","megabytes (×1000²)",1e6},{"GB","gigabytes (×1000³)",1e9},
            {"TB","terabytes (×1000⁴)",1e12},{"PB","petabytes (×1000⁵)",1e15},
            {"KiB","kibibytes (×1024)",1024},
            {"MiB","mebibytes (×1024²)",1048576},{"GiB","gibibytes (×1024³)",1073741824},
            {"TiB","tebibytes (×1024⁴)",1099511627776.0},
            {"PiB","pebibytes (×1024⁵)",1125899906842624.0}}},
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
template <typename T>
T toCelsius(T v, const QString& from) {
    if (from == QStringLiteral("°F")) return (v - 32) * 5.0L / 9.0L;
    if (from == QStringLiteral("K")) return v - 273.15L;
    return v;
}
template <typename T>
T fromCelsius(T c, const QString& to) {
    if (to == QStringLiteral("°F")) return c * 9.0L / 5.0L + 32;
    if (to == QStringLiteral("K")) return c + 273.15L;
    return c;
}

// ---- unit conversion inside expressions (Math Notes + evaluator) ----
// Grammar: "<quantity> in|to|into|-> <unit>", where a quantity is an
// arithmetic expression with a unit ("5 km", "72F", "(2+3) km",
// "sqrt(16) km"), a variable that was assigned a quantity
// ("trip = 5 km" then "trip in mi"), a sum of same-category
// quantities ("5 km + 500 m in m"), or a chained conversion
// ("5 km in mi in ft"). Bare quantities ("trip = 5 km") assign the
// value with its unit. Unknown or cross-category units are honest
// errors, never guessed; currency converts only at manual rates
// the user saved (per 1 USD, see below) and is refused outright
// without one — rates are never fetched or faked. Answers always
// carry the canonical symbol,
// so an alias interpretation ("gal" -> US gal, "mb" -> MB) is
// visible, and SI data (GB = 1000 MB) stays distinct from binary
// (GiB = 1024 MiB). Case matters where it changes meaning: "Mb"
// and "mW" are unknown units here, not silently MB / MW.
struct UnitRef {
    QString category;
    const Unit* unit = nullptr;
    // Currency refs point at one shared placeholder Unit and carry
    // their code + factor (USD value of one unit, from the saved
    // manual rate) here, since rates change at runtime and the
    // static table cannot.
    QString symbolOverride;
    long double factorOverride =
        std::numeric_limits<long double>::quiet_NaN();
    bool valid() const { return unit != nullptr; }
    QString symbol() const {
        return !symbolOverride.isEmpty() ? symbolOverride
               : unit ? unit->symbol : QString();
    }
    long double factor() const {
        return std::isfinite(factorOverride) ? factorOverride
               : unit ? unit->factor : 0.0L;
    }
};
const QHash<QString, QString>& unitAliases(); // defined below
// ---- manual currency rates ----
// The only rates source there is: values the user typed in
// Convert > Currency, stored in QSettings as units per 1 USD
// with the date of the last change. Nothing is fetched, seeded
// or defaulted; a code with no saved rate (and USD itself while
// no rate at all is saved) does not resolve as a unit, so the
// existing "no currency rates" errors fire exactly as before.
struct Currency { QString code; QString name; };
const QVector<Currency>& currencies() {
    static const QVector<Currency> c{
        {"USD", "US dollars"}, {"EUR", "euros"},
        {"GBP", "pounds sterling"}, {"INR", "Indian rupees"},
        {"JPY", "Japanese yen"}, {"AUD", "Australian dollars"},
        {"CAD", "Canadian dollars"}, {"CHF", "Swiss francs"},
        {"CNY", "Chinese yuan"}, {"KRW", "South Korean won"},
        {"AED", "UAE dirhams"}, {"SAR", "Saudi riyals"},
        {"MXN", "Mexican pesos"}, {"BRL", "Brazilian reais"},
        {"ZAR", "South African rand"}, {"TRY", "Turkish lira"}};
    return c;
}
bool isCurrencyCode(const QString& code) {
    for (const Currency& c : currencies())
        if (c.code == code) return true;
    return false;
}
// ISO code for a code/word/symbol ("dollars", "₹", "inr"), or "".
QString currencyCodeFor(const QString& rawIn) {
    const QString raw = rawIn.simplified();
    if (isCurrencyCode(raw.toUpper()) && raw.size() == 3)
        return raw.toUpper();
    const QString canon = unitAliases().value(raw.toLower());
    return isCurrencyCode(canon) ? canon : QString();
}
// Saved rates, re-read from QSettings on every call: the store
// is one small JSON object, and no cached copy can go stale
// against another window or a hand edit. Invalid entries (unknown
// code, non-finite, <= 0, a USD "rate") are dropped, never used.
QHash<QString, double> manualRates() {
    QHash<QString, double> out;
    QSettings st;
    const QJsonObject obj = QJsonDocument::fromJson(
        st.value(QStringLiteral("currency/rates")).toString().toUtf8())
        .object();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        const double rate = it.value().toDouble();
        if (it.key() != QStringLiteral("USD")
                && isCurrencyCode(it.key())
                && std::isfinite(rate) && rate > 0)
            out.insert(it.key(), rate);
    }
    return out;
}
bool saveManualRates(const QHash<QString, double>& rates) {
    QSettings st;
    if (rates.isEmpty()) {
        st.remove(QStringLiteral("currency/rates"));
        st.remove(QStringLiteral("currency/ratesUpdated"));
    } else {
        QJsonObject obj;
        for (auto it = rates.cbegin(); it != rates.cend(); ++it)
            obj.insert(it.key(), it.value());
        st.setValue(QStringLiteral("currency/rates"),
                    QString::fromUtf8(QJsonDocument(obj)
                        .toJson(QJsonDocument::Compact)));
        st.setValue(QStringLiteral("currency/ratesUpdated"),
                    QDateTime::currentDateTime().toString(Qt::ISODate));
    }
    st.sync();
    return st.status() == QSettings::NoError;
}
// A code converts only with a saved rate; USD (the base, rate 1)
// joins in once any rate exists, so a fresh profile keeps the
// old refusal behaviour byte for byte.
bool currencyActive(const QString& code, double& ratePerUsd) {
    const QHash<QString, double> rates = manualRates();
    if (rates.isEmpty()) return false;
    if (code == QStringLiteral("USD")) { ratePerUsd = 1.0; return true; }
    if (!rates.contains(code)) return false;
    ratePerUsd = rates.value(code);
    return true;
}
const QHash<QString, QString>& unitAliases() {
    static const QHash<QString, QString> a{
        // length
        {"mm", "mm"}, {"millimeter", "mm"}, {"millimeters", "mm"},
        {"millimetre", "mm"}, {"millimetres", "mm"},
        {"cm", "cm"}, {"centimeter", "cm"}, {"centimeters", "cm"},
        {"centimetre", "cm"}, {"centimetres", "cm"},
        {"m", "m"}, {"meter", "m"}, {"meters", "m"},
        {"metre", "m"}, {"metres", "m"},
        {"km", "km"}, {"kilometer", "km"}, {"kilometers", "km"},
        {"kilometre", "km"}, {"kilometres", "km"},
        {"in", "in"}, {"inch", "in"}, {"inches", "in"},
        {"ft", "ft"}, {"foot", "ft"}, {"feet", "ft"},
        {"yd", "yd"}, {"yard", "yd"}, {"yards", "yd"},
        {"mi", "mi"}, {"mile", "mi"}, {"miles", "mi"},
        {"nmi", "nmi"}, {"nautical mile", "nmi"}, {"nautical miles", "nmi"},
        // mass
        {"mg", "mg"}, {"milligram", "mg"}, {"milligrams", "mg"},
        {"g", "g"}, {"gram", "g"}, {"grams", "g"},
        {"kg", "kg"}, {"kilogram", "kg"}, {"kilograms", "kg"},
        {"t", "t"}, {"tonne", "t"}, {"tonnes", "t"},
        {"metric ton", "t"}, {"metric tons", "t"},
        {"oz", "oz"}, {"ounce", "oz"}, {"ounces", "oz"},
        {"lb", "lb"}, {"lbs", "lb"}, {"pound", "lb"}, {"pounds", "lb"},
        {"st", "st"}, {"stone", "st"}, {"stones", "st"},
        // volume (bare gal / fl oz / cup read as the US units and the
        // answer label says so: "US gal", "US fl oz", "cup")
        {"ml", "mL"}, {"milliliter", "mL"}, {"milliliters", "mL"},
        {"millilitre", "mL"}, {"millilitres", "mL"},
        {"l", "L"}, {"liter", "L"}, {"liters", "L"},
        {"litre", "L"}, {"litres", "L"},
        {"m3", "m3"}, {"cubic meter", "m3"}, {"cubic meters", "m3"},
        {"cubic metre", "m3"}, {"cubic metres", "m3"},
        {"gal", "US gal"}, {"gallon", "US gal"}, {"gallons", "US gal"},
        {"us gal", "US gal"}, {"us gallon", "US gal"},
        {"us gallons", "US gal"},
        {"fl oz", "US fl oz"}, {"floz", "US fl oz"},
        {"fluid ounce", "US fl oz"}, {"fluid ounces", "US fl oz"},
        {"us fl oz", "US fl oz"}, {"us fluid ounce", "US fl oz"},
        {"us fluid ounces", "US fl oz"},
        {"cup", "cup"}, {"cups", "cup"},
        {"us cup", "cup"}, {"us cups", "cup"},
        // area
        {"cm2", "cm2"}, {"square centimeter", "cm2"},
        {"square centimeters", "cm2"}, {"square centimetre", "cm2"},
        {"square centimetres", "cm2"},
        {"m2", "m2"}, {"sq m", "m2"}, {"square meter", "m2"},
        {"square meters", "m2"}, {"square metre", "m2"},
        {"square metres", "m2"},
        {"ha", "ha"}, {"hectare", "ha"}, {"hectares", "ha"},
        {"km2", "km2"}, {"sq km", "km2"}, {"square kilometer", "km2"},
        {"square kilometers", "km2"}, {"square kilometre", "km2"},
        {"square kilometres", "km2"},
        {"acre", "acre"}, {"acres", "acre"},
        {"ft2", "ft2"}, {"sq ft", "ft2"}, {"square foot", "ft2"},
        {"square feet", "ft2"},
        {"mi2", "mi2"}, {"sq mi", "mi2"}, {"square mile", "mi2"},
        {"square miles", "mi2"},
        // speed
        {"m/s", "m/s"}, {"meter per second", "m/s"},
        {"meters per second", "m/s"}, {"metre per second", "m/s"},
        {"metres per second", "m/s"},
        {"km/h", "km/h"}, {"kmh", "km/h"}, {"kph", "km/h"},
        {"km/hr", "km/h"}, {"kilometer per hour", "km/h"},
        {"kilometers per hour", "km/h"}, {"kilometre per hour", "km/h"},
        {"kilometres per hour", "km/h"},
        {"mph", "mph"}, {"mile per hour", "mph"},
        {"miles per hour", "mph"},
        {"ft/s", "ft/s"}, {"foot per second", "ft/s"},
        {"feet per second", "ft/s"},
        {"kn", "kn"}, {"knot", "kn"}, {"knots", "kn"},
        // time ("m" stays metres; minutes are min)
        {"ms", "ms"}, {"millisecond", "ms"}, {"milliseconds", "ms"},
        {"s", "s"}, {"sec", "s"}, {"secs", "s"},
        {"second", "s"}, {"seconds", "s"},
        {"min", "min"}, {"mins", "min"},
        {"minute", "min"}, {"minutes", "min"},
        {"h", "h"}, {"hr", "h"}, {"hrs", "h"},
        {"hour", "h"}, {"hours", "h"},
        {"day", "day"}, {"days", "day"},
        {"week", "week"}, {"weeks", "week"},
        {"year", "year"}, {"years", "year"}, {"yr", "year"}, {"yrs", "year"},
        // data: SI (KB = 1000 B) and binary (KiB = 1024 B) distinct
        {"bit", "bit"}, {"bits", "bit"},
        {"byte", "B"}, {"bytes", "B"},
        {"kb", "KB"}, {"kilobyte", "KB"}, {"kilobytes", "KB"},
        {"mb", "MB"}, {"megabyte", "MB"}, {"megabytes", "MB"},
        {"gb", "GB"}, {"gigabyte", "GB"}, {"gigabytes", "GB"},
        {"tb", "TB"}, {"terabyte", "TB"}, {"terabytes", "TB"},
        {"pb", "PB"}, {"petabyte", "PB"}, {"petabytes", "PB"},
        {"kib", "KiB"}, {"kibibyte", "KiB"}, {"kibibytes", "KiB"},
        {"mib", "MiB"}, {"mebibyte", "MiB"}, {"mebibytes", "MiB"},
        {"gib", "GiB"}, {"gibibyte", "GiB"}, {"gibibytes", "GiB"},
        {"tib", "TiB"}, {"tebibyte", "TiB"}, {"tebibytes", "TiB"},
        {"pib", "PiB"}, {"pebibyte", "PiB"}, {"pebibytes", "PiB"},
        // pressure / energy / power
        {"pa", "Pa"}, {"pascal", "Pa"}, {"pascals", "Pa"},
        {"kpa", "kPa"}, {"kilopascal", "kPa"}, {"kilopascals", "kPa"},
        {"bar", "bar"}, {"bars", "bar"},
        {"atm", "atm"}, {"atmosphere", "atm"}, {"atmospheres", "atm"},
        {"psi", "psi"},
        {"j", "J"}, {"joule", "J"}, {"joules", "J"},
        {"kj", "kJ"}, {"kilojoule", "kJ"}, {"kilojoules", "kJ"},
        {"cal", "cal"}, {"calorie", "cal"}, {"calories", "cal"},
        {"kcal", "kcal"}, {"kilocalorie", "kcal"},
        {"kilocalories", "kcal"},
        {"wh", "Wh"}, {"watt-hour", "Wh"}, {"watt-hours", "Wh"},
        {"watt hour", "Wh"}, {"watt hours", "Wh"},
        {"kwh", "kWh"}, {"kilowatt-hour", "kWh"},
        {"kilowatt-hours", "kWh"}, {"kilowatt hour", "kWh"},
        {"kilowatt hours", "kWh"},
        {"w", "W"}, {"watt", "W"}, {"watts", "W"},
        {"kw", "kW"}, {"kilowatt", "kW"}, {"kilowatts", "kW"},
        {"mw", "MW"}, {"megawatt", "MW"}, {"megawatts", "MW"},
        {"hp", "hp"}, {"horsepower", "hp"},
        // angle
        {"deg", "deg"}, {"degree", "deg"}, {"degrees", "deg"},
        {"°", "deg"},
        {"rad", "rad"}, {"radian", "rad"}, {"radians", "rad"},
        {"grad", "grad"}, {"gradian", "grad"}, {"gradians", "grad"},
        {"turn", "turn"}, {"turns", "turn"},
        {"rev", "turn"}, {"revolution", "turn"}, {"revolutions", "turn"},
        // temperature (affine; plain C/F/K accepted, label shows °C/°F/K)
        {"c", "°C"}, {"°c", "°C"}, {"celsius", "°C"}, {"degc", "°C"},
        {"degree celsius", "°C"}, {"degrees celsius", "°C"},
        {"f", "°F"}, {"°f", "°F"}, {"fahrenheit", "°F"}, {"degf", "°F"},
        {"degree fahrenheit", "°F"}, {"degrees fahrenheit", "°F"},
        {"k", "K"}, {"kelvin", "K"}, {"kelvins", "K"},
        // currency (canon = ISO code; lookupUnit resolves these
        // only while a manual rate makes the code active)
        {"usd", "USD"}, {"dollar", "USD"}, {"dollars", "USD"},
        {"$", "USD"},
        {"eur", "EUR"}, {"euro", "EUR"}, {"euros", "EUR"},
        {"€", "EUR"},
        {"gbp", "GBP"}, {"pound sterling", "GBP"}, {"£", "GBP"},
        {"inr", "INR"}, {"rupee", "INR"}, {"rupees", "INR"},
        {"₹", "INR"},
        {"jpy", "JPY"}, {"yen", "JPY"}, {"¥", "JPY"},
        {"aud", "AUD"}, {"cad", "CAD"},
        {"chf", "CHF"}, {"franc", "CHF"}, {"francs", "CHF"},
        {"cny", "CNY"}, {"yuan", "CNY"},
        {"krw", "KRW"}, {"won", "KRW"},
        {"aed", "AED"}, {"dirham", "AED"}, {"dirhams", "AED"},
        {"sar", "SAR"}, {"riyal", "SAR"}, {"riyals", "SAR"},
        {"mxn", "MXN"}, {"peso", "MXN"}, {"pesos", "MXN"},
        {"brl", "BRL"}, {"zar", "ZAR"}, {"rand", "ZAR"},
        {"try", "TRY"}, {"lira", "TRY"},
    };
    return a;
}
// Aliases whose mixed-case form would mean something else (Mb =
// megabit, mW = milliwatt, pA, Ml): only the all-lower or all-upper
// spelling is accepted, the mixed form stays an unknown unit.
const QHash<QString, bool>& strictAliases() {
    static const QHash<QString, bool> s{
        {"kb", true}, {"mb", true}, {"gb", true}, {"tb", true},
        {"pb", true}, {"kib", true}, {"mib", true}, {"gib", true},
        {"tib", true}, {"pib", true}, {"ml", true}, {"l", true},
        {"pa", true}, {"kpa", true}, {"j", true}, {"kj", true},
        {"wh", true}, {"kwh", true}, {"w", true}, {"kw", true},
        {"mw", true}, {"c", true}, {"f", true}, {"k", true},
        {"cal", true}, {"kcal", true}, {"bar", true}, {"atm", true},
        {"psi", true}, {"hp", true}};
    return s;
}
bool lookupUnit(const QString& rawIn, UnitRef& out) {
    const QString raw = rawIn.simplified();
    if (raw.isEmpty()) return false;
    if (const QString code = currencyCodeFor(raw); !code.isEmpty()) {
        double rate = 0;
        if (!currencyActive(code, rate)) return false;
        static const Unit placeholder{QString(), QStringLiteral("currency"), 1};
        out = {QStringLiteral("Currency"), &placeholder, code, 1.0L / rate};
        return true;
    }
    for (auto it = table().cbegin(); it != table().cend(); ++it)
        for (const Unit& u : it.value())
            if (u.symbol == raw) { out = {it.key(), &u}; return true; }
    const QString key = raw.toLower();
    if (unitAliases().contains(key)) {
        if (strictAliases().contains(key) && raw != key
                && raw != key.toUpper())
            return false; // Mb / mW / pA: not the unit it resembles
        const QString canon = unitAliases().value(key);
        for (auto it = table().cbegin(); it != table().cend(); ++it)
            for (const Unit& u : it.value())
                if (u.symbol == canon) { out = {it.key(), &u}; return true; }
        return false;
    }
    // Case-insensitive symbol fallback only for uniform case, so a
    // mixed-case lookalike never silently becomes another unit.
    if (raw != raw.toLower() && raw != raw.toUpper()) return false;
    const Unit* ci = nullptr;
    QString ciCat;
    int hits = 0;
    for (auto it = table().cbegin(); it != table().cend(); ++it)
        for (const Unit& u : it.value())
            if (u.symbol.compare(raw, Qt::CaseInsensitive) == 0) {
                ci = &u; ciCat = it.key(); ++hits;
            }
    if (hits == 1) { out = {ciCat, ci}; return true; }
    return false;
}
bool isCurrencyWord(const QString& rawIn) {
    return !currencyCodeFor(rawIn).isEmpty();
}
bool belowAbsoluteZero(double v, const UnitRef& ref) {
    return ref.category == QStringLiteral("Temperature")
        && toCelsius<long double>(v, ref.symbol()) + 273.15L < -1e-9L;
}
bool convertValue(double v, const UnitRef& from, const UnitRef& to,
                  double& result, QString& error) {
    if (from.category != to.category) {
        error = QStringLiteral("incompatible: %1/%2")
                    .arg(from.symbol(), to.symbol());
        return false;
    }
    if (belowAbsoluteZero(v, from)) {
        error = QStringLiteral("below absolute zero");
        return false;
    }
    // Compute in long double (batch423): in double, the
    // intermediate v * factor overflowed to inf (1e308 km -> mi,
    // even km -> km) or underflowed to 0 (1e-320 mg -> mg), and
    // the affine temperature step overflowed likewise
    // (9.9e307 C -> F), so representable results were refused as
    // out of range or silently zeroed. Only a result genuinely
    // past DBL_MAX (or a non-finite input) is refused now.
    const long double wide =
        from.category == QStringLiteral("Temperature")
            ? fromCelsius(toCelsius<long double>(v, from.symbol()),
                          to.symbol())
            : static_cast<long double>(v) * from.factor() / to.factor();
    if (!std::isfinite(wide)
            || wide > std::numeric_limits<double>::max()
            || wide < -std::numeric_limits<double>::max()) {
        error = QStringLiteral("result is out of range");
        return false;
    }
    result = static_cast<double>(wide);
    return true;
}
struct EvalCtx {
    bool degrees = false;
    double ans = 0;
    bool hasAns = false;
    QHash<QString, double> vars;
    QHash<QString, UnitRef> varUnits; // quantity variables only
};
bool evalArith(const QString& expr, const EvalCtx& ctx, double& value,
               QString& error) {
    Parser p;
    p.s = expr; p.degrees = ctx.degrees;
    p.ans = ctx.ans; p.hasAns = ctx.hasAns; p.vars = ctx.vars;
    const double v = p.expr(); p.ws();
    if (p.ok && p.i != expr.size())
        p.fail(QStringLiteral("unexpected trailing characters"));
    if (p.ok && !std::isfinite(v))
        p.fail(QStringLiteral("result is out of range"));
    if (!p.ok) { error = p.why; return false; }
    value = v;
    return true;
}
QString errorKindOf(const QString& why) {
    static const QStringList domain{
        QStringLiteral("division by zero"),
        QStringLiteral("modulo by zero"),
        QStringLiteral("factorial"), QStringLiteral("square root"),
        QStringLiteral("log of"), QStringLiteral("ln of"),
        QStringLiteral("asin"), QStringLiteral("acos"),
        QStringLiteral("acosh"), QStringLiteral("atanh"),
        QStringLiteral("tan is undefined"),
        QStringLiteral("that power"), QStringLiteral("result is out")};
    for (const QString& d : domain)
        if (why.startsWith(d)) return QStringLiteral("domain");
    return QStringLiteral("unknown");
}
QString stripOuterParens(QString s) {
    s = s.trimmed();
    while (s.size() > 1 && s.startsWith('(') && s.endsWith(')')) {
        int depth = 0;
        bool wraps = true;
        for (int i = 0; i < s.size(); ++i) {
            if (s[i] == '(') ++depth;
            else if (s[i] == ')') --depth;
            if (depth == 0 && i < s.size() - 1) { wraps = false; break; }
        }
        if (!wraps || depth != 0) break;
        s = s.mid(1, s.size() - 2).trimmed();
    }
    return s;
}
// Longest unit phrase at the end of a term: "5 km", "72F", "100 °C",
// "10 meters per second". The character before the phrase must not
// be a letter, so a variable like "alarm" never sheds its "m".
bool suffixUnitSplit(const QString& termIn, QString& prefix, UnitRef& ref) {
    struct Phrase { QString text, canon; bool symbol, loose; };
    static const QVector<Phrase> phrases = [] {
        QVector<Phrase> ps;
        for (auto it = table().cbegin(); it != table().cend(); ++it)
            for (const Unit& u : it.value())
                ps.append({u.symbol, u.symbol, true, false});
        for (auto it = unitAliases().cbegin();
             it != unitAliases().cend(); ++it)
            ps.append({it.key(), it.value(), false,
                       !strictAliases().contains(it.key())});
        std::sort(ps.begin(), ps.end(), [](const Phrase& a, const Phrase& b) {
            if (a.text.size() != b.text.size())
                return a.text.size() > b.text.size();
            return a.symbol && !b.symbol;
        });
        return ps;
    }();
    const QString term = termIn.trimmed();
    for (const Phrase& ph : phrases) {
        if (term.size() <= ph.text.size()) continue;
        const QString tail = term.right(ph.text.size());
        const bool match = ph.symbol ? tail == ph.text
            : ph.loose ? tail.compare(ph.text, Qt::CaseInsensitive) == 0
                       : tail == ph.text || tail == ph.text.toUpper();
        if (!match) continue;
        const QString head = term.left(term.size() - ph.text.size());
        const QChar before = head.back();
        if (!before.isSpace() && ph.text.front().isLetter()
                && before.isLetter())
            continue; // attached to a word, not a quantity
        if (!before.isSpace() && !before.isDigit() && before != '.'
                && before != ')' && before != '%' && before != '!'
                && before != QChar(0x00b0))
            continue;
        prefix = head.trimmed();
        if (prefix.isEmpty()) continue;
        if (lookupUnit(ph.canon, ref)) return true;
    }
    return false;
}
struct Quantity {
    bool matched = false; // shaped like a quantity (ok or honest error)
    bool ok = false;
    double value = 0;
    UnitRef ref;
    QString error;
    QString kind; // domain|unknown|incompatible|nounit|tempadd|belowzero
};
struct Conversion {
    bool matched = false;
    bool ok = false;
    bool hasConnector = false;
    double value = 0;
    UnitRef ref;
    QString error;
    QString kind;
};
Conversion parseConversion(const QString& raw, const EvalCtx& ctx,
                           bool explicitContext, int depth);
Quantity quantityFrom(const Conversion& c) {
    Quantity q;
    q.matched = c.matched; q.ok = c.ok; q.value = c.value;
    q.ref = c.ref; q.error = c.error; q.kind = c.kind;
    return q;
}
Quantity parseQuantityExpr(const QString& raw, const EvalCtx& ctx, int depth);
Quantity parseQuantityTerm(const QString& raw, const EvalCtx& ctx, int depth) {
    Quantity out;
    if (depth > 6) return out;
    const QString term = stripOuterParens(raw);
    if (term.isEmpty()) return out;
    static const QRegularExpression nameRe(
        QStringLiteral("^[A-Za-z][A-Za-z0-9]*$"));
    const QString lower = term.toLower();
    if (nameRe.match(term).hasMatch() && ctx.varUnits.contains(lower)
            && ctx.vars.contains(lower)) {
        out.matched = out.ok = true;
        out.value = ctx.vars.value(lower);
        out.ref = ctx.varUnits.value(lower);
        return out;
    }
    QString prefix;
    UnitRef ref;
    Quantity candidate;
    if (suffixUnitSplit(term, prefix, ref)) {
        double v = 0;
        QString err;
        if (evalArith(prefix, ctx, v, err)) {
            out.matched = true;
            out.ref = ref;
            out.value = v;
            if (belowAbsoluteZero(v, ref)) {
                out.error = QStringLiteral("below absolute zero");
                out.kind = QStringLiteral("belowzero");
            } else out.ok = true;
            return out;
        }
        candidate.matched = true;
        candidate.ref = ref;
        candidate.error = err;
        candidate.kind = errorKindOf(err);
    }
    // Scalar scaling: "5 km * 3", "10 km / 2", "3 * (5 km)".
    // Rightmost top-level operator first, so the "/" inside "km/h"
    // is only tried after the real scaling operator.
    QVector<int> ops;
    int parens = 0;
    for (int i = 0; i < term.size(); ++i) {
        if (term[i] == '(') ++parens;
        else if (term[i] == ')') --parens;
        else if (parens == 0 && i > 0
                 && (term[i] == '*' || term[i] == '/'
                     || term[i] == QChar(0x00d7)
                     || term[i] == QChar(0x00f7)))
            ops.append(i);
    }
    for (int oi = ops.size() - 1; oi >= 0; --oi) {
        const int i = ops.at(oi);
        const bool divide = term[i] == '/' || term[i] == QChar(0x00f7);
        const QString left = term.left(i).trimmed();
        const QString right = term.mid(i + 1).trimmed();
        if (left.isEmpty() || right.isEmpty()) continue;
        const Quantity lq = parseQuantityExpr(left, ctx, depth + 1);
        double scalar = 0;
        QString err;
        if (lq.ok && evalArith(right, ctx, scalar, err)) {
            out.matched = true;
            out.ref = lq.ref;
            if (divide && scalar == 0) {
                out.error = QStringLiteral("division by zero");
                out.kind = QStringLiteral("domain");
                return out;
            }
            out.value = divide ? lq.value / scalar : lq.value * scalar;
            if (belowAbsoluteZero(out.value, out.ref)) {
                out.error = QStringLiteral("below absolute zero");
                out.kind = QStringLiteral("belowzero");
            } else out.ok = true;
            return out;
        }
        if (lq.matched && lq.kind != QStringLiteral("unknown")
                && evalArith(right, ctx, scalar, err))
            return lq;
        if (!divide) {
            const Quantity rq = parseQuantityExpr(right, ctx, depth + 1);
            if (rq.ok && evalArith(left, ctx, scalar, err)) {
                out.matched = out.ok = true;
                out.ref = rq.ref;
                out.value = scalar * rq.value;
                if (belowAbsoluteZero(out.value, out.ref)) {
                    out.ok = false;
                    out.error = QStringLiteral("below absolute zero");
                    out.kind = QStringLiteral("belowzero");
                }
                return out;
            }
        }
    }
    // A parenthesised conversion used as a term: "(5 km in mi) + 1 mi".
    if (term.contains(QRegularExpression(
            QStringLiteral("\\s+(?:in|to|into)\\s+|->|\\x{2192}"),
            QRegularExpression::CaseInsensitiveOption))) {
        const Conversion nested = parseConversion(term, ctx, false, depth + 1);
        if (nested.matched) return quantityFrom(nested);
    }
    return candidate;
}
Quantity parseQuantityExpr(const QString& raw, const EvalCtx& ctx, int depth) {
    const QString expr = stripOuterParens(raw);
    // Split into +/- segments first: when an early segment is
    // already a quantity ("5 km + 500 m", "trip + 500 m" with trip
    // in km) the sum reading wins; when only the last segment
    // carries the unit ("2 + 3 km") the arithmetic reading
    // (2+3) km wins, as it did before quantity sums existed.
    QVector<QPair<double, QString>> segments;
    int parens = 0, segStart = 0;
    double sign = 1;
    for (int i = 0; i < expr.size(); ++i) {
        const QChar c = expr[i];
        if (c == '(') { ++parens; continue; }
        if (c == ')') { --parens; continue; }
        if (parens != 0 || i == 0) continue;
        if (c != '+' && c != '-' && c != QChar(0x2212)) continue;
        // An unspaced tens-ones hyphen is one spelled number, not a
        // subtraction segment: "twenty-five km + five km" sums
        // quantities instead of orphaning "twenty".
        if (c == '-' && i > 0 && i + 1 < expr.size()
                && expr[i - 1].isLetter() && expr[i + 1].isLetter()) {
            int b = i - 1;
            while (b >= 0 && expr[b].isLetter()) b--;
            int e = i + 1;
            while (e < expr.size() && expr[e].isLetter()) e++;
            const QString before =
                expr.mid(b + 1, i - b - 1).toLower();
            const QString after =
                expr.mid(i + 1, e - i - 1).toLower();
            if (Parser::tensWords().contains(before)
                    && Parser::smallWords().contains(after)
                    && Parser::smallWords().value(after) >= 1
                    && Parser::smallWords().value(after) <= 9)
                continue;
        }
        int j = i - 1;
        while (j >= 0 && expr[j].isSpace()) --j;
        if (j < 0) continue;
        const QChar prev = expr[j];
        if (!prev.isDigit() && !prev.isLetter() && prev != ')'
                && prev != '%' && prev != '!'
                && prev != QChar(0x00b0))
            continue;
        // Scientific notation sign ("1e-3 km") is not a binary minus.
        if ((prev == 'e' || prev == 'E') && j > 0
                && (expr[j - 1].isDigit() || expr[j - 1] == '.'))
            continue;
        segments.append({sign, expr.mid(segStart, i - segStart).trimmed()});
        sign = (c == '+') ? 1 : -1;
        segStart = i + 1;
    }
    segments.append({sign, expr.mid(segStart).trimmed()});
    QVector<QPair<double, Quantity>> parts;
    bool anyQuantity = false, earlyQuantity = false;
    if (segments.size() >= 2) {
        for (int i = 0; i < segments.size(); ++i) {
            const Quantity q =
                parseQuantityTerm(segments.at(i).second, ctx, depth + 1);
            if (q.matched) anyQuantity = true;
            if (q.ok && i < segments.size() - 1) earlyQuantity = true;
            parts.append({segments.at(i).first, q});
        }
    }
    auto sumParts = [&]() {
        Quantity out;
        out.matched = true;
        for (int i = 0; i < parts.size(); ++i) {
            const Quantity& q = parts.at(i).second;
            if (q.matched && !q.ok
                    && q.kind != QStringLiteral("unknown"))
                return q;
            if (!q.ok) {
                QString label = segments.at(i).second;
                if (label.size() > 14)
                    label = label.left(14) + QStringLiteral("…");
                out.error = QStringLiteral("%1 has no unit").arg(label);
                out.kind = QStringLiteral("nounit");
                return out;
            }
        }
        const UnitRef first = parts.first().second.ref;
        if (first.category == QStringLiteral("Temperature")) {
            out.error = QStringLiteral("temperatures don't add");
            out.kind = QStringLiteral("tempadd");
            return out;
        }
        double sum = 0;
        for (const auto& part : parts) {
            double converted = 0;
            QString err;
            if (!convertValue(part.second.value, part.second.ref, first,
                              converted, err)) {
                out.error = err;
                out.kind = QStringLiteral("incompatible");
                return out;
            }
            sum += part.first * converted;
        }
        out.ok = true;
        out.value = sum;
        out.ref = first;
        return out;
    };
    if (earlyQuantity) return sumParts();
    const Quantity term = parseQuantityTerm(expr, ctx, depth);
    if (term.ok || (term.matched
            && term.kind != QStringLiteral("unknown")))
        return term;
    if (segments.size() >= 2 && anyQuantity) return sumParts();
    return term;
}

Conversion parseConversion(const QString& rawIn, const EvalCtx& ctx,
                           bool explicitContext, int depth) {
    Conversion best;
    if (depth > 4) return best;
    QString expr = rawIn.trimmed();
    static const QRegularExpression convertRe(
        QStringLiteral("^convert\\s+"),
        QRegularExpression::CaseInsensitiveOption);
    const auto convMatch = convertRe.match(expr);
    if (convMatch.hasMatch()) {
        expr = expr.mid(convMatch.capturedLength()).trimmed();
        explicitContext = true;
    }
    static const QRegularExpression connectorRe(
        QStringLiteral("\\s+(?:in|to|into)(?=\\s)|\\s*(?:->|\\x{2192})\\s*"),
        QRegularExpression::CaseInsensitiveOption);
    QVector<QPair<int, int>> splits; // start, length of connector
    auto it = connectorRe.globalMatch(expr);
    while (it.hasNext()) {
        const auto m = it.next();
        splits.append({int(m.capturedStart()), int(m.capturedLength())});
    }
    if (splits.isEmpty()) {
        const Quantity q = parseQuantityExpr(expr, ctx, depth);
        best.matched = q.matched;
        best.ok = q.ok;
        best.value = q.value;
        best.ref = q.ref;
        best.error = q.error;
        best.kind = q.kind;
        return best;
    }
    best.hasConnector = true;
    int bestScore = -1;
    static const QRegularExpression nameRe(
        QStringLiteral("^[A-Za-z][A-Za-z0-9]*$"));
    static const QRegularExpression wordPhraseRe(
        QStringLiteral("^[A-Za-z\\x{00b0}][A-Za-z0-9\\x{00b0}/ ]*$"));
    for (const auto& split : splits) {
        const QString lhs = expr.left(split.first).trimmed();
        QString rhs = expr.mid(split.first + split.second).trimmed();
        if (rhs.endsWith('.')) rhs.chop(1);
        rhs = rhs.trimmed();
        if (lhs.isEmpty() || rhs.isEmpty()) continue;
        UnitRef rhsRef;
        const bool rhsKnown = lookupUnit(rhs, rhsRef);
        const bool rhsCurrency = !rhsKnown && isCurrencyWord(rhs);
        bool rhsWord = !rhsKnown && !rhsCurrency
            && (wordPhraseRe.match(rhs).hasMatch()
                || isCurrencyWord(rhs));
        if (rhsWord) {
            const QStringList words = rhs.toLower().split(' ',
                Qt::SkipEmptyParts);
            if (words.size() > 4 || words.contains(QStringLiteral("in"))
                    || words.contains(QStringLiteral("to"))
                    || words.contains(QStringLiteral("into")))
                rhsWord = false; // chained conversion: later split wins
        }
        Quantity lhsQ = parseQuantityExpr(lhs, ctx, depth);
        if (!lhsQ.ok && depth < 4) {
            const Conversion nested =
                parseConversion(lhs, ctx, explicitContext, depth + 1);
            if (nested.ok) lhsQ = quantityFrom(nested);
            else if (nested.matched && nested.hasConnector
                     && nested.kind != QStringLiteral("unknown"))
                lhsQ = quantityFrom(nested);
        }
        double plainValue = 0;
        QString plainErr;
        const bool plainOk = evalArith(lhs, ctx, plainValue, plainErr);
        const bool plainVar = nameRe.match(lhs).hasMatch()
            && ctx.vars.contains(lhs.toLower()) && !lhsQ.ok;
        // "<arith> <unknown word>": "5 furlong in m", "5 people in room"
        QString unknownWord;
        if (!lhsQ.ok && !plainOk) {
            static const QRegularExpression tailWordRe(
                QStringLiteral("^(.+?)\\s*([A-Za-z\\x{00b0}]"
                               "[A-Za-z\\x{00b0}/]*)$"));
            const auto wm = tailWordRe.match(lhs);
            if (wm.hasMatch()) {
                UnitRef probe;
                const QString word = wm.captured(2);
                double pv = 0;
                QString pe;
                bool prefixHasValue = false;
                for (const QChar c : wm.captured(1))
                    if (c.isDigit()) prefixHasValue = true;
                if (!prefixHasValue
                        && mentionsSpelledNumber(wm.captured(1)))
                    prefixHasValue = true; // "five furlong in m"
                if (!prefixHasValue)
                    for (auto vit = ctx.vars.cbegin();
                         vit != ctx.vars.cend(); ++vit)
                        if (wm.captured(1).toLower().contains(vit.key()))
                            prefixHasValue = true;
                if (prefixHasValue && !lookupUnit(word, probe)
                        && !mentionsSpelledNumber(word)
                        && word.toLower() != QStringLiteral("percent")
                        && !ctx.vars.contains(word.toLower())
                        && evalArith(wm.captured(1).trimmed(), ctx, pv, pe))
                    unknownWord = word;
            }
        }
        Conversion cand;
        cand.matched = true;
        cand.hasConnector = true;
        int score = -1;
        if (lhsQ.ok && rhsKnown) {
            QString err;
            double result = 0;
            if (convertValue(lhsQ.value, lhsQ.ref, rhsRef, result, err)) {
                cand.ok = true;
                cand.value = result;
                cand.ref = rhsRef;
                score = 100;
            } else {
                cand.error = err;
                cand.kind = err.startsWith(QStringLiteral("incompatible"))
                    ? QStringLiteral("incompatible")
                    : QStringLiteral("belowzero");
                score = 95;
            }
        } else if (lhsQ.ok && rhsCurrency) {
            cand.error = QStringLiteral("no currency rates — set a manual rate in Convert");
            cand.kind = QStringLiteral("currency");
            score = 90;
        } else if (lhsQ.ok && rhsWord) {
            cand.error = QStringLiteral("unknown unit: %1").arg(rhs);
            cand.kind = QStringLiteral("unknownunit");
            score = 90;
        } else if (lhsQ.matched && rhsKnown) {
            cand.error = lhsQ.error;
            cand.kind = lhsQ.kind;
            score = 85;
        } else if (lhsQ.matched
                   && lhsQ.kind != QStringLiteral("unknown")) {
            cand.error = lhsQ.error;
            cand.kind = lhsQ.kind;
            score = 84;
        } else if (plainVar && rhsKnown) {
            cand.error = QStringLiteral("%1 has no unit").arg(lhs);
            cand.kind = QStringLiteral("nounit");
            score = 80;
        } else if (plainVar && rhsCurrency) {
            cand.error = QStringLiteral("no currency rates — set a manual rate in Convert");
            cand.kind = QStringLiteral("currency");
            score = 80;
        } else if (plainVar && rhsWord) {
            cand.error = QStringLiteral("unknown unit: %1").arg(rhs);
            cand.kind = QStringLiteral("unknownunit");
            score = 78;
        } else if (!unknownWord.isEmpty()
                   && (rhsKnown || rhsCurrency || rhsWord)) {
            if (isCurrencyWord(unknownWord) || rhsCurrency) {
                cand.error = QStringLiteral("no currency rates — set a manual rate in Convert");
                cand.kind = QStringLiteral("currency");
            } else {
                cand.error =
                    QStringLiteral("unknown unit: %1").arg(unknownWord);
                cand.kind = QStringLiteral("unknownunit");
            }
            score = 76;
        } else if (plainOk && rhsKnown) {
            cand.error = QStringLiteral("missing source unit");
            cand.kind = QStringLiteral("nounit");
            score = 70;
        } else if (plainOk && rhsCurrency) {
            cand.error = QStringLiteral("no currency rates — set a manual rate in Convert");
            cand.kind = QStringLiteral("currency");
            score = 70;
        } else if (explicitContext && rhsKnown
                   && nameRe.match(lhs).hasMatch()) {
            cand.error = QStringLiteral("unknown name: %1")
                             .arg(lhs.toLower());
            cand.kind = QStringLiteral("unknown");
            score = 60;
        }
        if (score > bestScore) {
            bestScore = score;
            best = cand;
        }
    }
    if (bestScore < 0) {
        Conversion none;
        none.hasConnector = true;
        return none;
    }
    return best;
}
// Graph lines with a conversion: "y = x km in mi", "y = x °C in °F".
// Conversion is affine in the value, so sampling rewrites to
// "(prefix) * scale + offset"; the legend keeps the original text.
// Returns 1 = rewritten, -1 = honest error, 0 = not this shape.
int graphQuantityRewrite(const QString& exprIn, QString& rewritten,
                         QString& error) {
    const QString expr = exprIn.trimmed();
    static const QRegularExpression connectorRe(
        QStringLiteral("\\s+(?:in|to|into)(?=\\s)|\\s*(?:->|\\x{2192})\\s*"),
        QRegularExpression::CaseInsensitiveOption);
    auto it = connectorRe.globalMatch(expr);
    bool sawConnector = false;
    while (it.hasNext()) {
        sawConnector = true;
        const auto m = it.next();
        const QString lhs = stripOuterParens(expr.left(m.capturedStart()));
        QString rhs = expr.mid(m.capturedStart() + m.capturedLength())
                          .trimmed();
        if (rhs.endsWith('.')) rhs.chop(1);
        UnitRef rhsRef;
        const bool rhsKnown = lookupUnit(rhs, rhsRef);
        QString prefix;
        UnitRef lhsRef;
        const bool hasUnit = suffixUnitSplit(lhs, prefix, lhsRef);
        if (hasUnit && mentionsGraphX(prefix)) {
            if (!rhsKnown) {
                error = isCurrencyWord(rhs)
                    ? QStringLiteral("no currency rates — set a manual rate in Convert")
                    : QStringLiteral("unknown unit: %1").arg(rhs);
                return -1;
            }
            double offset = 0, one = 0;
            QString err;
            if (!convertValue(0, lhsRef, rhsRef, offset, err)
                    || !convertValue(1, lhsRef, rhsRef, one, err)) {
                error = err;
                return -1;
            }
            rewritten = QStringLiteral("(%1)*%2+%3")
                .arg(prefix, QString::number(one - offset, 'g', 17),
                     QString::number(offset, 'g', 17));
            return 1;
        }
        if (rhsKnown && mentionsGraphX(lhs)) {
            error = QStringLiteral("missing source unit");
            return -1;
        }
    }
    if (!sawConnector) {
        QString prefix;
        UnitRef ref;
        if (suffixUnitSplit(stripOuterParens(expr), prefix, ref)
                && mentionsGraphX(prefix)) {
            rewritten = QStringLiteral("(%1)").arg(prefix);
            return 1;
        }
    }
    return 0;
}
// numi-style date arithmetic, claimed only by these exact anchored
// shapes (whole expression, case-insensitive, optional final "."):
//   today + 30 days | today - 2 weeks | today plus 1 month
//   30 days from today
//   days between 2026-01-01 and 2026-02-01   (ISO dates only)
// Anything else falls through to the ordinary parsers untouched, so
// "30 days in h", "today + 30" and prose keep their old meaning.
// Units: day(s)/week(s) are exact day counts; month(s)/year(s) are
// calendar arithmetic (QDate::addMonths/addYears, so Jan 31 + 1
// month clamps to Feb 28/29). A shape-matching but impossible date
// ("2026-02-30") or an out-of-range result is an honest error, in
// the same spirit as unknown units. "days between" is a magnitude
// (order does not matter), never negative.
struct DateExpr {
    bool matched = false;
    bool ok = false;
    bool isDate = false; // true: date result; false: day count
    QDate date;
    qint64 days = 0;
    QString error;
};
DateExpr parseDateExpr(const QString& raw) {
    const QString s = raw.trimmed();
    static const QString unit =
        QStringLiteral("(days?|weeks?|months?|years?)");
    static const QRegularExpression todayOp(
        QStringLiteral("^today\\s*(\\+|-|") + QChar(0x2212)
            + QStringLiteral("|plus|minus)\\s*(\\d{1,9})\\s*") + unit
            + QStringLiteral("\\.?$"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression fromToday(
        QStringLiteral("^(\\d{1,9})\\s*") + unit
            + QStringLiteral("\\s+from\\s+today\\.?$"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression between(
        QStringLiteral("^days\\s+between\\s+(\\d{4}-\\d{2}-\\d{2})"
                       "\\s+and\\s+(\\d{4}-\\d{2}-\\d{2})\\.?$"),
        QRegularExpression::CaseInsensitiveOption);
    auto shift = [](qint64 n, const QString& u, int sign,
                    DateExpr& r) {
        r.matched = true;
        r.isDate = true;
        // Cap before QDate sees it: beyond ~9999 years every result
        // is out of QDate's range anyway, and addMonths/addYears
        // take int.
        const qint64 cap = u.startsWith(QLatin1Char('y')) ? 10000
            : u.startsWith(QLatin1Char('m')) ? 120000 : 4000000;
        if (n > cap) {
            r.error = QStringLiteral("date is out of range");
            return r;
        }
        const QDate today = QDate::currentDate();
        const int k = int(sign * n);
        r.date = u.startsWith(QLatin1Char('y')) ? today.addYears(k)
            : u.startsWith(QLatin1Char('m')) ? today.addMonths(k)
            : today.addDays(sign * n
                            * (u.startsWith(QLatin1Char('w')) ? 7 : 1));
        if (!r.date.isValid()) {
            r.error = QStringLiteral("date is out of range");
            return r;
        }
        r.ok = true;
        return r;
    };
    if (const auto m = todayOp.match(s); m.hasMatch()) {
        const QString op = m.captured(1).toLower();
        const int sign = (op == QStringLiteral("+")
                          || op == QStringLiteral("plus")) ? 1 : -1;
        DateExpr r;
        return shift(m.captured(2).toLongLong(),
                     m.captured(3).toLower(), sign, r);
    }
    if (const auto m = fromToday.match(s); m.hasMatch()) {
        DateExpr r;
        return shift(m.captured(1).toLongLong(),
                     m.captured(2).toLower(), 1, r);
    }
    if (const auto m = between.match(s); m.hasMatch()) {
        DateExpr r;
        r.matched = true;
        const QDate a = QDate::fromString(m.captured(1), Qt::ISODate);
        const QDate b = QDate::fromString(m.captured(2), Qt::ISODate);
        if (!a.isValid() || !b.isValid()) {
            r.error = QStringLiteral("invalid date: %1")
                          .arg(!a.isValid() ? m.captured(1)
                                            : m.captured(2));
            return r;
        }
        r.ok = true;
        r.days = qAbs(a.daysTo(b));
        return r;
    }
    return DateExpr{};
}
} // namespace

namespace {
// Stored-state normalization (batch343): QSettings is user-editable
// and version-drifted values must not invent state. A stored
// number counts only when it parses as a finite double (junk must
// not become ans=0, "inf"/"nan" must not poison memory/ans).
bool storedFinite(const QVariant& v, double& out) {
    if (!v.isValid()
            || v.typeId() == QMetaType::Bool
            || v.typeId() == QMetaType::QStringList
            || v.typeId() == QMetaType::QVariantList
            || v.typeId() == QMetaType::QVariantMap)
        return false;
    bool ok = false;
    const double d = v.typeId() == QMetaType::QString
        ? v.toString().trimmed().toDouble(&ok) : v.toDouble(&ok);
    if (!ok || !std::isfinite(d)) return false;
    out = d;
    return true;
}
constexpr int kMaxTape = 60; // pushTape's cap, applied on load too
} // namespace

CalcBackend::CalcBackend(QObject* parent) : QObject(parent) {
    QSettings st;
    double stored = 0;
    m_memory = storedFinite(st.value(QStringLiteral("memory")), stored)
        ? stored : 0.0;
    m_hasAns = storedFinite(st.value(QStringLiteral("ans")), stored);
    m_ans = m_hasAns ? stored : 0.0;
    QJsonDocument doc = QJsonDocument::fromJson(
        st.value(QStringLiteral("tape")).toString().toUtf8());
    m_notes = st.value(QStringLiteral("notes")).toString();
    for (const QJsonValue& v : doc.array()) {
        if (m_entries.size() >= kMaxTape) break;
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        if (!o.value("expr").isString() || !o.value("result").isString())
            continue;
        const QString expr = o.value("expr").toString().trimmed();
        const QString result = o.value("result").toString().trimmed();
        // evaluateEx caps expressions at 4096 chars; a longer stored
        // row cannot be one this app produced.
        if (expr.isEmpty() || result.isEmpty()
                || expr.size() > 4096 || result.size() > 4096)
            continue;
        const QString kind = o.value("kind").toString()
                == QStringLiteral("convert")
            ? QStringLiteral("convert") : QStringLiteral("calc");
        m_entries << QVariantMap{{QStringLiteral("expr"), expr},
            {QStringLiteral("result"), result},
            {QStringLiteral("kind"), kind}};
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
    while (m_entries.size() > kMaxTape) m_entries.removeLast();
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
    // Unit conversion in the expression evaluator too: "5 km in mi",
    // "72 F in C", "ans km in m". A connector form is claimed by the
    // conversion parser (honest error for unknown/mixed units); a
    // bare quantity ("5 km") is only tried after plain arithmetic,
    // so ordinary expressions keep their exact old meaning. The
    // result text carries the canonical unit; value/ans stay numeric.
    EvalCtx ctx;
    ctx.degrees = degrees; ctx.ans = m_ans; ctx.hasAns = m_hasAns;
    bool hasLetter = false;
    for (const QChar c : trimmed)
        if (c.isLetter() || c == QChar(0x00b0)) hasLetter = true;
    const Conversion conv = hasLetter
        ? parseConversion(trimmed, ctx, true, 0) : Conversion{};
    auto failWith = [&](const QString& why) {
        if (record) { m_error = why; emit changed(); }
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
            {QStringLiteral("error"), why}});
    };
    auto succeed = [&](double v, const QString& text,
                       const UnitRef& ref) {
        if (record) {
            m_error.clear(); m_ans = v; m_hasAns = true;
            pushTape(trimmed, text, QStringLiteral("calc"));
            save(); emit changed();
        }
        QVariantMap r{{QStringLiteral("ok"), true},
            {QStringLiteral("value"), v}, {QStringLiteral("text"), text}};
        if (ref.valid()) {
            r[QStringLiteral("unit")] = ref.symbol();
            r[QStringLiteral("category")] = ref.category;
        }
        return QVariant(r);
    };
    // Date arithmetic (numi-style): strict anchored shapes only, so
    // no ordinary expression changes meaning. A date result carries
    // the ISO date in text (and a "date" key), its Julian day number
    // in value, and deliberately leaves ans alone — ans stays the
    // last numeric result instead of becoming a Julian day count.
    // "days between …" is a plain number and goes through succeed.
    if (const DateExpr d = parseDateExpr(trimmed); d.matched) {
        if (!d.ok) return failWith(d.error);
        if (!d.isDate)
            return succeed(double(d.days), format(double(d.days)),
                           UnitRef{});
        const QString text = d.date.toString(Qt::ISODate);
        if (record) {
            m_error.clear();
            pushTape(trimmed, text, QStringLiteral("calc"));
            save(); emit changed();
        }
        return QVariant(QVariantMap{{QStringLiteral("ok"), true},
            {QStringLiteral("value"), double(d.date.toJulianDay())},
            {QStringLiteral("text"), text},
            {QStringLiteral("date"), text}});
    }
    if (conv.hasConnector && conv.matched) {
        if (!conv.ok) return failWith(conv.error);
        return succeed(conv.value,
                       format(conv.value) + QLatin1Char(' ')
                           + conv.ref.symbol(),
                       conv.ref);
    }
    Parser p; p.s = e; p.degrees = degrees; p.ans = m_ans; p.hasAns = m_hasAns;
    double v = p.expr(); p.ws();
    if (p.ok && p.i != e.size()) p.fail(QStringLiteral("unexpected trailing characters"));
    if (p.ok && !std::isfinite(v)) p.fail(QStringLiteral("result is out of range"));
    if (!p.ok) {
        if (!conv.hasConnector && conv.matched && conv.ok)
            return succeed(conv.value,
                           format(conv.value) + QLatin1Char(' ')
                               + conv.ref.symbol(),
                           conv.ref);
        if (!conv.hasConnector && conv.matched
                && conv.kind != QStringLiteral("unknown"))
            return failWith(conv.error);
        return failWith(p.why);
    }
    return succeed(v, format(v), UnitRef{});
}
QVariantMap CalcBackend::processNotes(const QString& text, bool degrees,
                                      double xmin, double xmax,
                                      bool wantGraph) {
    if (!std::isfinite(xmin) || !std::isfinite(xmax) || xmax <= xmin) {
        xmin = -10; xmax = 10;
    }
    struct RawSeries { QString label, expr, sampleExpr;
                       QVector<QPair<double, double>> pts; };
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
        {"ceil", true}, {"round", true},
        // conversion syntax keywords, not variable names
        {"in", true}, {"to", true}, {"into", true}, {"convert", true}};
    QHash<QString, double> vars;
    QHash<QString, UnitRef> varUnits; // quantity variables ("trip = 5 km")
    QStringList out;
    for (const QString& line : text.split('\n')) {
        const QString t = line.trimmed();
        QString answer;
        if (!t.isEmpty() && t.size() <= 4096) {
            QString gLabel, gExpr;
            if (graphExprOf(t, vars, gLabel, gExpr)) {
                // "y = x km in mi" / "y = x °C in °F": conversion is
                // affine, so sampling uses the rewritten arithmetic
                // while the legend keeps the line as written. Mixed
                // or unknown units on a graph line error honestly.
                QString rewritten, graphErr;
                const int gr = graphQuantityRewrite(gExpr, rewritten,
                                                    graphErr);
                if (gr < 0) {
                    out << QStringLiteral("⚠ ") + graphErr;
                    continue;
                }
                const QString sampleExpr = gr > 0 ? rewritten : gExpr;
                if (graphValid(sampleExpr, degrees, vars, m_ans,
                               m_hasAns)) {
                answer = QStringLiteral("Graph");
                ++graphTotal;
                if (wantGraph && rawSeries.size() < 6) {
                    RawSeries rs{gLabel, gExpr, sampleExpr, {}};
                    const int samples = 241;
                    for (int k = 0; k < samples; ++k) {
                        const double x = xmin + (xmax - xmin) * k
                            / (samples - 1);
                        double y = 0;
                        const bool ok = evalAtX(sampleExpr, degrees, vars,
                                                m_ans, m_hasAns, x, y);
                        rs.pts.append({x, ok ? y
                            : std::numeric_limits<double>::quiet_NaN()});
                    }
                    rawSeries.append(rs);
                }
                out << answer;
                continue;
                }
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
            if (!hasDigitOrVar) {
                // Word-boundary variable / constant mention, so a
                // prose line containing "rent" inside another word
                // does not become a calculation.
                const QString lower = expr.toLower();
                static const QStringList constants{
                    QStringLiteral("ans"), QStringLiteral("pi"),
                    QStringLiteral("tau"), QStringLiteral("phi")};
                for (const QString& name : constants)
                    if (QRegularExpression(QStringLiteral("\\b") + name
                            + QStringLiteral("\\b")).match(lower).hasMatch())
                        hasDigitOrVar = true;
                for (auto it = vars.cbegin(); it != vars.cend(); ++it)
                    if (QRegularExpression(QStringLiteral("\\b") + it.key()
                            + QStringLiteral("\\b")).match(lower).hasMatch())
                        hasDigitOrVar = true;
                // Spelled-out numbers calculate without a digit
                // ("five km in miles"); a line that then fails to
                // parse stays a note, as prose with a number word
                // ("I have five apples") must.
                if (mentionsSpelledNumber(expr))
                    hasDigitOrVar = true;
            }
            if (!expr.isEmpty() && hasDigitOrVar) {
                EvalCtx ctx;
                ctx.degrees = degrees; ctx.ans = m_ans;
                ctx.hasAns = m_hasAns; ctx.vars = vars;
                ctx.varUnits = varUnits;
                auto assignValue = [&](double v, const UnitRef& ref) {
                    if (assign.isEmpty()) return;
                    vars.insert(assign, v);
                    if (ref.valid()) varUnits.insert(assign, ref);
                    else varUnits.remove(assign);
                };
                const QString exprLower = expr.toLower();
                // Date arithmetic (numi-style), strict anchored
                // shapes only. A variable named "today" wins over
                // the keyword, exactly as a variable named "five"
                // wins over the number word, so old notes keep
                // their meaning.
                const DateExpr date =
                    vars.contains(QStringLiteral("today"))
                        ? DateExpr{} : parseDateExpr(expr);
                if (date.matched) {
                    if (!date.ok) {
                        answer = QStringLiteral("⚠ ") + date.error;
                    } else if (date.isDate) {
                        // A date has no numeric value to assign to
                        // a variable; the line still answers and
                        // any previous value of the name is left
                        // untouched.
                        answer = QStringLiteral("= ")
                            + date.date.toString(Qt::ISODate);
                    } else {
                        assignValue(double(date.days), UnitRef{});
                        answer = QStringLiteral("= ")
                            + format(double(date.days));
                    }
                } else if (varUnits.contains(exprLower)
                        && vars.contains(exprLower)) {
                    // A quantity variable on its own line (or copied
                    // to another name) keeps its unit visible.
                    const double v = vars.value(exprLower);
                    const UnitRef ref = varUnits.value(exprLower);
                    assignValue(v, ref);
                    answer = QStringLiteral("= ") + format(v)
                        + QLatin1Char(' ') + ref.symbol();
                } else {
                    // Unit conversion inside Math Notes: "5 km in mi",
                    // "72 F in C", "trip = 5 km" then "trip in mi",
                    // "5 km + 500 m in m". Same exact factor table as
                    // Convert mode. Unknown / cross-category units
                    // and currency without a manual rate answer with an
                    // honest error and assign nothing; a line that is
                    // not shaped like a conversion stays a note.
                    const Conversion conv = parseConversion(
                        expr, ctx, !assign.isEmpty(), 0);
                    if (conv.hasConnector) {
                        if (conv.matched && conv.ok) {
                            assignValue(conv.value, conv.ref);
                            answer = QStringLiteral("= ")
                                + format(conv.value) + QLatin1Char(' ')
                                + conv.ref.symbol();
                        } else if (conv.matched) {
                            answer = QStringLiteral("⚠ ") + conv.error;
                        }
                    } else {
                        // Plain arithmetic first, so a variable named
                        // like a unit ("h = 2" then "3h" = 6) keeps
                        // its meaning; bare quantities ("5 km",
                        // "5 km + 500 m") are claimed only when the
                        // plain parse fails.
                        Parser p;
                        p.s = expr; p.degrees = degrees;
                        p.ans = m_ans; p.hasAns = m_hasAns; p.vars = vars;
                        const double v = p.expr(); p.ws();
                        if (p.ok && p.i == expr.size()
                                && std::isfinite(v)) {
                            assignValue(v, UnitRef{});
                            answer = QStringLiteral("= ") + format(v);
                        } else if (conv.matched && conv.ok) {
                            assignValue(conv.value, conv.ref);
                            answer = QStringLiteral("= ")
                                + format(conv.value) + QLatin1Char(' ')
                                + conv.ref.symbol();
                        } else if (conv.matched
                                   && conv.kind
                                       != QStringLiteral("unknown")) {
                            answer = QStringLiteral("⚠ ") + conv.error;
                        }
                    }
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
void CalcBackend::memoryClear() {
    m_memory = 0; m_error.clear(); save(); emit changed();
}
// Backend batch904: MS/M+/M- accepted any double, so an RPN
// Infinity (10 enter 400 ^) stored verbatim, or 1e308 added to a
// stored 1e308, turned memory into inf/NaN, persisted it, showed
// "M --", and MR inserted the unparseable "(Infinity)".
// Refuse a non-finite next value, keeping the previous memory.
bool CalcBackend::applyMemory(double next) {
    if (!std::isfinite(next)) {
        m_error = QStringLiteral("memory result is out of range");
        emit changed();
        return false;
    }
    m_memory = next;
    m_error.clear();
    save();
    emit changed();
    return true;
}
bool CalcBackend::memoryStore(double v) { return applyMemory(v); }
bool CalcBackend::memoryAdd(double v) { return applyMemory(m_memory + v); }
bool CalcBackend::memorySubtract(double v) {
    return applyMemory(m_memory - v);
}
void CalcBackend::clearTape() { m_entries.clear(); save(); emit changed(); }
void CalcBackend::removeTape(int index) {
    if (index >= 0 && index < m_entries.size()) {
        m_entries.removeAt(index); save(); emit changed(); } }
QStringList CalcBackend::categories() const {
    return {QStringLiteral("Length"), QStringLiteral("Mass"),
            QStringLiteral("Temperature"), QStringLiteral("Volume"),
            QStringLiteral("Area"), QStringLiteral("Speed"), QStringLiteral("Time"),
            QStringLiteral("Data"), QStringLiteral("Pressure"),
            QStringLiteral("Energy"), QStringLiteral("Power"), QStringLiteral("Angle"),
            QStringLiteral("Currency")};
}
QStringList CalcBackend::units(const QString& category) const {
    QStringList out;
    if (category == QStringLiteral("Currency")) {
        for (const Currency& c : currencies()) out << c.code;
        return out;
    }
    for (const Unit& u : table().value(category)) out << u.symbol;
    return out;
}
QString CalcBackend::unitName(const QString& category, const QString& unit) const {
    if (category == QStringLiteral("Currency"))
        for (const Currency& c : currencies())
            if (c.code == unit) return c.name;
    for (const Unit& u : table().value(category))
        if (u.symbol == unit) return u.name;
    return unit;
}
QStringList CalcBackend::currencyCodes() const {
    return units(QStringLiteral("Currency"));
}
QVariantMap CalcBackend::currencyRates() const {
    QVariantMap out;
    const QHash<QString, double> rates = manualRates();
    for (auto it = rates.cbegin(); it != rates.cend(); ++it)
        out.insert(it.key(), it.value());
    return out;
}
bool CalcBackend::setCurrencyRate(const QString& codeIn, double rate) {
    const QString code = codeIn.trimmed().toUpper();
    if (code == QStringLiteral("USD") || !isCurrencyCode(code)
            || !std::isfinite(rate) || rate <= 0)
        return false; // USD is the base; nothing saved on refusal
    QHash<QString, double> rates = manualRates();
    rates.insert(code, rate);
    if (!saveManualRates(rates)) return false;
    emit changed();
    return true;
}
bool CalcBackend::clearCurrencyRate(const QString& codeIn) {
    const QString code = codeIn.trimmed().toUpper();
    QHash<QString, double> rates = manualRates();
    if (!rates.remove(code)) return false;
    if (!saveManualRates(rates)) return false;
    emit changed();
    return true;
}
QString CalcBackend::currencyRatesUpdated() const {
    if (manualRates().isEmpty()) return QString();
    QSettings st;
    const QDateTime when = QDateTime::fromString(
        st.value(QStringLiteral("currency/ratesUpdated")).toString(),
        Qt::ISODate);
    return when.isValid()
        ? when.toString(QStringLiteral("d MMM yyyy")) : QString();
}
QVariant CalcBackend::convertEx(double value, const QString& category,
                                const QString& from, const QString& to, bool record) {
    auto bad = [&](const QString& w) {
        if (record) { m_error = w; emit changed(); }
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
            {QStringLiteral("error"), w}}); };
    QVector<Unit> us = table().value(category);
    if (category == QStringLiteral("Currency")) {
        // Same-code is identity even before any rate is saved;
        // anything else needs a manual rate for each non-USD side,
        // refused by name rather than converted at a guessed rate.
        if (from != to) {
            for (const QString& code : {from, to}) {
                double rate = 0;
                if (isCurrencyCode(code)
                        && !currencyActive(code, rate))
                    return bad(QStringLiteral(
                        "no manual rate for %1 — save one below "
                        "(1 USD = ? %1); rates are never fetched")
                        .arg(code));
            }
        }
        for (const Currency& c : currencies()) {
            double rate = 1.0;
            currencyActive(c.code, rate);
            us.append({c.code, c.name, 1.0L / rate});
        }
    }
    const Unit *fu = nullptr, *tu = nullptr;
    for (const Unit& u : us) {
        if (u.symbol == from) fu = &u;
        if (u.symbol == to) tu = &u;
    }
    if (!fu || !tu) return bad(QStringLiteral("unknown category or unit"));
    double result = 0;
    QString convErr;
    if (!convertValue(value, UnitRef{category, fu}, UnitRef{category, tu},
                      result, convErr))
        return bad(convErr); // e.g. below absolute zero, never faked
    QString text = QStringLiteral("%1 %2 = %3 %4").arg(format(value), from,
                                                       format(result), to);
    const long double oneWide =
        category == QStringLiteral("Temperature")
            ? fromCelsius(toCelsius<long double>(1, from), to)
            : fu->factor / tu->factor;
    const double one =
        oneWide > std::numeric_limits<double>::max()
            ? std::numeric_limits<double>::infinity()
            : static_cast<double>(oneWide);
    QString formula = category == QStringLiteral("Temperature")
        ? QStringLiteral("affine scale — offset and ratio both apply")
        : QStringLiteral("1 %1 = %2 %3").arg(from, format(one), to);
    if (category == QStringLiteral("Currency") && from != to)
        formula += QStringLiteral(" · your manual rate");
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
QString CalcBackend::graphExportPath() const {
    QString dir = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    if (dir.isEmpty()) dir = QDir::homePath() + QStringLiteral("/Documents");
    if (!QDir().mkpath(dir)) return QString();
    for (int n = 1; n < 1000; ++n) {
        const QString name = n == 1
            ? QStringLiteral("Calculator Graph.png")
            : QStringLiteral("Calculator Graph %1.png").arg(n);
        const QString path = QDir(dir).filePath(name);
        if (!QFileInfo::exists(path)) return path;
    }
    return QString();
}
QString CalcBackend::clipboardText() const {
    QClipboard* clip = QGuiApplication::clipboard();
    return clip ? clip->text() : QString();
}
