#include "ocr.h"
#include <QFileInfo>
#include <QRegularExpression>

namespace GlassOcr {

QString languageCode(const QString& lang) {
    const QString code = lang.trimmed().toLower();
    if (code == QStringLiteral("en")) return QStringLiteral("eng");
    if (code == QStringLiteral("hi")) return QStringLiteral("hin");
    if (code == QStringLiteral("mr")) return QStringLiteral("mar");
    return QString();
}

QStringList toolCandidates() {
    return {QStringLiteral("tesseract")};
}

bool isSupportedImage(const QString& path) {
    static const QStringList exts = {
        QStringLiteral("png"), QStringLiteral("jpg"),
        QStringLiteral("jpeg"), QStringLiteral("webp"),
        QStringLiteral("bmp"), QStringLiteral("tif"),
        QStringLiteral("tiff"), QStringLiteral("pnm"),
        QStringLiteral("pbm"), QStringLiteral("pgm"),
        QStringLiteral("ppm")};
    return exts.contains(QFileInfo(path).suffix().toLower());
}

Command commandFor(const QString& tool, const QString& imagePath,
                   const QString& lang) {
    if (QFileInfo(tool).fileName() != QStringLiteral("tesseract"))
        return {};
    const QString path = imagePath.trimmed();
    if (path.isEmpty() || !isSupportedImage(path)) return {};
    Command cmd;
    cmd.program = tool;
    // A relative path starting with '-' would be read as a flag.
    cmd.arguments << (path.startsWith(QLatin1Char('-'))
                          ? QStringLiteral("./") + path
                          : path)
                  << QStringLiteral("stdout");
    const QString code = languageCode(lang);
    if (!code.isEmpty())
        cmd.arguments << QStringLiteral("-l") << code;
    cmd.arguments << QStringLiteral("--psm") << QStringLiteral("6");
    return cmd;
}

QString cleanText(const QString& raw) {
    QString text = raw;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    text.remove(QLatin1Char('\f'));
    QStringList kept;
    bool blankPending = false;
    for (QString line : text.split(QLatin1Char('\n'))) {
        line = line.simplified(); // trims + folds inner space runs
        if (line.isEmpty()) {
            blankPending = !kept.isEmpty();
            continue;
        }
        if (blankPending) kept << QString();
        blankPending = false;
        kept << line;
    }
    return kept.join(QLatin1Char('\n'));
}

QString missingLanguage(const QString& toolStderr) {
    static const QRegularExpression re(
        QStringLiteral("Failed loading language '([A-Za-z_]+)'"));
    const QRegularExpressionMatch m = re.match(toolStderr);
    return m.hasMatch() ? m.captured(1) : QString();
}

} // namespace GlassOcr
