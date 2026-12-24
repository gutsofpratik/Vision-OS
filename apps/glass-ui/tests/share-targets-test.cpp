// Adaptive share sheet harness: fixture desktop entries in a
// temp XDG tree prove targets appear/disappear with install
// state, carry real names/icons, filter by payload, and launch
// with the right argv (captured by a recorder script).
#include "glassshare.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QFileInfo>
#include <QThread>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int checks = 0, failures = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
static void writeFile(const QString& path, const QString& body) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(body.toUtf8());
}
static QStringList ids(const QVariantList& rows) {
    QStringList out;
    for (const QVariant& v : rows)
        out.append(v.toMap().value(QStringLiteral("id")).toString());
    return out;
}
static QVariantMap rowFor(const QVariantList& rows, const QString& id) {
    for (const QVariant& v : rows)
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return v.toMap();
    return {};
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    const QString data = tmp.path() + QStringLiteral("/data");
    const QString config = tmp.path() + QStringLiteral("/config");
    const QString apps = data + QStringLiteral("/applications");
    const QString record = tmp.path() + QStringLiteral("/record.txt");
    const QString recorder = tmp.path() + QStringLiteral("/recorder.sh");
    writeFile(recorder, QStringLiteral("#!/bin/sh\nprintf '%s\\n' \"$@\" >> ")
                            + record + QStringLiteral("\n"));
    QFile::setPermissions(recorder, QFile::ReadOwner | QFile::WriteOwner
                                        | QFile::ExeOwner);
    qputenv("XDG_DATA_HOME", data.toUtf8());
    qputenv("XDG_DATA_DIRS", tmp.path().toUtf8() + "/empty");
    qputenv("XDG_CONFIG_HOME", config.toUtf8());
    qputenv("HOME", tmp.path().toUtf8());

    auto desktop = [&](const QString& id, const QString& body) {
        writeFile(apps + QLatin1Char('/') + id, body);
    };
    desktop(QStringLiteral("org.glassos.Files.desktop"),
        "[Desktop Entry]\nType=Application\nName=Files\n"
        "Exec=" + recorder + " %f\nIcon=org.glassos.Files\n"
        "Categories=System;FileManager;\nMimeType=inode/directory;\n");
    desktop(QStringLiteral("org.glassos.Photos.desktop"),
        "[Desktop Entry]\nType=Application\nName=Photos\n"
        "Exec=" + recorder + " %F\nIcon=org.glassos.Photos\n"
        "Categories=Graphics;Photography;\nMimeType=image/png;image/jpeg;\n");
    desktop(QStringLiteral("org.glassos.Mail.desktop"),
        "[Desktop Entry]\nType=Application\nName=Mail\n"
        "Exec=" + recorder + " %u\nIcon=org.glassos.Mail\n"
        "Categories=Network;Email;\n"
        "MimeType=x-scheme-handler/mailto;message/rfc822;\n");
    desktop(QStringLiteral("org.glassos.Browser.desktop"),
        "[Desktop Entry]\nType=Application\nName=Browser\n"
        "Exec=" + recorder + " %u\nIcon=org.glassos.Browser\n"
        "Categories=Network;WebBrowser;\n"
        "MimeType=x-scheme-handler/http;x-scheme-handler/https;text/html;\n");
    desktop(QStringLiteral("org.glassos.Settings.desktop"),
        "[Desktop Entry]\nType=Application\nName=Settings\n"
        "Exec=" + recorder + "\nIcon=x\nCategories=Settings;\n"
        "MimeType=image/png;\n");
    desktop(QStringLiteral("hidden.desktop"),
        "[Desktop Entry]\nType=Application\nName=HiddenChat\n"
        "Exec=" + recorder + "\nNoDisplay=true\nCategories=Network;Chat;\n");
    desktop(QStringLiteral("term.desktop"),
        "[Desktop Entry]\nType=Application\nName=TermChat\n"
        "Exec=" + recorder + "\nTerminal=true\nCategories=Network;Chat;\n");
    desktop(QStringLiteral("gone.desktop"),
        "[Desktop Entry]\nType=Application\nName=GoneChat\n"
        "Exec=" + recorder + "\nTryExec=/nonexistent/xyz\n"
        "Categories=Network;Chat;\n");
    // Real icon artwork for Mail in the fixture theme.
    writeFile(data + QStringLiteral(
                  "/icons/hicolor/scalable/apps/org.glassos.Mail.svg"),
              QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg'/>"));

    const QString photo = tmp.path() + QStringLiteral("/pic one.png");
    writeFile(photo, QStringLiteral("png"));
    const QString doc = tmp.path() + QStringLiteral("/notes.txt");
    writeFile(doc, QStringLiteral("hi"));

    GlassShare share;
    // --- files payload from Files: Mail + Photos(mime), no
    // Browser (not html), no Files (self), no Settings/Hidden/
    // Terminal/TryExec-gone, no WhatsApp (not installed).
    QVariantList rows = share.targetsFor(QStringLiteral("files"), {photo},
                                         {}, {}, QStringLiteral("org.glassos.Files.desktop"));
    check(ids(rows).contains(QStringLiteral("org.glassos.Mail.desktop")),
          "files: Mail present");
    check(ids(rows).contains(QStringLiteral("org.glassos.Photos.desktop")),
          "files: mime app Photos present");
    check(!ids(rows).contains(QStringLiteral("org.glassos.Browser.desktop")),
          "files: Browser absent for png");
    check(!ids(rows).contains(QStringLiteral("org.glassos.Files.desktop")),
          "files: self absent");
    check(!ids(rows).contains(QStringLiteral("org.glassos.Settings.desktop")),
          "files: Settings absent");
    check(!ids(rows).contains(QStringLiteral("hidden.desktop")),
          "files: NoDisplay absent");
    check(!ids(rows).contains(QStringLiteral("term.desktop")),
          "files: Terminal absent");
    check(!ids(rows).contains(QStringLiteral("gone.desktop")),
          "files: TryExec-missing absent");
    check(rowFor(rows, QStringLiteral("org.glassos.Mail.desktop"))
                  .value(QStringLiteral("label")).toString()
              == QStringLiteral("Mail"),
          "files: Mail label is real name");
    check(rowFor(rows, QStringLiteral("org.glassos.Mail.desktop"))
                  .value(QStringLiteral("iconUrl")).toString()
              .endsWith(QStringLiteral("org.glassos.Mail.svg")),
          "files: Mail iconUrl is installed artwork");
    check(rowFor(rows, QStringLiteral("org.glassos.Mail.desktop"))
                  .value(QStringLiteral("kind")).toString()
              == QStringLiteral("mail"),
          "files: Mail kind");
    check(rowFor(rows, QStringLiteral("org.glassos.Photos.desktop"))
                  .value(QStringLiteral("detail")).toString()
              == QStringLiteral("Open with"),
          "files: mime app detail");

    // --- install WhatsApp: appears next open, first, with icon.
    desktop(QStringLiteral("whatsapp.desktop"),
        "[Desktop Entry]\nType=Application\nName=WhatsApp\n"
        "Exec=" + recorder + " %u\nIcon=whatsapp\n"
        "Categories=Network;InstantMessaging;\n"
        "MimeType=x-scheme-handler/whatsapp;\n");
    writeFile(data + QStringLiteral(
                  "/icons/hicolor/48x48/apps/whatsapp.png"),
              QStringLiteral("png"));
    rows = share.targetsFor(QStringLiteral("files"), {photo}, {}, {},
                            QStringLiteral("org.glassos.Files.desktop"));
    check(!rows.isEmpty()
              && rows.first().toMap().value(QStringLiteral("label")).toString()
                     == QStringLiteral("WhatsApp"),
          "adaptivity: WhatsApp appears first after install");
    check(rowFor(rows, QStringLiteral("whatsapp.desktop"))
                  .value(QStringLiteral("iconUrl")).toString()
              .endsWith(QStringLiteral("whatsapp.png")),
          "adaptivity: WhatsApp icon resolved");
    check(rowFor(rows, QStringLiteral("whatsapp.desktop"))
                  .value(QStringLiteral("detail")).toString()
              == QStringLiteral("Message"),
          "adaptivity: WhatsApp detail Message");

    // --- remove WhatsApp: gone next open (not faded).
    QFile::remove(apps + QStringLiteral("/whatsapp.desktop"));
    rows = share.targetsFor(QStringLiteral("files"), {photo}, {}, {},
                            QStringLiteral("org.glassos.Files.desktop"));
    check(!ids(rows).contains(QStringLiteral("whatsapp.desktop")),
          "adaptivity: WhatsApp gone after remove");

    // --- url payload: Browser + Mail, no Files, no mime apps.
    rows = share.targetsFor(QStringLiteral("url"), {}, {},
                            QStringLiteral("https://example.com/a?b=1"),
                            QStringLiteral("org.glassos.Browser.desktop"));
    check(ids(rows).contains(QStringLiteral("org.glassos.Mail.desktop")),
          "url: Mail present");
    check(!ids(rows).contains(QStringLiteral("org.glassos.Browser.desktop")),
          "url: self Browser absent");
    check(!ids(rows).contains(QStringLiteral("org.glassos.Files.desktop")),
          "url: Files absent");
    check(!ids(rows).contains(QStringLiteral("org.glassos.Photos.desktop")),
          "url: mime app absent");

    // --- html file: Browser becomes applicable.
    const QString html = tmp.path() + QStringLiteral("/page.html");
    writeFile(html, QStringLiteral("<html/>"));
    rows = share.targetsFor(QStringLiteral("files"), {html}, {}, {},
                            QStringLiteral("org.glassos.Files.desktop"));
    check(ids(rows).contains(QStringLiteral("org.glassos.Browser.desktop")),
          "html file: Browser present");

    // --- from Photos: Files appears (show in folder).
    rows = share.targetsFor(QStringLiteral("files"), {photo}, {}, {},
                            QStringLiteral("org.glassos.Photos.desktop"));
    check(ids(rows).contains(QStringLiteral("org.glassos.Files.desktop")),
          "photos: Files present");
    check(rowFor(rows, QStringLiteral("org.glassos.Files.desktop"))
                  .value(QStringLiteral("detail")).toString()
              == QStringLiteral("Show in folder"),
          "photos: Files detail");

    // --- empty payload / unknown kind: honest empty.
    check(share.targetsFor(QStringLiteral("files"), {}, {}, {}, {}).isEmpty(),
          "empty files payload -> no targets");
    check(share.targetsFor(QStringLiteral("url"), {}, {}, {}, {}).isEmpty(),
          "empty url payload -> no targets");
    check(share.targetsFor(QStringLiteral("bogus"), {photo}, {}, {}, {}).isEmpty(),
          "bogus kind -> no targets");

    // --- text payload: Mail present, Photos absent.
    rows = share.targetsFor(QStringLiteral("text"), {},
                            QStringLiteral("hello"), {}, {});
    check(ids(rows).contains(QStringLiteral("org.glassos.Mail.desktop")),
          "text: Mail present");
    check(!ids(rows).contains(QStringLiteral("org.glassos.Photos.desktop")),
          "text: Photos absent");

    // --- launch: Mail gets mailto with subject+attachment path.
    QVariantMap r = share.shareTo(QStringLiteral("org.glassos.Mail.desktop"),
                                  QStringLiteral("files"), {photo}, {}, {},
                                  QStringLiteral("pic one.png"));
    check(r.value(QStringLiteral("ok")).toBool(), "launch mail ok");
    // --- launch: removed app reports honestly.
    r = share.shareTo(QStringLiteral("whatsapp.desktop"),
                      QStringLiteral("files"), {photo}, {}, {}, {});
    check(!r.value(QStringLiteral("ok")).toBool(),
          "launch removed app fails honestly");
    check(r.value(QStringLiteral("message")).toString()
              .contains(QStringLiteral("no longer installed")),
          "launch removed app message");
    // --- launch: mime app gets the file path.
    r = share.shareTo(QStringLiteral("org.glassos.Photos.desktop"),
                      QStringLiteral("files"), {photo}, {}, {}, {});
    check(r.value(QStringLiteral("ok")).toBool(), "launch photos ok");
    // --- launch: Files gets the parent folder.
    r = share.shareTo(QStringLiteral("org.glassos.Files.desktop"),
                      QStringLiteral("files"), {photo}, {}, {}, {});
    check(r.value(QStringLiteral("ok")).toBool(), "launch files ok");
    // --- launch: Browser gets the URL.
    r = share.shareTo(QStringLiteral("org.glassos.Browser.desktop"),
                      QStringLiteral("url"), {}, {},
                      QStringLiteral("https://example.com/x"), {});
    check(r.value(QStringLiteral("ok")).toBool(), "launch browser ok");

    // Wait for detached recorders, then verify argv.
    for (int i = 0; i < 50; ++i) {
        QCoreApplication::processEvents();
        QFile f(record);
        if (f.open(QIODevice::ReadOnly)
            && QString::fromUtf8(f.readAll()).count(QLatin1Char('\n')) >= 4)
            break;
        QThread::msleep(50);
    }
    QFile f(record);
    f.open(QIODevice::ReadOnly);
    const QString recorded = QString::fromUtf8(f.readAll());
    check(recorded.contains(QStringLiteral("mailto:?subject=pic%20one.png")),
          "argv: mailto subject encoded");
    check(recorded.contains(QStringLiteral("Attachment%3A%20")),
          "argv: mailto body carries attachment path");
    check(recorded.contains(photo), "argv: mime app got file path");
    check(recorded.contains(tmp.path() + QLatin1Char('\n')),
          "argv: Files got parent folder");
    check(recorded.contains(QStringLiteral("https://example.com/x")),
          "argv: Browser got URL");

    // --- WhatsApp launch shapes a wa.me link for a URL payload.
    desktop(QStringLiteral("whatsapp.desktop"),
        "[Desktop Entry]\nType=Application\nName=WhatsApp\n"
        "Exec=" + recorder + " %u\nIcon=whatsapp\n"
        "Categories=Network;InstantMessaging;\n");
    QFile::remove(record);
    r = share.shareTo(QStringLiteral("whatsapp.desktop"),
                      QStringLiteral("url"), {}, {},
                      QStringLiteral("https://example.com/y"), {});
    check(r.value(QStringLiteral("ok")).toBool(), "launch whatsapp ok");
    for (int i = 0; i < 50 && !QFile::exists(record); ++i)
        QThread::msleep(50);
    QFile f2(record);
    f2.open(QIODevice::ReadOnly);
    check(QString::fromUtf8(f2.readAll())
              .contains(QStringLiteral("https://wa.me/?text=")),
          "argv: WhatsApp wa.me share link");

    // --- batch361: planted desktop/mimeapps entries must not
    // hang or OOM the share sheet, and hook env must not ride
    // into the launched share target.
    {
        const QString envRecord = tmp.path() + QStringLiteral("/env.txt");
        const QString envRecorder = tmp.path() + QStringLiteral("/env-recorder.sh");
        writeFile(envRecorder,
            QStringLiteral("#!/bin/sh\n{ echo \"BASH_ENV=$BASH_ENV\"; "
                           "echo \"QT_PLUGIN_PATH=$QT_PLUGIN_PATH\"; "
                           "echo \"PYTHONPATH=$PYTHONPATH\"; "
                           "echo \"LD_PRELOAD=$LD_PRELOAD\"; "
                           "echo \"PATH=$PATH\"; } > ")
            + envRecord + QStringLiteral("\n"));
        QFile::setPermissions(envRecorder, QFile::ReadOwner | QFile::WriteOwner
                                               | QFile::ExeOwner);
        desktop(QStringLiteral("envchat.desktop"),
            "[Desktop Entry]\nType=Application\nName=EnvChat\n"
            "Exec=" + envRecorder + " %u\nCategories=Network;Chat;\n");
        qputenv("BASH_ENV", "/tmp/planted-bash-env");
        qputenv("QT_PLUGIN_PATH", "/tmp/planted-qt-plugins");
        qputenv("PYTHONPATH", "/tmp/planted-python");
        qputenv("LD_PRELOAD", "/tmp/planted.so");
        qputenv("PATH", "/tmp/planted-bin:/usr/bin:/bin");
        r = share.shareTo(QStringLiteral("envchat.desktop"),
                          QStringLiteral("url"), {}, {},
                          QStringLiteral("https://example.com/z"), {});
        check(r.value(QStringLiteral("ok")).toBool(), "batch361 env launch ok");
        for (int i = 0; i < 50 && !QFile::exists(envRecord); ++i)
            QThread::msleep(50);
        QFile ef(envRecord); ef.open(QIODevice::ReadOnly);
        const QString envDump = QString::fromUtf8(ef.readAll());
        check(!envDump.contains(QStringLiteral("planted")),
              "batch361 hook env scrubbed from share child");
        check(envDump.contains(QStringLiteral(
                  "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin")),
              "batch361 share child PATH pinned trusted");
        qunsetenv("BASH_ENV"); qunsetenv("QT_PLUGIN_PATH");
        qunsetenv("PYTHONPATH"); qunsetenv("LD_PRELOAD");
        QFile::remove(apps + QStringLiteral("/envchat.desktop"));

        // Oversize regular .desktop: skipped, sheet still works.
        desktop(QStringLiteral("huge.desktop"),
            "[Desktop Entry]\nType=Application\nName=HugeChat\nExec="
            + recorder + "\nCategories=Network;Chat;\n#"
            + QString(2 * 1024 * 1024, QLatin1Char('x')) + "\n");
        rows = share.targetsFor(QStringLiteral("text"), {}, QStringLiteral("hi"), {}, {});
        check(!ids(rows).contains(QStringLiteral("huge.desktop")),
              "batch361 oversize desktop skipped");
        check(ids(rows).contains(QStringLiteral("org.glassos.Mail.desktop")),
              "batch361 sheet works beside oversize desktop");
        QFile::remove(apps + QStringLiteral("/huge.desktop"));
        std::printf("batch361 env+oversize done\n"); std::fflush(stdout);

        // Symlink to /dev/zero: wrong-type, must not stream.
        ::symlink("/dev/zero", (apps + QStringLiteral("/zero.desktop")).toLocal8Bit().constData());
        rows = share.targetsFor(QStringLiteral("text"), {}, QStringLiteral("hi"), {}, {});
        check(!ids(rows).contains(QStringLiteral("zero.desktop")),
              "batch361 /dev/zero desktop skipped");
        check(ids(rows).contains(QStringLiteral("org.glassos.Mail.desktop")),
              "batch361 sheet works beside /dev/zero desktop");
        QFile::remove(apps + QStringLiteral("/zero.desktop"));
        std::printf("batch361 zero done\n"); std::fflush(stdout);

        // FIFO .desktop + FIFO mimeapps.list: must not block.
        ::mkfifo((apps + QStringLiteral("/fifo.desktop")).toLocal8Bit().constData(), 0600);
        QDir().mkpath(config);
        const QString mimeFifo = tmp.path() + QStringLiteral("/mimeapps-fifo");
        ::mkfifo(mimeFifo.toLocal8Bit().constData(), 0600);
        ::symlink(mimeFifo.toLocal8Bit().constData(),
                  (config + QStringLiteral("/mimeapps.list")).toLocal8Bit().constData());
        rows = share.targetsFor(QStringLiteral("text"), {}, QStringLiteral("hi"), {}, {});
        check(!ids(rows).contains(QStringLiteral("fifo.desktop")),
              "batch361 FIFO desktop skipped");
        check(ids(rows).contains(QStringLiteral("org.glassos.Mail.desktop")),
              "batch361 sheet works beside FIFO desktop+mimeapps");
        std::printf("batch361 fifo done\n"); std::fflush(stdout);
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
