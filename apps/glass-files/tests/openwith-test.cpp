// Standalone harness for src/openwith.cpp: desktop-entry
// discovery (shadowing, Hidden, NoDisplay, TryExec, OnlyShowIn,
// subdir ids), MIME matching (exact/parent/wildcard), mimeapps
// ordering (default > added > name, removed excluded), Exec
// expansion (%f/%F/%u/%U/%i/%c/%k/%%, quoting, deprecated codes,
// no-code append), setDefault preservation, and a real launch of
// a fixture app. Temp dirs only; host applications untouched.
#include "openwith.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void expect(const QString& what, const QString& got,
                   const QString& want) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got [%s] want [%s]\n", qPrintable(what),
                    qPrintable(got), qPrintable(want));
    }
}
static void expectTrue(const QString& what, bool got) {
    expect(what, got ? QStringLiteral("true") : QStringLiteral("false"),
           QStringLiteral("true"));
}

static void writeFile(const QString& path, const QString& text,
                      bool executable = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)
        || f.write(text.toUtf8()) != text.toUtf8().size())
        std::printf("FAIL fixture write %s\n", qPrintable(path));
    f.close();
    if (executable)
        QFile::setPermissions(path, QFile::permissions(path)
                                        | QFileDevice::ExeOwner);
}
static QString desktop(const QString& name, const QString& exec,
                       const QString& extra = {}) {
    return QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\n"
                          "Exec=%2\n%3")
        .arg(name, exec, extra);
}
static QString ids(const QList<OpenWith::App>& apps) {
    QStringList out;
    for (const auto& a : apps) out.append(a.id);
    return out.join(QLatin1Char('|'));
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString user = tmp.filePath(QStringLiteral("user-share"));
    const QString system = tmp.filePath(QStringLiteral("system-share"));
    const QString config = tmp.filePath(QStringLiteral("config"));
    const QString uApps = user + QStringLiteral("/applications");
    const QString sApps = system + QStringLiteral("/applications");

    // A real fixture program that records its argv.
    const QString recorder = tmp.filePath(QStringLiteral("record.sh"));
    const QString recordOut = tmp.filePath(QStringLiteral("recorded.txt"));
    writeFile(recorder,
              QStringLiteral("#!/bin/sh\nprintf '%s\\n' \"$@\" > %1\n")
                  .arg(recordOut),
              true);

    writeFile(sApps + "/alpha.desktop",
              desktop("Alpha Text", recorder + " %F",
                      "MimeType=text/plain;\nComment=System alpha\n"));
    writeFile(sApps + "/beta.desktop",
              desktop("Beta Text", recorder + " %f",
                      "MimeType=text/plain;text/html;\n"));
    writeFile(sApps + "/gamma.desktop",
              desktop("Gamma Images", recorder + " %U",
                      "MimeType=image/*;\n"));
    writeFile(sApps + "/hidden.desktop",
              desktop("Hidden", recorder, "MimeType=text/plain;\nHidden=true\n"));
    writeFile(sApps + "/nodisplay.desktop",
              desktop("NoDisplay", recorder,
                      "MimeType=text/plain;\nNoDisplay=true\n"));
    writeFile(sApps + "/badtry.desktop",
              desktop("BadTry", recorder,
                      "MimeType=text/plain;\nTryExec=/nonexistent/nope\n"));
    writeFile(sApps + "/onlykde.desktop",
              desktop("OnlyKDE", recorder,
                      "MimeType=text/plain;\nOnlyShowIn=KDE;\n"));
    writeFile(sApps + "/link.desktop",
              "[Desktop Entry]\nType=Link\nName=Link\nURL=https://x\n");
    writeFile(sApps + "/sub/delta.desktop",
              desktop("Delta", recorder + " --file=%f %% %c %k %i %d",
                      "MimeType=text/x-c;\nIcon=delta-icon\n"));
    // User shadows system alpha with a different name; user also
    // hides beta via Hidden=true.
    writeFile(uApps + "/alpha.desktop",
              desktop("Alpha Mine", recorder + " %F",
                      "MimeType=text/plain;\n"));
    writeFile(uApps + "/beta.desktop",
              desktop("Beta", recorder, "Hidden=true\n"));

    OpenWith::Roots roots;
    roots.dataDirs = {user, system};
    roots.configHome = config;
    roots.configDirs = {};

    // Discovery: shadow wins, hidden/tryexec/onlyshowin/link
    // excluded, subdir id dashed. NoDisplay is excluded from
    // allApps (app lists) but stays a valid MIME handler
    // (system Preview viewer, Dec 26 2026).
    expect("allApps", ids(OpenWith::allApps(roots)),
           "alpha.desktop|sub-delta.desktop|gamma.desktop");
    expect("shadow name", OpenWith::findApp("alpha.desktop", roots).name,
           "Alpha Mine");

    // Matching: exact, parent chain, wildcard, no match.
    expect("text/plain", ids(OpenWith::appsFor(
               "text/plain", {"text/plain", "application/octet-stream"},
               roots)),
           "alpha.desktop|nodisplay.desktop");
    expectTrue("nodisplay handler flagged",
               OpenWith::findApp("nodisplay.desktop", roots).noDisplay);
    expect("parent chain", ids(OpenWith::appsFor(
               "text/x-c", {"text/x-c", "text/plain"}, roots)),
           "alpha.desktop|sub-delta.desktop|nodisplay.desktop");
    expect("wildcard", ids(OpenWith::appsFor("image/png", {"image/png"},
                                             roots)),
           "gamma.desktop");
    expect("no match", ids(OpenWith::appsFor("audio/mpeg",
                                             {"audio/mpeg"}, roots)),
           "");

    // mimeapps: default beats name order; removed excludes.
    writeFile(config + "/mimeapps.list",
              "[Default Applications]\n"
              "text/x-c=sub-delta.desktop;\n"
              "[Added Associations]\n"
              "text/plain=gamma.desktop;\n"
              "[Removed Associations]\n"
              "image/png=gamma.desktop;\n"
              "[X-Custom]\nkeep=me\n");
    const auto forC = OpenWith::appsFor(
        "text/x-c", {"text/x-c", "text/plain"}, roots);
    expect("default first", ids(forC), "sub-delta.desktop|alpha.desktop|nodisplay.desktop");
    expectTrue("default flagged", !forC.isEmpty() && forC.first().isDefault);
    expect("removed excluded",
           ids(OpenWith::appsFor("image/png", {"image/png"}, roots)), "");

    // setDefault: writes default + added, preserves other content.
    QString err;
    expectTrue("setDefault",
               OpenWith::setDefault("text/plain", "alpha.desktop", roots,
                                    &err));
    QFile mimeapps(config + "/mimeapps.list");
    mimeapps.open(QIODevice::ReadOnly);
    const QString written = QString::fromUtf8(mimeapps.readAll());
    expectTrue("custom section kept", written.contains("[X-Custom]\nkeep=me"));
    expectTrue("default written",
               written.contains("text/plain=alpha.desktop;"));
    expectTrue("removed kept",
               written.contains("[Removed Associations]"));
    const auto forText = OpenWith::appsFor("text/plain", {"text/plain"},
                                           roots);
    expectTrue("new default flagged",
               !forText.isEmpty() && forText.first().isDefault
                   && forText.first().id == "alpha.desktop");

    // Exec expansion.
    const OpenWith::App delta = OpenWith::findApp("sub-delta.desktop", roots);
    expect("expand embedded",
           OpenWith::expandExec(delta, {"/tmp/a b.c", "/tmp/two.c"})
               .join(QLatin1Char('|')),
           recorder + "|--file=/tmp/a b.c|%|Delta|" + sApps
               + "/sub/delta.desktop|--icon|delta-icon");
    expectTrue("delta not multi", !OpenWith::execIsMulti(delta));
    const OpenWith::App alpha = OpenWith::findApp("alpha.desktop", roots);
    expectTrue("alpha multi", OpenWith::execIsMulti(alpha));
    expect("expand %F",
           OpenWith::expandExec(alpha, {"/tmp/one", "/tmp/two"})
               .join(QLatin1Char('|')),
           recorder + "|/tmp/one|/tmp/two");
    OpenWith::App quoted;
    quoted.name = "Quoted";
    quoted.exec = QStringLiteral("prog \"--title=a b\" %u %%");
    expect("expand quoted %u",
           OpenWith::expandExec(quoted, {"/tmp/x y.txt"})
               .join(QLatin1Char('|')),
           "prog|--title=a b|file:///tmp/x%20y.txt|%");
    OpenWith::App bare;
    bare.name = "Bare";
    bare.exec = QStringLiteral("prog --flag");
    expect("expand no-code appends",
           OpenWith::expandExec(bare, {"/tmp/one"}).join(QLatin1Char('|')),
           "prog|--flag|/tmp/one");

    // Launching the app itself: bare %f/%u vanish instead of
    // becoming an empty-string filename argument.
    OpenWith::App fileApp;
    fileApp.name = "FileApp";
    fileApp.exec = QStringLiteral("prog %f");
    expect("expand %f no file",
           OpenWith::expandExec(fileApp, {}).join(QLatin1Char('|')),
           "prog");
    fileApp.exec = QStringLiteral("prog %u --flag");
    expect("expand %u no file",
           OpenWith::expandExec(fileApp, {}).join(QLatin1Char('|')),
           "prog|--flag");

    // Explicit .desktop file (Files browsing Applications): the
    // entry presents as its app even when NoDisplay hides it from
    // launchers, and Type=Link carries its URL.
    writeFile(sApps + "/nodisplay.desktop",
              "[Desktop Entry]\nType=Application\nName=Hidden App\n"
              "Exec=hiddenapp %f\nIcon=hidden-icon\nNoDisplay=true\n");
    const OpenWith::App hiddenApp =
        OpenWith::appForDesktopFile(sApps + "/nodisplay.desktop");
    expect("explicit nodisplay name", hiddenApp.name, "Hidden App");
    expect("explicit nodisplay icon", hiddenApp.icon, "hidden-icon");
    writeFile(sApps + "/link.desktop",
              "[Desktop Entry]\nType=Link\nName=Example\n"
              "URL=https://example.org/\nIcon=web-browser\n");
    const OpenWith::App linkApp =
        OpenWith::appForDesktopFile(sApps + "/link.desktop");
    expect("explicit link name", linkApp.name, "Example");
    expect("explicit link url", linkApp.url, "https://example.org/");
    writeFile(sApps + "/junk.desktop", "not a desktop entry\n");
    expectTrue("explicit junk rejected",
               OpenWith::appForDesktopFile(sApps + "/junk.desktop")
                   .name.isEmpty());

    // Real launch through the expanded argv.
    const QStringList argv2 =
        OpenWith::expandExec(alpha, {"/tmp/one file.txt", "/tmp/two.txt"});
    QProcess proc;
    proc.setProgram(argv2.first());
    proc.setArguments(argv2.mid(1));
    expectTrue("launch starts", proc.startDetached());
    // Security batch68 (testing67 race): redirection creates
    // the receipt before printf flushes; wait for both argv
    // lines, not mere existence.
    auto waitForRecord = [&] {
        for (int i = 0; i < 50; ++i) {
            QFile probe(recordOut);
            if (probe.open(QIODevice::ReadOnly)
                && QString::fromUtf8(probe.readAll())
                       .contains(QStringLiteral("/tmp/two.txt\n")))
                return true;
            QProcess::execute(QStringLiteral("sleep"),
                              {QStringLiteral("0.1")});
        }
        return false;
    };
    expectTrue("launch receipt complete", waitForRecord());
    QFile rec(recordOut);
    rec.open(QIODevice::ReadOnly);
    expect("launch argv", QString::fromUtf8(rec.readAll()),
           "/tmp/one file.txt\n/tmp/two.txt\n");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
