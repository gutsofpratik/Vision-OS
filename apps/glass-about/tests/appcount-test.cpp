// Backend batch698: About "Installed applications" must count
// each desktop id once, the way the launcher resolves it: a
// user/local shadow of a system entry is the same application
// (Vision itself ships NoDisplay shadows in
// /usr/local/share/applications for upstream entries in
// /usr/share/applications), and NoDisplay/Hidden entries are
// not applications the user can launch. HOME is a throwaway
// dir set by tests/run-appcount-test.sh; the system dirs are
// read as-is and only the delta is judged.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QString& body) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Text)
        && f.write(body.toUtf8()) == body.toUtf8().size();
}
static int installedCount(AboutBackend& b) {
    b.refresh();
    for (const QVariant& nodeV : b.tree()) {
        const QVariantMap node = nodeV.toMap();
        if (node.value(QStringLiteral("name")).toString()
                != QStringLiteral("Software"))
            continue;
        for (const QVariant& childV :
             node.value(QStringLiteral("children")).toList()) {
            const QVariantMap child = childV.toMap();
            if (child.value(QStringLiteral("name")).toString()
                    != QStringLiteral("Applications"))
                continue;
            for (const QVariant& rowV :
                 child.value(QStringLiteral("rows")).toList()) {
                const QVariantMap row = rowV.toMap();
                if (row.value(QStringLiteral("label")).toString()
                        == QStringLiteral("Installed applications"))
                    return row.value(QStringLiteral("value"))
                        .toString().split(QLatin1Char(' '))
                        .first().toInt();
            }
        }
    }
    return -1;
}
static QString entry(const QString& extra) {
    return QStringLiteral("[Desktop Entry]\nType=Application\n"
                          "Name=Batch698\nExec=/bin/true\n")
        + extra;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    AboutBackend b;
    const int before = installedCount(b);
    check(before >= 0, "baseline count readable");

    const QString dir = QDir::homePath()
        + QStringLiteral("/.local/share/applications");
    QDir().mkpath(dir);
    // A visible user application: +1.
    writeFile(dir + QStringLiteral("/batch698-visible.desktop"),
              entry(QString()));
    // NoDisplay helper and Hidden entry: not launchable apps.
    writeFile(dir + QStringLiteral("/batch698-nodisplay.desktop"),
              entry(QStringLiteral("NoDisplay=true\n")));
    writeFile(dir + QStringLiteral("/batch698-hidden.desktop"),
              entry(QStringLiteral("Hidden=true\n")));
    // A user shadow of a system entry (same desktop id) is the
    // same application, not a second one. Pick a system entry
    // that is itself visible so the baseline counted it.
    QString shadow;
    for (const QString& sysDir :
         {QStringLiteral("/usr/share/applications"),
          QStringLiteral("/usr/local/share/applications")}) {
        const QStringList names = QDir(sysDir).entryList(
            {QStringLiteral("*.desktop")}, QDir::Files, QDir::Name);
        for (const QString& name : names) {
            QFile f(QDir(sysDir).filePath(name));
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;
            const QString body = QString::fromUtf8(f.read(65536));
            if (body.contains(QStringLiteral("Type=Application"))
                    && !body.contains(QStringLiteral("NoDisplay=true"))
                    && !body.contains(QStringLiteral("Hidden=true"))) {
                shadow = name;
                break;
            }
        }
        if (!shadow.isEmpty()) break;
    }
    if (!shadow.isEmpty())
        writeFile(dir + QLatin1Char('/') + shadow, entry(QString()));

    const int after = installedCount(b);
    check(after == before + 1,
          QStringLiteral("only the visible new app adds to the "
                         "count (before %1, after %2, shadow %3)")
              .arg(before).arg(after)
              .arg(shadow.isEmpty() ? QStringLiteral("none")
                                    : shadow));
    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
