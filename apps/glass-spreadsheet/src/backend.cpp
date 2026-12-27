#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QClipboard>
#include <QGuiApplication>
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
                    // Backend batch683: references are ASCII
                    // A-Z + 0-9, accumulated saturating in
                    // qint64. The old plain-int col/row wrapped
                    // past INT_MAX (signed overflow), so
                    // =A4294967297 silently read A1 instead of
                    // #REF; isLetter/isDigit also let non-ASCII
                    // lookalikes in (=A<arabic-1> read A1).
                    // Keep consuming the whole reference so a
                    // huge one still parses as one #REF.
                    skip(); int save = pos; qint64 col = 0; bool any = false;
                    // Backend batch909: absolute/mixed refs ($A$1,
                    // $A1, A$1) are the standard spelling other
                    // spreadsheets write; anchors only matter when
                    // filling/copying, which this grid does not do,
                    // so accept and ignore one $ before the column
                    // and one before the row. A second $ or a $
                    // with no column/row still fails below and the
                    // caller reports #ERR, never a guessed cell.
                    if (pos < s.size() && s[pos] == QLatin1Char('$'))
                        ++pos;
                    while (pos < s.size()
                           && ((s[pos] >= QLatin1Char('A')
                                && s[pos] <= QLatin1Char('Z'))
                               || (s[pos] >= QLatin1Char('a')
                                   && s[pos] <= QLatin1Char('z')))) {
                        if (col <= INT_MAX)
                            col = col * 26
                                + (s[pos].toUpper().unicode() - 'A' + 1);
                        ++pos; any = true;
                    }
                    if (pos < s.size() && s[pos] == QLatin1Char('$'))
                        ++pos;
                    qint64 row = 0; bool digits = false;
                    while (pos < s.size() && s[pos] >= QLatin1Char('0')
                           && s[pos] <= QLatin1Char('9')) {
                        if (row <= INT_MAX)
                            row = row * 10 + (s[pos].unicode() - '0');
                        ++pos; digits = true;
                    }
                    if (!any || !digits) { pos = save; return false; }
                    if (col < 1 || col > g.cols || row < 1 || row > g.rows) {
                        err = QStringLiteral("#REF"); idx = -1; return true;
                    }
                    idx = int((row - 1) * g.cols + (col - 1)); return true;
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
                // F8: percent postfix on any factor: =50%, =A1%, =(1+1)%.
                double pct(double v) { while (err.isEmpty() && eat(QLatin1Char('%'))) v /= 100.0; return v; }
                // Backend batch1128: ^ was missing entirely, so
                // =2^3 / =A1^2 / =SUM(A1:B1)^2 all read #ERR.
                // Excel/Sheets grammar: ^ binds tighter than
                // * / + -, unary minus binds tighter than ^
                // (=-2^2 is 4, factor() already ate the sign),
                // and ^ is left-associative (=2^3^2 is 64).
                // Percent stays postfix on base and exponent
                // (=50%^2 is 0.25, =2^50% is sqrt(2)). A
                // non-finite power is #ERR here, not masked by
                // a later ^0 or MIN().
                double power() {
                    double v = pct(factor());
                    while (err.isEmpty() && eat(QLatin1Char('^'))) {
                        const double e = pct(factor());
                        if (!err.isEmpty()) break;
                        v = std::pow(v, e);
                        if (!std::isfinite(v))
                            err = QStringLiteral("#ERR");
                    }
                    return v;
                }
                double term() {
                    double v = power();
                    while (err.isEmpty()) {
                        if (eat(QLatin1Char('*'))) v *= power();
                        else if (eat(QLatin1Char('/'))) {
                            double d = power();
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
                    double v = primary();
                    // Backend batch1093: percent is a postfix
                    // /100 on any primary (literal, cell ref,
                    // parenthesised, function call), repeated
                    // included -- =50%, =A1%, =(20+30)% and
                    // =SUM(A1:B1)% all read #ERR before, though
                    // testing589 F8 flagged percent literals.
                    // Sheet grammar, not Calculator's: 200+10%
                    // is 200.1, never percent-of-base. An error
                    // primary keeps its error (% not consumed).
                    while (err.isEmpty() && eat(QLatin1Char('%')))
                        v /= 100.0;
                    return v;
                }
                double primary() {
                    skip();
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
                         || up == QStringLiteral("COUNT")
                         || up == QStringLiteral("COUNTA")) && eat(QLatin1Char('('))) {
                        QVector<double> vals;
                        // Backend batch899: each argument may be a
                        // range or an expression, mixed freely --
                        // SUM(A1:B2,C1), SUM(C1,A1:B2) and
                        // SUM(A1:A2,B1:B2) are standard spreadsheet
                        // grammar, but the old either/or shape (one
                        // range XOR a comma list) made every mixed
                        // form #ERR. Single-range and scalar-list
                        // semantics below are unchanged.
                        bool moreArgs = true;
                        while (moreArgs) {
                            int a = -1, b = -1; int save2 = pos;
                            if (cellRef(a) && eat(QLatin1Char(':'))) {
                                if (!cellRef(b)) {
                                    if (err.isEmpty())
                                        err = QStringLiteral("#ERR");
                                    return 0;
                                }
                                if (!err.isEmpty()) return 0;
                                int r1 = a / g.cols, c1 = a % g.cols;
                                int r2 = b / g.cols, c2 = b % g.cols;
                                for (int r = qMin(r1, r2); r <= qMax(r1, r2); ++r)
                                    for (int c = qMin(c1, c2); c <= qMax(c1, c2); ++c) {
                                        int i = r * g.cols + c; QString ce;
                                        double cv = g.cellValue(i, ce);
                                        if (!ce.isEmpty()) { err = ce; return 0; }
                                        // Frontend batch592 (F8): COUNT
                                        // counts numbers only (text was
                                        // counted -- that is COUNTA);
                                        // COUNTA counts non-empty;
                                        // SUM/AVERAGE/MIN/MAX aggregate
                                        // numeric cells only.
                                        if (up == QStringLiteral("COUNTA")) {
                                            if (!g.raw[i].trimmed().isEmpty()) vals << 1;
                                        } else if (g.numeric[i]) vals << cv;
                                    }
                            } else if ([&] {
                                // Backend batch1198: a bare cell
                                // reference argument follows range
                                // semantics, not expression
                                // semantics. Evaluated as an
                                // expression, an empty cell counted
                                // as numeric 0 (COUNT(C1)=1,
                                // AVERAGE(A1,C1) halved,
                                // COUNTA(C1)=1) and a label cell
                                // made SUM/COUNT/COUNTA #VALUE,
                                // while the same cells in a range
                                // are ignored (COUNTA: counted when
                                // non-empty). Only a reference
                                // immediately followed by , ; or )
                                // is bare; C1+0 stays an expression
                                // and still counts / #VALUEs.
                                pos = save2; err.clear();
                                int idx = -1;
                                if (!cellRef(idx)) return false;
                                const int afterRef = pos;
                                skip();
                                if (pos >= s.size()
                                    || (s[pos] != QLatin1Char(',')
                                        && s[pos] != QLatin1Char(';')
                                        && s[pos] != QLatin1Char(')'))) {
                                    pos = save2; err.clear();
                                    return false;
                                }
                                pos = afterRef;
                                if (!err.isEmpty()) return true;
                                QString ce;
                                const double cv =
                                    g.cellValue(idx, ce);
                                if (!ce.isEmpty()) { err = ce; return true; }
                                if (up == QStringLiteral("COUNTA")) {
                                    if (!g.raw[idx].trimmed().isEmpty())
                                        vals << 1;
                                } else if (g.numeric[idx]) vals << cv;
                                return true;
                            }()) {
                                if (!err.isEmpty()) return 0;
                            } else {
                                pos = save2; err.clear();
                                vals << expr();
                                if (!err.isEmpty()) return 0;
                            }
                            moreArgs = eat(QLatin1Char(','))
                                || eat(QLatin1Char(';'));
                        }
                        if (!eat(QLatin1Char(')'))) { err = QStringLiteral("#ERR"); return 0; }
                        if (up == QStringLiteral("COUNT")
                            || up == QStringLiteral("COUNTA")) return vals.size();
                        if (vals.isEmpty()) {
                            // F8: MIN/MAX/AVERAGE over no numbers is
                            // not silently 0 (looked like real data).
                            if (up != QStringLiteral("SUM"))
                                err = up == QStringLiteral("AVERAGE")
                                    ? QStringLiteral("#DIV/0")
                                    : QStringLiteral("#VALUE");
                            return 0;
                        }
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
                    // F8: exponent literal =1e3 (plain cell already parsed it).
                    if (pos < s.size() && (s[pos] == QLatin1Char('e') || s[pos] == QLatin1Char('E'))) {
                        int epos = pos + 1;
                        if (epos < s.size() && (s[epos] == QLatin1Char('+')
                                                || s[epos] == QLatin1Char('-'))) ++epos;
                        if (epos < s.size() && s[epos].isDigit()) {
                            pos = epos;
                            while (pos < s.size() && s[pos].isDigit()) ++pos;
                        }
                    }
                    bool ok = false;
                    double v = s.mid(start, pos - start).toDouble(&ok);
                    // Backend batch413: a non-finite literal must not
                    // slip past MIN/MAX masking as a usable number.
                    if (!ok || !std::isfinite(v)) err = QStringLiteral("#ERR");
                    return v;
                }
            };
            Parser p{*this, s.mid(1), 0, QString()};
            v = p.expr(); p.skip();
            if (p.err.isEmpty() && p.pos != p.s.size()) p.err = QStringLiteral("#ERR");
            e = p.err;
            // Backend batch413: overflow (1e308*1e308) or inf-inf
            // displayed raw "inf"/"nan" as if numeric and propagated
            // to dependents. A non-finite result is #ERR, the
            // existing error vocabulary.
            if (e.isEmpty() && !std::isfinite(v)) e = QStringLiteral("#ERR");
            numeric[idx] = e.isEmpty();
        } else {
            bool ok = false; v = s.toDouble(&ok);
            // Backend batch1093: a plain "50%" cell is the
            // number 0.5, not a label -- referencing it read
            // #VALUE and ranges counted it as 0. One trailing
            // % only: "50%%"/"abc%"/"inf%" stay labels below.
            if (!ok && s.endsWith(QLatin1Char('%'))) {
                const double pv =
                    s.left(s.size() - 1).trimmed().toDouble(&ok);
                if (ok) v = pv / 100.0;
            }
            // Backend batch413: "inf"/"nan"/"-inf" parse as doubles
            // in Qt, so they counted as numeric and references
            // propagated them. They are text labels (#VALUE on
            // reference, like any other label).
            numeric[idx] = ok && std::isfinite(v);
            if (!numeric[idx]) v = 0;
        }
        values[idx] = v; errors[idx] = e; state[idx] = 2;
        err = e; return v;
    }
};
QString formatNum(double v) {
    if (!std::isfinite(v)) return QStringLiteral("#ERR");
    // Backend batch778: only an exact integer displays as one.
    // The old within-1e-9 test showed a real nonzero cell
    // (0.0000000001, =1/3000000000) as "0" while dependents
    // still computed with the true value. The 'g' display
    // below already rounds float noise (0.1+0.2 -> 0.3) and
    // keeps tiny values scientific, like large ones (5e+307).
    if (v == std::round(v) && std::abs(v) < 1e15)
        return QString::number(qint64(v));
    return QString::number(v, 'g', 10);
}
QString expandPath(const QString& path) {
    QString p = path.trimmed();
    QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    if (p == QStringLiteral("~")) return home;
    if (p.startsWith(QStringLiteral("~/"))) p = home + p.mid(1);
    return QDir::cleanPath(p);
}
} // namespace

