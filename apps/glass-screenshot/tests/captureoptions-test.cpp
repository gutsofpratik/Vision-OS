// Harness for src/captureoptions.* — location catalog/sanitize/dir
// resolution, QSettings persistence round-trips (incl. corrupt
// stored values), spectacle argument building (modes, delay
// clamping + ms conversion, --pointer), and never-overwrite naming.
#include "captureoptions.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QFileInfo>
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
                    qPrintable(got.join(QLatin1Char(' '))),
                    qPrintable(want.join(QLatin1Char(' '))));
    }
}
using namespace shotoptions;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Catalog: menu order, labels, defaults.
    checkList(locationKeys(),
              {"pictures", "desktop", "documents", "downloads"},
              "four locations in menu order");
    check(locationLabel("pictures") == "Pictures", "pictures label");
    check(locationLabel("desktop") == "Desktop", "desktop label");
    check(locationLabel("documents") == "Documents", "documents label");
    check(locationLabel("downloads") == "Downloads", "downloads label");
    check(locationLabel("nope").isEmpty(), "unknown label is empty");
    check(Options{}.saveLocation == "pictures", "default is Pictures");
    check(!Options{}.includePointer && !Options{}.copyAfter,
          "pointer/copy default off (previous behaviour)");

    // Sanitize + dir resolution.
    check(sanitizeLocation("desktop") == "desktop", "known key survives");
    check(sanitizeLocation("") == "pictures", "empty falls back");
    check(sanitizeLocation("../../etc") == "pictures",
          "path-like junk falls back, never a folder");
    check(locationDir("desktop", "/home/u") == "/home/u/Desktop",
          "desktop dir");
    check(locationDir("downloads", "/home/u/") == "/home/u/Downloads",
          "trailing slash on home is trimmed");
    check(locationDir("bogus", "/home/u") == "/home/u/Pictures",
          "unknown key resolves to Pictures");

    // Persistence round-trip in a temp INI file.
    QTemporaryDir tmp;
    check(tmp.isValid(), "temp dir");
    const QString ini = tmp.path() + "/settings.ini";
    {
        QSettings s(ini, QSettings::IniFormat);
        Options fresh = load(s);
        check(fresh.saveLocation == "pictures" && !fresh.includePointer
                  && !fresh.copyAfter,
              "empty settings load as defaults");
        save(s, {"desktop", true, true, QString()});
        s.sync();
    }
    {
        QSettings s(ini, QSettings::IniFormat);
        Options back = load(s);
        check(back.saveLocation == "desktop" && back.includePointer
                  && back.copyAfter,
              "saved options round-trip");
        // Corrupt the stored location; load must sanitize, and the
        // booleans must survive untouched.
        s.setValue("capture/saveLocation", "moon");
        s.sync();
        Options healed = load(s);
        check(healed.saveLocation == "pictures" && healed.includePointer,
              "corrupt location heals to Pictures, toggles kept");
        // save() never persists an unknown key either.
        save(s, {"moon", false, false, QString()});
        s.sync();
        check(s.value("capture/saveLocation").toString() == "pictures",
              "save sanitizes before writing");
    }

    // Custom folder (Other Folder…).
    check(isKnownLocation("custom") && locationLabel("custom") == "Other Folder…",
          "custom is a known location");
    check(sanitizeCustomDir("/home/u/Shots", "/home/u") == "/home/u/Shots",
          "absolute custom dir survives");
    check(sanitizeCustomDir("~/Shots//2026/", "/home/u") == "/home/u/Shots/2026",
          "~/ expands and cleans");
    check(sanitizeCustomDir("relative/shots", "/home/u").isEmpty(),
          "relative custom dir rejected");
    check(sanitizeCustomDir("/", "/home/u").isEmpty(),
          "root is never a capture folder");
    check(sanitizeCustomDir("", "/home/u").isEmpty()
              && sanitizeCustomDir("~/Shots", "").isEmpty(),
          "empty / unexpandable custom dir rejected");
    check(sanitizeLocation("custom", "/home/u/Shots") == "custom",
          "custom with a folder survives");
    check(sanitizeLocation("custom", "") == "pictures",
          "custom without a folder heals to Pictures");
    check(locationDir("custom", "/home/u", "/data/shots") == "/data/shots",
          "custom dir resolves verbatim");
    check(locationDir("custom", "/home/u", "") == "/home/u/Pictures",
          "custom without folder resolves to Pictures");
    {
        QSettings s(ini, QSettings::IniFormat);
        Options o; o.saveLocation = "custom";
        o.customDir = "/data/my shots"; o.copyAfter = true;
        save(s, o); s.sync();
        Options back = load(s);
        check(back.saveLocation == "custom"
                  && back.customDir == "/data/my shots" && back.copyAfter,
              "custom folder round-trips");
        s.setValue("capture/customDir", "relative/junk"); s.sync();
        Options healed = load(s);
        check(healed.saveLocation == "pictures" && healed.customDir.isEmpty(),
              "corrupt custom folder heals to Pictures");
    }

    // Argument building.
    checkList(captureArgs("full", 0, false, "/x/a.png"),
              {"-f", "-b", "-o", "/x/a.png"}, "full, no delay/pointer");
    checkList(captureArgs("window", 5, true, "/x/a.png"),
              {"-a", "-d", "5000", "--pointer", "-b", "-o", "/x/a.png"},
              "window + 5 s in ms + pointer");
    checkList(captureArgs("region", 10, false, "/x/a.png"),
              {"-r", "-d", "10000", "-b", "-o", "/x/a.png"},
              "region + 10 s in ms");
    checkList(captureArgs("full", 999, false, "/x/a.png"),
              {"-f", "-d", "60000", "-b", "-o", "/x/a.png"},
              "delay clamps to 60 s");
    checkList(captureArgs("full", -3, false, "/x/a.png"),
              {"-f", "-b", "-o", "/x/a.png"}, "negative delay = none");
    check(captureArgs("sideways", 0, true, "/x/a.png").isEmpty(),
          "unknown mode builds no command");
    check(modeLabel("full") == "full screen"
              && modeLabel("monitor") == "current monitor"
              && modeLabel("window") == "active window"
              && modeLabel("cursor") == "window under cursor"
              && modeLabel("region") == "rectangular region"
              && modeLabel("sideways").isEmpty(),
          "mode labels (Spectacle set)");

    // Spectacle modes + options (Dec 23 parity).
    checkList(captureArgs("monitor", 0, false, true, false, true, "/x/a.png"),
              {"-m", "-b", "-o", "/x/a.png"}, "current monitor");
    checkList(captureArgs("cursor", 0, false, true, false, true, "/x/a.png"),
              {"-u", "-b", "-o", "/x/a.png"},
              "window under cursor incl. pop-up parents");
    checkList(captureArgs("cursor", 0, false, true, false, false, "/x/a.png"),
              {"-t", "-b", "-o", "/x/a.png"},
              "pop-up only = transient-only");
    checkList(captureArgs("window", 0, false, false, false, true, "/x/a.png"),
              {"-a", "-e", "-b", "-o", "/x/a.png"},
              "no decorations on active window");
    checkList(captureArgs("cursor", 0, true, false, false, true, "/x/a.png"),
              {"-u", "--pointer", "-e", "-b", "-o", "/x/a.png"},
              "pointer + no decorations on cursor window");
    checkList(captureArgs("full", 0, false, false, false, true, "/x/a.png"),
              {"-f", "-b", "-o", "/x/a.png"},
              "decorations flag never sent for full screen");
    checkList(captureArgs("region", 0, false, false, false, true, "/x/a.png"),
              {"-r", "-b", "-o", "/x/a.png"},
              "decorations flag never sent for region");
    checkList(captureArgs("full", 10, false, true, true, true, "/x/a.png"),
              {"-f", "-w", "-b", "-o", "/x/a.png"},
              "on-click replaces the delay");
    checkList(captureArgs("region", 3, true, true, true, true, "/x/a.png"),
              {"-r", "-w", "--pointer", "-b", "-o", "/x/a.png"},
              "on-click region + pointer, no delay arg");
    check(captureArgs("sideways", 0, false, false, true, false, "/x/a.png")
              .isEmpty(),
          "unknown mode with options builds no command");
    check(Options{}.includeDecorations && !Options{}.onClick
              && Options{}.includePopupParents,
          "Spectacle option defaults");
    {
        QSettings s(ini, QSettings::IniFormat);
        Options o; o.includeDecorations = false; o.onClick = true;
        o.includePopupParents = false;
        save(s, o); s.sync();
        Options back = load(s);
        check(!back.includeDecorations && back.onClick
                  && !back.includePopupParents,
              "Spectacle options round-trip");
        save(s, Options{}); s.sync();
        Options healed = load(s);
        check(healed.includeDecorations && !healed.onClick
                  && healed.includePopupParents,
              "defaults round-trip");
    }

    // Never-overwrite naming against real files.
    const QString dir = tmp.path();
    const QString stamp = "2026-12-19 04.53.20";
    const QString first = uniqueCapturePath(dir, stamp);
    check(first == dir + "/Glass Screenshot " + stamp + ".png",
          "first name is the plain timestamped name");
    QFile f1(first); check(f1.open(QIODevice::WriteOnly), "create first");
    f1.close();
    const QString second = uniqueCapturePath(dir, stamp);
    check(second == dir + "/Glass Screenshot " + stamp + " 2.png",
          "collision appends 2");
    QFile f2(second); check(f2.open(QIODevice::WriteOnly), "create second");
    f2.close();
    check(uniqueCapturePath(dir, stamp)
              == dir + "/Glass Screenshot " + stamp + " 3.png",
          "second collision appends 3");

    // Security batch456: a planted DANGLING symlink at the next
    // capture name must count as taken. QFileInfo::exists()
    // follows the link, so the old check handed the name to
    // spectacle -o, which wrote the PNG through the link and
    // created/overwrote the target outside the save folder.
    const QString stamp2 = "2026-12-24 09.45.00";
    const QString victim = dir + "/victim-outside.png";
    const QString planted = dir + "/Glass Screenshot " + stamp2 + ".png";
    check(QFile::link(victim, planted), "plant dangling capture-name link");
    check(QFileInfo(planted).isSymLink() && !QFileInfo::exists(planted),
          "planted link is dangling");
    const QString afterPlant = uniqueCapturePath(dir, stamp2);
    check(afterPlant == dir + "/Glass Screenshot " + stamp2 + " 2.png",
          "dangling symlink capture name is skipped");
    check(!QFileInfo::exists(victim),
          "choosing a capture name creates no link target");
    const QString planted2 = dir + "/Glass Screenshot " + stamp2 + " 2.png";
    check(QFile::link(victim, planted2), "plant second dangling link");
    check(uniqueCapturePath(dir, stamp2)
              == dir + "/Glass Screenshot " + stamp2 + " 3.png",
          "second dangling symlink capture name is skipped");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
