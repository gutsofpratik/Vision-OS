#include "speech.h"
#include <QFileInfo>
#include <QRegularExpression>

namespace GlassSpeech {

QString spokenText(const QString& text) {
    QString out = text;
    // "[?word]" -> "word": the marker is for eyes, not ears.
    static const QRegularExpression unknown(
        QStringLiteral("\\[\\?([^\\]]*)\\]"));
    out.replace(unknown, QStringLiteral("\\1"));
    out = out.simplified();
    if (out.size() > kMaxSpokenChars) {
        out = out.left(kMaxSpokenChars);
        // Back off to a word boundary so the cap does not cut a
        // word (or a Devanagari combining sequence) in half, when
        // a boundary exists in the kept text at all.
        const int boundary = out.lastIndexOf(QLatin1Char(' '));
        if (boundary > 0) out = out.left(boundary);
        out = out.trimmed();
    }
    return out;
}

QString languageCode(const QString& lang) {
    const QString code = lang.trimmed().toLower();
    if (code == QStringLiteral("en") || code == QStringLiteral("hi")
        || code == QStringLiteral("mr"))
        return code;
    return QString();
}

QStringList toolCandidates() {
    return {QStringLiteral("spd-say"), QStringLiteral("espeak-ng"),
            QStringLiteral("espeak")};
}

namespace {
// Neither tool is trusted with a bare "--" separator here; a
// leading space stops dash-leading text being read as a flag and
// is inaudible.
QString guarded(const QString& text) {
    return text.startsWith(QLatin1Char('-'))
        ? QStringLiteral(" ") + text
        : text;
}
QString toolName(const QString& tool) {
    return QFileInfo(tool).fileName();
}
} // namespace

Command commandFor(const QString& tool, const QString& text,
                   const QString& lang) {
    const QString say = spokenText(text);
    if (tool.isEmpty() || say.isEmpty()) return {};
    const QString name = toolName(tool);
    const QString code = languageCode(lang);
    Command cmd;
    cmd.program = tool;
    if (name == QStringLiteral("spd-say")) {
        // -w: wait until the utterance finishes, so process
        // lifetime == speaking. Without it spd-say returns as
        // soon as the message is queued.
        cmd.arguments << QStringLiteral("-w");
        if (!code.isEmpty())
            cmd.arguments << QStringLiteral("-l") << code;
    } else if (name == QStringLiteral("espeak-ng")
               || name == QStringLiteral("espeak")) {
        if (!code.isEmpty())
            cmd.arguments << QStringLiteral("-v") << code;
    } else {
        return {};
    }
    cmd.arguments << guarded(say);
    return cmd;
}

Command stopCommandFor(const QString& tool) {
    if (toolName(tool) != QStringLiteral("spd-say")) return {};
    return {tool, {QStringLiteral("-S")}};
}

} // namespace GlassSpeech
