// Backend harness (batch758+1163): addEntry/setEntryTotp must not
// persist an entry the loader (cleanVaultEntry, batch463+466)
// refuses whole on next launch. Oversize/spoof fields saved
// "successfully" (error cleared) then vanished after restart.
// Refuse at intake with a visible error, store nothing; legit
// boundary entries still save and reload exact.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>
static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    QString id;
    {
        PasswordsBackend pw;
        check(pw.setPassphrase(QStringLiteral("hunter2")), "set passphrase");
        pw.addEntry(QStringLiteral("Mail"), QStringLiteral("me@example.com"),
                    QStringLiteral("s3cret"), QStringLiteral("note"),
                    QStringLiteral("JBSWY3DPEHPK3PXP"));
        check(pw.entries().size() == 1 && pw.error().isEmpty(), "legit entry added");
        id = pw.entries()[0].toMap().value(QStringLiteral("id")).toString();

        // Each of these is refused whole by cleanVaultEntry on reload.
        pw.addEntry(QString(513, QLatin1Char('t')), QStringLiteral("u"),
                    QStringLiteral("s"), QString());
        check(pw.entries().size() == 1 && !pw.error().isEmpty(),
              "title >512 refused with error, not stored");
        pw.addEntry(QStringLiteral("BigUser"), QString(513, QLatin1Char('u')),
                    QStringLiteral("s"), QString());
        check(pw.entries().size() == 1 && !pw.error().isEmpty(),
              "username >512 refused with error, not stored");
        pw.addEntry(QStringLiteral("BigSecret"), QStringLiteral("u"),
                    QString(8193, QLatin1Char('s')), QString());
        check(pw.entries().size() == 1 && !pw.error().isEmpty(),
              "secret >8192 refused with error, not stored");
        pw.addEntry(QStringLiteral("BigNotes"), QStringLiteral("u"),
                    QStringLiteral("s"), QString(16385, QLatin1Char('n')));
        check(pw.entries().size() == 1 && !pw.error().isEmpty(),
              "notes >16384 refused with error, not stored");
        pw.addEntry(QStringLiteral("Evil") + QChar(0x202E) + QStringLiteral("title"),
                    QStringLiteral("u"), QStringLiteral("s"), QString());
        check(pw.entries().size() == 1 && !pw.error().isEmpty(),
              "bidi title refused with error, not stored");
        pw.addEntry(QStringLiteral("Ctrl"), QStringLiteral("u"),
                    QStringLiteral("bad") + QChar(0x01) + QStringLiteral("secret"),
                    QString());
        check(pw.entries().size() == 1 && !pw.error().isEmpty(),
              "control-char secret refused with error, not stored");
        // Valid otpauth URL over the loader's 2048 totp cap: entry
        // would reload with its code secret silently dropped.
        const QString longTotp = QStringLiteral(
            "otpauth://totp/") + QString(2100, QLatin1Char('a'))
            + QStringLiteral("?secret=JBSWY3DPEHPK3PXP");
        pw.addEntry(QStringLiteral("LongTotp"), QStringLiteral("u"),
                    QStringLiteral("s"), QString(), longTotp);
        check(pw.entries().size() == 1 && !pw.error().isEmpty(),
              "totp >2048 refused with error, not stored");
        check(!pw.setEntryTotp(id, longTotp) && !pw.error().isEmpty(),
              "setEntryTotp >2048 refused with error");
        check(pw.entries()[0].toMap().value(QStringLiteral("totp")).toString()
                  == QStringLiteral("JBSWY3DPEHPK3PXP"),
              "refused setEntryTotp leaves old secret intact");

        // batch1163: updateEntry intake (never guarded; the
        // batch758 addEntry guard landed misplaced in copyText
        // and broke the build). Oversize/spoof edits refuse
        // visibly and leave the stored entry exact.
        check(!pw.updateEntry(id, QString(513, QLatin1Char('t')),
                              QStringLiteral("u"), QStringLiteral("s"),
                              QString())
                  && !pw.error().isEmpty(),
              "updateEntry title >512 refused with error");
        check(!pw.updateEntry(id, QStringLiteral("Mail"),
                              QStringLiteral("u"), QStringLiteral("s"),
                              QString(16385, QLatin1Char('n')))
                  && !pw.error().isEmpty(),
              "updateEntry notes >16384 refused with error");
        check(!pw.updateEntry(id, QStringLiteral("Evil")
                                          + QChar(0x202E)
                                          + QStringLiteral("title"),
                              QStringLiteral("u"), QStringLiteral("s"),
                              QString())
                  && !pw.error().isEmpty(),
              "updateEntry bidi title refused with error");
        check(pw.entries()[0].toMap()
                      .value(QStringLiteral("title")).toString()
                  == QStringLiteral("Mail")
                  && pw.entries()[0].toMap()
                             .value(QStringLiteral("secret")).toString()
                         == QStringLiteral("s3cret"),
              "refused updateEntry leaves entry exact");
        check(pw.updateEntry(id, QStringLiteral("Mail"),
                             QStringLiteral("me@example.com"),
                             QStringLiteral("s3cret"),
                             QStringLiteral("note2"))
                  && pw.error().isEmpty(),
              "legit updateEntry still accepted");

        // Boundary-legit entry still accepted.
        pw.addEntry(QString(512, QLatin1Char('b')), QString(512, QLatin1Char('u')),
                    QString(8192, QLatin1Char('s')),
                    QString(16384, QLatin1Char('n')));
        check(pw.entries().size() == 2 && pw.error().isEmpty(),
              "boundary-size entry accepted");
    }
    {
        PasswordsBackend pw;
        check(pw.unlock(QStringLiteral("hunter2")), "unlock after restart");
        check(pw.entries().size() == 2,
              "both accepted entries survive reload (none vanished)");
        bool mail = false, boundary = false;
        for (const QVariant& v : pw.entries()) {
            const QVariantMap e = v.toMap();
            if (e.value(QStringLiteral("title")).toString() == QStringLiteral("Mail")
                && e.value(QStringLiteral("totp")).toString()
                       == QStringLiteral("JBSWY3DPEHPK3PXP")) mail = true;
            if (e.value(QStringLiteral("title")).toString().size() == 512
                && e.value(QStringLiteral("secret")).toString().size() == 8192
                && e.value(QStringLiteral("notes")).toString().size() == 16384)
                boundary = true;
        }
        check(mail, "legit entry + totp exact after reload");
        check(boundary, "boundary entry exact after reload");
    }
    std::printf("%d checks, %d failure(s)\n", checks, failures);
    if (!failures) std::printf("ALL PASS\n");
    return failures ? 1 : 0;
}