QStringList SpreadsheetBackend::compute(const QVariantList& cells, int cols, int rows) const {
    Grid g; g.cols = cols; g.rows = rows;
    for (int i = 0; i < cols * rows; ++i)
        g.raw << (i < cells.size() ? cells[i].toString() : QString());
    g.state = QVector<int>(g.raw.size(), 0);
    g.values = QVector<double>(g.raw.size(), 0);
    g.errors = QVector<QString>(g.raw.size());
    g.numeric = QVector<bool>(g.raw.size(), false);
    QStringList out;
    for (int i = 0; i < g.raw.size(); ++i) {
        QString err; double v = g.cellValue(i, err);
        QString s = g.raw[i].trimmed();
        if (!err.isEmpty()) out << err;
        else if (s.startsWith(QLatin1Char('=')) || g.numeric[i]) out << formatNum(v);
        else out << g.raw[i];
    }
    return out;
}

QVariant SpreadsheetBackend::saveFile(const QString& path, const QVariantList& cells,
                                         int cols, int rows) const {
    QString p = expandPath(path);
    if (p.isEmpty())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Type a path first, e.g. ~/Documents/sheet.csv or .json")}};
    if (!p.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)
        && !p.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive))
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"),
                 QStringLiteral("Use a .csv or .json path so the format is explicit.")}};
    if (!QFileInfo(p).absoluteDir().exists())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Folder does not exist: ")
                    + QFileInfo(p).absolutePath()}};
    QByteArray data;
    if (p.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) {
        QJsonArray arr;
        for (int i = 0; i < cols * rows; ++i)
            arr << (i < cells.size() ? cells[i].toString() : QString());
        data = QJsonDocument(QJsonObject{{QStringLiteral("cols"), cols},
            {QStringLiteral("rows"), rows}, {QStringLiteral("cells"), arr}}).toJson();
    } else {
        QStringList lines;
        for (int r = 0; r < rows; ++r) {
            QStringList fields;
            for (int c = 0; c < cols; ++c) {
                int i = r * cols + c;
                QString v = i < cells.size() ? cells[i].toString() : QString();
                if (v.contains(QLatin1Char(',')) || v.contains(QLatin1Char('"'))
                    || v.contains(QLatin1Char('\n')))
                    v = QLatin1Char('"') + v.replace(QLatin1Char('"'), QStringLiteral("\"\""))
                        + QLatin1Char('"');
                fields << v;
            }
            // Trim trailing empty rows from the file.
            bool allEmpty = true;
            for (const QString& f : fields) if (!f.isEmpty()) allEmpty = false;
            if (!allEmpty || r == 0) lines << fields.join(QLatin1Char(','));
            else lines << QString();
        }
        while (lines.size() > 1 && lines.last().isEmpty()) lines.removeLast();
        data = lines.join(QLatin1Char('\n')).toUtf8() + '\n';
    }
    QSaveFile f(p);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Could not write ") + p}};
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("error"), QString()}};
}

