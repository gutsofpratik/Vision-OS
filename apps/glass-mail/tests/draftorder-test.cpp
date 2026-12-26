// Harness (backend batch954): the Drafts list is newest-first
// (a new draft is prepended and each card shows its "updated"
// time), but editing an existing draft updated its timestamp
// in place -- the just-edited draft stayed at the bottom of
// the list under drafts it is now newer than, and a stored
// list in any other order loaded as-is. The list must stay
// ordered by updated, newest first, on load and after edit.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QString subjects(const QVariantList& drafts) {
    QStringList out;
    for (const QVariant& v : drafts)
        out << v.toMap().value(QStringLiteral("subject")).toString();
    return out.join(QLatin1Char(','));
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-mail-draftorder-test");

    // Seed a stored list that is not newest-first, as a sync,
    // restore or hand edit could leave it.
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    QFile seed(dir + QStringLiteral("/drafts.json"));
    if (!seed.open(QIODevice::WriteOnly)) return 2;
    seed.write(R"([
      {"id":"mid","to":"","subject":"Mid","body":"",
       "updated":"2026-12-23T09:00:00"},
      {"id":"old","to":"","subject":"Old","body":"",
       "updated":"2026-12-20T09:00:00"},
      {"id":"new","to":"","subject":"New","body":"",
       "updated":"2026-12-25T09:00:00"},
      {"id":"bad","to":"","subject":"Bad","body":"",
       "updated":"not-a-date"}
    ])");
    seed.close();

    MailBackend mail;
    check(subjects(mail.drafts())
              == QStringLiteral("New,Mid,Old,Bad"),
          "stored drafts load newest-first, undated last: "
              + subjects(mail.drafts()));

    // Editing the oldest draft makes it the newest: it must
    // move to the top, not keep its old slot.
    mail.saveDraft(QStringLiteral("old"), QString(),
                   QStringLiteral("Old edited"), QString());
    check(subjects(mail.drafts())
              == QStringLiteral("Old edited,New,Mid,Bad"),
          "edited draft moves to top: " + subjects(mail.drafts()));

    // A brand-new draft still lands on top, order otherwise kept.
    mail.saveDraft(QString(), QString(), QStringLiteral("Fresh"),
                   QString());
    check(subjects(mail.drafts())
              == QStringLiteral("Fresh,Old edited,New,Mid,Bad"),
          "new draft on top: " + subjects(mail.drafts()));

    // The persisted order reloads identically.
    MailBackend reloaded;
    check(subjects(reloaded.drafts()) == subjects(mail.drafts()),
          "order survives reload: " + subjects(reloaded.drafts()));

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
