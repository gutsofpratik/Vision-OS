// Text intake for the polkit auth dialog (security
// batch606). The message and icon name can be supplied by
// the requesting process (polkit.message / polkit.icon_name
// details) and the prompt/error/info strings come from the
// PAM conversation, so they are untrusted display text:
// never markup (the dialog renders every label PlainText),
// never bidi/control spoofing, and never unbounded -- a
// huge message must not push the password field and the
// Cancel button off the fixed-width sheet.
#pragma once
#include <QString>

// Strip C0/C1 controls (newline kept) and bidi
// overrides/isolates/marks, then cap at maxChars with an
// ellipsis. Normal prompts pass through verbatim.
inline QString glassPolkitText(const QString& in, int maxChars) {
    QString out;
    out.reserve(qMin(in.size(), maxChars));
    for (const QChar c : in) {
        const ushort u = c.unicode();
        if (u == u'\n') { out += c; continue; }
        if (u < 0x20 || (u >= 0x7F && u <= 0x9F)) continue;
        if (u == 0x061C || u == 0x200E || u == 0x200F
            || (u >= 0x202A && u <= 0x202E)
            || (u >= 0x2066 && u <= 0x2069))
            continue;
        out += c;
        if (out.size() > maxChars) break;
    }
    if (out.size() > maxChars) {
        out.truncate(maxChars - 1);
        out += QChar(0x2026); // ellipsis
    }
    return out;
}

// Icon names are theme names, never paths: accept only a
// bounded [A-Za-z0-9._-] name with no ".." so a requester
// cannot steer QIcon::fromTheme at a file path. Anything
// else yields empty and the dialog uses its fallback icon.
inline QString glassPolkitIconName(const QString& in) {
    if (in.isEmpty() || in.size() > 128
        || in.contains(QStringLiteral("..")))
        return QString();
    for (const QChar c : in) {
        if (!c.isLetterOrNumber() && c != QLatin1Char('.')
            && c != QLatin1Char('_') && c != QLatin1Char('-'))
            return QString();
    }
    if (!in.at(0).isLetterOrNumber()) return QString();
    return in;
}
