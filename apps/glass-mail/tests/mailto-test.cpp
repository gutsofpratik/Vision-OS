// Harness (security batch411): the mailto: scheme-handler intake
// in MailBackend's constructor takes a URL argument from any
// app / web page that invokes the handler and persists it as a
// draft. It must be bounded and header-safe: an oversize link
// creates no draft, CR/LF/control/bidi in recipient or subject
// never reach the stored draft (header injection / display
// spoofing), a ?to= recipient is honoured, and ?cc=/?bcc= are
// never silently dropped. Scenario is chosen by
// GLASS_MAIL_TEST_SCENARIO; the mailto argument itself is passed
// on argv by the runner, exactly as xdg-open would deliver it.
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
static bool hasControlOrBidi(const QString& s) {
    for (const QChar c : s) {
        const ushort u = c.unicode();
        if (u < 0x20 || u == 0x7f) return true;
        if ((u >= 0x202a && u <= 0x202e)
            || (u >= 0x2066 && u <= 0x2069)
            || u == 0x200e || u == 0x200f || u == 0x061c)
            return true;
    }
    return false;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-mail-mailto-test");
    const QString scenario =
        qEnvironmentVariable("GLASS_MAIL_TEST_SCENARIO");
    MailBackend mail;
    const QVariantList drafts = mail.drafts();
    const QVariantMap draft =
        drafts.isEmpty() ? QVariantMap{} : drafts.first().toMap();
    const QString to = draft.value(QStringLiteral("to")).toString();
    const QString subject =
        draft.value(QStringLiteral("subject")).toString();
    const QString body =
        draft.value(QStringLiteral("body")).toString();

    if (scenario == QStringLiteral("normal")) {
        check(drafts.size() == 1, "normal mailto creates one draft");
        check(to == QStringLiteral("alice@example.com"),
              "normal recipient exact: " + to);
        check(subject == QStringLiteral("Hello there"),
              "normal subject exact: " + subject);
        check(body == QStringLiteral("Line1\nLine2"),
              "normal body exact");
        check(mail.error().isEmpty(), "normal mailto has no error");
    } else if (scenario == QStringLiteral("share")) {
        // First-party share shape (Notes mailNote / GlassShare):
        // empty recipient, subject + body only.
        check(drafts.size() == 1, "share mailto creates one draft");
        check(to.isEmpty(), "share recipient empty exact");
        check(subject == QStringLiteral("Secret Title"),
              "share subject exact: " + subject);
        check(body == QStringLiteral("note body"),
              "share body exact");
        check(mail.error().isEmpty(), "share mailto has no error");
    } else if (scenario == QStringLiteral("inject")) {
        check(!hasControlOrBidi(to),
              "recipient carries no CR/LF/control/bidi: " + to);
        check(!hasControlOrBidi(subject),
              "subject carries no CR/LF/control/bidi: " + subject);
        check(!subject.contains(QStringLiteral("\nBcc:")),
              "subject cannot smuggle a Bcc header line");
        check(drafts.isEmpty() || to == QStringLiteral("bob@example.com"),
              "injected recipient rejected or cleaned, got: " + to);
        check(drafts.isEmpty() ? !mail.error().isEmpty() : true,
              "rejected mailto explains itself");
    } else if (scenario == QStringLiteral("oversize")) {
        check(drafts.isEmpty(),
              "oversize mailto creates no draft (got "
                  + QString::number(drafts.size()) + ", body "
                  + QString::number(body.size()) + " chars)");
        check(!mail.error().isEmpty(),
              "oversize mailto explains itself: " + mail.error());
        const QString dir = QStandardPaths::writableLocation(
            QStandardPaths::AppDataLocation);
        const QFileInfo fi(dir + QStringLiteral("/drafts.json"));
        check(!fi.exists() || fi.size() < 65536,
              "drafts.json not bloated by oversize link ("
                  + QString::number(fi.size()) + " bytes)");
    } else if (scenario == QStringLiteral("toquery")) {
        check(drafts.size() == 1, "?to= mailto creates one draft");
        check(to == QStringLiteral("carol@example.com"),
              "?to= recipient honoured, got: " + to);
    } else if (scenario == QStringLiteral("ccbcc")) {
        check(drafts.size() == 1, "cc/bcc mailto creates one draft");
        check(to == QStringLiteral("dan@example.com"),
              "cc/bcc recipient exact: " + to);
        check(mail.error().contains(QStringLiteral("Cc"),
                                    Qt::CaseInsensitive),
              "cc/bcc not silently dropped, warning: "
                  + mail.error());
    } else if (scenario == QStringLiteral("multito")) {
        // Backend batch1143 (mailto1143): RFC 6068 hfields may
        // repeat -- every ?to= adds recipients. queryItemValue
        // returned only the first, silently dropping the rest.
        check(drafts.size() == 1, "batch1143 repeated-to creates one draft");
        check(to == QStringLiteral(
                  "alice@example.com,bob@example.com,carol@example.com"),
              "batch1143 every ?to= recipient kept, got: " + to);
        check(subject == QStringLiteral("Hi"),
              "batch1143 repeated-to subject exact: " + subject);
    } else if (scenario == QStringLiteral("casehname")) {
        // Backend batch1143 (mailto1143): hnames are
        // case-insensitive; ?TO=/?Subject=/?Body=/?CC= from
        // other producers were silently ignored whole.
        check(drafts.size() == 1, "batch1143 case-hname creates one draft");
        check(to == QStringLiteral("dan@example.com"),
              "batch1143 ?TO= recipient honoured, got: " + to);
        check(subject == QStringLiteral("Hello"),
              "batch1143 ?Subject= honoured, got: " + subject);
        check(body == QStringLiteral("Text"),
              "batch1143 ?Body= honoured, got: " + body);
        check(mail.error().contains(QStringLiteral("Cc"),
                                    Qt::CaseInsensitive),
              "batch1143 ?CC= not silently dropped, warning: "
                  + mail.error());
    } else if (scenario == QStringLiteral("bidi")) {
        check(drafts.size() == 1, "bidi mailto creates one draft");
        check(!hasControlOrBidi(subject),
              "bidi override stripped from subject: " + subject);
        check(subject.contains(QStringLiteral("invoice")),
              "subject text survives bidi strip: " + subject);
    } else {
        check(false, "unknown scenario " + scenario);
    }
    std::printf("%s (%d failures)\n",
                failures ? "FAILURES" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
