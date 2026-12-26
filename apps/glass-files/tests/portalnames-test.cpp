// Harness: file-chooser portal app-supplied names (security
// batch431). A sandboxed app's SaveFiles ".." / "." and
// SaveFile current_name "../../x.desktop" must never escape
// the folder the user picked; normal names pass unchanged.
#include "portalnames.h"
#include <QCoreApplication>
#include <cstdio>
static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    using namespace portalnames;
    check(plainFileName("photo.png") == "photo.png", "normal name unchanged");
    check(plainFileName("My Photo (1).jpg") == "My Photo (1).jpg",
          "spaces/parens unchanged");
    check(plainFileName("..").isEmpty(), "dotdot refused");
    check(plainFileName(".").isEmpty(), "dot refused");
    check(plainFileName("a/../..").isEmpty(), "nested dotdot refused");
    check(plainFileName("../").isEmpty(), "dotdot slash refused");
    check(plainFileName("../../.config/autostart/evil.desktop")
              == "evil.desktop",
          "current_name traversal reduces to plain name");
    check(plainFileName("/etc/passwd") == "passwd",
          "absolute path reduces to plain name");
    check(plainFileName("").isEmpty(), "empty refused");
    check(plainFileName(QString(300, QLatin1Char('a'))).isEmpty(),
          "over NAME_MAX refused");
    check(plainFileName(QStringLiteral("a") + QChar('\0')
                        + QStringLiteral("b")).isEmpty(),
          "NUL-bearing refused");
    const QStringList uris = saveFileUris(
        QStringLiteral("/home/user/Downloads"),
        {QStringLiteral(".."), QStringLiteral("."),
         QStringLiteral("a/../.."), QStringLiteral("photo.png"),
         QStringLiteral("../../notes.txt"), QStringLiteral("photo.png")});
    check(uris == QStringList{"file:///home/user/Downloads/photo.png",
                              "file:///home/user/Downloads/notes.txt"},
          "savefiles URIs stay inside picked folder, deduped: "
              + uris.join(QStringLiteral(",")));
    check(saveFileUris(QStringLiteral("/home/user/Downloads"),
                       {QStringLiteral("..")}).isEmpty(),
          "all-invalid savefiles yields no grant");
    // batch681: only the xdg-desktop-portal frontend connection
    // (owner of org.freedesktop.portal.Desktop) may drive the
    // impl picker; any other session-bus caller is refused.
    check(callerIsPortalFrontend(":1.42", ":1.42"),
          "frontend owner accepted");
    check(!callerIsPortalFrontend(":1.99", ":1.42"),
          "foreign session caller refused");
    check(!callerIsPortalFrontend("", ":1.42"),
          "no sender refused");
    check(!callerIsPortalFrontend(":1.42", ""),
          "no frontend owner refused");
    check(!callerIsPortalFrontend("org.freedesktop.portal.Desktop",
                                  "org.freedesktop.portal.Desktop"),
          "well-known name is not a connection identity");
    // batch644 F3: user-typed save name must be one plain name
    // inside the shown folder, refused (not reduced) otherwise.
    check(saveTarget("/home/user/Downloads", "photo.png")
              == "/home/user/Downloads/photo.png",
          "saveTarget plain name joins shown folder");
    check(saveTarget("/", "photo.png") == "/photo.png",
          "saveTarget root folder");
    check(saveTarget("/home/user/Downloads",
                     "../../.config/autostart/x.desktop").isEmpty(),
          "saveTarget traversal refused");
    check(saveTarget("/home/user/Downloads",
                     "sub/dir/file.txt").isEmpty(),
          "saveTarget subdir refused");
    check(saveTarget("/home/user/Downloads", "..").isEmpty(),
          "saveTarget dotdot refused");
    check(saveTarget("/home/user/Downloads", ".").isEmpty(),
          "saveTarget dot refused");
    check(saveTarget("/home/user/Downloads", "  ").isEmpty(),
          "saveTarget blank refused");
    check(kMaxAcceptLabelChars == 64, "accept label bound");
    check(boundedLabel(QString(5000, QLatin1Char('x'))).size()
              == kMaxLabelChars,
          "label bounded");
    // Security batch676: Request.Close is sender-bound. The
    // handle path is caller-named and enumerable, so only the
    // connection that opened the request may close it.
    check(closeAllowed(":1.42", ":1.42"), "owner may Close its request");
    check(!closeAllowed(":1.42", ":1.99"),
          "foreign sender may not Close another request");
    check(!closeAllowed(":1.42", ""), "no-sender Close refused");
    check(!closeAllowed("", ":1.42"), "ownerless request not closable");
    check(!closeAllowed("", ""), "empty/empty Close refused");
    std::printf(failures ? "FAILURES %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
