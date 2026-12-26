// Backend batch964: Archive / About / Screenshot size text must
// promote to the next unit when one-decimal rounding reaches
// 1000.0 -- a 999,999 B archive source read "1000.0 KB", a
// 999.96 MB capture read "1000.0 MB" (Screenshot's unit list
// also topped out at GB, so ~1 TB read "1000.0 GB"), and About
// storage/RAM text had the same boundary. Same class as
// batch934 Disks / batch944 Monitor, fresh surfaces (934 noted
// these three copies untouched). Real ArchiveBackend sources
// and ShotBackend recents fed sparse files of boundary sizes;
// AboutBackend refreshed on the real system as a no-"1000.0"
// regression (its sizes cannot be planted).
#include "../../glass-archive/src/backend.h"
#include "../../glass-screenshot/src/backend.h"
#include "../../glass-about/src/backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QVariantMap>
#include <cstdio>

static int failures = 0;
static void check(const QString& name, const QString& got,
                  const QString& want) {
    const bool ok = got == want;
    std::printf("%s %s -> %s (want %s)\n", ok ? "PASS" : "FAIL",
                qPrintable(name), qPrintable(got), qPrintable(want));
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool sparse(const QString& path, qint64 size) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.resize(size);
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir home;
    if (!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + "/config").toUtf8());
    const QString pics = home.path() + QStringLiteral("/Pictures");
    QDir().mkpath(pics);

    struct Case { const char* name; qint64 size; const char* want; };
    const Case cases[] = {
        {"B999", 999, "999 B"},
        {"KB1", 1000, "1.0 KB"},
        {"KBEdge", 999999, "1.0 MB"},
        {"MB15", 1500000, "1.5 MB"},
        {"MB999", 999949999, "999.9 MB"},
        {"GBEdge", 999960000, "1.0 GB"},
        {"TBEdge", qint64(999999999999LL), "1.0 TB"},
    };

    // Archive: each source row's sizeText + the sources total.
    {
        ArchiveBackend b;
        for (const Case& c : cases) {
            const QString p = home.path() + QLatin1Char('/')
                + QString::fromLatin1(c.name) + QStringLiteral(".bin");
            if (!sparse(p, c.size)) return 2;
            b.clearSources();
            b.addSources({p});
            const QVariantList rows = b.sources();
            check(QStringLiteral("archive-") + QString::fromLatin1(c.name),
                  rows.isEmpty() ? QStringLiteral("<none>")
                      : rows.first().toMap()
                            .value(QStringLiteral("sizeText")).toString(),
                  QString::fromLatin1(c.want));
            check(QStringLiteral("archive-total-")
                      + QString::fromLatin1(c.name),
                  b.sourcesTotalText(), QString::fromLatin1(c.want));
        }
    }

    // Screenshot: recent captures' sizeText (GB was the top
    // unit, so the TB case also proves TB exists now).
    for (const Case& c : cases) {
        const QString p = pics + QStringLiteral("/Glass Screenshot ")
            + QString::fromLatin1(c.name) + QStringLiteral(".png");
        if (!sparse(p, c.size)) return 2;
    }
    {
        ShotBackend b;
        QMap<QString, QString> byName;
        for (const QVariant& v : b.recents()) {
            const QVariantMap m = v.toMap();
            byName.insert(m.value(QStringLiteral("name")).toString(),
                          m.value(QStringLiteral("sizeText")).toString());
        }
        for (const Case& c : cases)
            check(QStringLiteral("shot-") + QString::fromLatin1(c.name),
                  byName.value(QStringLiteral("Glass Screenshot ")
                                   + QString::fromLatin1(c.name)
                                   + QStringLiteral(".png"),
                               QStringLiteral("<missing>")),
                  QString::fromLatin1(c.want));
    }

    // About: real-system summaries never print the boundary.
    {
        AboutBackend b;
        b.refresh();
        const QString all = b.memorySummary() + QLatin1Char('|')
            + b.storageSummary() + QLatin1Char('|') + b.memoryDetail()
            + QLatin1Char('|') + b.storageDetail();
        check(QStringLiteral("about-no-1000"),
              all.contains(QStringLiteral("1000.0"))
                  ? QStringLiteral("1000.0 present")
                  : QStringLiteral("clean"),
              QStringLiteral("clean"));
    }

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