QVariant SpreadsheetBackend::loadFile(const QString& path, int cols, int rows) const {
    QString p = expandPath(path);
    // Security batch116: the grid is only 12x20, but this readAll()ed
    // the whole file (and built a full CSV grid) before truncating --
    // a huge shared/downloaded sheet OOMs the app, and a sheet path
    // symlinked to /dev/zero never finishes reading. Same 2 MB cap
    // as the Writer/Code editors; regular files only, bounded read
    // so a file growing after the size check still cannot run away.
    constexpr qint64 kMaxSheetBytes = 2 * 1024 * 1024;
    QFileInfo fi(p);
    if (!fi.isFile())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("No readable file at ") + p}};
    if (fi.size() > kMaxSheetBytes)
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"),
                 QStringLiteral("That sheet is over the 2 MB limit and was not opened.")}};
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly))
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("No readable file at ") + p}};
    QByteArray data = f.read(kMaxSheetBytes + 1);
    if (data.size() > kMaxSheetBytes)
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"),
                 QStringLiteral("That sheet is over the 2 MB limit and was not opened.")}};
    if (!p.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)
        && !p.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive))
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"),
                 QStringLiteral("Use a .csv or .json path so the format is explicit.")}};
    QStringList flat(cols * rows, QString());
    bool truncated = false;
    if (p.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) {
        QJsonParseError err;
        QJsonDocument doc = QJsonDocument::fromJson(data, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject())
            return QVariantMap{{QStringLiteral("ok"), false},
                    {QStringLiteral("error"), QStringLiteral("That .json file is not a saved sheet.")}};
        QJsonArray arr = doc.object().value(QStringLiteral("cells")).toArray();
        // F9: honour declared cols/rows enough to report truncation.
        truncated = arr.size() > cols * rows
            || doc.object().value(QStringLiteral("cols")).toInt(cols) > cols
            || doc.object().value(QStringLiteral("rows")).toInt(rows) > rows;
        for (int i = 0; i < qMin(int(arr.size()), cols * rows); ++i)
            flat[i] = arr[i].toString();
    } else {
        // Minimal CSV parser: quotes, doubled quotes, commas, CRLF.
        QString text = QString::fromUtf8(data);
        QVector<QStringList> grid; QStringList row; QString field; bool quoted = false;
        for (int i = 0; i < text.size(); ++i) {
            QChar ch = text[i];
            if (quoted) {
                if (ch == QLatin1Char('"')) {
                    if (i + 1 < text.size() && text[i + 1] == QLatin1Char('"')) { field += ch; ++i; }
                    else quoted = false;
                } else field += ch;
            } else if (ch == QLatin1Char('"') && field.isEmpty()) quoted = true;
            else if (ch == QLatin1Char(',')) { row << field; field.clear(); }
            else if (ch == QLatin1Char('\n')) {
                row << field; field.clear(); grid << row; row.clear();
            } else if (ch != QLatin1Char('\r')) field += ch;
        }
        if (!field.isEmpty() || !row.isEmpty()) { row << field; grid << row; }
        truncated = grid.size() > rows;
        for (const QStringList& gr : grid) if (gr.size() > cols) truncated = true;
        for (int r = 0; r < qMin(int(grid.size()), rows); ++r)
            for (int c = 0; c < qMin(int(grid[r].size()), cols); ++c)
                flat[r * cols + c] = grid[r][c];
    }
    QVariantList cells; for (const QString& s : flat) cells << s;
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("cells"), cells}, {QStringLiteral("truncated"), truncated},
            {QStringLiteral("error"), QString()}};
}

// Frontend batch592 (F3/F6): overwrite-confirm probe + cell clipboard.
QString SpreadsheetBackend::canonicalPath(const QString& path) const {
    return expandPath(path);
}
bool SpreadsheetBackend::fileExists(const QString& path) const {
    return QFileInfo::exists(expandPath(path));
}
void SpreadsheetBackend::copyText(const QString& text) const {
    if (QGuiApplication::clipboard()) QGuiApplication::clipboard()->setText(text);
}
QString SpreadsheetBackend::clipboardText() const {
    return QGuiApplication::clipboard() ? QGuiApplication::clipboard()->text() : QString();
}
