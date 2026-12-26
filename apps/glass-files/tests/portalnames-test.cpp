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
    std::printf(failures ? "FAILURES %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
