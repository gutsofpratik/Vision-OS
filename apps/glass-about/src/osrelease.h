#pragma once
#include <QMap>
#include <QString>

// /etc/os-release KEY=value parsing (os-release(5) quoting rules).
// Values may be unquoted, single-quoted (contents literal) or
// double-quoted (backslash escapes ", \, $ and `; a backslash
// before anything else stays). The previous inline parser only
// stripped double quotes, so ID='glassos' never matched "glassos"
// and About reported a development host on Vision OS itself, and
// escaped quotes in NAME/PRETTY_NAME were shown with backslashes.
inline QMap<QString, QString> parseOsRelease(const QString& text) {
    QMap<QString, QString> out;
    QString body = text;
    if (body.startsWith(QChar(0xFEFF))) body.remove(0, 1); // BOM
    for (const QString& line : body.split(QLatin1Char('\n'))) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#')))
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString key = line.left(eq).trimmed();
        bool keyOk = !key.isEmpty();
        for (QChar c : key)
            if (!c.isLetterOrNumber() && c != QLatin1Char('_'))
                keyOk = false;
        if (!keyOk) continue;
        QString v = line.mid(eq + 1).trimmed();
        if (v.size() >= 2 && v.startsWith(QLatin1Char('\''))) {
            const int close = v.indexOf(QLatin1Char('\''), 1);
            // Properly terminated single quote: contents literal.
            // Unterminated: keep the raw value, as before.
            if (close == v.size() - 1) v = v.mid(1, close - 1);
        } else if (v.size() >= 2 && v.startsWith(QLatin1Char('"'))) {
            QString unescaped;
            bool closed = false;
            for (int i = 1; i < v.size(); ++i) {
                const QChar c = v[i];
                if (c == QLatin1Char('\\') && i + 1 < v.size()
                    && (v[i + 1] == QLatin1Char('"')
                        || v[i + 1] == QLatin1Char('\\')
                        || v[i + 1] == QLatin1Char('$')
                        || v[i + 1] == QLatin1Char('`'))) {
                    unescaped += v[i + 1];
                    ++i;
                } else if (c == QLatin1Char('"')) {
                    closed = i == v.size() - 1;
                    break;
                } else {
                    unescaped += c;
                }
            }
            if (closed) v = unescaped;
        }
        out.insert(key, v);
    }
    return out;
}
