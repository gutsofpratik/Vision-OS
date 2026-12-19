// Harness for src/columns.* — catalog/defaults integrity, toggle
// rules (locked column, unknown keys), sanitize of corrupt stored
// values, and QSettings persistence round-trips in a temp file.
#include "columns.h"
#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static void checkList(const QStringList& got, const QStringList& want,
                      const char* what) {
    checks++;
    if (got != want) {
        failures++;
        std::printf("FAIL: %s\n  got:  %s\n  want: %s\n", what,
                    qPrintable(got.join(QLatin1Char(','))),
                    qPrintable(want.join(QLatin1Char(','))));
    }
}
using namespace monitorcolumns;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    checkList(tabs(), {"cpu", "memory", "energy", "disk", "network"},
              "five tabs in segmented order");

    // Defaults are the mac-shaped column sets, and they filter out
    // of the catalog in the same order (display order is catalog
    // order, so this pins the visual order).
    checkList(defaults("cpu"),
              {"name", "cpu", "cpuTimeSec", "threads", "wakeUps", "pid", "user"},
              "cpu defaults: mac order with Wake Ups");
    checkList(defaults("memory"),
              {"name", "rssKb", "swapKb", "memPercent", "threads", "pid", "user"},
              "memory defaults: mac order with Swap");
    checkList(defaults("energy"),
              {"name", "cpuTimeSec", "cpu", "threads", "pid", "user"},
              "energy defaults unchanged (CPU Time leads)");
    checkList(defaults("disk"),
              {"name", "ioReadKb", "ioWriteKb", "ioRate", "pid", "user"},
              "disk defaults unchanged");
    checkList(defaults("network"),
              {"name", "txRate", "rxRate", "txTotal", "rxTotal", "packets"},
              "network defaults: Sent before Received (mac)");
    for (const QString& tab : tabs()) {
        checkList(sanitize(tab, defaults(tab)), defaults(tab),
                  qPrintable(tab + " defaults survive sanitize in order"));
        for (const QString& key : defaults(tab))
            check(isKnownColumn(tab, key),
                  qPrintable(tab + " default " + key + " is in catalog"));
        check(lockedKey(tab) == QStringLiteral("name"),
              qPrintable(tab + " locked column is name"));
        check(catalog(tab).first() == QStringLiteral("name"),
              qPrintable(tab + " catalog leads with locked column"));
        // No duplicate keys in a catalog.
        QStringList sorted = catalog(tab);
        sorted.sort();
        sorted.removeDuplicates();
        check(sorted.size() == catalog(tab).size(),
              qPrintable(tab + " catalog has no duplicates"));
    }
    // New optional columns exist where the sampler has real data.
    for (const char* key : {"ppid", "state", "rssKb", "swapKb", "wakeUps", "memPercent",
                            "ioReadKb", "ioWriteKb", "ioRate",
                            "gpuPercent", "gpuMemKb"})
        check(isKnownColumn("cpu", key), key);
    // GPU columns are opt-in on every process tab, never defaults
    // (the fdinfo scan only runs while one is visible), and the
    // network tab (interfaces, not processes) does not offer them.
    for (const char* tab : {"cpu", "memory", "energy", "disk"}) {
        check(!defaults(tab).contains(QStringLiteral("gpuPercent")),
              "gpuPercent not a default");
        check(isKnownColumn(tab, "gpuMemKb"), "gpuMemKb in catalog");
    }
    check(!isKnownColumn("network", "gpuPercent"),
          "network has no GPU column");
    for (const char* key : {"errors", "dropped", "mtu", "operstate"})
        check(isKnownColumn("network", key), key);
    check(!isKnownColumn("network", "pid"), "network has no pid column");
    check(!isKnownColumn("cpu", "mtu"), "cpu has no mtu column");

    // Unknown tab/column handling.
    check(catalog("bogus").isEmpty(), "unknown tab: empty catalog");
    check(defaults("bogus").isEmpty(), "unknown tab: empty defaults");
    check(lockedKey("bogus").isEmpty(), "unknown tab: no locked key");
    check(sanitize("bogus", {"name"}).isEmpty(), "unknown tab: sanitize empty");
    check(toggled("bogus", {}, "cpu").isEmpty(), "unknown tab: toggle refused");
    check(toggled("cpu", defaults("cpu"), "bogus").isEmpty(),
          "unknown column: toggle refused");
    check(toggled("cpu", defaults("cpu"), "name").isEmpty(),
          "locked column: toggle refused");

    // Toggle on/off, catalog-order insertion.
    checkList(toggled("cpu", defaults("cpu"), "ppid"),
              {"name", "cpu", "cpuTimeSec", "threads", "wakeUps", "pid", "user", "ppid"},
              "enabling Parent PID appends in catalog order");
    checkList(toggled("cpu", defaults("cpu"), "rssKb"),
              {"name", "cpu", "cpuTimeSec", "rssKb", "threads", "wakeUps", "pid", "user"},
              "enabling Memory inserts at its catalog slot");
    checkList(toggled("cpu", toggled("cpu", defaults("cpu"), "rssKb"), "rssKb"),
              defaults("cpu"), "toggling twice restores defaults");
    checkList(toggled("cpu", defaults("cpu"), "threads"),
              {"name", "cpu", "cpuTimeSec", "wakeUps", "pid", "user"},
              "hiding a default column");
    // Hiding everything optional is allowed; name remains.
    QStringList onlyName = defaults("cpu");
    for (const QString& key : defaults("cpu"))
        if (key != QStringLiteral("name"))
            onlyName = toggled("cpu", onlyName, key);
    checkList(onlyName, {"name"}, "all optional columns can hide");
    checkList(toggled("network", defaults("network"), "errors"),
              {"name", "txRate", "rxRate", "txTotal", "rxTotal",
               "packets", "errors"},
              "enabling Errors on network");

    // Sanitize: corrupt/hand-edited values cannot break the table.
    checkList(sanitize("cpu", {"pid", "bogus", "pid", "cpu"}),
              {"name", "cpu", "pid"},
              "sanitize drops unknown+dupes, re-adds locked, catalog order");
    checkList(sanitize("cpu", {}), {"name"}, "sanitize empty keeps locked");
    checkList(sanitize("cpu", {"name", "name"}), {"name"},
              "sanitize dedupes locked");

    // Persistence round-trip in a temp ini file.
    QTemporaryDir dir;
    check(dir.isValid(), "temp dir");
    const QString path = dir.filePath(QStringLiteral("settings.ini"));
    {
        QSettings s(path, QSettings::IniFormat);
        checkList(load(s, "cpu"), defaults("cpu"),
                  "nothing stored: defaults");
        save(s, "cpu", toggled("cpu", defaults("cpu"), "state"));
        save(s, "network", {"name"});
        save(s, "bogus", {"name", "cpu"}); // must be a no-op
        check(!s.contains(QStringLiteral("columns/bogus")),
              "unknown tab is never persisted");
    }
    {
        QSettings s(path, QSettings::IniFormat);
        checkList(load(s, "cpu"),
                  {"name", "cpu", "cpuTimeSec", "threads", "wakeUps", "state",
                   "pid", "user"},
                  "stored choice round-trips");
        checkList(load(s, "network"), {"name"},
                  "explicit all-hidden round-trips (not defaults)");
        checkList(load(s, "disk"), defaults("disk"),
                  "untouched tab still defaults");
        // Corrupt the stored value behind the API's back.
        s.setValue(QStringLiteral("columns/cpu"),
                   QStringList{"haxx", "pid", "pid"});
        s.sync();
        checkList(load(s, "cpu"), {"name", "pid"},
                  "corrupt stored value sanitized on load");
        clear(s, "cpu");
        checkList(load(s, "cpu"), defaults("cpu"),
                  "clear (Reset Columns) returns to defaults");
        checkList(load(s, "bogus"), {}, "load unknown tab is empty");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
