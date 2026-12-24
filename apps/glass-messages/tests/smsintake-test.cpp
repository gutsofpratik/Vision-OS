// Backend harness (security batch486, sms/share intake): Messages
// is the x-scheme-handler/sms app, so any local app or web page
// click can hand it an sms: URL (or shared text) as argv. That
// untrusted intake was persisted verbatim into the "Shared"
// conversation: near-ARG_MAX bodies bloated conversations.json on
// every click, bidi/control characters spoofed the bubble, a
// recipient-only sms:+1... stored the number itself as if it were
// a message, and smsto: URLs were stored whole. Intake must be
// capped, stripped of control/bidi, and an sms:/smsto: URL with
// no body must create nothing. XDG dirs are throwaway (runner);
// the scenario name arrives via MESSAGES_INTAKE_SCENARIO and the
// intake argument itself is argv[1], exactly as the desktop
// handler delivers it.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static bool hasControlOrBidi(const QString& s) {
    for (const QChar c : s) {
        const ushort u = c.unicode();
        if ((u < 0x20 && c != QLatin1Char('\n') && c != QLatin1Char('\t'))
            || u == 0x7f
            || (u >= 0x202a && u <= 0x202e)
            || (u >= 0x2066 && u <= 0x2069)
            || u == 0x200e || u == 0x200f || u == 0x061c)
            return true;
    }
    return false;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-messages-smsintake-test");
    const QString scenario =
        qEnvironmentVariable("MESSAGES_INTAKE_SCENARIO");

    MessagesBackend b;
    const QVariantList convs = b.conversations();
    QString text;
    if (!convs.isEmpty()) {
        const QVariantList msgs =
            convs.first().toMap().value(QStringLiteral("messages")).toList();
        if (!msgs.isEmpty())
            text = msgs.first().toMap().value(QStringLiteral("text")).toString();
    }

    if (scenario == QStringLiteral("oversize")) {
        check(convs.size() == 1, "oversize intake creates Shared");
        check(text.size() > 0 && text.size() <= 32768,
              QStringLiteral("oversize intake capped at 32768, got %1")
                  .arg(text.size()));
    } else if (scenario == QStringLiteral("bidi")) {
        check(convs.size() == 1, "bidi sms body creates Shared");
        check(!hasControlOrBidi(text),
              "bidi/control stripped from stored body");
        check(text.contains(QStringLiteral("invoice"))
                  && text.contains(QStringLiteral("fdp")),
              "body text survives strip: " + text);
    } else if (scenario == QStringLiteral("recipient-only")) {
        check(convs.isEmpty(),
              "recipient-only sms: creates no conversation/message");
    } else if (scenario == QStringLiteral("smsto")) {
        check(convs.size() == 1, "smsto body creates Shared");
        check(text == QStringLiteral("hi there"),
              "smsto stores body only, got: " + text);
    } else if (scenario == QStringLiteral("legit")) {
        check(convs.size() == 1
                  && convs.first().toMap()
                             .value(QStringLiteral("name")).toString()
                         == QStringLiteral("Shared"),
              "legit sms body lands in Shared");
        check(text == QStringLiteral("hello there"),
              "legit sms body exact, got: " + text);
    } else if (scenario == QStringLiteral("shared-text")) {
        check(text == QStringLiteral("line one\nline two"),
              "shared text newline preserved, got: " + text);
    } else {
        check(false, "unknown scenario " + scenario);
    }
    std::printf("%s\n", failures ? "FAILURES" : "ALL PASS");
    return failures ? 1 : 0;
}
