#include "captureoptions.h"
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
    const Location* loc = find(key);
    return loc ? QString::fromLatin1(loc->label) : QString();
}
bool isKnownLocation(const QString& key) { return find(key) != nullptr; }
QString sanitizeLocation(const QString& key) {
    return isKnownLocation(key) ? key : QStringLiteral("pictures");
}
QString locationDir(const QString& key, const QString& home) {
    const Location* loc = find(sanitizeLocation(key));
    QString base = home;
    while (base.size() > 1 && base.endsWith(QLatin1Char('/')))
        base.chop(1);
    return base + QLatin1Char('/') + QString::fromLatin1(loc->folder);
}

Options load(QSettings& settings) {
    Options options;
    options.saveLocation = sanitizeLocation(
        settings.value(QStringLiteral("capture/saveLocation"),
                       options.saveLocation).toString());
    options.includePointer =
        settings.value(QStringLiteral("capture/includePointer"), false).toBool();
    options.copyAfter =
        settings.value(QStringLiteral("capture/copyAfter"), false).toBool();
    return options;
}
void save(QSettings& settings, const Options& options) {
    settings.setValue(QStringLiteral("capture/saveLocation"),
                      sanitizeLocation(options.saveLocation));
    settings.setValue(QStringLiteral("capture/includePointer"),
                      options.includePointer);
    settings.setValue(QStringLiteral("capture/copyAfter"), options.copyAfter);
}

QString modeLabel(const QString& mode) {
    if (mode == QStringLiteral("full")) return QStringLiteral("full screen");
    if (mode == QStringLiteral("window")) return QStringLiteral("window");
    if (mode == QStringLiteral("region")) return QStringLiteral("region");
    return QString();
}
QStringList captureArgs(const QString& mode, int delaySeconds,
                        bool includePointer, const QString& outputFile) {
    QStringList args;
    if (mode == QStringLiteral("window")) args << QStringLiteral("-a");
    else if (mode == QStringLiteral("region")) args << QStringLiteral("-r");
    else if (mode == QStringLiteral("full")) args << QStringLiteral("-f");
    else return QStringList(); // unknown mode: run nothing
    const int delay = qBound(0, delaySeconds, 60);
    // spectacle's -d delay is in milliseconds, not seconds.
    if (delay > 0)
        args << QStringLiteral("-d") << QString::number(delay * 1000);
    if (includePointer) args << QStringLiteral("--pointer");
    args << QStringLiteral("-b") << QStringLiteral("-o") << outputFile;
    return args;
}

QString uniqueCapturePath(const QString& dir, const QString& stamp) {
    QString file = dir + QStringLiteral("/Glass Screenshot ") + stamp
                 + QStringLiteral(".png");
    for (int n = 2; QFileInfo::exists(file); ++n)
        file = dir + QStringLiteral("/Glass Screenshot ") + stamp
             + QStringLiteral(" ") + QString::number(n)
             + QStringLiteral(".png");
    return file;
}

} // namespace shotoptions
