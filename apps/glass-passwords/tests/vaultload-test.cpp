// Backend harness (batch463+466 merged, vaultload): vault.json /
// deleted.json / passphrase.sha256 loads must be bounded
// regular-file reads with strict entry cleaning. A planted
// FIFO or device symlink must not hang Passwords on open
// or on unlock, an oversize/invalid store must be preserved
// aside (never silently overwritten by the next save), and
// drifted rows (numeric/blank/bidi/huge title, duplicate or
// missing id, numeric secret, extra keys, invalid TOTP) must
// not reach QML raw. Legit entries load byte-exact in value.
// XDG_DATA_HOME is a throwaway dir set by the runner.
#include "backend.h"
#include <QCryptographicHash>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QString dirPath() {
    QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(d);
    return d;
}
static void writeFile(const QString& name, const QByteArray& bytes) {
    QFile::remove(dirPath() + QLatin1Char('/') + name);
    QFile f(dirPath() + QLatin1Char('/') + name);
    if (f.open(QIODevice::WriteOnly)) f.write(bytes);
}
static QByteArray hashOf(const QString& pass) {
    return QCryptographicHash::hash(pass.toUtf8(), QCryptographicHash::Sha256).toHex();
}
static bool anyAside(const QString& prefix) {
    return !QDir(dirPath()).entryList({prefix + QStringLiteral(".corrupt-*")},
                                       QDir::Files).isEmpty();
}
static void clearAsides() {
    for (const QString& n : QDir(dirPath()).entryList(
             {QStringLiteral("*.corrupt-*")}, QDir::Files))
        QFile::remove(dirPath() + QLatin1Char('/') + n);
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    const QString bidi = QString(QChar(0x202E));
    writeFile(QStringLiteral("passphrase.sha256"), hashOf(QStringLiteral("hunter2")));

    // 1. Legit vault + deleted load exact.
    writeFile(QStringLiteral("vault.json"),
        "[{\"id\":\"a-1\",\"title\":\"Mail\",\"username\":\"me@example.com\","
        "\"secret\":\"s3cret\",\"notes\":\"line1\\nline2\","
        "\"totp\":\"JBSWY3DPEHPK3PXP\"}]");
    writeFile(QStringLiteral("deleted.json"),
        "[{\"id\":\"d-1\",\"title\":\"Old\",\"username\":\"u\",\"secret\":\"x\","
        "\"notes\":\"\",\"deletedAt\":\"2026-12-24T10:00:00\"}]");
    {
        PasswordsBackend pw;
        check(pw.hasPassphrase(), "legit passphrase recognised");
        check(!pw.unlock(QStringLiteral("wrong")), "wrong passphrase refused");
        check(pw.unlock(QStringLiteral("hunter2")), "legit passphrase unlocks");
        check(pw.entries().size() == 1
              && pw.entries()[0].toMap().value(QStringLiteral("title")).toString()
                     == QStringLiteral("Mail")
              && pw.entries()[0].toMap().value(QStringLiteral("secret")).toString()
                     == QStringLiteral("s3cret")
              && pw.entries()[0].toMap().value(QStringLiteral("notes")).toString()
                     == QStringLiteral("line1\nline2")
              && pw.entries()[0].toMap().value(QStringLiteral("totp")).toString()
                     == QStringLiteral("JBSWY3DPEHPK3PXP"),
              "legit entry exact incl totp");
        check(pw.deletedEntries().size() == 1
              && pw.deletedEntries()[0].toMap()
                     .value(QStringLiteral("deletedAt")).toString()
                     == QStringLiteral("2026-12-24T10:00:00"),
              "legit deleted entry exact");
        check(!pw.totpCode(QStringLiteral("a-1")).isEmpty(),
              "legit totp still codes");
    }

    // 2. Drifted rows cleaned, valid kept.
    QString huge(600, QLatin1Char('x'));
    QByteArray drift = QStringLiteral(
        "[{\"id\":\"ok-1\",\"title\":\"Keep\",\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\"},"
        "{\"id\":\"num-title\",\"title\":123,\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\"},"
        "{\"id\":\"blank\",\"title\":\"  \",\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\"},"
        "{\"title\":\"No id\",\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\"},"
        "{\"id\":\"ok-1\",\"title\":\"Dupe\",\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\"},"
        "{\"id\":\"num-secret\",\"title\":\"NS\",\"username\":\"u\",\"secret\":42,\"notes\":\"\"},"
        "{\"id\":\"bidi\",\"title\":\"Evil%1title\",\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\"},"
        "{\"id\":\"huge\",\"title\":\"%2\",\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\"},"
        "{\"id\":\"extra\",\"title\":\"Extra\",\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\",\"admin\":true},"
        "{\"id\":\"bad-totp\",\"title\":\"BT\",\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\",\"totp\":\"!!!\"},"
        "\"junk\",42,null]").arg(bidi, huge).toUtf8();
    writeFile(QStringLiteral("vault.json"), drift);
    writeFile(QStringLiteral("deleted.json"),
        "[{\"id\":\"d-2\",\"title\":\"Gone\",\"username\":\"u\",\"secret\":\"x\","
        "\"notes\":\"\",\"deletedAt\":12345}]");
    {
        PasswordsBackend pw;
        pw.unlock(QStringLiteral("hunter2"));
        QStringList titles;
        for (const QVariant& v : pw.entries())
            titles << v.toMap().value(QStringLiteral("title")).toString();
        check(titles == QStringList({QStringLiteral("Keep"),
                                     QStringLiteral("Extra"),
                                     QStringLiteral("BT")}),
              QStringLiteral("drifted rows dropped, valid kept: ")
                  + titles.join(QLatin1Char(',')));
        bool extraGone = true, totpGone = true;
        for (const QVariant& v : pw.entries()) {
            if (v.toMap().contains(QStringLiteral("admin"))) extraGone = false;
            if (v.toMap().value(QStringLiteral("id")).toString()
                    == QStringLiteral("bad-totp")
                && v.toMap().contains(QStringLiteral("totp"))) totpGone = false;
        }
        check(extraGone, "extra keys dropped");
        check(totpGone, "invalid stored totp dropped, entry kept");
        check(pw.deletedEntries().size() == 1
              && !pw.deletedEntries()[0].toMap()
                      .contains(QStringLiteral("deletedAt")),
              "numeric deletedAt dropped, deleted entry kept");
    }

    // 3. Count cap.
    QByteArray many = "[";
    for (int i = 0; i < 5000; ++i) {
        if (i) many += ',';
        many += QStringLiteral("{\"id\":\"id-%1\",\"title\":\"T%1\","
                               "\"username\":\"u\",\"secret\":\"s\",\"notes\":\"\"}")
                    .arg(i).toUtf8();
    }
    many += ']';
    writeFile(QStringLiteral("vault.json"), many);
    writeFile(QStringLiteral("deleted.json"), "[]");
    {
        PasswordsBackend pw;
        pw.unlock(QStringLiteral("hunter2"));
        check(pw.entries().size() == 4096, "entry count capped at 4096");
    }

    // 4. Oversize + invalid stores preserved aside, not overwritten.
    clearAsides();
    writeFile(QStringLiteral("vault.json"), QByteArray(17 * 1024 * 1024, 'x'));
    writeFile(QStringLiteral("deleted.json"), "not json");
    {
        PasswordsBackend pw;
        pw.unlock(QStringLiteral("hunter2"));
        check(pw.entries().isEmpty() && pw.deletedEntries().isEmpty(),
              "oversize/invalid stores load empty");
        check(anyAside(QStringLiteral("vault.json")), "oversize vault preserved aside");
        check(anyAside(QStringLiteral("deleted.json")), "invalid deleted preserved aside");
        pw.addEntry(QStringLiteral("New"), QStringLiteral("u"),
                    QStringLiteral("s"), QString());
        check(pw.entries().size() == 1 && anyAside(QStringLiteral("vault.json")),
              "save after aside does not destroy preserved vault");
    }

    // 5. FIFO stores + passphrase: prompt, never hang.
    clearAsides();
    for (const QString& n : {QStringLiteral("vault.json"),
                             QStringLiteral("deleted.json"),
                             QStringLiteral("passphrase.sha256")}) {
        QFile::remove(dirPath() + QLatin1Char('/') + n);
        mkfifo(qPrintable(dirPath() + QLatin1Char('/') + n), 0600);
    }
    {
        PasswordsBackend pw;
        check(pw.hasPassphrase(), "FIFO passphrase counts as set (466 fail-closed, no set-new offer)");
        check(!pw.unlock(QStringLiteral("hunter2")), "FIFO passphrase unlock refused promptly");
        check(pw.setPassphrase(QStringLiteral("hunter2")), "set passphrase over FIFO heals");
        check(pw.entries().isEmpty() && pw.deletedEntries().isEmpty(),
              "FIFO stores load empty promptly");
    }

    // 6. device symlink passphrase + vault: refused promptly.
    for (const QString& n : {QStringLiteral("vault.json"),
                             QStringLiteral("passphrase.sha256")}) {
        QFile::remove(dirPath() + QLatin1Char('/') + n);
        symlink("/dev/full", qPrintable(dirPath() + QLatin1Char('/') + n));
    }
    writeFile(QStringLiteral("deleted.json"), "[]");
    {
        PasswordsBackend pw;
        check(pw.hasPassphrase(), "/dev/full passphrase counts as set (466 fail-closed)");
        check(!pw.unlock(QStringLiteral("hunter2")), "/dev/full unlock refused promptly");
        check(pw.entries().isEmpty(), "/dev/full vault loads empty promptly");
    }

    // 7. Symlink to a victim file: saves must not write through.
    const QString victim = dirPath() + QStringLiteral("/victim.txt");
    { QFile vf(victim); vf.open(QIODevice::WriteOnly); vf.write("sentinel"); }
    for (const QString& n : {QStringLiteral("vault.json"),
                             QStringLiteral("passphrase.sha256")}) {
        QFile::remove(dirPath() + QLatin1Char('/') + n);
        symlink(qPrintable(victim), qPrintable(dirPath() + QLatin1Char('/') + n));
    }
    writeFile(QStringLiteral("deleted.json"), "[]");
    {
        PasswordsBackend pw;
        check(pw.setPassphrase(QStringLiteral("hunter2")),
              "set passphrase over victim symlink heals");
        pw.addEntry(QStringLiteral("New"), QStringLiteral("u"),
                    QStringLiteral("s"), QString());
        QFile vf(victim); vf.open(QIODevice::ReadOnly);
        check(vf.readAll() == "sentinel", "victim file untouched by saves");
        check(!QFileInfo(dirPath() + QStringLiteral("/vault.json")).isSymLink()
              && !QFileInfo(dirPath() + QStringLiteral("/passphrase.sha256")).isSymLink(),
              "vault/passphrase are regular files after save");
        check(pw.entries().size() == 1, "entry saved after symlink heal");
    }


    // 8. security466-only cases: oversize + dangling passphrase
    // count as set and refuse unlock; /dev/zero vault prompt.
    writeFile(QStringLiteral("passphrase.sha256"), QByteArray(1024 * 1024, 'a'));
    writeFile(QStringLiteral("vault.json"), "[]");
    writeFile(QStringLiteral("deleted.json"), "[]");
    {
        PasswordsBackend pw;
        check(pw.hasPassphrase(), "oversize passphrase counts as set");
        check(!pw.unlock(QStringLiteral("hunter2")), "oversize passphrase unlock refused");
    }
    QFile::remove(dirPath() + QStringLiteral("/passphrase.sha256"));
    symlink("/nonexistent-target",
            qPrintable(dirPath() + QStringLiteral("/passphrase.sha256")));
    QFile::remove(dirPath() + QStringLiteral("/vault.json"));
    symlink("/dev/zero", qPrintable(dirPath() + QStringLiteral("/vault.json")));
    {
        PasswordsBackend pw;
        check(pw.hasPassphrase(), "dangling passphrase symlink counts as set");
        check(!pw.unlock(QStringLiteral("hunter2")), "dangling passphrase unlock refused promptly");
        check(pw.entries().isEmpty(), "/dev/zero vault loads empty promptly");
    }

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    if (!failures) std::printf("ALL PASS\n");
    return failures ? 1 : 0;
}
