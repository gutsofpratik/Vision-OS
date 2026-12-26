// Polkit auth-dialog text intake (security batch606): the
// message/icon can be supplied by the requesting process
// (polkit.message / polkit.icon_name details) and the
// prompt/error/info strings come from the PAM conversation,
// so none of them may render as markup, carry bidi/control
// spoofing, or grow the fixed-width sheet without bound.
#include "../src/polkittext.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* name) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Normal prompts pass through verbatim.
    check(glassPolkitText(QStringLiteral(
              "Authentication is required to change "
              "system settings."), 512)
              == QStringLiteral("Authentication is required "
                                "to change system settings."),
          "normal message verbatim");
    check(glassPolkitText(QStringLiteral("Password:"), 128)
              == QStringLiteral("Password:"),
          "normal prompt verbatim");
    check(glassPolkitText(QStringLiteral("line one\nline two"),
                          512)
              == QStringLiteral("line one\nline two"),
          "newline kept");

    // Markup is data, not formatting: the helper keeps the
    // characters (the dialog renders PlainText) but strips
    // the controls that could hide or reorder them.
    const QString markup = glassPolkitText(
        QStringLiteral("<b>Vision OS</b> <img src=\"file:///x\">"),
        512);
    check(markup.contains(QStringLiteral("<b>Vision OS</b>")),
          "markup kept literal for PlainText rendering");

    // Bidi overrides/isolates and C0/C1 controls are removed
    // so a requester cannot visually reorder the action id
    // or message (e.g. make "evil" read as a system action).
    const QString spoof = glassPolkitText(
        QStringLiteral("org.example.\u202Etxt.sgnittes\u202C"
                       "\u2066x\u2069\u0007\u001B[31m"),
        512);
    check(!spoof.contains(QChar(0x202E))
              && !spoof.contains(QChar(0x202C))
              && !spoof.contains(QChar(0x2066))
              && !spoof.contains(QChar(0x2069))
              && !spoof.contains(QChar(0x0007))
              && !spoof.contains(QChar(0x001B)),
          "bidi/control stripped");
    check(spoof.startsWith(QStringLiteral("org.example.")),
          "visible text survives stripping");

    // Length is capped with an ellipsis so a huge message
    // cannot push the password field / Cancel off screen.
    const QString huge(100000, QLatin1Char('A'));
    const QString capped = glassPolkitText(huge, 512);
    check(capped.size() == 512
              && capped.endsWith(QChar(0x2026)),
          "huge message capped at 512 with ellipsis");
    check(glassPolkitText(huge, 128).size() == 128,
          "prompt cap honoured");
    check(glassPolkitText(QString(), 512).isEmpty(),
          "empty stays empty");

    // Icon names are theme names, never paths: a requester
    // must not steer QIcon::fromTheme at a file path or an
    // unbounded string. Real theme names pass verbatim.
    check(glassPolkitIconName(QStringLiteral("dialog-password"))
              == QStringLiteral("dialog-password"),
          "theme icon verbatim");
    check(glassPolkitIconName(
              QStringLiteral("preferences-system"))
              == QStringLiteral("preferences-system"),
          "system icon verbatim");
    check(glassPolkitIconName(QStringLiteral("../../etc/passwd"))
              .isEmpty(),
          "path icon refused");
    check(glassPolkitIconName(QStringLiteral("/usr/share/x.svg"))
              .isEmpty(),
          "absolute icon refused");
    check(glassPolkitIconName(QStringLiteral("a..b")).isEmpty(),
          "dotdot icon refused");
    check(glassPolkitIconName(QString(5000, QLatin1Char('a')))
              .isEmpty(),
          "huge icon refused");
    check(glassPolkitIconName(QString()).isEmpty(),
          "empty icon stays empty");

    std::printf("%s: polkit-text-test %d failure(s)\n",
                failures ? "FAIL" : "PASS", failures);
    return failures ? 1 : 0;
}
