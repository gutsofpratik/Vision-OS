// Backend harness: encoding + line-ending preservation, symlink-
// following saves, permission preservation, binary refusal. Real
// files in a temp dir, byte-exact assertions after load/save round
// trips. Run via tests/run-format-test.sh.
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
}
static bool writeBytes(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}
static QByteArray readBytes(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>");
}
static QVariantMap load(TextBackend& doc, const QString& path) {
    return doc.loadFile(path).toMap();
}
static QVariantMap save(TextBackend& doc, const QString& path,
                        const QString& text) {
    return doc.saveFile(path, text).toMap();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("glass-test"));
    QCoreApplication::setApplicationName(QStringLiteral("glass-text-test"));
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QString root = tmp.path();
    TextBackend doc;

    // CRLF UTF-8: editor sees LF, save restores CRLF byte-exactly.
    {
        const QString p = root + "/win.txt";
        writeBytes(p, "one\r\ntwo\r\n");
        QVariantMap r = load(doc, p);
        check(r.value("ok").toBool() && r.value("text").toString() == "one\ntwo\n"
                  && r.value("format").toString() == "UTF-8 · CRLF",
              "CRLF load: LF in editor, format labelled ("
                  + r.value("format").toString() + ")");
        check(save(doc, p, "one\nTWO\nthree\n").value("ok").toBool()
                  && readBytes(p) == "one\r\nTWO\r\nthree\r\n",
              "CRLF save: CRLF re-applied to every line");
    }
    // UTF-8 BOM survives.
    {
        const QString p = root + "/bom.txt";
        writeBytes(p, QByteArray("\xEF\xBB\xBF", 3) + "héllo\n");
        QVariantMap r = load(doc, p);
        check(r.value("ok").toBool()
                  && r.value("format").toString() == "UTF-8 BOM · LF"
                  && r.value("text").toString() == "héllo\n",
              "UTF-8 BOM load: BOM stripped, label honest");
        check(save(doc, p, "héllo!\n").value("ok").toBool()
                  && readBytes(p)
                         == QByteArray("\xEF\xBB\xBF", 3) + "héllo!\n",
              "UTF-8 BOM save: BOM rewritten");
    }
    // UTF-16LE + CRLF (classic Windows Notepad file).
    {
        const QString p = root + "/utf16.txt";
        auto u16le = [](const QString& s) {
            QByteArray out("\xFF\xFE", 2);
            for (QChar c : s) {
                out.append(char(c.unicode() & 0xFF));
                out.append(char(c.unicode() >> 8));
            }
            return out;
        };
        writeBytes(p, u16le("alpha\r\nbeta\r\n"));
        QVariantMap r = load(doc, p);
        check(r.value("ok").toBool()
                  && r.value("text").toString() == "alpha\nbeta\n"
                  && r.value("format").toString() == "UTF-16LE · CRLF",
              "UTF-16LE load: decoded, format labelled ("
                  + r.value("format").toString() + ")");
        check(save(doc, p, "alpha\ngamma\n").value("ok").toBool()
                  && readBytes(p) == u16le("alpha\r\ngamma\r\n"),
              "UTF-16LE save: encoding + CRLF preserved byte-exactly");
    }
    // UTF-16BE without CRLF.
    {
        const QString p = root + "/utf16be.txt";
        QByteArray bytes("\xFE\xFF", 2);
        for (QChar c : QStringLiteral("hi\n")) {
            bytes.append(char(c.unicode() >> 8));
            bytes.append(char(c.unicode() & 0xFF));
        }
        writeBytes(p, bytes);
        QVariantMap r = load(doc, p);
        check(r.value("ok").toBool() && r.value("text").toString() == "hi\n"
                  && r.value("format").toString() == "UTF-16BE · LF",
              "UTF-16BE load: decoded, format labelled");
        check(save(doc, p, "hi!\n").value("ok").toBool()
                  && readBytes(p).startsWith(QByteArray("\xFE\xFF", 2)),
              "UTF-16BE save: BOM + encoding preserved");
    }
    // Mixed endings: dominant wins, save normalises to it.
    {
        const QString p = root + "/mixed.txt";
        writeBytes(p, "a\r\nb\r\nc\n");
        QVariantMap r = load(doc, p);
        check(r.value("format").toString() == "UTF-8 · CRLF",
              "mixed endings: dominant CRLF detected");
        save(doc, p, r.value("text").toString());
        check(readBytes(p) == "a\r\nb\r\nc\r\n",
              "mixed endings: save normalises to dominant");
    }
    // New file: plain UTF-8/LF, no BOM invented.
    {
        const QString p = root + "/new.txt";
        QVariantMap r = save(doc, p, "fresh\n");
        check(r.value("ok").toBool()
                  && r.value("format").toString() == "UTF-8 · LF"
                  && readBytes(p) == "fresh\n",
              "new file: UTF-8/LF, no BOM");
    }
    // Symlink: save writes the target, link stays a link.
    {
        const QString target = root + "/real.txt";
        const QString link = root + "/link.txt";
        writeBytes(target, "before\n");
        QFile::link(target, link);
        QVariantMap r = load(doc, link);
        QVariantMap s = save(doc, link, "after\n");
        check(r.value("ok").toBool() && s.value("ok").toBool()
                  && s.value("throughLink").toBool()
                  && QFileInfo(link).isSymLink()
                  && readBytes(target) == "after\n",
              "symlink save: target written, link preserved");
    }
    // Broken symlink: save recreates the target, link preserved.
    {
        const QString target = root + "/gone.txt";
        const QString link = root + "/broken.txt";
        QFile::link(QStringLiteral("gone.txt"), link);
        QVariantMap s = save(doc, link, "back\n");
        check(s.value("ok").toBool() && QFileInfo(link).isSymLink()
                  && readBytes(target) == "back\n",
              "broken symlink save: target recreated, link preserved");
    }
    // Permissions: 0600 stays 0600 across atomic replace.
    {
        const QString p = root + "/secret.txt";
        writeBytes(p, "s\n");
        QFile::setPermissions(p, QFileDevice::ReadOwner
                                     | QFileDevice::WriteOwner);
        const auto before = QFile::permissions(p);
        load(doc, p);
        save(doc, p, "s2\n");
        const auto after = QFile::permissions(p);
        check(after == before
                  && !(after & (QFileDevice::ReadGroup
                                | QFileDevice::ReadOther)),
              "permissions preserved across save (0600 stays 0600)");
    }
    // Refusals: binary, UTF-32 BOM, truncated UTF-16 — bytes untouched.
    {
        const QString p = root + "/bin.dat";
        QByteArray bin("a\0b", 3);
        writeBytes(p, bin);
        check(!load(doc, p).value("ok").toBool() && readBytes(p) == bin,
              "binary refused, bytes untouched");
        writeBytes(p, QByteArray("\xFF\xFE\x00\x00", 4) + "x");
        check(!load(doc, p).value("ok").toBool(),
              "UTF-32 refused honestly");
        writeBytes(p, QByteArray("\xFF\xFE", 2) + "abc");
        check(!load(doc, p).value("ok").toBool(),
              "truncated UTF-16 refused");
    }

    std::printf("%s (%d failure(s))\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
