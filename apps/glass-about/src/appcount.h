#pragma once
#include <QDir>
#include <QFile>
#include <QSet>
#include <QStringList>
#include <sys/stat.h>

// Installed-applications count for About (backend batch698).
// The old count summed *.desktop files across the user, local
// and system applications dirs, so one application shadowed
// in a higher-priority dir counted twice (Vision itself ships
// NoDisplay shadows in /usr/local/share/applications for
// upstream entries in /usr/share/applications), and
// NoDisplay/Hidden helpers counted as applications. Count
// each desktop id once, highest-priority dir first (the
// launcher's resolution order), and only entries that are
// launchable applications: Type=Application without
// NoDisplay/Hidden in [Desktop Entry].
inline int countInstalledApps(const QStringList& dirsHighestFirst) {
    QSet<QString> seen;
    int count = 0;
    for (const QString& dir : dirsHighestFirst) {
        const QDir d(dir);
        for (const QString& name : d.entryList(
                 {QStringLiteral("*.desktop")}, QDir::Files)) {
            if (seen.contains(name)) continue;
            seen.insert(name); // first dir wins, even if unusable
            const QString path = d.filePath(name);
            // Judge the real type: a FIFO/device named *.desktop
            // must not block or stream the count (QFileInfo
            // isFile() is true for character devices).
            struct stat st {};
            if (::stat(path.toUtf8().constData(), &st) != 0
                    || !S_ISREG(st.st_mode))
                continue;
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) continue;
            const QString body =
                QString::fromUtf8(f.read(256 * 1024));
            bool inEntry = false, isApp = false, hidden = false;
            for (const QString& rawLine :
                 body.split(QLatin1Char('\n'))) {
                const QString line = rawLine.trimmed();
                if (line.startsWith(QLatin1Char('['))) {
                    inEntry = line == QStringLiteral("[Desktop Entry]");
                    continue;
                }
                if (!inEntry) continue;
                const int eq = line.indexOf(QLatin1Char('='));
                if (eq <= 0) continue;
                const QString key = line.left(eq).trimmed();
                const QString value = line.mid(eq + 1).trimmed();
                if (key == QStringLiteral("Type"))
                    isApp = value == QStringLiteral("Application");
                else if ((key == QStringLiteral("NoDisplay")
                          || key == QStringLiteral("Hidden"))
                         && value.compare(QStringLiteral("true"),
                                          Qt::CaseInsensitive) == 0)
                    hidden = true;
            }
            if (isApp && !hidden) ++count;
        }
    }
    return count;
}
