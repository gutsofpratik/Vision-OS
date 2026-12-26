// Security batch616: concealed clipboard content must never be
// archived into the persistent Search clipboard history.
// Password managers (KeePassXC, 1Password, Bitwarden) mark a
// copied secret with the x-kde-passwordManagerHint clipboard
// format precisely so clipboard managers (Klipper, GPaste) do
// not store it; macOS-style concealed/transient types carry the
// same meaning. The shell's noteClipboard archived clip->text()
// verbatim (trimmed, 500 chars, last 20) into QSettings
// search/clipboardHistory and SearchOverlay renders it -- a
// copied password outlived the copy on disk, in plaintext,
// shown in Search. Real SystemController, offscreen clipboard,
// throwaway HOME (runner script).
#include "systemcontroller.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QSettings>
#include <cstdio>

static int failures = 0;
static void expect(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

static void setClip(const QString& text, const QStringList& extraFormats) {
    auto* md = new QMimeData;
    md->setText(text);
    for (const QString& f : extraFormats)
        md->setData(f, QByteArrayLiteral("secret"));
    QGuiApplication::clipboard()->setMimeData(md);
    QCoreApplication::processEvents();
}

static QString persistedRaw() {
    QSettings settings;
    settings.sync();
    return settings.value(QStringLiteral("search/clipboardHistory"))
        .toString();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    SystemController ctl;
    ctl.clearClipboardHistory();

    // Legit plain copy still archives (feature preserved).
    setClip(QStringLiteral("weekly shopping list"), {});
    expect(ctl.clipboardHistory().contains(
               QStringLiteral("weekly shopping list")),
           "plain copy archived");

    // Password-manager concealed copies never archive.
    setClip(QStringLiteral("hunter2-vault-secret"),
            {QStringLiteral("application/x-kde-passwordManagerHint")});
    expect(!ctl.clipboardHistory().contains(
               QStringLiteral("hunter2-vault-secret")),
           "x-kde-passwordManagerHint copy not archived");
    expect(!persistedRaw().contains(
               QStringLiteral("hunter2-vault-secret")),
           "concealed secret absent from persisted history");

    setClip(QStringLiteral("bare-hint-secret"),
            {QStringLiteral("x-kde-passwordManagerHint")});
    expect(!ctl.clipboardHistory().contains(
               QStringLiteral("bare-hint-secret")),
           "bare passwordManagerHint copy not archived");

    setClip(QStringLiteral("concealed-type-secret"),
            {QStringLiteral("org.nspasteboard.ConcealedType")});
    expect(!ctl.clipboardHistory().contains(
               QStringLiteral("concealed-type-secret")),
           "ConcealedType copy not archived");

    setClip(QStringLiteral("transient-type-secret"),
            {QStringLiteral("org.nspasteboard.TransientType")});
    expect(!ctl.clipboardHistory().contains(
               QStringLiteral("transient-type-secret")),
           "TransientType copy not archived");

    setClip(QStringLiteral("case-variant-secret"),
            {QStringLiteral("APPLICATION/X-KDE-PASSWORDMANAGERHINT")});
    expect(!ctl.clipboardHistory().contains(
               QStringLiteral("case-variant-secret")),
           "case-variant hint copy not archived");

    // A concealed copy purges the same string archived earlier
    // from a plain copy (the marker is the source saying: this
    // string is a secret, wherever it was copied from before).
    setClip(QStringLiteral("purge-me-secret"), {});
    expect(ctl.clipboardHistory().contains(
               QStringLiteral("purge-me-secret")),
           "plain copy archived before purge check");
    setClip(QStringLiteral("purge-me-secret"),
            {QStringLiteral("application/x-kde-passwordManagerHint")});
    expect(!ctl.clipboardHistory().contains(
               QStringLiteral("purge-me-secret")),
           "concealed copy purges earlier plain archive");
    expect(!persistedRaw().contains(QStringLiteral("purge-me-secret")),
           "purged secret absent from persisted history");

    // Existing behaviour preserved: bare verification codes are
    // not archived, ordinary text still is, newest first.
    setClip(QStringLiteral("123456"), {});
    expect(!ctl.clipboardHistory().contains(QStringLiteral("123456")),
           "bare verification code still not archived");
    setClip(QStringLiteral("after concealed, still works"), {});
    expect(!ctl.clipboardHistory().isEmpty()
               && ctl.clipboardHistory().first()
                   == QStringLiteral("after concealed, still works"),
           "plain copy after concealed copies archives newest-first");
    expect(ctl.clipboardHistory().contains(
               QStringLiteral("weekly shopping list")),
           "earlier plain entries survive concealed copies");

    std::printf(failures ? "%d failure(s)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
