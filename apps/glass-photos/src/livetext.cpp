#include "livetext.h"

namespace GlassLiveText {

bool enabledFromValue(const QVariant& value, bool fallback) {
    if (!value.isValid() || value.isNull()) return fallback;
    if (value.metaType().id() == QMetaType::Bool) return value.toBool();
    const QString s = value.toString().trimmed().toLower();
    if (s == QStringLiteral("true") || s == QStringLiteral("1"))
        return true;
    if (s == QStringLiteral("false") || s == QStringLiteral("0"))
        return false;
    return fallback;
}

QStringList parseListLangs(const QString& output) {
    QStringList langs;
    for (const QString& raw : output.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.contains(QLatin1Char(' '))
                || line.contains(QLatin1Char('\t'))
                || line.contains(QLatin1Char(':')))
            continue; // header / noise, never a language code
        if (!langs.contains(line)) langs.append(line);
    }
    return langs;
}

QString localeTesseractCode(const QString& localeName) {
    const QString lang = localeName.section(QLatin1Char('_'), 0, 0)
                             .section(QLatin1Char('-'), 0, 0)
                             .toLower();
    if (lang == QStringLiteral("hi")) return QStringLiteral("hin");
    if (lang == QStringLiteral("mr")) return QStringLiteral("mar");
    if (lang == QStringLiteral("en")) return QStringLiteral("eng");
    return QString();
}

QStringList chooseLanguages(const QStringList& installed,
                            const QString& localeName) {
    QStringList candidates;
    const QString locale = localeTesseractCode(localeName);
    if (!locale.isEmpty()) candidates.append(locale);
    for (const QString& code : {QStringLiteral("eng"),
                                QStringLiteral("hin"),
                                QStringLiteral("mar")})
        if (!candidates.contains(code)) candidates.append(code);
    QStringList chosen;
    for (const QString& code : candidates)
        if (installed.contains(code)) chosen.append(code);
    return chosen;
}

QString notInstalledMessage() {
    return QStringLiteral(
        "tesseract is not installed, so Live Text cannot recognise "
        "text in this photo. Install it with your package manager "
        "(pacman -S tesseract tesseract-data-eng, plus "
        "tesseract-data-hin / tesseract-data-mar for Hindi and "
        "Marathi), then try again.");
}

QString noLanguageMessage(const QStringList& installed) {
    return QStringLiteral(
               "tesseract is installed but has no English, Hindi or "
               "Marathi language data (installed: %1). Install "
               "tesseract-data-eng (and tesseract-data-hin / "
               "tesseract-data-mar for Hindi and Marathi), then try "
               "again.")
        .arg(installed.isEmpty() ? QStringLiteral("none")
                                 : installed.join(QStringLiteral(", ")));
}

} // namespace GlassLiveText
