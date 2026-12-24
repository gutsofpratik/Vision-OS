// Backend batch473: Recorder recordings list (refresh) must stay
// bounded and honest on hostile ~/Recordings contents: a planted
// FIFO named *.wav (or a symlink to one) is not a recording and
// must not be listed as a deletable memo, the scan must cap how
// many recordings it loads, sizeKb must not wrap negative for a
// multi-TB (sparse) memo, and bidi/control characters in a
// filename must not spoof the name shown in the list/delete
// alert. Normal memos (incl. symlink-to-regular) unchanged; the
// path stays byte-exact so Delete still targets the real file.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    std::fflush(stdout);
    if (!ok) ++failures;
}
static bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
static QVariantMap findRec(const QVariantList& recs, const QString& suffix) {
    for (const QVariant& v : recs) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("path")).toString().endsWith(suffix))
            return m;
    }
    return {};
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir home;
    if (!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    const QString folder = home.path() + QStringLiteral("/Recordings");
    QDir().mkpath(folder);
    writeFile(folder + QStringLiteral("/Memo real.wav"), "RIFFfake");
    const QString spoofName = QStringLiteral("Safe\u202Eevil\u0007.wav");
    writeFile(folder + QLatin1Char('/') + spoofName, "RIFFspoof");
    {
        QFile big(folder + QStringLiteral("/Huge.wav"));
        if (big.open(QIODevice::WriteOnly))
            big.resize(qint64(3) * 1024 * 1024 * 1024 * 1024);
    }
    const QString fifo = folder + QStringLiteral("/Pipe.wav");
    ::mkfifo(fifo.toUtf8().constData(), 0600);
    QFile::link(fifo, folder + QStringLiteral("/LinkPipe.wav"));
    QFile::link(folder + QStringLiteral("/Memo real.wav"),
                folder + QStringLiteral("/Linked.wav"));
    QFile::link(folder + QStringLiteral("/no-such-target.wav"),
                folder + QStringLiteral("/Dangling.wav"));

    RecorderBackend backend;
    const QVariantList listed = backend.recordings();
    check("normal memo listed",
          !findRec(listed, QStringLiteral("/Memo real.wav")).isEmpty());
    check("symlink-to-regular memo still listed",
          !findRec(listed, QStringLiteral("/Linked.wav")).isEmpty());
    check("FIFO not listed as a recording",
          findRec(listed, QStringLiteral("/Pipe.wav")).isEmpty());
    check("symlink-to-FIFO not listed as a recording",
          findRec(listed, QStringLiteral("/LinkPipe.wav")).isEmpty());
    check("dangling symlink not listed as a recording",
          findRec(listed, QStringLiteral("/Dangling.wav")).isEmpty());
    const QVariantMap huge = findRec(listed, QStringLiteral("/Huge.wav"));
    check("sizeKb does not wrap negative on 3 TiB memo",
          huge.value(QStringLiteral("sizeKb")).toLongLong()
              == qint64(3) * 1024 * 1024 * 1024);
    const QVariantMap spoof = findRec(listed, spoofName);
    const QString name = spoof.value(QStringLiteral("name")).toString();
    check("name carries no bidi/control spoof characters",
          !name.contains(QChar(0x202E)) && !name.contains(QChar(0x0007))
              && name.contains(QStringLiteral("Safe")));
    check("path stays byte-exact for delete",
          spoof.value(QStringLiteral("path")).toString()
              == folder + QLatin1Char('/') + spoofName);

    // Unbounded scan: flood the folder past the cap and refresh.
    for (int i = 0; i < 10050; ++i)
        writeFile(folder + QStringLiteral("/f%1.wav").arg(i), "x");
    backend.refresh();
    check("recordings scan caps loaded memos at 10000",
          backend.recordings().size() <= 10000);
    check("cap is reported honestly in error",
          backend.error().contains(QStringLiteral("10,000"))
              || backend.error().contains(QStringLiteral("10000")));

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
