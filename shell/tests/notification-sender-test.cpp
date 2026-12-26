// Security batch671: notification replaces_id / CloseNotification
// were not bound to the sender. Ids are sequential, so any
// session-bus process (incl. a sandboxed app allowed to talk to
// org.freedesktop.Notifications) could guess a victim's id and
// replace its banner/centre entry with its own text, or close
// it outright. Only the owning D-Bus unique name may replace
// or close its item; a foreign replaces_id gets a fresh id and
// a foreign close is ignored. In-process callers (sender
// empty: test/login-item/restart banners) are the shell itself.
#include <QGuiApplication>
#include <cstdio>
#include "notificationserver.h"

static int failures = 0, checks = 0;
static void check(const char* name, bool ok) {
    ++checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if (!ok) ++failures;
}
static bool hasSummary(NotificationServer& s, const QString& sum) {
    for (const QVariant& v : s.items())
        if (v.toMap().value(QStringLiteral("summary")).toString() == sum)
            return true;
    return false;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    NotificationServer s;
    const QString victim = QStringLiteral(":1.42");
    const QString attacker = QStringLiteral(":1.99");

    const uint id = s.notify(QStringLiteral("Mail"), 0, QString(),
        QStringLiteral("Real mail"), QStringLiteral("body"), {}, {}, -1,
        victim);
    check("victim stored", id != 0 && s.count() == 1
          && hasSummary(s, QStringLiteral("Real mail")));

    // Foreign replace: fresh id, victim untouched.
    const uint foreign = s.notify(QStringLiteral("Bank"), id, QString(),
        QStringLiteral("Fake bank"), QStringLiteral("send money"),
        {}, {}, -1, attacker);
    check("foreign replace gets fresh id", foreign != 0 && foreign != id);
    check("victim survives foreign replace",
          hasSummary(s, QStringLiteral("Real mail"))
          && hasSummary(s, QStringLiteral("Fake bank"))
          && s.count() == 2);

    // Foreign close: ignored for both victim and in-process items.
    s.closeNotification(id, attacker);
    check("foreign close ignored", hasSummary(s, QStringLiteral("Real mail")));
    const uint internal = s.notify(QStringLiteral("Vision"), 0, QString(),
        QStringLiteral("Login item added"), QString(), {}, {}, -1);
    s.closeNotification(internal, attacker);
    check("foreign close of shell item ignored",
          hasSummary(s, QStringLiteral("Login item added")));
    const uint foreignInternal = s.notify(QStringLiteral("Bank"),
        internal, QString(), QStringLiteral("Hijacked shell"),
        QString(), {}, {}, -1, attacker);
    check("foreign replace of shell item gets fresh id",
          foreignInternal != internal
          && hasSummary(s, QStringLiteral("Login item added")));

    // Owner replace + close still work exactly as before.
    const uint replaced = s.notify(QStringLiteral("Mail"), id, QString(),
        QStringLiteral("Real mail updated"), QStringLiteral("body2"),
        {}, {}, -1, victim);
    check("owner replace keeps id", replaced == id
          && hasSummary(s, QStringLiteral("Real mail updated"))
          && !hasSummary(s, QStringLiteral("Real mail")));
    s.closeNotification(id, victim);
    check("owner close works",
          !hasSummary(s, QStringLiteral("Real mail updated")));

    // Unknown id close is still silent; in-process close works.
    s.closeNotification(999999, attacker);
    s.closeNotification(internal);
    check("in-process close works",
          !hasSummary(s, QStringLiteral("Login item added")));

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
