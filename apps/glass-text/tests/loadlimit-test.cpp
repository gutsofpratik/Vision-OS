// Backend harness (security batch118): loadFile/diffAgainstDisk
// must refuse non-regular files and files over the 16 MB limit
// instead of readAll()ing them unbounded (a symlink to /dev/zero
// hung the editor forever; a huge shared/downloaded text file
// OOMed it). Normal files load byte-exactly as before.
// Run via tests/run-loadlimit-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
    std::fflush(stdout);
}
static bool writeBytes(const QString& path, const QByteArray& bytes) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("glass-test"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-text-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    TextBackend doc;

    // Normal file loads unchanged.
    {
        const QString p = root + "/normal.txt";
        writeBytes(p, "hello\nworld\n");
        QVariantMap r = doc.loadFile(p).toMap();
        check(r.value("ok").toBool()
                  && r.value("text").toString() == "hello\nworld\n",
              "normal file loads intact");
        QVariantMap d = doc.diffAgainstDisk(p, "hello\nworld\n").toMap();
        check(d.value("ok").toBool() && d.value("identical").toBool(),
              "normal diffAgainstDisk identical");
    }
    // Oversized regular file: refused honestly, not read whole.
    {
        const QString p = root + "/huge.txt";
        writeBytes(p, QByteArray(16 * 1024 * 1024 + 1, 'a'));
        QVariantMap r = doc.loadFile(p).toMap();
        check(!r.value("ok").toBool()
                  && r.value("error").toString().contains("16 MB"),
              "oversized file refused with 16 MB limit error ("
                  + r.value("error").toString() + ")");
        QVariantMap d = doc.diffAgainstDisk(p, "x").toMap();
        check(!d.value("ok").toBool()
                  && d.value("error").toString().contains("16 MB"),
              "oversized diffAgainstDisk refused with 16 MB limit error");
    }
    // Symlink to /dev/zero: not a regular file, refused promptly
    // (pre-fix this readAll()ed forever).
    {
        const QString p = root + "/zero.txt";
        QFile::link(QStringLiteral("/dev/zero"), p);
        QVariantMap r = doc.loadFile(p).toMap();
        check(!r.value("ok").toBool(),
              "symlink to /dev/zero refused, no hang");
    }
    std::printf(failures ? "%d failure(s)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
