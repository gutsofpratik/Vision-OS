#include "captureoptions.h"
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QtGlobal>

namespace shotoptions {
namespace {
struct Location { const char* key; const char* label; const char* folder; };
const Location kLocations[] = {
    {"pictures", "Pictures", "Pictures"},
    {"desktop", "Desktop", "Desktop"},
    {"documents", "Documents", "Documents"},
    {"downloads", "Downloads", "Downloads"},
};
const Location* find(const QString& key) {
    for (const Location& loc : kLocations)
        if (key == QLatin1String(loc.key)) return &loc;
    return nullptr;
}
} // namespace

QStringList locationKeys() {
    QStringList keys;
    for (const Location& loc : kLocations)
        keys << QString::fromLatin1(loc.key);
    return keys;
}
QString locationLabel(const QString& key) {
    if (key == QStringLiteral("custom"))
        return QStringLiteral("Other Folder…");
    const Location* loc = find(key);
    return loc ? QString::fromLatin1(loc->label) : QString();
}
bool isKnownLocation(const QString& key) {
    return find(key) != nullptr || key == QStringLiteral("custom");
}
QString sanitizeCustomDir(const QString& path, const QString& home) {
    QString p = path.trimmed();
    if (p.startsWith(QLatin1Char('~')) && home.isEmpty())
        return QString(); // cannot expand without a home
    if (p == QStringLiteral("~")) p = home;
    else if (p.startsWith(QStringLiteral("~/")))
        p = home + p.mid(1);
    if (!p.startsWith(QLatin1Char('/'))) return QString();
    p = QDir::cleanPath(p);
    // The filesystem root is never a capture folder.
    if (p.size() <= 1) return QString();
    return p;
}
QString sanitizeLocation(const QString& key, const QString& customDir) {
    if (key == QStringLiteral("custom"))
        return sanitizeCustomDir(customDir, QString()).isEmpty()
            ? QStringLiteral("pictures")
            : key;
    return find(key) != nullptr ? key : QStringLiteral("pictures");
}
QString locationDir(const QString& key, const QString& home,
                    const QString& customDir) {
    const QString clean = sanitizeLocation(key, customDir);
    if (clean == QStringLiteral("custom"))
        return sanitizeCustomDir(customDir, home);
    const Location* loc = find(clean);
    QString base = home;
    while (base.size() > 1 && base.endsWith(QLatin1Char('/')))
        base.chop(1);
    return base + QLatin1Char('/') + QString::fromLatin1(loc->folder);
}

Options load(QSettings& settings) {
    Options options;
    options.customDir = sanitizeCustomDir(
        settings.value(QStringLiteral("capture/customDir")).toString(),
        QDir::homePath());
    options.saveLocation = sanitizeLocation(
        settings.value(QStringLiteral("capture/saveLocation"),
                       options.saveLocation).toString(),
        options.customDir);
    options.includePointer =
        settings.value(QStringLiteral("capture/includePointer"), false).toBool();
    options.copyAfter =
        settings.value(QStringLiteral("capture/copyAfter"), false).toBool();
    options.includeDecorations = settings.value(
        QStringLiteral("capture/includeDecorations"), true).toBool();
    options.onClick =
        settings.value(QStringLiteral("capture/onClick"), false).toBool();
    options.includePopupParents = settings.value(
        QStringLiteral("capture/includePopupParents"), true).toBool();
    return options;
}
void save(QSettings& settings, const Options& options) {
    const QString customDir =
        sanitizeCustomDir(options.customDir, QDir::homePath());
    settings.setValue(QStringLiteral("capture/customDir"), customDir);
    settings.setValue(QStringLiteral("capture/saveLocation"),
                      sanitizeLocation(options.saveLocation, customDir));
    settings.setValue(QStringLiteral("capture/includePointer"),
                      options.includePointer);
    settings.setValue(QStringLiteral("capture/copyAfter"), options.copyAfter);
    settings.setValue(QStringLiteral("capture/includeDecorations"),
                      options.includeDecorations);
    settings.setValue(QStringLiteral("capture/onClick"), options.onClick);
    settings.setValue(QStringLiteral("capture/includePopupParents"),
                      options.includePopupParents);
}

QString modeLabel(const QString& mode) {
    if (mode == QStringLiteral("full")) return QStringLiteral("full screen");
    if (mode == QStringLiteral("monitor"))
        return QStringLiteral("current monitor");
    if (mode == QStringLiteral("window"))
        return QStringLiteral("active window");
    if (mode == QStringLiteral("cursor"))
        return QStringLiteral("window under cursor");
    if (mode == QStringLiteral("region"))
        return QStringLiteral("rectangular region");
    return QString();
}
QStringList captureArgs(const QString& mode, int delaySeconds,
                        bool includePointer, const QString& outputFile) {
    return captureArgs(mode, delaySeconds, includePointer, true, false,
                       true, outputFile);
}
QStringList captureArgs(const QString& mode, int delaySeconds,
                        bool includePointer, bool includeDecorations,
                        bool onClick, bool includePopupParents,
                        const QString& outputFile) {
    QStringList args;
    const bool windowMode = mode == QStringLiteral("window")
        || mode == QStringLiteral("cursor");
    if (mode == QStringLiteral("window")) args << QStringLiteral("-a");
    else if (mode == QStringLiteral("cursor"))
        args << (includePopupParents ? QStringLiteral("-u")
                                     : QStringLiteral("-t"));
    else if (mode == QStringLiteral("monitor")) args << QStringLiteral("-m");
    else if (mode == QStringLiteral("region")) args << QStringLiteral("-r");
    else if (mode == QStringLiteral("full")) args << QStringLiteral("-f");
    else return QStringList(); // unknown mode: run nothing
    if (onClick) {
        // spectacle -w: wait for a click; invalidates the delay.
        args << QStringLiteral("-w");
    } else {
        const int delay = qBound(0, delaySeconds, 60);
        // spectacle's -d delay is in milliseconds, not seconds.
        if (delay > 0)
            args << QStringLiteral("-d") << QString::number(delay * 1000);
    }
    if (includePointer) args << QStringLiteral("--pointer");
    if (!includeDecorations && windowMode)
        args << QStringLiteral("-e"); // --no-decoration
    args << QStringLiteral("-b") << QStringLiteral("-o") << outputFile;
    return args;
}

QString uniqueCapturePath(const QString& dir, const QString& stamp) {
    // Security batch456: a name is taken when anything is there,
    // including a planted DANGLING symlink. QFileInfo::exists()
    // follows links, so a dangling "Glass Screenshot <stamp>.png"
    // read as free and was handed to spectacle -o, which wrote
    // the PNG through the link -- creating or overwriting its
    // target outside the save folder. isSymLink() does not
    // follow, so dangling links are skipped like real files.
    // Bounded: a folder stuffed with planted names must refuse
    // honestly (empty) instead of scanning forever; capture()
    // surfaces that refusal and runs nothing.
    for (int n = 1; n < 10000; ++n) {
        const QString file = dir + QStringLiteral("/Glass Screenshot ")
            + stamp
            + (n == 1 ? QString() : QStringLiteral(" ")
                                        + QString::number(n))
            + QStringLiteral(".png");
        const QFileInfo info(file);
        if (!info.exists() && !info.isSymLink()) return file;
    }
    return QString();
}

} // namespace shotoptions
