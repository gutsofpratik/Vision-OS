#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <cmath>
#include <functional>

SpreadsheetBackend::SpreadsheetBackend(QObject* parent) : QObject(parent) {}

namespace {
struct Grid {
    QStringList raw; int cols = 0; int rows = 0;
    QVector<int> state; // 0 unseen, 1 visiting, 2 done
    QVector<double> values; QVector<QString> errors; QVector<bool> numeric;
    double cellValue(int idx, QString& err) {
        if (idx < 0 || idx >= raw.size()) { err = QStringLiteral("#REF"); return 0; }
        if (state[idx] == 1) { err = QStringLiteral("#CIRC"); return 0; }
        if (state[idx] == 2) { err = errors[idx]; return values[idx]; }
        state[idx] = 1;
        QString s = raw[idx].trimmed();
        double v = 0; QString e;
        if (s.isEmpty()) { numeric[idx] = false; }
        else if (s.startsWith(QLatin1Char('='))) {
            struct Parser {
                Grid& g; QString s; int pos = 0; QString err;
                void skip() { while (pos < s.size() && s[pos].isSpace()) ++pos; }
                bool eat(QChar c) { skip(); if (pos < s.size() && s[pos] == c) { ++pos; return true; } return false; }
                bool cellRef(int& idx) {
                    skip(); int save = pos; int col = 0; bool any = false;
                    while (pos < s.size() && s[pos].isLetter()) {
                        col = col * 26 + (s[pos].toUpper().unicode() - 'A' + 1); ++pos; any = true;
                    }
                    int row = 0; bool digits = false;
                    while (pos < s.size() && s[pos].isDigit()) {
                        row = row * 10 + s[pos].digitValue(); ++pos; digits = true;
                    }
                    if (!any || !digits) { pos = save; return false; }
                    if (col < 1 || col > g.cols || row < 1 || row > g.rows) {
                        err = QStringLiteral("#REF"); idx = -1; return true;
                    }
                    idx = (row - 1) * g.cols + (col - 1); return true;
                }
                double expr() {
                    double v = term();
                    while (err.isEmpty()) {
                        if (eat(QLatin1Char('+'))) v += term();
                        else if (eat(QLatin1Char('-'))) v -= term();
                        else break;
                    }
                    return v;
                }
                double term() {
                    double v = factor();
                    while (err.isEmpty()) {
                        if (eat(QLatin1Char('*'))) v *= factor();
                        else if (eat(QLatin1Char('/'))) {
                            double d = factor();
                            if (err.isEmpty() && d == 0) err = QStringLiteral("#DIV/0");
                            else v /= d;
                        } else break;
                    }
                    return v;
                }
                double factor() {
                    skip();
                    if (eat(QLatin1Char('-'))) return -factor();
                    if (eat(QLatin1Char('+'))) return factor();
                    if (eat(QLatin1Char('('))) {
                        double v = expr();
                        if (!eat(QLatin1Char(')'))) err = QStringLiteral("#ERR");
                        return v;
                    }
                    // Function call?
                    int save = pos; QString name;
                    while (pos < s.size() && s[pos].isLetter()) name += s[pos++];
                    QString up = name.toUpper();
                    if ((up == QStringLiteral("SUM") || up == QStringLiteral("AVERAGE")
                         || up == QStringLiteral("MIN") || up == QStringLiteral("MAX")
                         || up == QStringLiteral("COUNT")) && eat(QLatin1Char('('))) {
                        QVector<double> vals;
                        int a = -1, b = -1; int save2 = pos;
                        if (cellRef(a) && eat(QLatin1Char(':')) && cellRef(b)) {
                            if (!err.isEmpty()) return 0;
                            int r1 = a / g.cols, c1 = a % g.cols;
                            int r2 = b / g.cols, c2 = b % g.cols;
                            for (int r = qMin(r1, r2); r <= qMax(r1, r2); ++r)
                                for (int c = qMin(c1, c2); c <= qMax(c1, c2); ++c) {
                                    int i = r * g.cols + c; QString ce;
                                    double cv = g.cellValue(i, ce);
                                    if (!ce.isEmpty()) { err = ce; return 0; }
                                    if (g.numeric[i] || !g.raw[i].trimmed().isEmpty()) vals << cv;
                                    else if (up == QStringLiteral("SUM")) vals << 0;
                                }
                        } else {
                            pos = save2; err.clear();
                            vals << expr();
                            while (eat(QLatin1Char(',')) || eat(QLatin1Char(';'))) vals << expr();
                        }
                        if (!eat(QLatin1Char(')'))) { err = QStringLiteral("#ERR"); return 0; }
                        if (up == QStringLiteral("COUNT")) return vals.size();
                        if (vals.isEmpty()) return 0;
                        double acc = vals[0];
                        if (up == QStringLiteral("SUM") || up == QStringLiteral("AVERAGE")) {
                            acc = 0; for (double x : vals) acc += x;
                            if (up == QStringLiteral("AVERAGE")) acc /= vals.size();
                        } else if (up == QStringLiteral("MIN")) {
                            for (double x : vals) acc = qMin(acc, x);
                        } else { for (double x : vals) acc = qMax(acc, x); }
                        return acc;
                    }
                    pos = save;
                    int idx = -1;
                    if (cellRef(idx)) {
                        if (!err.isEmpty()) return 0;
                        QString ce; double cv = g.cellValue(idx, ce);
                        if (!ce.isEmpty()) { err = ce; return 0; }
                        if (!g.numeric[idx] && !g.raw[idx].trimmed().isEmpty()
                            && !g.raw[idx].trimmed().startsWith(QLatin1Char('='))) {
                            err = QStringLiteral("#VALUE"); return 0;
                        }
                        return cv;
                    }
                    // Number literal
                    int start = pos;
                    while (pos < s.size() && (s[pos].isDigit() || s[pos] == QLatin1Char('.'))) ++pos;
                    bool ok = false;
                    double v = s.mid(start, pos - start).toDouble(&ok);
                    if (!ok) err = QStringLiteral("#ERR");
                    return v;
                }
            };
            Parser p{*this, s.mid(1), 0, QString()};
            v = p.expr(); p.skip();
            if (p.err.isEmpty() && p.pos != p.s.size()) p.err = QStringLiteral("#ERR");
            e = p.err; numeric[idx] = e.isEmpty();
        } else {
            bool ok = false; v = s.toDouble(&ok);
            numeric[idx] = ok;
            if (!ok) v = 0;
        }
        values[idx] = v; errors[idx] = e; state[idx] = 2;
        err = e; return v;
    }
};
QString formatNum(double v) {
